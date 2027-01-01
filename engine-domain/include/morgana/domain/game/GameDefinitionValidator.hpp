#pragma once

#include "morgana/domain/game/GameDefinition.hpp"

#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::game {

struct GameIssue {
    std::string pointer;
    std::string message;

    std::string toString() const { return pointer + ": " + message; }
    bool operator==(const GameIssue&) const = default;
};

class GameDefinitionException : public std::runtime_error {
public:
    explicit GameDefinitionException(std::vector<GameIssue> issues);
    const std::vector<GameIssue>& issues() const noexcept { return issues_; }

private:
    static std::string formatMessage(const std::vector<GameIssue>& issues);
    std::vector<GameIssue> issues_;
};

struct GameDefinitionValidator {
    static constexpr int kMaxAttributes = 32;
    static constexpr int kMaxVitals = 8;
    static constexpr int kMaxLevelLimit = 1000;

    static std::vector<GameIssue> validate(const GameDefinition& definition);
};

namespace detail {

using IssueFn = std::function<void(const std::string&, const std::string&)>;

bool isBlank(std::string_view sv) noexcept;
std::string toLowerAscii(std::string_view sv);
bool matchesGameId(std::string_view sv) noexcept;
bool matchesIdPattern(std::string_view sv) noexcept;
bool matchesColorPattern(std::string_view sv) noexcept;
bool matchesTileTagPattern(std::string_view sv) noexcept;
bool matchesSlotIdPattern(std::string_view sv) noexcept;
bool matchesWorldFlagIdPattern(std::string_view sv) noexcept;
bool matchesTipIdPattern(std::string_view sv) noexcept;

void checkContentSections(const GameDefinition& definition, const IssueFn& error);
void checkSystemSections(const GameDefinition& definition, const IssueFn& error);
void checkTrailingRules(const GameDefinition& definition, const IssueFn& error);

} // namespace detail

} // namespace morgana::domain::game
