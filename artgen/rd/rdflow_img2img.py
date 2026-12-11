"""Pixel-space SDEdit img2img and masked inpainting for RD Flow 64."""

from __future__ import annotations

from typing import Optional, Sequence

import numpy as np
import torch
from PIL import Image


def to_model(rgba: np.ndarray, device: torch.device | str) -> torch.Tensor:
    """Convert RGBA uint8 [..., 64, 64, 4] to RD Flow 64 OKLab+alpha model space float32."""
    from rdflow.flow import AB_SCALE
    from rdflow.palette import srgb_to_oklab

    arr = np.asarray(rgba, dtype=np.uint8)
    single = arr.ndim == 3
    if single:
        arr = arr[None, ...]

    rgb = arr[..., :3]
    opaque = arr[..., 3] >= 128
    lab = srgb_to_oklab(rgb)  # [B, H, W, 3] float32

    out = np.zeros(arr.shape[:3] + (4,), dtype=np.float32)
    out[..., 0] = np.where(opaque, 2.0 * lab[..., 0] - 1.0, 0.0)
    out[..., 1] = np.where(opaque, lab[..., 1] * AB_SCALE, 0.0)
    out[..., 2] = np.where(opaque, lab[..., 2] * AB_SCALE, 0.0)
    out[..., 3] = np.where(opaque, 1.0, -1.0)

    t = torch.from_numpy(out).to(device=device, dtype=torch.float32)
    return t[0] if single else t


def _interior_solid_mask(guide_np: np.ndarray) -> np.ndarray:
    """Opaque pixels with at least 3 opaque 4-neighbors (protects limb/torso/neck interiors from cuts)."""
    op = (guide_np[:, :, :, 3] >= 128).astype(np.int32)
    padded = np.pad(op, ((0, 0), (1, 1), (1, 1)), mode="constant", constant_values=0)
    neighbors = (
        padded[:, :-2, 1:-1]
        + padded[:, 2:, 1:-1]
        + padded[:, 1:-1, :-2]
        + padded[:, 1:-1, 2:]
    )
    return (op == 1) & (neighbors >= 3)


def _sample_chunk(
    pipe,
    guide_chunk: list[Image.Image],
    feats_single: torch.Tensor,
    mask_single: torch.Tensor,
    *,
    strength: float,
    base_noise: Optional[torch.Tensor],
    seeds: list[int],
    transparent: bool,
    palette: Optional[np.ndarray],
    keep_masks: Optional[np.ndarray],
    preserve_interior_alpha: bool,
    steps: int,
    guidance: float,
    shift: float = 3.0,
    palette_at: float = 0.6,
    max_colours: int = 64,
    merge: float = 0.05,
    pointer_from: float = 0.35,
    commit_from: float = 0.55,
    commit_thresh: float = 0.9,
) -> list[Image.Image]:
    from rdflow.flow import (
        SOURCE,
        bucket_palette,
        extract_palette,
        palette_dict,
        palette_model_space,
    )
    from rdflow.palette import decode

    dev = pipe.placement.model_device
    B = len(guide_chunk)
    n = pipe.model.cfg.size

    guide_np = np.stack([np.asarray(im.convert("RGBA"), dtype=np.uint8) for im in guide_chunk], axis=0)
    x_guide = to_model(guide_np, dev)

    if base_noise is not None:
        noise = base_noise.to(dev).expand(B, -1, -1, -1).clone()
    else:
        noise = torch.stack(
            [torch.randn((n, n, 4), generator=torch.Generator().manual_seed(s)) for s in seeds]
        ).to(dev)

    ts = torch.linspace(0.0, 1.0, steps + 1, device=dev)
    ts = ts / (ts + shift * (1.0 - ts))

    t_target = max(0.0, min(0.95, 1.0 - float(strength)))
    start_idx = 0
    while start_idx < steps - 1 and float(ts[start_idx]) < t_target:
        start_idx += 1
    t_start = ts[start_idx]

    x = t_start * x_guide + (1.0 - t_start) * noise
    sc = x_guide

    text = feats_single.to(dev, pipe.placement.model_dtype).expand(B, -1, -1)
    text_mask = mask_single.to(dev).expand(B, -1)
    null_mask = torch.zeros_like(text_mask)
    bg = torch.full((B,), 2 if transparent else 1, dtype=torch.long, device=dev)
    style = torch.zeros(B, dtype=torch.long, device=dev)
    source = torch.full((B,), SOURCE, dtype=torch.long, device=dev)
    attrs = torch.zeros(B, 4, dtype=torch.long, device=dev)

    locked = palette is not None and len(palette) > 0
    pal = palette_dict([palette] * B, dev) if locked else None
    Xpal = palette_model_space(pal) if pal is not None else None

    keep_t = (
        torch.from_numpy(keep_masks.astype(bool)).to(dev)
        if keep_masks is not None
        else None
    )
    solid_t = (
        torch.from_numpy(_interior_solid_mask(guide_np)).to(dev)
        if preserve_interior_alpha
        else None
    )

    feats = None
    x_hat = x_guide
    probs = None

    with torch.no_grad(), pipe._autocast():
        for i in range(start_idx, steps):
            t, t2 = ts[i], ts[i + 1]
            tv = t.expand(B)
            if pal is None and float(t) >= palette_at:
                pal = palette_dict(
                    [extract_palette(x_hat[b], max_colours=max_colours, merge=merge) for b in range(B)],
                    dev,
                )
                Xpal = palette_model_space(pal)

            guide = guidance != 1.0 and float(t) <= 0.9
            kw = {}
            pb = bucket_palette(pal) if pal is not None else None
            if pb is not None:
                kw["pal"] = {k: torch.cat([v, v]) for k, v in pb.items()} if guide else pb
            kw["attrs"] = torch.cat([attrs, torch.zeros_like(attrs)]) if guide else attrs
            kw["bg"] = torch.cat([bg, bg]) if guide else bg
            if sc is not None:
                kw["sc"] = torch.cat([sc, sc]) if guide else sc

            if guide:
                xh, fe = pipe.model(
                    torch.cat([x, x]),
                    torch.cat([tv, tv]),
                    torch.cat([style, torch.zeros_like(style)]),
                    torch.cat([source, source]),
                    torch.cat([text, text]),
                    torch.cat([text_mask, null_mask]),
                    **kw,
                )
                xc, xu = xh.float().chunk(2)
                x_hat, feats, feats_u = xu + guidance * (xc - xu), fe[:B], fe[B:]
            else:
                xh, feats = pipe.model(x, tv, style, source, text, text_mask, **kw)
                x_hat, feats_u = xh.float(), None

            if pal is not None and float(t) >= pointer_from:
                def expected(f):
                    lg = pipe.model.pointer_logits(f, pal["rgb"], pal["valid"], pal["ramp"], pal["level"])
                    lg[..., 1:] = lg[..., 1:].masked_fill(~pal["valid"].any(1)[:, None, None], float("-inf"))
                    if solid_t is not None:
                        lg[..., 0] = lg[..., 0].masked_fill(solid_t.view(B, n * n), float("-inf"))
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

            sc = x_hat
            x = x + (t2 - t) * (x_hat - x) / (1.0 - t).clamp_min(1e-4)
            if solid_t is not None:
                x[..., 3] = torch.where(solid_t, x[..., 3].clamp_min(0.5), x[..., 3])
            if keep_t is not None:
                x_clamp = t2 * x_guide + (1.0 - t2) * noise
                x = torch.where(keep_t[..., None], x_clamp, x)

        if pal is None:
            pal = palette_dict(
                [extract_palette(x_hat[b], max_colours=max_colours, merge=merge) for b in range(B)],
                dev,
            )
        if probs is not None:
            tokens = probs.argmax(-1).view(B, n, n)
        else:
            logits = pipe.model.pointer_logits(feats, pal["rgb"], pal["valid"], pal["ramp"], pal["level"])
            logits[..., 1:] = logits[..., 1:].masked_fill(~pal["valid"].any(1)[:, None, None], float("-inf"))
            if solid_t is not None:
                logits[..., 0] = logits[..., 0].masked_fill(solid_t.view(B, n * n), float("-inf"))
            tokens = logits.argmax(-1).view(B, n, n)

    pal_cpu = pal["rgb"].cpu().numpy()
    tok_cpu = tokens.cpu().numpy()
    out: list[Image.Image] = []
    for b in range(B):
        rgba_out = decode(pal_cpu[b], tok_cpu[b])
        if keep_masks is not None:
            km = keep_masks[b]
            rgba_out[km] = guide_np[b][km]
        out.append(Image.fromarray(rgba_out, mode="RGBA"))
    return out


def sample_img2img(
    pipe,
    guide_images: Sequence[Image.Image],
    caption: str,
    *,
    strength: float = 0.48,
    seed: int = 42,
    shared_noise: bool = True,
    transparent: bool = True,
    palette: Optional[np.ndarray] = None,
    mask: Optional[np.ndarray] = None,
    preserve_interior_alpha: bool = False,
    steps: int = 16,
    guidance: float = 4.0,
    batch_size: int = 4,
) -> list[Image.Image]:
    """Repaint a sequence of 64x64 guide images via SDEdit flow matching."""
    if not guide_images:
        return []
    if strength <= 0.0:
        return [im.convert("RGBA") for im in guide_images]

    feats_single, mask_single = pipe.read(caption)
    n = pipe.model.cfg.size

    base_noise = (
        torch.randn((1, n, n, 4), generator=torch.Generator().manual_seed(int(seed)))
        if shared_noise
        else None
    )

    out: list[Image.Image] = []
    bs = max(1, int(batch_size))
    for start in range(0, len(guide_images), bs):
        end = min(len(guide_images), start + bs)
        chunk = list(guide_images[start:end])
        seeds = [int(seed) + i for i in range(start, end)]
        chunk_mask = None
        if mask is not None:
            m = np.asarray(mask, dtype=bool)
            chunk_mask = np.broadcast_to(m, (len(chunk), n, n)).copy() if m.ndim == 2 else m[start:end]

        if torch.cuda.is_available():
            torch.cuda.empty_cache()

        out.extend(
            _sample_chunk(
                pipe,
                chunk,
                feats_single,
                mask_single,
                strength=strength,
                base_noise=base_noise,
                seeds=seeds,
                transparent=transparent,
                palette=palette,
                keep_masks=chunk_mask,
                preserve_interior_alpha=preserve_interior_alpha,
                steps=steps,
                guidance=guidance,
            )
        )
    return out
