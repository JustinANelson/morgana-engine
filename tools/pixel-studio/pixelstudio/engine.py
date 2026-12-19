"""The RD Flow 64 engine: one loaded pipeline, a disk cache of caption features, and txt2img / img2img / inpaint.

Reading a caption costs about 30 s on a CPU (the prompt reader is a 3B-parameter model); drawing four images costs a
few seconds on a GPU. Agents iterate on drawings far more often than on captions, so features are cached on disk by
the caption's SHA-256 and survive restarts.
"""

from __future__ import annotations

import hashlib
import os
import sys
import time
from pathlib import Path
from typing import Optional, Sequence

import numpy as np
from PIL import Image

from .paths import rdflow_dir

if str(rdflow_dir()) not in sys.path:
    sys.path.insert(0, str(rdflow_dir()))

import torch  # noqa: E402
from rdflow import Pipeline, parse_hex  # noqa: E402
from rdflow.palette import decode  # noqa: E402

from .rdedit import encode_rgba, sample_edit  # noqa: E402

MODEL_ID = "Retro-Diffusion/rd-flow-64"


def caption_key(caption: str) -> str:
    return hashlib.sha256(caption.strip().encode("utf-8")).hexdigest()[:32]


class Engine:
    def __init__(self, cache_dir: Path, text_device: str = "auto", model_device: str = "auto",
                 precision: str = "auto"):
        self.cache_dir = Path(cache_dir)
        self.cache_dir.mkdir(parents=True, exist_ok=True)
        t = time.perf_counter()
        self.pipe = Pipeline.load(text_device=text_device, model_device=model_device, precision=precision)
        self.load_s = round(time.perf_counter() - t, 1)
        self.placement = str(self.pipe.placement)

    # -- captions ---------------------------------------------------------------------------------------------
    def features(self, caption: str):
        """(feats, mask) for a caption: from memory, then disk, then the prompt reader."""
        caption = caption.strip()
        if caption in self.pipe._prompts:
            return self.pipe.read(caption), "memory"
        path = self.cache_dir / f"{caption_key(caption)}.pt"
        if path.exists():
            try:
                feats, mask = torch.load(path, map_location="cpu", weights_only=True)
                self.pipe._prompts[caption] = (feats, mask)
                return (feats, mask), "disk"
            except Exception:  # a torn write: read the caption again
                path.unlink(missing_ok=True)
        feats, mask = self.pipe.read(caption)
        tmp = path.with_suffix(".tmp")
        torch.save((feats.cpu(), mask.cpu()), tmp)
        os.replace(tmp, path)
        return (feats, mask), "read"

    # -- drawing ----------------------------------------------------------------------------------------------
    def _palette(self, palette) -> Optional[np.ndarray]:
        if palette is None or (hasattr(palette, "__len__") and len(palette) == 0):
            return None
        if isinstance(palette, np.ndarray):
            return palette.astype(np.uint8).reshape(-1, 3)
        return parse_hex(list(palette))

    @torch.no_grad()
    def draw(self, caption: str, *, n: int = 4, seed: Optional[int] = None, transparent: bool = True,
             palette: Optional[Sequence[str] | np.ndarray] = None, steps: int = 16, guidance: float = 4.0,
             source: Optional[Image.Image] = None, strength: float = 1.0,
             mask: Optional[Image.Image] = None) -> tuple[list[Image.Image], dict]:
        """n images. With `source` (64 x 64): img2img at `strength`; with `mask` too (white = redraw): inpaint.
        Returns (images, info) with seeds and timings."""
        pipe = self.pipe
        dev = pipe.placement.model_device
        seed = int(np.random.randint(0, 2**31 - 1)) if seed is None else int(seed)
        seeds = [seed + i for i in range(n)]
        t0 = time.perf_counter()
        (feats, tmask), cache = self.features(caption)
        t1 = time.perf_counter()
        feats = feats.to(dev, pipe.placement.model_dtype).expand(n, -1, -1)
        tmask = tmask.to(dev).expand(n, -1)
        noise = torch.stack([torch.randn((64, 64, 4), generator=torch.Generator().manual_seed(s))
                             for s in seeds]).to(dev)
        bg = torch.full((n,), 2 if transparent else 1, dtype=torch.long, device=dev)
        pal = self._palette(palette)
        lock = [pal] * n if pal is not None else None
        init = keep = None
        src = None
        if source is not None:
            src = np.asarray(source.convert("RGBA"), np.uint8)
            init = encode_rgba(src)[None].expand(n, -1, -1, -1).to(dev)
            if mask is not None:
                m = np.asarray(mask.convert("L"), np.uint8) >= 128
                if m.shape != (64, 64):
                    raise ValueError("the mask must be 64 x 64 like the source")
                keep = torch.from_numpy(~m)[None].expand(n, -1, -1).to(dev)
        with pipe._autocast():
            out = sample_edit(pipe.model, feats, tmask, noise, bg, init=init, strength=strength, keep=keep,
                              steps=steps, guidance=guidance, lock_palette=lock)
        pals = out["pal"].cpu().numpy().astype(np.uint8)
        toks = out["tokens"].cpu().numpy()
        images = []
        for j in range(n):
            rgba = decode(pals[j], toks[j])
            if keep is not None:
                k = keep[j].cpu().numpy()
                rgba[k] = src[k]
                rgba[k & (src[..., 3] < 128)] = 0
            images.append(Image.fromarray(rgba, "RGBA"))
        info = {"seeds": seeds, "caption_cache": cache, "prompt_s": round(t1 - t0, 2),
                "draw_s": round(time.perf_counter() - t1, 2), "steps": steps, "guidance": guidance,
                "transparent": transparent, "strength": strength if source is not None else None,
                "inpaint": keep is not None, "palette_locked": pal is not None, "model": MODEL_ID}
        return images, info
