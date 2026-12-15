---
name: cpp-client-and-protocol
description: Build, test, and mirror wire protocol changes in the native C++20 + SDL3 client (client-cpp/) and verify with CTest and headless Playwright smoke tests.
---

# C++ Client & Protocol Mirroring Skill

## Protocol Mirroring (`shared-protocol` <-> `client-cpp`)
The C++ client shares only the JSON wire format with `shared-protocol`. Whenever you add or change a packet or field in `shared-protocol/src/main/kotlin/com/morgana/protocol/Packets.kt`:
1. Mirror the exact packet struct and JSON codec in `client-cpp/src/protocol/Packets.hpp` and `client-cpp/src/protocol/Packets.cpp`.
2. **Default-value omission gotcha**: The Kotlin server omits fields equal to their default when serializing JSON. Always provide explicit defaults when deserializing optional/default-omitted fields in `Packets.cpp` (never assume a missing `cur`/`max` means a non-zero fallback).
3. Add round-trip / edge-case unit tests in `client-cpp/tests/` and `shared-protocol/src/test/`.

## Build & Test (`client-cpp/`)
```powershell
cmake -B client-cpp/build -S client-cpp -G Ninja
cmake --build client-cpp/build
ctest --test-dir client-cpp/build --output-on-failure
```
Note: `.\gradlew.bat check` does **not** run `ctest`; run `ctest` (or `.\scripts\verify.ps1`) whenever `client-cpp/` or `shared-protocol/` changes.

## WebAssembly / Itch.io & Headless Smoke Test
- Build web client: `client-cpp\scripts\build-itch.ps1`
- Run headless Playwright smoke test against a `--web --agent` server:
  ```powershell
  .\gradlew.bat :server-app:run --args="--game games/blank --ws-port 7002 --agent"
  node smoke-test/run.mjs
  ```
- When running alongside another LLM worktree, use `node tools/agent-coord/cli.mjs ports` for non-conflicting `--ws-port` / `--admin-port`.
