"""Contact sheets (one PNG an agent or a person can look at) and a review page for a run."""

from __future__ import annotations

import html
import json
from pathlib import Path
from typing import Optional, Sequence

import numpy as np
from PIL import Image, ImageDraw, ImageFont

BG = (34, 37, 46, 255)
CHECK = ((58, 62, 74, 255), (48, 52, 62, 255))


def _checker(w: int, h: int, cell: int = 8) -> Image.Image:
    yy, xx = np.mgrid[0:h, 0:w]
    a = np.where(((yy // cell + xx // cell) % 2)[..., None] == 0, CHECK[0], CHECK[1]).astype(np.uint8)
    return Image.fromarray(a, "RGBA")


def contact_sheet(images: Sequence[np.ndarray], labels: Optional[Sequence[str]] = None, scale: int = 4,
                  columns: Optional[int] = None, title: str = "") -> Image.Image:
    """Images side by side at `scale`x nearest neighbour on a checkerboard, each numbered (0-based) with its label."""
    font = ImageFont.load_default()
    n = len(images)
    columns = columns or min(n, 8)
    rows = (n + columns - 1) // columns
    cw = max(im.shape[1] for im in images) * scale
    ch = max(im.shape[0] for im in images) * scale
    pad, label_h, title_h = 8, 26, (18 if title else 0)
    sheet = Image.new("RGBA", (columns * (cw + pad) + pad, title_h + rows * (ch + label_h + pad) + pad), BG)
    d = ImageDraw.Draw(sheet)
    if title:
        d.text((pad, 4), title[:160], fill=(220, 220, 230, 255), font=font)
    for i, im in enumerate(images):
        r, c = divmod(i, columns)
        x = pad + c * (cw + pad)
        y = title_h + pad + r * (ch + label_h + pad)
        tile = _checker(cw, ch)
        pic = Image.fromarray(im, "RGBA").resize((im.shape[1] * scale, im.shape[0] * scale), Image.NEAREST)
        tile.alpha_composite(pic, ((cw - pic.width) // 2, (ch - pic.height) // 2))
        sheet.alpha_composite(tile, (x, y))
        d.text((x + 2, y + ch + 2), f"#{i}", fill=(255, 214, 102, 255), font=font)
        if labels and i < len(labels):
            d.text((x + 24, y + ch + 2), str(labels[i])[: max(8, cw // 6)], fill=(200, 205, 215, 255), font=font)
    return sheet


def review_page(run_dir: Path, meta: dict) -> Path:
    """index.html in the run folder: the caption, the settings and every candidate with its checks."""
    rows = []
    for c in meta.get("candidates", []):
        m = c.get("metrics", {})
        flags = ", ".join(m.get("flags", [])) or "none"
        rows.append(
            f"<figure><img src='{html.escape(c['preview'])}' width='256' height='256'>"
            f"<figcaption><b>#{c['index']}</b> seed {c['seed']} &middot; score {m.get('score', '?')} &middot; "
            f"{m.get('colours', '?')} colours<br><small>flags: {html.escape(flags)}</small></figcaption></figure>")
    body = (f"<h1>{html.escape(meta.get('name', 'run'))}</h1><p class='cap'>{html.escape(meta.get('caption', ''))}</p>"
            f"<pre>{html.escape(json.dumps(meta.get('settings', {}), indent=1))}</pre>"
            f"<div class='grid'>{''.join(rows)}</div>")
    page = ("<!doctype html><meta charset='utf-8'><title>pixel studio run</title><style>"
            "body{background:#1e2129;color:#dde;font:14px system-ui;margin:24px}"
            "img{image-rendering:pixelated;background:repeating-conic-gradient(#3a3e4a 0 25%,#30343e 0 50%) 0 0/16px 16px}"
            ".grid{display:flex;flex-wrap:wrap;gap:16px}.cap{max-width:900px;color:#aab}figure{margin:0}"
            "pre{color:#889;font-size:12px}</style>" + body)
    p = run_dir / "index.html"
    p.write_text(page, encoding="utf-8")
    return p
