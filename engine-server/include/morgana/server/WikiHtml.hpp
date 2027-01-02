#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::server::wiki {

// Exact port of server-app/.../tools/wiki/WikiHtml.kt.
struct WikiCell {
    std::string html;
    std::optional<std::string> sort = std::nullopt;
    std::string cls;
};

struct WikiHtml {
    static std::string esc(std::string_view text);
    static std::string link(std::string_view href, std::string_view text);

    static WikiCell cell(std::string_view text, std::optional<double> sortNum = std::nullopt, std::string_view cls = "");
    static WikiCell cellInt(std::string_view text, int64_t sortNum, std::string_view cls = "");
    static WikiCell rawCell(std::string html, std::optional<double> sortNum = std::nullopt, std::string_view cls = "");
    static WikiCell numInt(int64_t value, std::string_view cls = "num");
    static WikiCell numDouble(double value, std::string_view cls = "num");

    static std::string table(
        const std::vector<std::string>& headers,
        const std::vector<std::vector<WikiCell>>& rows,
        std::string_view id,
        bool filterable = true
    );

    static std::string facts(const std::vector<std::pair<std::string, std::string>>& rows);

    static const std::vector<std::pair<std::string_view, std::string_view>>& nav();

    static std::string page(
        std::string_view title,
        std::string_view gameName,
        std::string_view current,
        std::string_view body
    );

    static const char* css();
    static const char* js();
};

} // namespace morgana::server::wiki
