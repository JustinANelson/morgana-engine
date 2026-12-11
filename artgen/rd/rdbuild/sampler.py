"""RD Flow 64 sampling with three additions the stock pipeline does not have:

* a **disk prompt cache**: the 3.1B prompt reader runs on the CPU on small GPUs (~19 s a caption); its features are
  saved per caption hash, so seed sweeps and re-runs cost only the drawing;
* **img2img** (`init` + `strength`): RD Flow 64 is a rectified flow (x_t = t * x + (1 - t) * noise), so an existing
  sprite can be noised to t0 = 1 - strength and drawn back from there. Low strength keeps the design and redraws the
  pixels (clean-up, pose fixes from the part rig); high strength keeps only the layout;
* **inpainting** (`keep`): pixels in the keep mask are pinned to the init's noised value at every step and pasted back
  exactly at the end, so only the rest is redrawn.

This is the only module that imports torch. Seeds are per image (the stock pipeline's CPU generator), so a lock file's
seed, caption, init and strength reproduce the same pixels on the same weights.
"""

from __future__ import annotations

import hashlib
import os
import sys
from pathlib import Path
from typing import Optional, Sequence

import numpy as np

RD_DIR = Path(__file__).resolve().parent.parent
RDFLOW_DIR = RD_DIR / "rd-flow-64"


def _ensure_path() -> None:
    if RDFLOW_DIR.is_dir() and str(RDFLOW_DIR) not in sys.path:
        sys.path.insert(0, str(RDFLOW_DIR))


def default_cache_dir() -> Path:
    env = os.environ.get("MORGANA_RD_CACHE")
    return Path(env) if env else RD_DIR / ".prompt-cache"


def weights_sha() -> Optional[str]:
    """Short hash of the drawing weights file in the Hugging Face cache, for the lock file (None if not found)."""
    try:
        from huggingface_hub import try_to_load_from_cache

        p = try_to_load_from_cache("Retro-Diffusion/rd-flow-64", "rd-flow-64.safetensors")
        if isinstance(p, str) and Path(p).is_file():
            h = hashlib.sha256()
            with open(p, "rb") as f:
                for chunk in iter(lambda: f.read(1 << 22), b""):
                    h.update(chunk)
            return h.hexdigest()[:16]
    except Exception:  # noqa: BLE001 - optional metadata
        return None
    return None


def load_pipeline(cache_dir: Optional[Path] = None):
    """The stock Pipeline with its prompt reader wrapped by a disk cache."""
    _ensure_path()
    import torch
    from rdflow import Pipeline

    pipe = Pipeline.load(text_device="auto", model_device="auto", precision="auto")
    cache = cache_dir or default_cache_dir()
    cache.mkdir(parents=True, exist_ok=True)
    mem_read = pipe.read

    def read(caption: str):
        key = hashlib.sha256(caption.encode("utf-8")).hexdigest()[:24]
        f = cache / f"{key}.pt"
        if f.is_file():
            try:
                feats, msk = torch.load(f, map_location="cpu", weights_only=True)
                return feats, msk
            except Exception:  # noqa: BLE001 - a broken cache file is just re-read
                f.unlink(missing_ok=True)
        feats, msk = mem_read(caption)
        torch.save((feats.detach().cpu(), msk.detach().cpu()), f)
        return feats, msk

    pipe.read = read
    return pipe


def encode(arr: np.ndarray):
    """RGBA uint8 [64, 64, 4] -> model space float [64, 64, 4] (OKLab L*2-1, a*3, b*3, alpha +-1)."""
    _ensure_path()
    import torch
    from rdflow.flow import AB_SCALE
    from rdflow.palette import srgb_to_oklab

    lab = srgb_to_oklab(arr[..., :3])
    op = arr[..., 3] == 255
    x = np.zeros((64, 64, 4), np.float32)
    x[..., 0] = 2 * lab[..., 0] - 1
    x[..., 1] = lab[..., 1] * AB_SCALE
    x[..., 2] = lab[..., 2] * AB_SCALE
    x[..., 3] = np.where(op, 1.0, -1.0)
    x[~op, :3] = 0
    return torch.from_numpy(x)


def generate(pipe, caption: str, *, n: int = 4, seed: int = 0, transparent: bool = True,
             palette: Optional[np.ndarray] = None, steps: int = 16, guidance: float = 4.0,
             init: Optional[np.ndarray] = None, strength: float = 1.0,
             keep: Optional[np.ndarray] = None) -> list[np.ndarray]:
    """n RGBA uint8 images. Without init this matches the stock pipeline (same seeds, same pixels)."""
    _ensure_path()
    import torch
    from rdflow.flow import (SOURCE, _has, bucket_palette, extract_palette, palette_dict,
                             palette_model_space)
    from rdflow.palette import decode

    if init is None:
        imgs = pipe(caption, n=n, seed=seed, transparent=transparent, palette=palette, steps=steps,
                    guidance=guidance)
        return [np.asarray(im.convert("RGBA"), np.uint8).copy() for im in imgs]

    if palette is None or not len(palette):
        op = init[..., 3] == 255
        palette = np.unique(init[op][:, :3], axis=0) if op.any() else None

    model = pipe.model
    dev = pipe.placement.model_device
    dtype = pipe.placement.model_dtype
    seeds = [seed + i for i in range(n)]
    feats_t, mask_t = pipe.read(caption)
    text = feats_t.to(dev, dtype).expand(n, -1, -1)
    text_mask = mask_t.to(dev).expand(n, -1)
    noise = torch.stack([torch.randn((64, 64, 4), generator=torch.Generator().manual_seed(s)) for s in seeds]).to(dev)
    x0 = encode(init).to(dev)[None].expand(n, -1, -1, -1)
    keep_t = None
    if keep is not None:
        keep_t = torch.from_numpy(keep.astype(bool)).to(dev)[None, :, :, None]
    bg = torch.full((n,), 2 if transparent else 1, dtype=torch.long, device=dev)

    cfg = model.cfg
    B, S = n, cfg.size
    style = torch.zeros(B, dtype=torch.long, device=dev)
    source = torch.full((B,), SOURCE, dtype=torch.long, device=dev)
    attrs = torch.zeros(B, 4, dtype=torch.long, device=dev)
    shift_, interval = 3.0, (0.0, 0.9)
    palette_at, pointer_from, commit_from, commit_thresh = 0.6, 0.35, 0.55, 0.9
    ts = torch.linspace(0.0, 1.0, steps + 1, device=dev)
    ts = ts / (ts + shift_ * (1 - ts))
    t_start = 1.0 - float(np.clip(strength, 0.02, 1.0))
    i0 = int(torch.nonzero(ts >= t_start - 1e-6)[0].item())
    i0 = min(i0, steps - 1)
    t0 = ts[i0]
    x = t0 * x0 + (1 - t0) * noise
    null_mask = torch.zeros_like(text_mask)
    lock = [palette] * n if palette is not None and len(palette) else None
    locked = lock is not None and all(_has(p) for p in lock)
    pal = palette_dict(lock, dev) if locked else None
    Xpal = palette_model_space(pal) if pal is not None else None
    feats = x_hat = sc = probs = None

    with pipe._autocast(), torch.no_grad():
        for i in range(i0, steps):
            t, t2 = ts[i], ts[i + 1]
            tv = t.expand(B)
            if pal is None and float(t) >= palette_at and x_hat is not None:
                pal = palette_dict([extract_palette(x_hat[b]) for b in range(B)], dev)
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
                               torch.cat([source, source]), torch.cat([text, text]),
                               torch.cat([text_mask, null_mask]), **kw)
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
                    return p, (p @ Xpal).view(B, S, S, 4)
                probs, xp = expected(feats)
                if feats_u is not None:
                    _, xpu = expected(feats_u)
                    xp = xpu + guidance * (xp - xpu)
                if float(t) >= commit_from:
                    conf, idx = probs.max(-1)
                    exact = torch.gather(Xpal, 1, idx[..., None].expand(-1, -1, 4)).view(B, S, S, 4)
                    xp = torch.where((conf >= commit_thresh).view(B, S, S, 1), exact, xp)
                x_hat = xp
            if keep_t is not None:
                x_hat = torch.where(keep_t, x0.float(), x_hat)
            sc = x_hat
            x = x + (t2 - t) * (x_hat - x) / (1 - t).clamp_min(1e-4)
            if keep_t is not None:
                x = torch.where(keep_t, (t2 * x0 + (1 - t2) * noise).to(x.dtype), x)
        if pal is None:
            pal = palette_dict([extract_palette(x_hat[b]) for b in range(B)], dev)
        if probs is not None:
            tokens = probs.argmax(-1).view(B, S, S)
        else:
            logits = model.pointer_logits(feats, pal["rgb"], pal["valid"], pal["ramp"], pal["level"])
            tokens = logits.argmax(-1).view(B, S, S)
    pal_np = pal["rgb"].cpu().numpy().astype(np.uint8)
    tok = tokens.cpu().numpy()
    out = []
    for j in range(B):
        img = decode(pal_np[j], tok[j])
        if keep is not None:
            img[keep.astype(bool)] = init[keep.astype(bool)]
        out.append(img)
    return out
