#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../moderation/ModerationService.kt.
enum class SanctionKind {
    BAN,
    MUTE,
};

struct Sanction {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.moderation.Sanction"; }
    std::string accountId;
    std::string accountName;
    SanctionKind kind = SanctionKind::BAN;
    std::string reason;
    std::string byName;
    int64_t atMillis = 0;
    int64_t untilMillis = 0;
    bool operator==(const Sanction&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("accountId", &Sanction::accountId),
            domain::schema::field("accountName", &Sanction::accountName),
            domain::schema::field("kind", &Sanction::kind),
            domain::schema::field("reason", &Sanction::reason),
            domain::schema::field("byName", &Sanction::byName),
            domain::schema::field("atMillis", &Sanction::atMillis),
            domain::schema::field("untilMillis", &Sanction::untilMillis)
        );
    }
};

enum class ReportStatus {
    OPEN,
    CLOSED,
};

struct Report {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.moderation.Report"; }
    int id = 0;
    std::string reporterAccountId;
    std::string reporterName;
    std::string targetName;
    std::string reason;
    int64_t atMillis = 0;
    ReportStatus status = ReportStatus::OPEN;
    std::string closedBy;
    std::string note;
    int64_t closedAtMillis = 0;
    bool operator==(const Report&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &Report::id),
            domain::schema::field("reporterAccountId", &Report::reporterAccountId),
            domain::schema::field("reporterName", &Report::reporterName),
            domain::schema::field("targetName", &Report::targetName),
            domain::schema::field("reason", &Report::reason),
            domain::schema::field("atMillis", &Report::atMillis),
            domain::schema::field("status", &Report::status),
            domain::schema::field("closedBy", &Report::closedBy),
            domain::schema::field("note", &Report::note),
            domain::schema::field("closedAtMillis", &Report::closedAtMillis)
        );
    }
};

struct AuditEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.moderation.AuditEntry"; }
    int64_t atMillis = 0;
    std::string actor;
    std::string action;
    std::string target;
    std::string detail;
    bool operator==(const AuditEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("atMillis", &AuditEntry::atMillis),
            domain::schema::field("actor", &AuditEntry::actor),
            domain::schema::field("action", &AuditEntry::action),
            domain::schema::field("target", &AuditEntry::target),
            domain::schema::field("detail", &AuditEntry::detail)
        );
    }
};

struct ModerationState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.moderation.ModerationState"; }
    std::vector<Sanction> sanctions;
    std::vector<Report> reports;
    int nextReportId = 1;
    bool operator==(const ModerationState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("sanctions", &ModerationState::sanctions),
            domain::schema::field("reports", &ModerationState::reports),
            domain::schema::field("nextReportId", &ModerationState::nextReportId)
        );
    }
};

struct ReportFiled {
    Report report;
};

struct ReportRefused {
    std::string why;
};

using ReportResult = std::variant<ReportFiled, ReportRefused>;

class ModerationService {
public:
    static constexpr const char* kStateFile = "moderation.json";
    static constexpr const char* kLogFile = "moderation-log.jsonl";
    static constexpr size_t kMaxReason = 200;
    static constexpr int64_t kReportCooldownMs = 30'000;
    static constexpr size_t kMaxOpenReports = 200;
    static constexpr size_t kMaxKeptReports = 500;
    static constexpr uintmax_t kMaxLogBytes = 5'000'000;
    static constexpr int64_t kMaxDays = 3650;

    explicit ModerationService(
        std::filesystem::path dir,
        std::function<int64_t()> clock = {}
    );

    Sanction sanction(
        SanctionKind kind,
        std::string_view accountId,
        std::string_view accountName,
        std::string_view reason,
        std::string_view byName,
        int64_t durationMillis
    );

    bool lift(
        SanctionKind kind,
        std::string_view accountId,
        std::string_view accountName,
        std::string_view byName
    );

    std::optional<Sanction> active(SanctionKind kind, std::string_view accountId);
    std::vector<Sanction> activeList(SanctionKind kind);

    ReportResult report(
        std::string_view reporterAccountId,
        std::string_view reporterName,
        std::string_view targetName,
        std::string_view reason
    );

    std::vector<Report> openReports();
    std::optional<Report> closeReport(int id, std::string_view byName, std::string_view note);

    void audit(
        std::string_view actor,
        std::string_view action,
        std::string_view target = "",
        std::string_view detail = ""
    );

    std::vector<AuditEntry> recentAudit(
        const std::optional<std::string>& name = std::nullopt,
        size_t limit = 10
    );

    static std::optional<int64_t> parseDuration(std::string_view text);
    static std::string describeDuration(int64_t untilMillis, int64_t nowMillis);

private:
    ModerationState load();
    void saveLocked();
    void auditLocked(
        std::string_view actor,
        std::string_view action,
        std::string_view target,
        std::string_view detail
    );

    std::filesystem::path dir_;
    std::filesystem::path stateFile_;
    std::filesystem::path logFile_;
    std::function<int64_t()> clock_;
    std::mutex mu_;
    ModerationState state_;
    std::map<std::string, int64_t> lastReportAt_;
};

} // namespace morgana::server

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::server::SanctionKind> {
    static constexpr const char* defName() noexcept { return "com.morgana.server.moderation.SanctionKind"; }
    struct Entry { const char* name; morgana::server::SanctionKind value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        return {{
            {"BAN", morgana::server::SanctionKind::BAN},
            {"MUTE", morgana::server::SanctionKind::MUTE},
        }};
    }
};

template <>
struct EnumTraits<morgana::server::ReportStatus> {
    static constexpr const char* defName() noexcept { return "com.morgana.server.moderation.ReportStatus"; }
    struct Entry { const char* name; morgana::server::ReportStatus value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        return {{
            {"OPEN", morgana::server::ReportStatus::OPEN},
            {"CLOSED", morgana::server::ReportStatus::CLOSED},
        }};
    }
};

} // namespace morgana::domain::schema
