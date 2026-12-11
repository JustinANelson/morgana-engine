# RD Flow 64 Integration (`artgen/rd`)

Local **RD Flow 64** (`64×64` native RGBA pixel art) integration for Morgana Engine's `:artgen` CLI.

## Setup

1. Clone `https://github.com/Retro-Diffusion/rd-flow-64.git` into `artgen/rd/rd-flow-64`.
2. Create `artgen/rd/rd-flow-64/.venv` and install CUDA-enabled PyTorch + `requirements.txt`.
3. Run via Gradle from the repository root:

```powershell
.\gradlew.bat :artgen:run --args="rd --help"
.\gradlew.bat :artgen:run --args="rd-sheet --help"
```

## Commands

- `artgen rd "<120-200 word caption>" [-o <dir>] [-n 4] [-s 42] [--prefix sprite] [--palette <file|hexes>] [--sheet] [--opaque]`
- `artgen rd --batch <manifest.json>` — runs multiple jobs with a single model load.
- `artgen rd --extract-palette <in.png> <out.hex>` — dumps unique opaque RGB hexes in OKLab ramp order.
- `artgen rd-sheet --down <png> --left <png> --up <png> --out <sheet.png>` — assembles a `23×4` (`1472×256`) engine hero sprite sheet (`idle`, `walk`, `attack`, `cast`, `harvest`, `jump`, `hurt`; rows `down`, `left`, `right`, `up`).

## Unit Tests

```powershell
.\artgen\rd\rd-flow-64\.venv\Scripts\python.exe -m unittest discover -s artgen/rd -v
```
