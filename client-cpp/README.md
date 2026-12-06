# MorganaRealmsClientpp

Native C++20 + SDL3 client for **Morgana Engine** games (including **Trevena**), built for desktop, WebAssembly (Emscripten), and console-ready controller/integer-pixel rendering.

## Prerequisites
- CMake 3.24+
- Ninja + C++20 compiler (WinLibs GCC UCRT, Clang, or MSVC)

## Build & Test
```powershell
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

## Run (Local Trevena World Viewer + Appearance Sandbox)
```powershell
.\build\morgana_client.exe --game C:\Users\jnels\Projects\Trevena\game --map 27
```

Controls:
- `WASD` / `Arrow Keys` or **Gamepad Left Stick / D-Pad**: Walk around Trevena
- `Z` or **Gamepad Y**: Cycle integer zoom (`Auto` / `1x` / `2x` / `3x`)
- `H` or **Gamepad X**: Cycle hairstyle
- `C` or **Gamepad B**: Randomize skin, hair, and basic clothes
- `Esc`: Quit
