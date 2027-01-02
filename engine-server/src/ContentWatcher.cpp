#include "morgana/server/ContentWatcher.hpp"

#include <chrono>

namespace morgana::server {

namespace {

int64_t nowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
}

bool endsWith(const std::string& s, std::string_view suffix) noexcept {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace

ContentWatcher::ContentWatcher(
    std::vector<WatchedTree> trees,
    int64_t debounceMs,
    std::function<void(const std::set<std::string>&)> onChange
) : trees_(std::move(trees)),
    debounceMs_(debounceMs),
    onChange_(std::move(onChange)) {}

ContentWatcher::ContentWatcher(
    const std::filesystem::path& worldDir,
    int64_t debounceMs,
    std::function<void()> onChange
) : ContentWatcher(
        std::vector<WatchedTree>{WatchedTree{
            ChangeKind::kContent,
            worldDir,
            false,
            [](const std::string& name) { return endsWith(name, ".json"); }
        }},
        debounceMs,
        [cb = std::move(onChange)](const std::set<std::string>&) {
            if (cb) cb();
        }
    ) {}

ContentWatcher::~ContentWatcher() {
    close();
}

bool ContentWatcher::counts(const std::string& name, const WatchedTree& tree) {
    if (name.empty() || name.front() == '.') return false;
    if (endsWith(name, "~") || endsWith(name, ".tmp")) return false;
    return !tree.accepts || tree.accepts(name);
}

std::map<std::string, ContentWatcher::FileStamp> ContentWatcher::scanTree(const WatchedTree& tree) {
    std::map<std::string, FileStamp> result;
    std::error_code ec;
    if (!std::filesystem::exists(tree.dir, ec)) return result;

    auto recordEntry = [&](const std::filesystem::directory_entry& entry) {
        std::error_code entryEc;
        if (!entry.is_regular_file(entryEc) || entryEc) return;
        const std::string name = entry.path().filename().string();
        if (!counts(name, tree)) return;
        FileStamp stamp;
        stamp.writeTime = entry.last_write_time(entryEc);
        if (entryEc) return;
        stamp.size = entry.file_size(entryEc);
        if (entryEc) return;
        result[entry.path().lexically_normal().generic_string()] = stamp;
    };

    if (tree.recursive) {
        std::filesystem::recursive_directory_iterator it(
            tree.dir,
            std::filesystem::directory_options::skip_permission_denied,
            ec
        );
        std::filesystem::recursive_directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            recordEntry(*it);
        }
    } else {
        // World content tree watches root and one level of collection folders.
        std::filesystem::directory_iterator it(
            tree.dir,
            std::filesystem::directory_options::skip_permission_denied,
            ec
        );
        std::filesystem::directory_iterator end;
        for (; !ec && it != end; it.increment(ec)) {
            std::error_code dirEc;
            if (it->is_directory(dirEc) && !dirEc) {
                std::filesystem::directory_iterator subIt(
                    it->path(),
                    std::filesystem::directory_options::skip_permission_denied,
                    dirEc
                );
                std::filesystem::directory_iterator subEnd;
                for (; !dirEc && subIt != subEnd; subIt.increment(dirEc)) {
                    recordEntry(*subIt);
                }
            } else {
                recordEntry(*it);
            }
        }
    }
    return result;
}

ContentWatcher& ContentWatcher::start() {
    if (running_.exchange(true)) return *this;
    closed_.store(false);
    baselines_.clear();
    baselines_.reserve(trees_.size());
    for (const auto& tree : trees_) {
        std::error_code ec;
        if (!std::filesystem::exists(tree.dir, ec)) {
            std::filesystem::create_directories(tree.dir, ec);
        }
        baselines_.push_back(scanTree(tree));
    }
    thread_ = std::thread([this]() { loop(); });
    return *this;
}

void ContentWatcher::loop() {
    int64_t pendingSince = 0;
    std::set<std::string> pendingKinds;

    while (running_.load()) {
        {
            std::unique_lock<std::mutex> lock(mu_);
            cv_.wait_for(lock, std::chrono::milliseconds(100), [this]() { return !running_.load(); });
        }
        if (!running_.load()) break;

        const int64_t now = nowMillis();
        for (size_t i = 0; i < trees_.size(); ++i) {
            auto current = scanTree(trees_[i]);
            if (current != baselines_[i]) {
                baselines_[i] = std::move(current);
                pendingSince = now;
                pendingKinds.insert(trees_[i].kind);
            }
        }

        if (pendingSince != 0 && (now - pendingSince) >= debounceMs_) {
            pendingSince = 0;
            std::set<std::string> kinds;
            kinds.swap(pendingKinds);
            if (onChange_) {
                try {
                    onChange_(kinds);
                } catch (...) {
                    // Keep watcher running if reload callback throws.
                }
            }
        }
    }
}

void ContentWatcher::close() {
    if (closed_.exchange(true)) return;
    running_.store(false);
    cv_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

} // namespace morgana::server
