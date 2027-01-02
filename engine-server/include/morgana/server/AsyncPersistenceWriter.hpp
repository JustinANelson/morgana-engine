#pragma once

#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ServerState.hpp"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../AsyncPersistenceWriter.kt.
// Offloads periodic persistence writes from the tick loop onto a dedicated single-thread writer.
// Generation counters ensure stale queued writes never overwrite newer synchronous saves.
// Lock order: dataStore_.inTransaction(...) ALWAYS before charLock(id).
class AsyncPersistenceWriter {
public:
    explicit AsyncPersistenceWriter(persistence::MorganaDataStore& dataStore);
    ~AsyncPersistenceWriter();

    AsyncPersistenceWriter(const AsyncPersistenceWriter&) = delete;
    AsyncPersistenceWriter& operator=(const AsyncPersistenceWriter&) = delete;

    void enqueueAutosave(
        const std::vector<domain::entity::CharacterState>& characters,
        const persistence::ServerState& serverState
    );
    void enqueueWorldObjects(int mapId, const std::vector<domain::entity::WorldObject>& objects);
    void saveWorldObjectsNow(int mapId, const std::vector<domain::entity::WorldObject>& objects);
    void enqueueHome(const domain::entity::OwnedHome& home);
    void saveHomeNow(const domain::entity::OwnedHome& home);
    void enqueueExploration(const domain::entity::ExplorationDocument& doc);
    void saveCharacterNow(const domain::entity::CharacterState& character);
    void invalidateCharacter(const std::string& characterId);
    void saveExplorationNow(const domain::entity::ExplorationDocument& doc);
    void saveServerStateNow(const persistence::ServerState& serverState);

    void flush();
    void close();

private:
    struct PendingAutosave {
        std::vector<std::pair<int64_t, domain::entity::CharacterState>> characters;
        int64_t serverStateGen = 0;
        persistence::ServerState serverState;
    };

    std::mutex& charLock(const std::string& id);
    int64_t nextCharacterGenLocked(const std::string& id);
    int64_t nextExplorationGenLocked(const std::string& id);

    void submitSafely(std::function<void()> task);
    void workerLoop();
    void drainAutosave();
    void writeExplorationIfCurrent(const domain::entity::ExplorationDocument& doc, int64_t gen);

    persistence::MorganaDataStore& dataStore_;

    std::array<std::mutex, 64> charLocks_;
    std::mutex genMu_;
    std::map<std::string, int64_t> charGenerations_;
    std::map<std::string, int64_t> explorationGenerations_;

    std::mutex worldObjectMu_;
    std::map<int, int64_t> worldObjectGenerations_;

    std::mutex homeMu_;
    std::map<std::string, int64_t> homeGenerations_;

    std::mutex serverStateMu_;
    int64_t serverStateGeneration_ = 0;

    std::mutex pendingAutosaveMu_;
    std::optional<PendingAutosave> pendingAutosave_;
    std::atomic<bool> autosaveScheduled_{false};

    std::atomic<bool> closed_{false};
    std::mutex queueMu_;
    std::condition_variable queueCv_;
    std::condition_variable idleCv_;
    std::deque<std::function<void()>> queue_;
    bool stopWorker_ = false;
    bool busy_ = false;
    std::thread worker_;
};

} // namespace morgana::server
