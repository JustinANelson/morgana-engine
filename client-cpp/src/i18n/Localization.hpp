#pragma once

#include <cstdint>
#include <initializer_list>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Localization: every piece of text the player reads goes through here. No SDL; unit tested.
//
// The source text (English) is the key, as in gettext: code writes tr("Inventory") and a language file maps
// "Inventory" to "Inventaire". A string with no translation shows the English, so a partial translation always works.
// Placeholders are named, {name}, so a translation can reorder them. See wiki/client/localization.md.
namespace morgana::i18n {

/** CLDR plural categories, in the order a language file lists its plural forms. */
enum class PluralCategory { Zero, One, Two, Few, Many, Other };

/**
 * A plural rule: which category a count falls in, and which categories the language uses (the order of the forms
 * in a language file). Rules are named by language ("en", "fr", "ru", "ja", ...).
 */
struct PluralRule {
    std::string id = "en";
    std::vector<PluralCategory> categories{PluralCategory::One, PluralCategory::Other};
    PluralCategory categoryFor(long long n) const;
    /** Index into a language file's plural array for [n]; falls back to the last form. */
    std::size_t formIndex(long long n) const;
};

/** The plural rule for a language tag ("pt-BR" -> Portuguese (Brazil) rule, unknown -> English one/other). */
PluralRule pluralRuleFor(std::string_view languageTag);

/** One value in a format call: a named placeholder and its text. */
struct Arg {
    std::string_view key;
    std::string value;
    Arg(std::string_view k, std::string v) : key(k), value(std::move(v)) {}
    Arg(std::string_view k, const char* v) : key(k), value(v ? v : "") {}
    Arg(std::string_view k, std::string_view v) : key(k), value(v) {}
    Arg(std::string_view k, int v) : key(k), value(std::to_string(v)) {}
    Arg(std::string_view k, long v) : key(k), value(std::to_string(v)) {}
    Arg(std::string_view k, long long v) : key(k), value(std::to_string(v)) {}
    Arg(std::string_view k, unsigned v) : key(k), value(std::to_string(v)) {}
    Arg(std::string_view k, unsigned long v) : key(k), value(std::to_string(v)) {}
    Arg(std::string_view k, unsigned long long v) : key(k), value(std::to_string(v)) {}
};
using Args = std::initializer_list<Arg>;

/**
 * Replaces each {key} in [pattern] with its value. Unknown placeholders are left as written; "{{" and "}}" are
 * literal braces.
 */
std::string format(std::string_view pattern, const std::vector<std::pair<std::string, std::string>>& args);
std::string format(std::string_view pattern, Args args);

/** The placeholder names in [pattern], in order of appearance (duplicates kept once). */
std::vector<std::string> placeholders(std::string_view pattern);

/** Pseudo-localization (language "qps"): accented, bracketed, about a third longer, placeholders kept intact. */
std::string pseudoLocalize(std::string_view text);

/**
 * One language file: `{ "language": "fr", "name": "Français", "plural": "fr", "fonts": [...],
 * "strings": { "source": "translation" | ["one form", "other form"] }, "contexts": { "ctx": { ... } } }`.
 * An empty translation counts as missing.
 */
struct Catalog {
    std::string language;
    std::string name;
    PluralRule plural;
    /** Font files that cover this language's script, tried before the engine font (game asset or engine paths). */
    std::vector<std::string> fonts;
    std::unordered_map<std::string, std::vector<std::string>> strings;
    std::unordered_map<std::string, std::unordered_map<std::string, std::vector<std::string>>> contexts;

    /** Parses a language file. Throws std::runtime_error with a readable message when it is malformed. */
    static Catalog parse(const nlohmann::json& json);
    static Catalog parseText(std::string_view text);

    const std::vector<std::string>* find(std::string_view source) const;
    const std::vector<std::string>* find(std::string_view context, std::string_view source) const;
};

/** A language offered in the settings: its tag and its own name for itself. */
struct LanguageInfo {
    std::string tag;
    std::string name;
};

/** BCP 47 normalisation: "pt_br" -> "pt-BR", "ZH-hant-tw" -> "zh-Hant-TW", "" stays empty. */
std::string normalizeTag(std::string_view tag);

/** The tags to try for [tag], most specific first: "pt-BR" -> {"pt-BR", "pt"}. */
std::vector<std::string> fallbackChain(std::string_view tag);

/**
 * The client's current language: the engine's catalogs (shipped with the client) under the game's (from its
 * assets/lang/ folder), looked up most specific first, then the English source.
 *
 * Results are cached; a returned reference stays valid until the language or a catalog changes.
 */
class Localizer {
public:
    /** The pseudo-language that marks every localized string; always offered. */
    static constexpr std::string_view kPseudoTag = "qps";

    /** Clears everything and goes back to the English source. */
    void reset();

    void addEngineCatalog(Catalog catalog);
    void clearGameCatalogs();
    void addGameCatalog(Catalog catalog);

    /** Picks the language; "" or "en" means the English source. Unknown tags fall back by chain, then to English. */
    void setLanguage(std::string_view tag);
    const std::string& language() const { return language_; }
    bool isPseudo() const { return language_ == kPseudoTag; }
    const PluralRule& pluralRule() const { return plural_; }

    /** Every language a catalog exists for, plus English and the pseudo-language, sorted by tag. */
    std::vector<LanguageInfo> availableLanguages() const;

    /** Fonts the current language's catalogs ask for (game catalogs first). */
    std::vector<std::string> fonts() const;

    const std::string& tr(std::string_view source);
    const std::string& trc(std::string_view context, std::string_view source);
    std::string trf(std::string_view source, Args args);
    std::string trn(std::string_view singular, std::string_view plural, long long n, Args args = {});

    /**
     * Text a server or a game sent (system messages, dialogue, item names, quest text). An exact catalog entry wins;
     * otherwise a catalog entry with placeholders that matches the whole text ("You hit {target} for {damage}.") is
     * used, and the captured values are themselves looked up exactly (an item name inside a message). Text with no
     * match is returned unchanged (pseudo-localized in "qps").
     */
    std::string localizeServerText(std::string_view text);

    /** Content names and descriptions: exact match only (never pattern-matched). */
    std::string localizeContent(std::string_view text);

    /** Bumped whenever the language or a catalog changes, so callers can refresh derived text. */
    std::uint64_t revision() const { return revision_; }

private:
    struct Pattern {
        std::vector<std::string> literals;   // literals.size() == names.size() + 1
        std::vector<std::string> names;
        std::string source;
    };

    void rebuild();
    const std::vector<std::string>* lookup(std::string_view source) const;
    const std::vector<std::string>* lookupContext(std::string_view context, std::string_view source) const;
    std::string finish(std::string_view text) const;

    std::vector<Catalog> engine_;
    std::vector<Catalog> game_;
    std::string language_;
    PluralRule plural_;
    /** Catalogs for the current language, most specific and game first. */
    std::vector<const Catalog*> active_;
    std::vector<Pattern> patterns_;
    std::unordered_map<std::string, std::string> cache_;
    std::unordered_map<std::string, std::string> contextCache_;
    std::uint64_t revision_ = 0;
};

/** The client-wide localizer (UI code is single-threaded). */
Localizer& localizer();

// Short forms for UI code. The literal is the English source text and the key; the extractor
// (tools/i18n/extract.mjs) finds every tr/trc/trf/trn call with a string literal and lists it for translators.
inline const std::string& tr(std::string_view source) { return localizer().tr(source); }
inline const std::string& trc(std::string_view context, std::string_view source) { return localizer().trc(context, source); }
inline std::string trf(std::string_view source, Args args) { return localizer().trf(source, args); }
/** Marks a literal for the extractor without translating it (static tables); translate where it is shown with tr(). */
constexpr const char* N_(const char* source) { return source; }

inline std::string trn(std::string_view singular, std::string_view plural, long long n, Args args = {}) {
    return localizer().trn(singular, plural, n, args);
}

} // namespace morgana::i18n
