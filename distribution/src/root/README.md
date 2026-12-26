# Morgana ORPG SDK @VERSION@

Everything you need to run a Morgana dedicated server, manage realms and content from the CLI, and build your own game without the
engine's source code or a build tool. Download the native C++20 + SDL3 client (`morgana-client-*`) for Windows, Linux, or Android
from the same GitHub Release to connect and play.

## What you need

- **Java 17 or newer** (a JDK or JRE, for example [Eclipse Temurin 17](https://adoptium.net/)). Set `JAVA_HOME` or put
  `java` on your `PATH`. The launchers stop with a clear message if Java is missing.
- Windows, macOS or Linux. On Windows use the `.bat` launchers; on macOS and Linux use the ones without an extension
  (run `chmod +x bin/*` once if your unzip tool dropped the execute bit).

All launchers switch to this folder before they start, so relative paths such as `games/my-game` or `worlds/my-realm`
always mean folders next to `bin/`, wherever you run them from.

**New here?** [`docs/GETTING_STARTED.md`](docs/GETTING_STARTED.md) walks you through making a game using the in-game `F1` editors.

## What is inside

| Path | What it is |
| :--- | :--- |
| `bin/morgana-server` | A dedicated authoritative server (default TCP 7001; `--web` enables WebSocket port 7002) |
| `bin/morgana` | Command-line tools: create games and realms, validate content, owners, modules, TLS, world packs |
| `games/blank/` | A minimal game (one map, one class, one item, one NPC, one Lua script) to copy or edit |
| `games/roguelike/` | **Ashen Keep**, the reference co-op dungeon crawler & roguelike: a multiplayer fortress hub and instanced procedural Sunken Crypt floor with action combat, paperdoll gear, and boss encounter |
| `games/tutorial-village/` | The finished game from the getting-started guide: a village, a gardener, a quest and its reward |
| `games/white-river/` | **White River Online**, an original sandbox ORPG with open map seams, classes, life skills, and action combat |
| `docs/` | The getting-started guide, creator guide, Lua API reference, `game.json` reference, plugin docs, and JSON Schemas for every content file |
| `lib/` | The server engine and its libraries |
| `licenses/` | Licenses of bundled third-party code |

## Run a dedicated server

```
bin\morgana-server.bat --web          (macOS / Linux: bin/morgana-server --web)
```

This serves `games/blank` on TCP port 7001 and WebSocket port 7002, keeping accounts and characters in `server-data/`.
Connect from the native C++ client (`morgana_client`) with `--connect 127.0.0.1:7002` (or via the client's **Direct Join** /
**Local Worlds** tab). Options: `--port <n>`, `--ws-port <n>`, `--game <game folder>`, `--data <data folder>`, `--web`.
Press `Ctrl+C` to stop; everything is saved.

## Create a new server (realm)

A realm is a folder holding its own copy of a game plus its players. Create one, then serve it:

```
bin\morgana.bat world-new --name "My Realm"
bin\morgana-server.bat --data worlds/my-realm --web
```

- `--template <id>` picks the starting point: `blank` (default) or the id of any game folder under `games/`.
- `--disable trading,guilds` switches optional systems off (written to the realm's `server.json`); see the list with
  `bin\morgana modules --dir worlds/my-realm`.
- `bin\morgana worlds` lists the realms.

On a machine others connect to, name the owner first, since the "first local account" rule only applies to accounts
made on the server's own machine:

```
bin\morgana.bat owner --user Alice --dir worlds/my-realm
```

To let friends join over the internet, forward the port on your router and share your address. For encrypted
connections set `"tls": { "mode": "required" }` in the realm's `server.json` and share the invite code from
`bin\morgana tls --host <your address> --dir worlds/my-realm`.

## Make your own game

```
bin\morgana.bat new-game --name "Shadows of Eldoria" --dir games/eldoria
```

Edit the JSON files in `games/eldoria/data/` (the schemas in `docs/schemas/` describe every field) or log in as Owner
in the native C++ client and use the `F1` editors; both go through the same validation. Lua scripts live in `games/eldoria/scripts/`.
Check your work and play it:

```
bin\morgana.bat validate --game games/eldoria
bin\morgana.bat validate-scripts --game games/eldoria
bin\morgana-server.bat --game games/eldoria --data server-data/eldoria --web
```

Edits to content files are hot-reloaded while the server runs.

## All tool commands

Run `bin\morgana` with no arguments for the full list. The most used:

| Command | Does |
| :--- | :--- |
| `new-game --name <n> [--dir <dir>]` | Create a game project |
| `world-new --name <n> [--template <id>] [--disable a,b] [--pack <zip>]` | Create a realm under `worlds/` |
| `worlds` | List realms |
| `validate [--game <dir>] [--json]` | Validate a game's content |
| `validate-scripts [--game <dir>]`, `validate-art [--game <dir>]` | Check Lua scripts and art |
| `owner --user <name> [--dir <data dir>]` | Make an account an Owner |
| `modules [--dir <data dir>] [--enable a] [--disable b]` | Show or switch optional systems |
| `pack-export --out <zip> --name <n> [--dir <world dir>]`, `pack-import --file <zip>` | Share content as a world pack |
| `tls [--host <address>] [--dir <data dir>]` | Show the TLS setup and an invite code |

## Troubleshooting

- **"Address already in use"**: another server is on that port; pass `--port 7003 --ws-port 7004`.
- **Logs**: the server logs to the console. Set `MORGANA_JAVA_OPTS` for JVM options such as `-Xmx2g`.
