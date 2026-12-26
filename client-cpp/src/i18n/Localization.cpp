#include "i18n/Localization.hpp"

#include "i18n/Utf8.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

namespace morgana::i18n {

// ---------------------------------------------------------------------------------------------------------------
// Plural rules (CLDR cardinal rules for integers, the common languages; anything else uses one/other)
// ---------------------------------------------------------------------------------------------------------------

namespace {

using PC = PluralCategory;

std::string primarySubtag(std::string_view tag) {
    std::string out;
    for (char c : tag) {
        if (c == '-' || c == '_') break;
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

PluralRule makeRule(std::string id, std::vector<PC> cats) {
    PluralRule r;
    r.id = std::move(id);
    r.categories = std::move(cats);
    return r;
}

} // namespace

PluralCategory PluralRule::categoryFor(long long n) const {
    const long long a = n < 0 ? -n : n;
    const long long m10 = a % 10;
    const long long m100 = a % 100;
    if (id == "none") return PC::Other;
    if (id == "fr") return a <= 1 ? PC::One : PC::Other;
    if (id == "ru") {
        if (m10 == 1 && m100 != 11) return PC::One;
        if (m10 >= 2 && m10 <= 4 && !(m100 >= 12 && m100 <= 14)) return PC::Few;
        return PC::Many;
    }
    if (id == "pl") {
        if (a == 1) return PC::One;
        if (m10 >= 2 && m10 <= 4 && !(m100 >= 12 && m100 <= 14)) return PC::Few;
        return PC::Many;
    }
    if (id == "cs") {
        if (a == 1) return PC::One;
        if (a >= 2 && a <= 4) return PC::Few;
        return PC::Other;
    }
    if (id == "ro") {
        if (a == 1) return PC::One;
        if (a == 0 || (m100 >= 2 && m100 <= 19)) return PC::Few;
        return PC::Other;
    }
    if (id == "lt") {
        if (m10 == 1 && !(m100 >= 11 && m100 <= 19)) return PC::One;
        if (m10 >= 2 && !(m100 >= 11 && m100 <= 19)) return PC::Few;
        return PC::Other;
    }
    if (id == "lv") {
        if (m10 == 0 || (m100 >= 11 && m100 <= 19)) return PC::Zero;
        if (m10 == 1 && m100 != 11) return PC::One;
        return PC::Other;
    }
    if (id == "he") {
        if (a == 1) return PC::One;
        if (a == 2) return PC::Two;
        return PC::Other;
    }
    if (id == "ar") {
        if (a == 0) return PC::Zero;
        if (a == 1) return PC::One;
        if (a == 2) return PC::Two;
        if (m100 >= 3 && m100 <= 10) return PC::Few;
        if (m100 >= 11 && m100 <= 99) return PC::Many;
        return PC::Other;
    }
    if (id == "ga") {
        if (a == 1) return PC::One;
        if (a == 2) return PC::Two;
        if (a >= 3 && a <= 6) return PC::Few;
        if (a >= 7 && a <= 10) return PC::Many;
        return PC::Other;
    }
    if (id == "sl") {
        if (m100 == 1) return PC::One;
        if (m100 == 2) return PC::Two;
        if (m100 == 3 || m100 == 4) return PC::Few;
        return PC::Other;
    }
    return a == 1 ? PC::One : PC::Other;
}

std::size_t PluralRule::formIndex(long long n) const {
    const PC c = categoryFor(n);
    for (std::size_t i = 0; i < categories.size(); ++i) {
        if (categories[i] == c) return i;
    }
    return categories.empty() ? 0 : categories.size() - 1;
}

PluralRule pluralRuleFor(std::string_view languageTag) {
    const std::string lang = primarySubtag(languageTag);
    static const std::set<std::string> none{"ja", "zh", "ko", "th", "vi", "id", "ms", "lo", "my", "km", "yue", "jv"};
    static const std::set<std::string> fr{"fr", "hy", "kab", "ff"};
    static const std::set<std::string> ru{"ru", "uk", "be", "sr", "hr", "bs"};
    static const std::set<std::string> cs{"cs", "sk"};
    if (none.count(lang)) return makeRule("none", {PC::Other});
    if (fr.count(lang)) return makeRule("fr", {PC::One, PC::Other});
    // Brazilian Portuguese counts 0 and 1 as singular; European Portuguese only 1.
    if (lang == "pt") {
        std::string t = normalizeTag(languageTag);
        if (t == "pt-PT") return makeRule("en", {PC::One, PC::Other});
        return makeRule("fr", {PC::One, PC::Other});
    }
    if (ru.count(lang)) return makeRule("ru", {PC::One, PC::Few, PC::Many});
    if (lang == "pl") return makeRule("pl", {PC::One, PC::Few, PC::Many});
    if (cs.count(lang)) return makeRule("cs", {PC::One, PC::Few, PC::Other});
    if (lang == "ro") return makeRule("ro", {PC::One, PC::Few, PC::Other});
    if (lang == "lt") return makeRule("lt", {PC::One, PC::Few, PC::Other});
    if (lang == "lv") return makeRule("lv", {PC::Zero, PC::One, PC::Other});
    if (lang == "he" || lang == "iw") return makeRule("he", {PC::One, PC::Two, PC::Other});
    if (lang == "ar") return makeRule("ar", {PC::Zero, PC::One, PC::Two, PC::Few, PC::Many, PC::Other});
    if (lang == "ga") return makeRule("ga", {PC::One, PC::Two, PC::Few, PC::Many, PC::Other});
    if (lang == "sl") return makeRule("sl", {PC::One, PC::Two, PC::Few, PC::Other});
    return makeRule("en", {PC::One, PC::Other});
}

// ---------------------------------------------------------------------------------------------------------------
// Formatting
// ---------------------------------------------------------------------------------------------------------------

namespace {

template <typename Lookup>
std::string formatWith(std::string_view pattern, Lookup&& lookup) {
    std::string out;
    out.reserve(pattern.size() + 16);
    for (std::size_t i = 0; i < pattern.size();) {
        const char c = pattern[i];
        if (c == '{' && i + 1 < pattern.size() && pattern[i + 1] == '{') { out.push_back('{'); i += 2; continue; }
        if (c == '}' && i + 1 < pattern.size() && pattern[i + 1] == '}') { out.push_back('}'); i += 2; continue; }
        if (c == '{') {
            const std::size_t close = pattern.find('}', i + 1);
            if (close != std::string_view::npos) {
                const std::string_view key = pattern.substr(i + 1, close - i - 1);
                if (const std::string* v = lookup(key)) {
                    out += *v;
                    i = close + 1;
                    continue;
                }
            }
        }
        out.push_back(c);
        ++i;
    }
    return out;
}

bool isPlaceholderName(std::string_view key) {
    if (key.empty() || key.size() > 64) return false;
    for (char c : key) {
        const auto u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '.' || c == '-')) return false;
    }
    return true;
}

} // namespace

std::string format(std::string_view pattern, const std::vector<std::pair<std::string, std::string>>& args) {
    return formatWith(pattern, [&](std::string_view key) -> const std::string* {
        for (const auto& [k, v] : args) if (k == key) return &v;
        return nullptr;
    });
}

std::string format(std::string_view pattern, Args args) {
    return formatWith(pattern, [&](std::string_view key) -> const std::string* {
        for (const auto& a : args) if (a.key == key) return &a.value;
        return nullptr;
    });
}

std::vector<std::string> placeholders(std::string_view pattern) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        if (pattern[i] == '{' && i + 1 < pattern.size() && pattern[i + 1] == '{') { ++i; continue; }
        if (pattern[i] != '{') continue;
        const std::size_t close = pattern.find('}', i + 1);
        if (close == std::string_view::npos) break;
        const std::string_view key = pattern.substr(i + 1, close - i - 1);
        if (isPlaceholderName(key) && std::find(out.begin(), out.end(), key) == out.end()) out.emplace_back(key);
        i = close;
    }
    return out;
}

std::string pseudoLocalize(std::string_view text) {
    static const char* const kLower[26] = {
        "\xC3\xA5", "\xC6\x80", "\xC3\xA7", "\xC3\xB0", "\xC3\xA9", "\xC6\x92", "\xC4\x9D", "\xC4\xA5", "\xC3\xAE",
        "\xC4\xB5", "\xC4\xB7", "\xC4\xBC", "m", "\xC3\xB1", "\xC3\xB6", "\xC3\xBE", "q", "\xC5\x95", "\xC5\xA1",
        "\xC5\xA3", "\xC3\xBC", "v", "\xC5\xB5", "x", "\xC3\xBD", "\xC5\xBE"};
    static const char* const kUpper[26] = {
        "\xC3\x85", "\xC6\x81", "\xC3\x87", "\xC3\x90", "\xC3\x89", "F", "\xC4\x9C", "\xC4\xA4", "\xC3\x8E",
        "\xC4\xB4", "\xC4\xB6", "\xC4\xBB", "M", "\xC3\x91", "\xC3\x96", "\xC3\x9E", "Q", "\xC5\x94", "\xC5\xA0",
        "\xC5\xA2", "\xC3\x9C", "V", "\xC5\xB4", "X", "\xC3\x9D", "\xC5\xBD"};
    std::string out = "[";
    std::size_t letters = 0;
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '{') {
            const std::size_t close = text.find('}', i + 1);
            if (close != std::string_view::npos && isPlaceholderName(text.substr(i + 1, close - i - 1))) {
                out.append(text.substr(i, close - i + 1));
                i = close + 1;
                continue;
            }
        }
        if (c >= 'a' && c <= 'z') { out += kLower[c - 'a']; ++letters; }
        else if (c >= 'A' && c <= 'Z') { out += kUpper[c - 'A']; ++letters; }
        else out.push_back(c);
        ++i;
    }
    // About a third longer, the usual growth from English to German or Finnish.
    const std::size_t pad = (letters + 2) / 3;
    if (pad > 0) out.push_back(' ');
    for (std::size_t i = 0; i < pad; ++i) out.push_back('~');
    out.push_back(']');
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Tags
// ---------------------------------------------------------------------------------------------------------------

std::string normalizeTag(std::string_view tag) {
    std::string out;
    std::size_t index = 0;
    std::string part;
    auto flush = [&]() {
        if (part.empty()) return;
        if (index == 0) {
            for (auto& ch : part) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        } else if (part.size() == 4) {
            for (auto& ch : part) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            part[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(part[0])));
        } else if (part.size() == 2 || (part.size() == 3 && std::isdigit(static_cast<unsigned char>(part[0])))) {
            for (auto& ch : part) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        } else {
            for (auto& ch : part) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        if (!out.empty()) out.push_back('-');
        out += part;
        part.clear();
        ++index;
    };
    for (char c : tag) {
        if (c == '-' || c == '_') flush();
        else if (c == '.' || c == '@') break; // POSIX "fr_FR.UTF-8@euro"
        else part.push_back(c);
    }
    flush();
    return out;
}

std::vector<std::string> fallbackChain(std::string_view tag) {
    std::vector<std::string> out;
    std::string t = normalizeTag(tag);
    while (!t.empty()) {
        out.push_back(t);
        const std::size_t dash = t.rfind('-');
        if (dash == std::string::npos) break;
        t.erase(dash);
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------
// Catalog
// ---------------------------------------------------------------------------------------------------------------

namespace {

std::vector<std::string> readForms(const nlohmann::json& v, const std::string& where) {
    std::vector<std::string> forms;
    if (v.is_string()) {
        forms.push_back(v.get<std::string>());
    } else if (v.is_array()) {
        for (const auto& f : v) {
            if (!f.is_string()) throw std::runtime_error(where + ": plural forms must be strings");
            forms.push_back(f.get<std::string>());
        }
    } else {
        throw std::runtime_error(where + ": a translation must be a string or an array of plural forms");
    }
    // An all-empty entry is untranslated.
    if (std::all_of(forms.begin(), forms.end(), [](const std::string& s) { return s.empty(); })) forms.clear();
    return forms;
}

} // namespace

Catalog Catalog::parse(const nlohmann::json& json) {
    if (!json.is_object()) throw std::runtime_error("a language file must be a JSON object");
    Catalog c;
    c.language = normalizeTag(json.value("language", std::string{}));
    if (c.language.empty()) throw std::runtime_error("a language file needs \"language\" (for example \"fr\" or \"pt-BR\")");
    c.name = json.value("name", c.language);
    c.plural = json.contains("plural") && json["plural"].is_string()
        ? pluralRuleFor(json["plural"].get<std::string>() == "none" ? "ja" : json["plural"].get<std::string>())
        : pluralRuleFor(c.language);
    if (json.contains("fonts") && json["fonts"].is_array()) {
        for (const auto& f : json["fonts"]) if (f.is_string()) c.fonts.push_back(f.get<std::string>());
    }
    if (json.contains("strings")) {
        if (!json["strings"].is_object()) throw std::runtime_error("\"strings\" must be an object");
        for (const auto& [k, v] : json["strings"].items()) {
            auto forms = readForms(v, "strings[\"" + k + "\"]");
            if (!forms.empty()) c.strings.emplace(k, std::move(forms));
        }
    }
    if (json.contains("contexts")) {
        if (!json["contexts"].is_object()) throw std::runtime_error("\"contexts\" must be an object");
        for (const auto& [ctx, table] : json["contexts"].items()) {
            if (!table.is_object()) throw std::runtime_error("contexts[\"" + ctx + "\"] must be an object");
            for (const auto& [k, v] : table.items()) {
                auto forms = readForms(v, "contexts[\"" + ctx + "\"][\"" + k + "\"]");
                if (!forms.empty()) c.contexts[ctx].emplace(k, std::move(forms));
            }
        }
    }
    return c;
}

Catalog Catalog::parseText(std::string_view text) {
    nlohmann::json j;
    try {
        j = nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception& e) {
        throw std::runtime_error(std::string("not valid JSON: ") + e.what());
    }
    return parse(j);
}

const std::vector<std::string>* Catalog::find(std::string_view source) const {
    const auto it = strings.find(std::string(source));
    return it == strings.end() ? nullptr : &it->second;
}

const std::vector<std::string>* Catalog::find(std::string_view context, std::string_view source) const {
    const auto ct = contexts.find(std::string(context));
    if (ct == contexts.end()) return nullptr;
    const auto it = ct->second.find(std::string(source));
    return it == ct->second.end() ? nullptr : &it->second;
}

// ---------------------------------------------------------------------------------------------------------------
// Localizer
// ---------------------------------------------------------------------------------------------------------------

Localizer& localizer() {
    static Localizer instance;
    return instance;
}

void Localizer::reset() {
    engine_.clear();
    game_.clear();
    language_.clear();
    rebuild();
}

void Localizer::addEngineCatalog(Catalog catalog) {
    engine_.push_back(std::move(catalog));
    rebuild();
}

void Localizer::clearGameCatalogs() {
    if (game_.empty()) return;
    game_.clear();
    rebuild();
}

void Localizer::addGameCatalog(Catalog catalog) {
    game_.push_back(std::move(catalog));
    rebuild();
}

void Localizer::setLanguage(std::string_view tag) {
    std::string t = normalizeTag(tag);
    if (t == "en") t.clear();
    if (t == language_) return;
    language_ = std::move(t);
    rebuild();
}

std::vector<LanguageInfo> Localizer::availableLanguages() const {
    std::vector<LanguageInfo> out{{"en", "English"}, {std::string(kPseudoTag), "Pseudo (test)"}};
    auto add = [&](const Catalog& c) {
        for (const auto& l : out) if (l.tag == c.language) return;
        out.push_back({c.language, c.name.empty() ? c.language : c.name});
    };
    for (const auto& c : game_) add(c);
    for (const auto& c : engine_) add(c);
    std::sort(out.begin(), out.end(), [](const LanguageInfo& a, const LanguageInfo& b) { return a.tag < b.tag; });
    return out;
}

std::vector<std::string> Localizer::fonts() const {
    std::vector<std::string> out;
    for (const Catalog* c : active_) {
        for (const auto& f : c->fonts) {
            if (std::find(out.begin(), out.end(), f) == out.end()) out.push_back(f);
        }
    }
    return out;
}

void Localizer::rebuild() {
    ++revision_;
    cache_.clear();
    contextCache_.clear();
    active_.clear();
    patterns_.clear();
    plural_ = pluralRuleFor(language_.empty() ? "en" : language_);
    if (language_.empty() || isPseudo()) return;
    for (const std::string& t : fallbackChain(language_)) {
        for (const auto& c : game_) if (c.language == t) active_.push_back(&c);
        for (const auto& c : engine_) if (c.language == t) active_.push_back(&c);
    }
    if (!active_.empty()) plural_ = active_.front()->plural;

    // Server text is matched against every source string with placeholders. Longer literal text first, so the most
    // specific pattern wins ("You hit {t} for {n} (critical)." before "You hit {t} for {n}").
    std::set<std::string> seen;
    for (const Catalog* c : active_) {
        for (const auto& [source, forms] : c->strings) {
            if (source.find('{') == std::string::npos || !seen.insert(source).second) continue;
            Pattern p;
            p.source = source;
            std::string literal;
            for (std::size_t i = 0; i < source.size();) {
                if (source[i] == '{') {
                    const std::size_t close = source.find('}', i + 1);
                    if (close != std::string::npos && isPlaceholderName(std::string_view(source).substr(i + 1, close - i - 1))) {
                        p.literals.push_back(literal);
                        literal.clear();
                        p.names.push_back(source.substr(i + 1, close - i - 1));
                        i = close + 1;
                        continue;
                    }
                }
                literal.push_back(source[i]);
                ++i;
            }
            p.literals.push_back(literal);
            if (p.names.empty()) continue;
            // Two placeholders with nothing between them cannot be told apart.
            bool ambiguous = false;
            for (std::size_t i = 1; i + 1 < p.literals.size(); ++i) if (p.literals[i].empty()) ambiguous = true;
            if (!ambiguous) patterns_.push_back(std::move(p));
        }
    }
    auto literalLen = [](const Pattern& p) {
        std::size_t n = 0;
        for (const auto& l : p.literals) n += l.size();
        return n;
    };
    std::stable_sort(patterns_.begin(), patterns_.end(), [&](const Pattern& a, const Pattern& b) {
        const auto la = literalLen(a), lb = literalLen(b);
        if (la != lb) return la > lb;
        return a.source < b.source;
    });
}

const std::vector<std::string>* Localizer::lookup(std::string_view source) const {
    for (const Catalog* c : active_) if (const auto* f = c->find(source)) return f;
    return nullptr;
}

const std::vector<std::string>* Localizer::lookupContext(std::string_view context, std::string_view source) const {
    for (const Catalog* c : active_) if (const auto* f = c->find(context, source)) return f;
    return nullptr;
}

std::string Localizer::finish(std::string_view text) const {
    return isPseudo() ? pseudoLocalize(text) : std::string(text);
}

const std::string& Localizer::tr(std::string_view source) {
    std::string key(source);
    if (auto it = cache_.find(key); it != cache_.end()) return it->second;
    std::string value;
    if (const auto* f = lookup(source)) value = f->front();
    else value = finish(source);
    return cache_.emplace(std::move(key), std::move(value)).first->second;
}

const std::string& Localizer::trc(std::string_view context, std::string_view source) {
    std::string key(context);
    key.push_back('\x04');
    key.append(source);
    if (auto it = contextCache_.find(key); it != contextCache_.end()) return it->second;
    std::string value;
    if (const auto* f = lookupContext(context, source)) value = f->front();
    else if (const auto* g = lookup(source)) value = g->front();
    else value = finish(source);
    return contextCache_.emplace(std::move(key), std::move(value)).first->second;
}

std::string Localizer::trf(std::string_view source, Args args) {
    return morgana::i18n::format(tr(source), args);
}

std::string Localizer::trn(std::string_view singular, std::string_view plural, long long n, Args args) {
    std::string pattern;
    if (const auto* f = lookup(singular)) {
        pattern = (*f)[std::min(plural_.formIndex(n), f->size() - 1)];
    } else {
        pattern = finish(n == 1 ? singular : plural);
    }
    std::vector<std::pair<std::string, std::string>> all;
    all.emplace_back("n", std::to_string(n));
    for (const auto& a : args) all.emplace_back(std::string(a.key), a.value);
    return morgana::i18n::format(pattern, all);
}

namespace {

/** Matches [text] against literal/placeholder chunks; each placeholder takes at least one character, shortest first. */
bool matchChunks(std::string_view text, const std::vector<std::string>& literals, std::size_t index,
                 std::vector<std::string>& captures) {
    if (index == literals.size() - 1) return text == literals.back();
    const std::string& lit = literals[index];
    if (text.substr(0, lit.size()) != lit) return false;
    text.remove_prefix(lit.size());
    const std::string& nextLit = literals[index + 1];
    const bool last = index + 1 == literals.size() - 1;
    if (last) {
        if (text.size() <= nextLit.size()) return false;
        if (text.substr(text.size() - nextLit.size()) != nextLit) return false;
        captures.emplace_back(text.substr(0, text.size() - nextLit.size()));
        return true;
    }
    for (std::size_t pos = nextLit.empty() ? 1 : text.find(nextLit, 1); pos != std::string_view::npos && pos <= text.size();
         pos = text.find(nextLit, pos + 1)) {
        captures.emplace_back(text.substr(0, pos));
        if (matchChunks(text.substr(pos), literals, index + 1, captures)) return true;
        captures.pop_back();
        if (nextLit.empty()) break;
    }
    return false;
}

} // namespace

std::string Localizer::localizeServerText(std::string_view text) {
    if (text.empty()) return {};
    if (language_.empty()) return std::string(text);
    if (isPseudo()) return pseudoLocalize(text);
    if (const auto* f = lookup(text)) return f->front();
    for (const Pattern& p : patterns_) {
        if (text.size() < p.literals.front().size() || text.substr(0, p.literals.front().size()) != p.literals.front()) continue;
        std::vector<std::string> captures;
        // Leading literal checked above; matchChunks re-checks it cheaply.
        if (!matchChunks(text, p.literals, 0, captures) || captures.size() != p.names.size()) continue;
        const auto* forms = lookup(p.source);
        if (!forms) continue;
        std::vector<std::pair<std::string, std::string>> args;
        for (std::size_t i = 0; i < p.names.size(); ++i) {
            const auto* inner = lookup(captures[i]);
            args.emplace_back(p.names[i], inner ? inner->front() : captures[i]);
        }
        return morgana::i18n::format(forms->front(), args);
    }
    return std::string(text);
}

std::string Localizer::localizeContent(std::string_view text) {
    if (text.empty() || language_.empty()) return std::string(text);
    if (isPseudo()) return pseudoLocalize(text);
    if (const auto* f = lookup(text)) return f->front();
    return std::string(text);
}

} // namespace morgana::i18n
