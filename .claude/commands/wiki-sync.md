Update the Morgana OKF knowledge wiki after engine or tooling changes:
1. Run `.\gradlew.bat :dev-tools:wikiImpact -PwikiArgs="--git HEAD~1"` to find affected wiki pages.
2. Update those pages (frontmatter `code:` / `symbols:`, `generated.at`) and prepend a dated bullet to `wiki/log.md`.
3. Regenerate the index and lint: `.\gradlew.bat :dev-tools:wikiIndex :dev-tools:wikiLint`.
