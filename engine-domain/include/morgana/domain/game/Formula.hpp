#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::domain::game {

class FormulaException : public std::runtime_error {
public:
    FormulaException(std::string message, int position = -1)
        : std::runtime_error(std::move(message)), position_(position) {}

    int position() const noexcept { return position_; }

private:
    int position_;
};

class FormulaEvaluationException : public std::runtime_error {
public:
    explicit FormulaEvaluationException(std::string message)
        : std::runtime_error(std::move(message)) {}
};

// Pure 64-bit signed integer expression language matching core-domain Formula.kt.
class Formula {
public:
    static constexpr size_t kMaxSourceLength = 1000;
    static constexpr int kMaxNodes = 200;
    static constexpr size_t kMaxSteps = 16;
    static constexpr int kMaxDepth = 40;
    static constexpr int64_t kMaxPowExponent = 16;

    using EnvFn = std::function<std::optional<int64_t>(std::string_view)>;

    static Formula parse(std::string_view source);

    int64_t evaluate(const EnvFn& env) const;

    const std::string& source() const noexcept { return source_; }
    const std::vector<std::string>& variables() const noexcept { return variables_; }
    const std::vector<std::string>& stepNames() const noexcept { return stepNames_; }
    int nodeCount() const noexcept { return nodeCount_; }

    struct Node;
    struct Step {
        std::string name;
        std::shared_ptr<const Node> expr;
    };

private:
    Formula(std::string source,
            std::vector<Step> steps,
            std::shared_ptr<const Node> result,
            std::vector<std::string> variables,
            std::vector<std::string> stepNames,
            int nodeCount);

    std::string source_;
    std::vector<Step> steps_;
    std::shared_ptr<const Node> result_;
    std::vector<std::string> variables_;
    std::vector<std::string> stepNames_;
    int nodeCount_ = 0;
};

} // namespace morgana::domain::game
