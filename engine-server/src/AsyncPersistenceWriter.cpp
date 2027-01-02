#include "morgana/server/AsyncPersistenceWriter.hpp"

#include <chrono>

namespace morgana::server {

namespace {

size_t stripeIndex(const std::string& id, size_t count) noexcept {
    int32_t h = 0;
    for (unsigned char c : id) {
        h = static_cast<int32_t>(static_cast<uint32_t>(h) * 31u + c);
    }
    return static_cast<size_t>(h & 0x7fffffff) % count;
}

} // namespace

AsyncPersistenceWriter::AsyncPersistenceWriter(persistence::MorganaDataStore& dataStore)
    : dataStore_(dataStore),
      worker_([this]() { workerLoop(); }) {}

AsyncPersistenceWriter::~AsyncPersistenceWriter() {
    close();
}

std::mutex& AsyncPersistenceWriter::charLock(const std::string& id) {
    return charLocks_[stripeIndex(id, charLocks_.size())];
}

int64_t AsyncPersistenceWriter::nextCharacterGenLocked(const std::string& id) {
    std::lock_guard<std::mutex> lock(genMu_);
    return ++charGenerations_[id];
}

int64_t AsyncPersistenceWriter::nextExplorationGenLocked(const std::string& id) {
    std::lock_guard<std::mutex> lock(genMu_);
    return ++explorationGenerations_[id];
}

void AsyncPersistenceWriter::enqueueAutosave(
    const std::vector<domain::entity::CharacterState>& characters,
    const persistence::ServerState& serverState
) {
    if (closed_.load()) return;
    std::vector<std::pair<int64_t, domain::entity::CharacterState>> batch;
    batch.reserve(characters.size());
    for (const auto& ch : characters) {
        int64_t gen = 0;
        {
            std::lock_guard<std::mutex> lock(charLock(ch.id));
            gen = nextCharacterGenLocked(ch.id);
        }
        batch.emplace_back(gen, ch);
    }
    int64_t ssGen = 0;
    {
        std::lock_guard<std::mutex> lock(serverStateMu_);
        ssGen = ++serverStateGeneration_;
    }
    {
        std::lock_guard<std::mutex> lock(pendingAutosaveMu_);
        pendingAutosave_ = PendingAutosave{std::move(batch), ssGen, serverState};
    }
    bool expected = false;
    if (autosaveScheduled_.compare_exchange_strong(expected, true)) {
        submitSafely([this]() { drainAutosave(); });
    }
}

void AsyncPersistenceWriter::enqueueWorldObjects(
    int mapId,
    const std::vector<domain::entity::WorldObject>& objects
) {
    if (closed_.load()) return;
    int64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(worldObjectMu_);
        gen = ++worldObjectGenerations_[mapId];
    }
    submitSafely([this, mapId, gen, objects]() {
        std::lock_guard<std::mutex> lock(worldObjectMu_);
        if (worldObjectGenerations_[mapId] == gen) {
            dataStore_.worldObjects.save(mapId, objects);
        }
    });
}

void AsyncPersistenceWriter::saveWorldObjectsNow(
    int mapId,
    const std::vector<domain::entity::WorldObject>& objects
) {
    std::lock_guard<std::mutex> lock(worldObjectMu_);
    ++worldObjectGenerations_[mapId];
    dataStore_.worldObjects.save(mapId, objects);
}

void AsyncPersistenceWriter::enqueueHome(const domain::entity::OwnedHome& home) {
    if (closed_.load()) return;
    int64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(homeMu_);
        gen = ++homeGenerations_[home.ownerId];
    }
    submitSafely([this, gen, home]() {
        std::lock_guard<std::mutex> lock(homeMu_);
        if (homeGenerations_[home.ownerId] == gen) {
            dataStore_.homes.save(home);
        }
    });
}

void AsyncPersistenceWriter::saveHomeNow(const domain::entity::OwnedHome& home) {
    std::lock_guard<std::mutex> lock(homeMu_);
    ++homeGenerations_[home.ownerId];
    dataStore_.homes.save(home);
}

void AsyncPersistenceWriter::enqueueExploration(const domain::entity::ExplorationDocument& doc) {
    if (closed_.load()) return;
    int64_t gen = 0;
    {
        std::lock_guard<std::mutex> lock(charLock(doc.id));
        gen = nextExplorationGenLocked(doc.id);
    }
    submitSafely([this, doc, gen]() { writeExplorationIfCurrent(doc, gen); });
}

void AsyncPersistenceWriter::saveCharacterNow(const domain::entity::CharacterState& character) {
    // Lock order: dataStore_.inTransaction -> charLock (matches drainAutosave).
    dataStore_.inTransaction([&]() {
        std::lock_guard<std::mutex> lock(charLock(character.id));
        nextCharacterGenLocked(character.id);
        dataStore_.characters.save(character);
    });
}

void AsyncPersistenceWriter::invalidateCharacter(const std::string& characterId) {
    std::lock_guard<std::mutex> lock(charLock(characterId));
    nextCharacterGenLocked(characterId);
    nextExplorationGenLocked(characterId);
}

void AsyncPersistenceWriter::saveExplorationNow(const domain::entity::ExplorationDocument& doc) {
    // Lock order: dataStore_.inTransaction -> charLock (matches drainAutosave).
    dataStore_.inTransaction([&]() {
        std::lock_guard<std::mutex> lock(charLock(doc.id));
        nextExplorationGenLocked(doc.id);
        dataStore_.social.exploration->save(doc.id, doc);
    });
}

void AsyncPersistenceWriter::saveServerStateNow(const persistence::ServerState& serverState) {
    std::lock_guard<std::mutex> lock(serverStateMu_);
    ++serverStateGeneration_;
    dataStore_.saveServerState(serverState);
}

void AsyncPersistenceWriter::flush() {
    if (closed_.load()) return;
    bool hasPending = false;
    {
        std::lock_guard<std::mutex> lock(pendingAutosaveMu_);
        hasPending = pendingAutosave_.has_value();
    }
    bool expected = false;
    if (hasPending && autosaveScheduled_.compare_exchange_strong(expected, true)) {
        submitSafely([this]() { drainAutosave(); });
    }
    std::unique_lock<std::mutex> lock(queueMu_);
    idleCv_.wait(lock, [this]() { return (queue_.empty() && !busy_) || stopWorker_; });
}

void AsyncPersistenceWriter::close() {
    bool expected = false;
    if (!closed_.compare_exchange_strong(expected, true)) return;
    bool hasPending = false;
    {
        std::lock_guard<std::mutex> lock(pendingAutosaveMu_);
        hasPending = pendingAutosave_.has_value();
    }
    bool schedExpected = false;
    if (hasPending && autosaveScheduled_.compare_exchange_strong(schedExpected, true)) {
        std::lock_guard<std::mutex> lock(queueMu_);
        queue_.push_back([this]() { drainAutosave(); });
    }
    {
        std::lock_guard<std::mutex> lock(queueMu_);
        stopWorker_ = true;
    }
    queueCv_.notify_all();
    idleCv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void AsyncPersistenceWriter::submitSafely(std::function<void()> task) {
    if (closed_.load()) return;
    {
        std::lock_guard<std::mutex> lock(queueMu_);
        if (stopWorker_) return;
        queue_.push_back(std::move(task));
    }
    queueCv_.notify_one();
}

void AsyncPersistenceWriter::workerLoop() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(queueMu_);
            queueCv_.wait(lock, [this]() { return !queue_.empty() || stopWorker_; });
            if (queue_.empty() && stopWorker_) {
                busy_ = false;
                idleCv_.notify_all();
                return;
            }
            task = std::move(queue_.front());
            queue_.pop_front();
            busy_ = true;
        }
        try {
            task();
        } catch (...) {
            // Keep background persistence thread alive on transient errors.
        }
        {
            std::lock_guard<std::mutex> lock(queueMu_);
            busy_ = false;
            if (queue_.empty()) {
                idleCv_.notify_all();
            }
        }
    }
}

void AsyncPersistenceWriter::drainAutosave() {
    while (true) {
        autosaveScheduled_.store(false);
        std::optional<PendingAutosave> batch;
        {
            std::lock_guard<std::mutex> lock(pendingAutosaveMu_);
            batch = std::move(pendingAutosave_);
            pendingAutosave_.reset();
        }
        if (!batch.has_value()) return;
        if (!batch->characters.empty()) {
            dataStore_.inTransaction([&]() {
                for (const auto& [gen, ch] : batch->characters) {
                    std::lock_guard<std::mutex> lock(charLock(ch.id));
                    bool isCurrent = false;
                    {
                        std::lock_guard<std::mutex> gLock(genMu_);
                        auto it = charGenerations_.find(ch.id);
                        isCurrent = (it != charGenerations_.end() && it->second == gen);
                    }
                    if (isCurrent) {
                        dataStore_.characters.save(ch);
                    }
                }
            });
        }
        {
            std::lock_guard<std::mutex> lock(serverStateMu_);
            if (serverStateGeneration_ == batch->serverStateGen) {
                dataStore_.saveServerState(batch->serverState);
            }
        }
        bool morePending = false;
        {
            std::lock_guard<std::mutex> lock(pendingAutosaveMu_);
            morePending = pendingAutosave_.has_value();
        }
        bool expected = false;
        if (!morePending || !autosaveScheduled_.compare_exchange_strong(expected, true)) {
            return;
        }
    }
}

void AsyncPersistenceWriter::writeExplorationIfCurrent(
    const domain::entity::ExplorationDocument& doc,
    int64_t gen
) {
    dataStore_.inTransaction([&]() {
        std::lock_guard<std::mutex> lock(charLock(doc.id));
        bool isCurrent = false;
        {
            std::lock_guard<std::mutex> gLock(genMu_);
            auto it = explorationGenerations_.find(doc.id);
            isCurrent = (it != explorationGenerations_.end() && it->second == gen);
        }
        if (isCurrent) {
            dataStore_.social.exploration->save(doc.id, doc);
        }
    });
}

} // namespace morgana::server
