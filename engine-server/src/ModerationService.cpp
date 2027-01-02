#include "morgana/server/ModerationService.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <regex>

namespace morgana::server {

namespace {

int64_t defaultClockMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

std::string toLowerTrim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool isBlank(std::string_view s) noexcept {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

std::string takeMax(std::string_view s, size_t maxLen) {
    return std::string(s.substr(0, std::min(s.size(), maxLen)));
}

std::string kindLower(SanctionKind kind) {
    return (kind == SanctionKind::BAN) ? "ban" : "mute";
}

} // namespace

ModerationService::ModerationService(std::filesystem::path dir, std::function<int64_t()> clock)
    : dir_(std::move(dir)),
      stateFile_(dir_ / kStateFile),
      logFile_(dir_ / kLogFile),
      clock_(clock ? std::move(clock) : std::function<int64_t()>(defaultClockMillis)),
      state_(load()) {}

ModerationState ModerationService::load() {
    std::error_code ec;
    if (!std::filesystem::exists(stateFile_, ec)) return ModerationState{};
    try {
        return domain::schema::fromJson<ModerationState>(
            nlohmann::json::parse(persistence::detail::readAllText(stateFile_))
        );
    } catch (...) {
        const auto broken = dir_ / "moderation.broken.json";
        std::filesystem::rename(stateFile_, broken, ec);
        if (ec) {
            std::filesystem::remove(broken, ec);
            ec.clear();
            std::filesystem::rename(stateFile_, broken, ec);
        }
        return ModerationState{};
    }
}

void ModerationService::saveLocked() {
    std::filesystem::create_directories(dir_);
    persistence::detail::atomicWriteText(
        stateFile_,
        domain::schema::toJson(state_).dump(2)
    );
}

Sanction ModerationService::sanction(
    SanctionKind kind,
    std::string_view accountId,
    std::string_view accountName,
    std::string_view reason,
    std::string_view byName,
    int64_t durationMillis
) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    Sanction s;
    s.accountId = std::string(accountId);
    s.accountName = std::string(accountName);
    s.kind = kind;
    s.reason = takeMax(reason, kMaxReason);
    s.byName = std::string(byName);
    s.atMillis = now;
    s.untilMillis = (durationMillis > 0) ? (now + durationMillis) : 0;

    std::vector<Sanction> next;
    next.reserve(state_.sanctions.size() + 1);
    for (const auto& existing : state_.sanctions) {
        if (!(existing.accountId == accountId && existing.kind == kind)) {
            next.push_back(existing);
        }
    }
    next.push_back(s);
    state_.sanctions = std::move(next);
    saveLocked();
    auditLocked(
        byName,
        kindLower(kind),
        accountName,
        describeDuration(s.untilMillis, now) + ": " + s.reason
    );
    return s;
}

bool ModerationService::lift(
    SanctionKind kind,
    std::string_view accountId,
    std::string_view accountName,
    std::string_view byName
) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    auto it = std::find_if(state_.sanctions.begin(), state_.sanctions.end(), [&](const Sanction& s) {
        return s.accountId == accountId && s.kind == kind;
    });
    if (it == state_.sanctions.end()) return false;
    if (it->untilMillis != 0 && it->untilMillis <= now) {
        state_.sanctions.erase(it);
        saveLocked();
        return false;
    }
    state_.sanctions.erase(it);
    saveLocked();
    auditLocked(byName, "un" + kindLower(kind), accountName, "");
    return true;
}

std::optional<Sanction> ModerationService::active(SanctionKind kind, std::string_view accountId) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    auto it = std::find_if(state_.sanctions.begin(), state_.sanctions.end(), [&](const Sanction& s) {
        return s.accountId == accountId && s.kind == kind;
    });
    if (it == state_.sanctions.end()) return std::nullopt;
    if (it->untilMillis != 0 && it->untilMillis <= now) {
        state_.sanctions.erase(it);
        saveLocked();
        return std::nullopt;
    }
    return *it;
}

std::vector<Sanction> ModerationService::activeList(SanctionKind kind) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    std::vector<Sanction> out;
    for (const auto& s : state_.sanctions) {
        if (s.kind == kind && (s.untilMillis == 0 || s.untilMillis > now)) {
            out.push_back(s);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Sanction& a, const Sanction& b) {
        return a.atMillis > b.atMillis;
    });
    return out;
}

ReportResult ModerationService::report(
    std::string_view reporterAccountId,
    std::string_view reporterName,
    std::string_view targetName,
    std::string_view reason
) {
    std::lock_guard<std::mutex> lock(mu_);
    const int64_t now = clock_();
    const std::string reporterKey(reporterAccountId);
    if (auto it = lastReportAt_.find(reporterKey); it != lastReportAt_.end() && now - it->second < kReportCooldownMs) {
        const int64_t waitSecs = ((kReportCooldownMs - (now - it->second)) / 1000) + 1;
        return ReportRefused{"Please wait " + std::to_string(waitSecs) + " seconds before sending another report."};
    }
    const size_t openCount = static_cast<size_t>(std::count_if(
        state_.reports.begin(),
        state_.reports.end(),
        [](const Report& r) { return r.status == ReportStatus::OPEN; }
    ));
    if (openCount >= kMaxOpenReports) {
        return ReportRefused{"The report queue is full. A moderator will clear it soon."};
    }
    Report r;
    r.id = state_.nextReportId++;
    r.reporterAccountId = reporterKey;
    r.reporterName = std::string(reporterName);
    r.targetName = std::string(targetName);
    r.reason = takeMax(reason, kMaxReason);
    r.atMillis = now;
    r.status = ReportStatus::OPEN;
    state_.reports.push_back(r);
    lastReportAt_[reporterKey] = now;
    saveLocked();
    auditLocked(reporterName, "report", targetName, "#" + std::to_string(r.id) + ": " + r.reason);
    return ReportFiled{std::move(r)};
}

std::vector<Report> ModerationService::openReports() {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<Report> out;
    for (const auto& r : state_.reports) {
        if (r.status == ReportStatus::OPEN) out.push_back(r);
    }
    return out;
}

std::optional<Report> ModerationService::closeReport(int id, std::string_view byName, std::string_view note) {
    std::lock_guard<std::mutex> lock(mu_);
    auto it = std::find_if(state_.reports.begin(), state_.reports.end(), [id](const Report& r) {
        return r.id == id && r.status == ReportStatus::OPEN;
    });
    if (it == state_.reports.end()) return std::nullopt;
    it->status = ReportStatus::CLOSED;
    it->closedBy = std::string(byName);
    it->note = takeMax(note, kMaxReason);
    it->closedAtMillis = clock_();
    const Report closed = *it;
    if (state_.reports.size() > kMaxKeptReports) {
        const size_t drop = state_.reports.size() - kMaxKeptReports;
        state_.reports.erase(state_.reports.begin(), state_.reports.begin() + static_cast<std::ptrdiff_t>(drop));
    }
    saveLocked();
    std::string detail = "#" + std::to_string(id);
    if (!isBlank(note)) detail += ": " + std::string(note);
    auditLocked(byName, "report-closed", closed.targetName, detail);
    return closed;
}

void ModerationService::audit(
    std::string_view actor,
    std::string_view action,
    std::string_view target,
    std::string_view detail
) {
    std::lock_guard<std::mutex> lock(mu_);
    auditLocked(actor, action, target, detail);
}

void ModerationService::auditLocked(
    std::string_view actor,
    std::string_view action,
    std::string_view target,
    std::string_view detail
) {
    std::filesystem::create_directories(dir_);
    std::error_code ec;
    if (std::filesystem::exists(logFile_, ec) && std::filesystem::file_size(logFile_, ec) > kMaxLogBytes) {
        const auto rotated = dir_ / (std::string(kLogFile) + ".1");
        std::filesystem::rename(logFile_, rotated, ec);
        if (ec) {
            std::filesystem::remove(rotated, ec);
            ec.clear();
            std::filesystem::rename(logFile_, rotated, ec);
        }
    }
    AuditEntry entry;
    entry.atMillis = clock_();
    entry.actor = takeMax(actor, 64);
    entry.action = std::string(action);
    entry.target = takeMax(target, 64);
    entry.detail = takeMax(detail, 400);
    std::ofstream ofs(logFile_, std::ios::binary | std::ios::app);
    ofs << domain::schema::toJson(entry).dump() << "\n";
}

std::vector<AuditEntry> ModerationService::recentAudit(
    const std::optional<std::string>& name,
    size_t limit
) {
    std::lock_guard<std::mutex> lock(mu_);
    std::error_code ec;
    if (!std::filesystem::exists(logFile_, ec)) return {};
    std::ifstream ifs(logFile_, std::ios::binary);
    std::vector<AuditEntry> matched;
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        try {
            auto entry = domain::schema::fromJson<AuditEntry>(nlohmann::json::parse(line));
            if (!name.has_value() || equalsIgnoreCase(entry.target, *name) || equalsIgnoreCase(entry.actor, *name)) {
                matched.push_back(std::move(entry));
            }
        } catch (...) {
            // Skip malformed audit lines.
        }
    }
    if (matched.size() > limit) {
        matched.erase(matched.begin(), matched.begin() + static_cast<std::ptrdiff_t>(matched.size() - limit));
    }
    return matched;
}

std::optional<int64_t> ModerationService::parseDuration(std::string_view text) {
    const std::string t = toLowerTrim(text);
    if (t == "perm" || t == "permanent" || t == "forever") return 0;
    static const std::regex kPattern(R"(^(\d{1,6})([mhd])$)");
    std::smatch m;
    if (!std::regex_match(t, m, kPattern)) return std::nullopt;
    const int64_t n = std::stoll(m[1].str());
    const char suffix = m[2].str()[0];
    const int64_t unit = (suffix == 'm') ? 60'000LL : ((suffix == 'h') ? 3'600'000LL : 86'400'000LL);
    if (n <= 0 || n * unit > kMaxDays * 86'400'000LL) return std::nullopt;
    return n * unit;
}

std::string ModerationService::describeDuration(int64_t untilMillis, int64_t nowMillis) {
    if (untilMillis == 0) return "permanent";
    const int64_t diff = std::max<int64_t>(0, untilMillis - nowMillis);
    const int64_t minutes = (diff + 59'999) / 60'000;
    if (minutes >= 1440) {
        return std::to_string(minutes / 1440) + " d " + std::to_string((minutes % 1440) / 60) + " h";
    }
    if (minutes >= 60) {
        return std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
    }
    return std::to_string(minutes) + " min";
}

} // namespace morgana::server
