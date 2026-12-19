"""Image-to-image and inpainting for RD Flow 64.

RD Flow 64 samples in pixel space (OKLab + alpha), along x_t = t * x + (1 - t) * noise, so an edit needs no encoder:

* img2img (SDEdit): start part-way along the path from the source image instead of from pure noise. `strength` is how
  much of the path is redrawn: 1.0 is a fresh image, 0.3 keeps the layout and colours and redraws the detail.
* inpainting: after every step, pixels outside the edit mask are put back on the source image's path at the new time,
  so the model redraws only the masked pixels but sees the whole picture while doing it. The kept pixels are copied
  back exactly at the end.

`sample_edit` follows `rdflow.flow.sample` (MIT, Retro Diffusion) step for step; only the start point and the
re-projection of kept pixels differ, so with strength 1 and no mask it gives the same images as `sample`.
"""

from __future__ import annotations

from typing import Optional

import numpy as np
import torch

from rdflow.flow import (SOURCE, AB_SCALE, _has, bucket_palette, extract_palette, palette_dict,
                         palette_model_space)
from rdflow.palette import srgb_to_oklab


def encode_rgba(img: np.ndarray) -> torch.Tensor:
    """RGBA uint8 [64, 64, 4] -> model space float [64, 64, 4]: (2L - 1, a * 3, b * 3, +1) opaque, (0, 0, 0, -1)
    transparent. Pixels with alpha below 128 count as transparent."""
    if img.shape != (64, 64, 4):
        raise ValueError(f"RD Flow 64 edits need a 64 x 64 RGBA source, got {img.shape}")
    lab = srgb_to_oklab(img[..., :3])
    opaque = img[..., 3] >= 128
    x = np.zeros((64, 64, 4), np.float32)
    x[..., 0] = 2 * lab[..., 0] - 1
    x[..., 1] = lab[..., 1] * AB_SCALE
    x[..., 2] = lab[..., 2] * AB_SCALE
    x[..., 3] = 1.0
    x[~opaque] = (0.0, 0.0, 0.0, -1.0)
    return torch.from_numpy(x)


def start_index(ts: torch.Tensor, strength: float) -> int:
    """The first step whose time is at or past 1 - strength (the path is redrawn from there)."""
    strength = float(min(max(strength, 0.0), 1.0))
    if strength >= 1.0:
        return 0
    target = 1.0 - strength
    idx = int(torch.searchsorted(ts[:-1].contiguous(), torch.tensor(target, dtype=ts.dtype, device=ts.device)))
    return min(idx, len(ts) - 2)


@torch.no_grad()
def sample_edit(model, text, text_mask, noise, bg, *, init: Optional[torch.Tensor] = None, strength: float = 1.0,
                keep: Optional[torch.Tensor] = None, steps: int = 16, guidance: float = 4.0, interval=(0.0, 0.9),
                shift: float = 3.0, lock_palette=None, palette_at: float = 0.6, max_colours: int = 64,
                merge: float = 0.05, pointer_from: float = 0.35, commit_from: float = 0.55,
                commit_thresh: float = 0.9):
    """Like `rdflow.flow.sample`, plus: init [B, 64, 64, 4] model-space source images; strength in (0, 1]; keep
    [B, 64, 64] bool, the pixels held on the source's path (None = redraw everything)."""
    cfg = model.cfg
    dev = text.device
    B = text.shape[0]
    n = cfg.size
    style = torch.zeros(B, dtype=torch.long, device=dev)
    source = torch.full((B,), SOURCE, dtype=torch.long, device=dev)
    attrs = torch.zeros(B, 4, dtype=torch.long, device=dev)
    ts = torch.linspace(0.0, 1.0, steps + 1, device=dev)
    ts = ts / (ts + shift * (1 - ts))
    if init is not None:
        init = init.to(dev, torch.float32)
        noise = noise.to(dev, torch.float32)
        i0 = start_index(ts, strength) if keep is None else start_index(ts, max(strength, 1e-3))
        t0 = ts[i0]
        x = t0 * init + (1 - t0) * noise
    else:
        i0 = 0
        x = noise
    keep4 = keep.to(dev)[..., None] if keep is not None else None
    null_mask = torch.zeros_like(text_mask)
    locked = lock_palette is not None and all(_has(p) for p in lock_palette)
    pal = palette_dict(lock_palette, dev) if locked else None
    Xpal = palette_model_space(pal) if pal is not None else None
    feats = x_hat = sc = probs = None
    for i in range(i0, steps):
        t, t2 = ts[i], ts[i + 1]
        tv = t.expand(B)
        if pal is None and float(t) >= palette_at:
            guess = x_hat if x_hat is not None else (init if init is not None else None)
            if guess is not None:
                pal = palette_dict([extract_palette(guess[b], max_colours=max_colours, merge=merge)
                                    for b in range(B)], dev)
                Xpal = palette_model_space(pal)
        guide = guidance != 1.0 and interval[0] <= float(t) <= interval[1]
        kw = {}
        pb = bucket_palette(pal) if pal is not None else None
        if pb is not None:
            kw["pal"] = {k: torch.cat([v, v]) for k, v in pb.items()} if guide else pb
        kw["attrs"] = torch.cat([attrs, torch.zeros_like(attrs)]) if guide else attrs
        kw["bg"] = torch.cat([bg, bg]) if guide else bg
        if sc is not None:
            kw["sc"] = torch.cat([sc, sc]) if guide else sc
        if guide:
            xh, fe = model(torch.cat([x, x]), torch.cat([tv, tv]), torch.cat([style, torch.zeros_like(style)]),
                           torch.cat([source, source]), torch.cat([text, text]), torch.cat([text_mask, null_mask]), **kw)
            xc, xu = xh.float().chunk(2)
            x_hat, feats, feats_u = xu + guidance * (xc - xu), fe[:B], fe[B:]
        else:
            xh, feats = model(x, tv, style, source, text, text_mask, **kw)
            x_hat, feats_u = xh.float(), None
        if pal is not None and float(t) >= pointer_from:
            def expected(f):
                lg = model.pointer_logits(f, pal["rgb"], pal["valid"], pal["ramp"], pal["level"])
                lg[..., 1:] = lg[..., 1:].masked_fill(~pal["valid"].any(1)[:, None, None], float("-inf"))
                p = lg.softmax(-1)
                return p, (p @ Xpal).view(B, n, n, 4)
            probs, xp = expected(feats)
            if feats_u is not None:
                _, xpu = expected(feats_u)
                xp = xpu + guidance * (xp - xpu)
            if float(t) >= commit_from:
                conf, idx = probs.max(-1)
                exact = torch.gather(Xpal, 1, idx[..., None].expand(-1, -1, 4)).view(B, n, n, 4)
                xp = torch.where((conf >= commit_thresh).view(B, n, n, 1), exact, xp)
            x_hat = xp
        if keep4 is not None:
            x_hat = torch.where(keep4, init, x_hat)
        sc = x_hat
        x = x + (t2 - t) * (x_hat - x) / (1 - t).clamp_min(1e-4)
        if keep4 is not None:
            x = torch.where(keep4, t2 * init + (1 - t2) * noise, x)
    if pal is None:
        guess = x_hat if x_hat is not None else init
        pal = palette_dict([lock_palette[b] if lock_palette is not None and _has(lock_palette[b]) else
                            extract_palette(guess[b], max_colours=max_colours, merge=merge) for b in range(B)], dev)
    if probs is not None:
        tokens = probs.argmax(-1).view(B, n, n)
    else:
        logits = model.pointer_logits(feats, pal["rgb"], pal["valid"], pal["ramp"], pal["level"])
        logits[..., 1:] = logits[..., 1:].masked_fill(~pal["valid"].any(1)[:, None, None], float("-inf"))
        tokens = logits.argmax(-1).view(B, n, n)
    return {"pal": pal["rgb"], "tokens": tokens}
