"""A static HTML build report per asset: finished keyframes, finishing notes, the sheet, and lint results."""

from __future__ import annotations

import html
from pathlib import Path

from .imageops import contact_sheet, save_rgba
from .spec import Asset


def write_report(asset: Asset, res) -> Path:
    d = asset.project.scratch(asset.name)
    d.mkdir(parents=True, exist_ok=True)
    keys = list(res.keyframes)
    if keys:
        save_rgba(contact_sheet([res.keyframes[k] for k in keys], scale=4), d / "keyframes.png")
    rows = "".join(
        f"<tr><td>{html.escape(k)}</td><td>{html.escape(res.finish_reports[k].line()) if k in res.finish_reports else 'mirrored'}</td></tr>"
        for k in keys)
    notes = "".join(f"<li>{html.escape(n)}</li>" for n in res.notes) or "<li>none</li>"
    errors = "".join(f"<li class=err>{html.escape(n)}</li>" for n in res.errors)
    sheet = f'<h2>Sheet</h2><img class=px src="{asset.name}_sheet.png" style="width:{1472 * 1}px">' if res.sheet is not None else ""
    page = f"""<!DOCTYPE html><html><head><meta charset=utf-8><title>{html.escape(asset.name)} build</title>
<style>body{{background:#16171d;color:#dde;font:14px system-ui;margin:24px}} img.px{{image-rendering:pixelated;
background:#2a2b36;max-width:100%}} td{{padding:2px 12px}} .err{{color:#f77}}</style></head><body>
<h1>{html.escape(asset.name)} <small>({html.escape(asset.kind)}, uiHeight {res.ui_height})</small></h1>
<h2>Keyframes ({', '.join(map(html.escape, keys))})</h2><img class=px src="keyframes.png">
<table>{rows}</table><h2>Notes</h2><ul>{errors}{notes}</ul>{sheet}
<p>Play the sheet: <code>artgen preview</code> and pick this file.</p>
</body></html>"""
    p = d / "report.html"
    p.write_text(page, encoding="utf-8")
    return p
