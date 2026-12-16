# client-cpp Agent Guidelines

Read root `AGENTS.md` and `.agents/skills/cpp-client-and-protocol/SKILL.md` before editing `client-cpp/`.

- **Protocol mirroring**: `client-cpp/src/protocol/Packets.{hpp,cpp}` must mirror `shared-protocol/.../Packets.kt` (`ParityContractTest` enforces this).
- **Default-value JSON omission**: The Kotlin server omits fields equal to their default when serializing JSON. Always initialize missing fields explicitly when parsing (never assume a missing `cur`/`max` means a non-zero fallback).
- **Multi-game neutrality**: Never hardcode game names, item IDs, map IDs, or game-specific UI text in `client-cpp/`. Drive everything from `game.json` (`GameMetadata`, `UiProfile`, `HudDefinition`).
- **Emscripten builds**: Keep `#ifdef __EMSCRIPTEN__` paths clean (no blocking sockets or desktop-only SDL calls in web builds).
- **Verification**:
  ```powershell
  cmake -B client-cpp/build -S client-cpp -G Ninja
  cmake --build client-cpp/build
  ctest --test-dir client-cpp/build --output-on-failure
  ```
