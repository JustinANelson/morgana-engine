---
type: Known Issue
title: "Leftovers of the libGDX client retirement"
description: "Launchers, release script, SDK packaging and some docs still point at the removed libGDX client modules."
tags: [issue, client, tooling]
code: ["morgana.bat", "morgana.sh", "release.ps1", "distribution/build.gradle.kts"]
symbols: []
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-06T12:00:00-05:00 }
stale_after: 2027-03-06T00:00:00-05:00
---

# Leftovers of the libGDX client retirement

The libGDX client modules were removed on 2026-12-06 in favour of the [C++ client](/architecture/client_cpp.md), but some entry points
were not updated (found while updating the docs the same day):

- ~~**`morgana.bat` / `morgana.sh`**~~ *Fixed 2026-12-15*: now launch `:server-app:run --args="--game games/blank --web"` by default.
- ~~**`release.ps1`**~~ *Fixed 2026-12-15*: release notes updated to drop retired APK/TeaVM client assets.
- **SDK packaging** (`distribution/build.gradle.kts`, `bin/morgana-client` launchers) was built around the JVM client; check what the SDK zip
  contains now and whether it should bundle a `client-cpp` build.
- ~~**The local-world flow** (Local Worlds, embedded server) existed only in the libGDX desktop client~~ *Fixed 2026-12-24*: desktop `client-cpp/` now has a **Local Worlds** tab and `--host-local` CLI spawning the authoritative server with `--exit-on-stdin-eof` (creating, deleting, hosting, and auto-joining saved worlds and game templates). `docs/GETTING_STARTED.md` and `docs/BUILD_A_ROGUELIKE_IN_F1.md` still need rewriting for the C++ client's `F1` editor.
- The browser smoke test (`:client-web:smokeTest`) and `docs/ITCH_DEPLOYMENT.md` targeted the TeaVM client; the C++ web build uses
  `client-cpp/scripts/build-itch.ps1`.

**Suggested fix**: make the launchers start the dedicated server and the C++ client (or print how to), update `release.ps1` and the SDK
contents to ship `client-cpp` builds, and rewrite the two walkthroughs for the C++ client's `F1` editor. Delete this page when done.
