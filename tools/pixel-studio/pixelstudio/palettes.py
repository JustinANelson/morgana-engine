"""Palettes: read and write the formats pixel artists use, built-in presets, a game's art bible, and OKLab matching."""

from __future__ import annotations

import json
import re
from pathlib import Path
from typing import Iterable, Optional

import numpy as np

# Published, widely used palettes (hex values as their authors list them).
PRESETS: dict[str, list[str]] = {
    "pico8": ["000000", "1d2b53", "7e2553", "008751", "ab5236", "5f574f", "c2c3c7", "fff1e8",
              "ff004d", "ffa300", "ffec27", "00e436", "29adff", "83769c", "ff77a8", "ffccaa"],
    "sweetie16": ["1a1c2c", "5d275d", "b13e53", "ef7d57", "ffcd75", "a7f070", "38b764", "257179",
                  "29366f", "3b5dc9", "41a6f6", "73eff7", "f4f4f4", "94b0c2", "566c86", "333c57"],
    "endesga32": ["be4a2f", "d77643", "ead4aa", "e4a672", "b86f50", "733e39", "3e2731", "a22633",
                  "e43b44", "f77622", "feae34", "fee761", "63c74d", "3e8948", "265c42", "193c3e",
                  "124e89", "0099db", "2ce8f5", "ffffff", "c0cbdc", "8b9bb4", "5a6988", "3a4466",
                  "262b44", "181425", "ff0044", "68386c", "b55088", "f6757a", "e8b796", "c28569"],
}

_HEX = re.compile(r"#?([0-9a-fA-F]{6})\b")


def parse(colours: Iterable[str]) -> np.ndarray:
    out = []
    for c in colours:
        m = _HEX.search(str(c))
        if not m:
            raise ValueError(f"not a hex colour: {c!r}")
        v = int(m.group(1), 16)
        out.append(((v >> 16) & 255, (v >> 8) & 255, v & 255))
    return np.asarray(out, np.uint8).reshape(-1, 3)


def to_hex(pal: np.ndarray) -> list[str]:
    return ["#%02x%02x%02x" % tuple(int(x) for x in c) for c in np.asarray(pal).reshape(-1, 3)]


def read_file(path: str | Path) -> np.ndarray:
    """.gpl (GIMP/Aseprite), .hex (one per line), .pal (JASC), .txt (Paint.NET, ARGB) or .json (list or art bible)."""
    p = Path(path)
    text = p.read_text(encoding="utf-8", errors="replace")
    ext = p.suffix.lower()
    if ext == ".json":
        data = json.loads(text)
        return parse(data["palette"] if isinstance(data, dict) else data)
    if ext == ".gpl":
        rows = []
        for line in text.splitlines():
            parts = line.split()
            if len(parts) >= 3 and all(x.isdigit() for x in parts[:3]):
                rows.append(tuple(int(x) for x in parts[:3]))
        return np.asarray(rows, np.uint8).reshape(-1, 3)
    if ext == ".pal" and text.startswith("JASC-PAL"):
        rows = [tuple(int(x) for x in ln.split()[:3]) for ln in text.splitlines()[3:] if len(ln.split()) >= 3]
        return np.asarray(rows, np.uint8).reshape(-1, 3)
    if ext == ".txt":   # Paint.NET: AARRGGBB, ';' comments
        return parse([ln.strip()[-6:] for ln in text.splitlines() if ln.strip() and not ln.startswith(";")])
    return parse(_HEX.findall(text))


def write_gpl(pal: np.ndarray, path: str | Path, name: str = "Morgana") -> Path:
    p = Path(path)
    lines = ["GIMP Palette", f"Name: {name}", "Columns: 8", "#"]
    lines += ["%3d %3d %3d\t%s" % (*(int(x) for x in c), h[1:]) for c, h in zip(pal, to_hex(pal))]
    p.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return p


def from_game(game_dir: str | Path) -> Optional[np.ndarray]:
    """The `palette` of a game's art-bible.json, or None."""
    p = Path(game_dir) / "art-bible.json"
    if not p.exists():
        return None
    data = json.loads(p.read_text(encoding="utf-8"))
    pal = data.get("palette") or []
    return parse(pal) if pal else None


def resolve(spec: Optional[str], game_dir: Optional[str] = None) -> Optional[np.ndarray]:
    """A palette from a preset name, a file, a comma list of hex colours, 'game' (the art bible), 'ref:<image>:K'
    (the K colours that best stand for an image or candidate, default 16), or None."""
    if spec is None or spec == "" or spec == "none":
        return None
    if spec.startswith("ref:"):
        body = spec[4:]
        k = 16
        head, sep, tail = body.rpartition(":")
        if sep and tail.isdigit() and head:
            body, k = head, int(tail)
        from . import ops, studio   # local import: studio imports this module
        if studio.REF.match(body):
            path, _ = studio.resolve_ref(body)
        else:
            path = body
        return reduce(ops.load(path), k)
    if spec == "game":
        if not game_dir:
            raise ValueError("palette 'game' needs a game folder")
        pal = from_game(game_dir)
        if pal is None:
            raise ValueError(f"{game_dir} has no art-bible.json palette")
        return pal
    if spec in PRESETS:
        return parse(PRESETS[spec])
    if Path(spec).exists():
        return read_file(spec)
    return parse([s for s in re.split(r"[,\s]+", spec) if s])


# -- colour maths (OKLab, matching the model's own colour space) -----------------------------------------------------
def srgb_to_oklab(rgb: np.ndarray) -> np.ndarray:
    c = rgb.astype(np.float64) / 255.0
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    l = np.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b)
    m = np.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b)
    s = np.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b)
    return np.stack([0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
                     1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
                     0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s], -1)


def nearest(rgb: np.ndarray, pal: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """For colours [N, 3]: (index into pal [N], OKLab distance [N])."""
    a = srgb_to_oklab(np.asarray(rgb, np.uint8).reshape(-1, 3))
    b = srgb_to_oklab(np.asarray(pal, np.uint8).reshape(-1, 3))
    d = np.sqrt(((a[:, None, :] - b[None, :, :]) ** 2).sum(-1))
    idx = d.argmin(1)
    return idx, d[np.arange(len(a)), idx]


def reduce(img: np.ndarray, k: int, iters: int = 8) -> np.ndarray:
    """At most k colours that best stand for an RGBA image's opaque pixels: k-means in OKLab weighted by pixel count,
    seeded deterministically (the most common colour, then the colour farthest from those chosen, weighted by its
    count, so small but distinct accents such as eyes and highlights survive). Returns real colours of the image."""
    px = img[img[..., 3] >= 128][:, :3]
    if not len(px):
        return np.zeros((0, 3), np.uint8)
    cols, counts = np.unique(px, axis=0, return_counts=True)
    if len(cols) <= k:
        return cols[np.argsort(-counts, kind="stable")]
    lab = srgb_to_oklab(cols)
    w = counts.astype(np.float64)
    centres = [int(np.argmax(w))]
    dist = np.sqrt(((lab - lab[centres[0]]) ** 2).sum(-1))
    while len(centres) < k:
        nxt = int(np.argmax(dist * np.sqrt(w)))
        if dist[nxt] <= 0:
            break
        centres.append(nxt)
        dist = np.minimum(dist, np.sqrt(((lab - lab[nxt]) ** 2).sum(-1)))
    C = lab[centres]
    for _ in range(iters):
        a = np.argmin(((lab[:, None] - C[None]) ** 2).sum(-1), 1)
        for j in range(len(C)):
            sel = a == j
            if sel.any():
                C[j] = (lab[sel] * w[sel, None]).sum(0) / w[sel].sum()
    # snap each centre to the most-used real colour of its cluster, so no new colour is invented
    a = np.argmin(((lab[:, None] - C[None]) ** 2).sum(-1), 1)
    out = []
    for j in range(len(C)):
        sel = np.where(a == j)[0]
        if len(sel):
            out.append(cols[sel[np.argmax(w[sel])]])
    out = np.unique(np.asarray(out, np.uint8), axis=0)
    return out


def used_colours(img: np.ndarray) -> np.ndarray:
    """The distinct opaque colours of an RGBA array, most common first."""
    px = img[img[..., 3] >= 128][:, :3]
    if not len(px):
        return np.zeros((0, 3), np.uint8)
    cols, counts = np.unique(px, axis=0, return_counts=True)
    return cols[np.argsort(-counts, kind="stable")]
