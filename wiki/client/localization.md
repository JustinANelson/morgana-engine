---
type: Reference
title: Client Localization (i18n)
description: How the C++ client translates UI, server messages, and game content using UTF-8, gettext-style catalogs, CLDR plurals, dynamic font fallback chains, and server-delivered language packs.
tags: [client, i18n, localization, fonts, assets]
generated:
  by: gemini
  at: 2026-12-20T23:55:00Z
code:
  - client-cpp/src/i18n/Localization.hpp
  - client-cpp/src/i18n/Localization.cpp
  - client-cpp/src/i18n/TextLocalization.hpp
  - client-cpp/src/i18n/TextLocalization.cpp
  - client-cpp/src/i18n/Utf8.hpp
  - client-cpp/src/i18n/Utf8.cpp
  - client-cpp/src/render/FontRenderer.hpp
  - client-cpp/src/render/FontRenderer.cpp
  - engine-server/include/morgana/server/GameAssets.hpp
  - engine-server/src/GameAssets.cpp
  - engine-server/include/morgana/server/AssetHttpHandler.hpp
  - engine-server/src/AssetHttpHandler.cpp
  - tools/i18n/extract.mjs
  - tools/i18n/audit.mjs
  - tools/agent-coord/lib/i18n-guard.mjs
  - tools/repo-check/test/repo-check.test.mjs
symbols:
  - Localizer
  - Catalog
  - PluralRule
  - localizeServerPacket
  - localizeCatalog
  - localizeGameMetadata
  - localizeAppearance
  - FontRenderer
  - GameAssets
  - AssetHttpHandler
---

# Client Localization (i18n)

All player-facing text in the native C++20 + SDL3 client goes through `morgana::i18n` (`client-cpp/src/i18n/`). English source strings are the lookup keys (gettext-style), so partial translations always fall back cleanly to English.

## Layering & Fallback Order

1. **Game catalogs** (`<game>/assets/lang/<tag>.json`) — loaded offline from disk or online from the server's asset manifest. They override engine catalogs for the same language tag.
2. **Engine catalogs** (`client-cpp/assets/lang/<tag>.json`, copied next to desktop binaries and preloaded in WebAssembly under `/engine_assets/lang`) — ship shared UI translations (`es.json`, `fr.json`).
3. **BCP 47 fallback chain** — tags are normalized (`pt_br` → `pt-BR`, `fr_FR.UTF-8` → `fr-FR`) and searched most-specific first (`zh-Hant-TW` → `zh-Hant` → `zh`).
4. **English source** — returned whenever no catalog defines a non-empty translation.
5. **Pseudo-language (`qps`)** — wraps every localized string in brackets, accents ASCII letters, preserves `{placeholders}`, and pads length by ~33% to catch truncation and missing `tr()` calls.

The chosen language is stored in `ClientSettings.language` (empty means follow `SDL_GetPreferredLocales()`). Pass `--lang <tag>` on the CLI to override without saving (for example `--lang qps`).

## C++ API

- `tr("Inventory")` — exact lookup, cached per revision.
- `trc("verb", "Open")` — context-scoped lookup, falling back to plain `"Open"`.
- `trf("Welcome, {name}!", {{"name", n}})` — named `{placeholder}` substitution (`{{` and `}}` render literal braces).
- `trn("{n} item", "{n} items", count)` — CLDR cardinal plural selection (`en`, `fr`, `pt-BR`/`pt-PT`, `ru`, `pl`, `cs`, `ro`, `lt`, `lv`, `he`, `ar`, `ga`, `sl`, CJK `none`).
- `N_("...")` — marks static literals for the extractor without translating at declaration time.
- `utf8::*` — code-point-safe decoding, `length`, `popBack`, `truncateBytes`, `prefixCodePoints`, and `isValid` so editing/clipping never splits multibyte UTF-8 characters.

### Keeping Raw Data Untranslated for Editors

`TextLocalization.cpp` translates only display copies:

- `localizeServerPacket()` translates system/NPC chat (`isServerAuthoredChat`), floating text, dialogue windows, tips, text prompts, plugin windows, auth/session messages, character list metadata, quest guides, boss telegraphs, and offline training reports. Player-authored chat is never translated.
- `localizeCatalog()`, `localizeGameMetadata()`, and `localizeAppearance()` translate copies used by HUD/gameplay while keeping `contentCatalog` and `rawGame` untranslated so the `F1` editors never save translated text back into a game's JSON files.

## Language Catalog Schema

```json
{
  "language": "fr",
  "name": "Français",
  "plural": "fr",
  "fonts": ["fonts/NotoSans.ttf"],
  "strings": {
    "Inventory": "Inventaire",
    "{n} item": ["{n} objet", "{n} objets"]
  },
  "contexts": {
    "verb": { "Open": "Ouvrir" }
  }
}
```

Empty strings and all-empty plural arrays count as untranslated. `template.json` is ignored by both the client and `GameAssets.scan()`.

## Font Rendering & Script Fallbacks

`FontRenderer` renders UTF-8 text on demand into up to 8 RGBA atlas pages (`1024×1024`) using a font fallback chain:

1. Fonts declared in the active language catalog's `"fonts"` list.
2. The engine UI font (`assets/ui_font.ttf`, or the game's `assets/fonts/ui.ttf`).
3. Lazy platform system fallback fonts (CJK ordered by active language, plus Cyrillic/Greek/Thai/Arabic/Devanagari/Hebrew where available), opened only when a drawn glyph is missing.

`MapEditorUi` applies the same font chain and builds the matching ImGui glyph range for the active language.

## Server Asset Delivery

`GameAssets.scan()` accepts two localization asset folders inside `<game>/assets/`:

- `assets/lang/<BCP-47-tag>.json` (`AssetKind.MISC`, ≤ 4 MB, valid JSON object with non-empty `"language"`; `template.json` is skipped).
- `assets/fonts/<name>.{ttf,otf,ttc}` (`AssetKind.FONT`, ≤ 8 MB, validated TTF/OTF/TTC header; `importPng` rejects `FONT`).

`AssetHttpHandler` serves `.json` with `application/json; charset=utf-8` and fonts with `font/ttf`, `font/otf`, or `font/collection`.

## Tooling Workflow

```powershell
# Extract C++ engine strings -> client-cpp/assets/lang/template.json
node tools/i18n/extract.mjs

# Extract a game's game.json + data/ strings -> <game>/assets/lang/template.json
node tools/i18n/extract.mjs --game games/blank

# Merge newly extracted keys into an existing catalog without overwriting translations
node tools/i18n/extract.mjs --merge client-cpp/assets/lang/fr.json

# Validate JSON, language tags, placeholder parity, and coverage
node tools/i18n/extract.mjs --check client-cpp/assets/lang

# Audit client UI files for bare visible literals, template drift, and catalog coverage
node tools/i18n/extract.mjs --audit
node tools/i18n/extract.mjs --audit-strict   # exit non-zero on findings, drift, or errors
```

### Guardrails Encouraging Complete Localization

1. **Live `PostToolUse` nudge (`[i18n-guard]`)** — `tools/agent-coord/lib/i18n-guard.mjs` runs automatically in both Antigravity and Claude Code hooks whenever a file under `client-cpp/src/{app,ui,render,state}/` is edited, flagging bare string literals passed to visible UI/messaging sinks and `tr()` keys not yet extracted into `template.json`. Append `// i18n-ignore` on the line only for intentionally untranslated literals.
2. **Audit report (`--audit` / `--audit-strict`)** — `tools/i18n/audit.mjs` scans all client UI sources for bare literals, template drift (missing/stale keys), and catalog coverage.
3. **CI / Gradle gate (`ClientLocalizationTest`)** — part of `.\gradlew.bat check` (`:dev-tools:test`), verifying `client-cpp/assets/lang/template.json` covers every `tr`/`trf`/`trc`/`trn`/`N_` key in `client-cpp/src/` and every shipped catalog preserves `{placeholder}` parity.
4. **Visual verification (`--lang qps`)** — launch the client with `--lang qps` to pseudo-localize every translated string (brackets, accents, +33% length) so any unlocalized or clipped UI label stands out immediately.

WebAssembly hosts expose `language` and `languageTag` in `morgana_desktop_state()` and accept `"language"` in `morgana_setting_action()` to cycle languages.

See also: [Assets and Audio](/client/assets_and_audio.md), [Rendering](/client/rendering.md), [Accessibility](/client/accessibility.md).
