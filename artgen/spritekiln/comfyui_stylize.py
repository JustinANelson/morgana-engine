"""Engine-neutral ComfyUI Option-B stylizer for SpriteKiln 64x64 animation frames."""

from __future__ import annotations

import argparse
import io
import json
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid
from pathlib import Path

import numpy as np
from PIL import Image

DEFAULT_COMFYUI_URL = "http://127.0.0.1:8188"
DEFAULT_CHECKPOINT = "DreamShaper_8_pruned.safetensors"
DEFAULT_LORA = "PixelArtRedmond15V-PixelArt-PIXARFK.safetensors"
DEFAULT_CONTROLNET = "control_v11p_sd15_canny_fp16.safetensors"
DEFAULT_POSITIVE = (
    "pixel art, 16-bit JRPG character sprite sheet, cyber fantasy anime style, "
    "crisp cel shading, sharp dark outlines, vibrant contrast, clean solid light gray background"
)
DEFAULT_NEGATIVE = (
    "blurry, smooth gradient, 3d render, photorealistic, realistic skin, "
    "text, watermark, signature, extra limbs, deformed, noisy background"
)
MATTE_BG = (212, 220, 230, 255)


def check_server(base_url: str = DEFAULT_COMFYUI_URL, timeout: float = 3.0) -> dict:
    """Return ComfyUI `/system_stats` JSON or raise ConnectionError."""
    url = f"{base_url.rstrip('/')}/system_stats"
    try:
        with urllib.request.urlopen(url, timeout=timeout) as resp:
            return json.loads(resp.read().decode("utf-8"))
    except (urllib.error.URLError, TimeoutError) as exc:
        raise ConnectionError(f"ComfyUI server not reachable at {base_url}: {exc}") from exc


def _multipart_upload(base_url: str, filename: str, png_bytes: bytes) -> str:
    boundary = f"----SpriteKiln{uuid.uuid4().hex}"
    body = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="image"; filename="{filename}"\r\n'
        f"Content-Type: image/png\r\n\r\n"
    ).encode("utf-8") + png_bytes + (
        f"\r\n--{boundary}\r\n"
        f'Content-Disposition: form-data; name="overwrite"\r\n\r\ntrue\r\n'
        f"--{boundary}--\r\n"
    ).encode("utf-8")

    req = urllib.request.Request(
        f"{base_url.rstrip('/')}/upload/image",
        data=body,
        headers={"Content-Type": f"multipart/form-data; boundary={boundary}"},
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        info = json.loads(resp.read().decode("utf-8"))
    return info["name"]


def build_workflow(
    uploaded_image: str,
    *,
    positive_prompt: str = DEFAULT_POSITIVE,
    negative_prompt: str = DEFAULT_NEGATIVE,
    checkpoint: str = DEFAULT_CHECKPOINT,
    lora: str = DEFAULT_LORA,
    controlnet: str = DEFAULT_CONTROLNET,
    seed: int = 42,
    steps: int = 20,
    cfg: float = 7.0,
    denoise: float = 0.48,
    lora_strength: float = 0.75,
    cn_strength: float = 0.75,
) -> dict:
    """Build a ComfyUI API prompt graph: Checkpoint + PixelArt LoRA + Canny ControlNet + img2img KSampler."""
    return {
        "1": {
            "class_type": "CheckpointLoaderSimple",
            "inputs": {"ckpt_name": checkpoint},
        },
        "2": {
            "class_type": "LoraLoader",
            "inputs": {
                "model": ["1", 0],
                "clip": ["1", 1],
                "lora_name": lora,
                "strength_model": lora_strength,
                "strength_clip": lora_strength,
            },
        },
        "3": {
            "class_type": "CLIPTextEncode",
            "inputs": {"text": positive_prompt, "clip": ["2", 1]},
        },
        "4": {
            "class_type": "CLIPTextEncode",
            "inputs": {"text": negative_prompt, "clip": ["2", 1]},
        },
        "5": {
            "class_type": "LoadImage",
            "inputs": {"image": uploaded_image},
        },
        "6": {
            "class_type": "Canny",
            "inputs": {"image": ["5", 0], "low_threshold": 0.15, "high_threshold": 0.45},
        },
        "7": {
            "class_type": "ControlNetLoader",
            "inputs": {"control_net_name": controlnet},
        },
        "8": {
            "class_type": "ControlNetApplyAdvanced",
            "inputs": {
                "positive": ["3", 0],
                "negative": ["4", 0],
                "control_net": ["7", 0],
                "image": ["6", 0],
                "strength": cn_strength,
                "start_percent": 0.0,
                "end_percent": 0.90,
            },
        },
        "9": {
            "class_type": "VAEEncode",
            "inputs": {"pixels": ["5", 0], "vae": ["1", 2]},
        },
        "10": {
            "class_type": "KSampler",
            "inputs": {
                "seed": int(seed),
                "steps": int(steps),
                "cfg": float(cfg),
                "sampler_name": "euler_ancestral",
                "scheduler": "normal",
                "denoise": float(denoise),
                "model": ["2", 0],
                "positive": ["8", 0],
                "negative": ["8", 1],
                "latent_image": ["9", 0],
            },
        },
        "11": {
            "class_type": "VAEDecode",
            "inputs": {"samples": ["10", 0], "vae": ["1", 2]},
        },
        "12": {
            "class_type": "SaveImage",
            "inputs": {"images": ["11", 0], "filename_prefix": "spritekiln_optb"},
        },
    }


def _queue_and_wait(base_url: str, workflow: dict, timeout_s: float = 180.0) -> Image.Image:
    client_id = uuid.uuid4().hex
    payload = json.dumps({"prompt": workflow, "client_id": client_id}).encode("utf-8")
    req = urllib.request.Request(
        f"{base_url.rstrip('/')}/prompt",
        data=payload,
        headers={"Content-Type": "application/json"},
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        prompt_id = json.loads(resp.read().decode("utf-8"))["prompt_id"]

    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        with urllib.request.urlopen(f"{base_url.rstrip('/')}/history/{prompt_id}", timeout=15) as resp:
            hist = json.loads(resp.read().decode("utf-8"))
        if prompt_id in hist:
            entry = hist[prompt_id]
            status = entry.get("status", {})
            if status.get("status_str") == "error":
                raise RuntimeError(f"ComfyUI prompt failed: {status}")
            images = entry.get("outputs", {}).get("12", {}).get("images", [])
            if images:
                img_meta = images[0]
                qs = urllib.parse.urlencode(
                    {
                        "filename": img_meta["filename"],
                        "subfolder": img_meta.get("subfolder", ""),
                        "type": img_meta.get("type", "output"),
                    }
                )
                with urllib.request.urlopen(f"{base_url.rstrip('/')}/view?{qs}", timeout=30) as vresp:
                    return Image.open(io.BytesIO(vresp.read())).convert("RGBA")
        time.sleep(0.5)
    raise TimeoutError(f"ComfyUI prompt {prompt_id} timed out after {timeout_s}s")


def pack_grid_2x2(frames: list[Image.Image], frame_size: int = 64) -> Image.Image:
    """Pack up to 4 RGBA frames into a 512x512 (2x2 @ 4x nearest) grid on a neutral matte background."""
    if not 1 <= len(frames) <= 4:
        raise ValueError(f"Expected 1..4 frames, got {len(frames)}")
    grid = Image.new("RGBA", (frame_size * 2, frame_size * 2), MATTE_BG)
    for idx, fr in enumerate(frames):
        col = idx % 2
        row = idx // 2
        tile = Image.new("RGBA", (frame_size, frame_size), MATTE_BG)
        tile.alpha_composite(fr.convert("RGBA"))
        grid.paste(tile, (col * frame_size, row * frame_size))
    return grid.resize((frame_size * 8, frame_size * 8), Image.NEAREST)


def unpack_grid_2x2(
    stylized_grid: Image.Image,
    orig_frames: list[Image.Image],
    frame_size: int = 64,
) -> list[Image.Image]:
    """Downscale 512x512 ComfyUI output back to 64x64 frames and mask cleanly to original alpha."""
    scale = stylized_grid.width // (frame_size * 2)
    cell_px = frame_size * scale
    out: list[Image.Image] = []
    for idx, orig in enumerate(orig_frames):
        col = idx % 2
        row = idx // 2
        quad = stylized_grid.crop((col * cell_px, row * cell_px, (col + 1) * cell_px, (row + 1) * cell_px))
        q_arr = np.asarray(quad.convert("RGBA"), dtype=np.float32)
        # Center-sample the inner 2x2 of each 4x4 block to avoid diffusion edge bleed
        if scale >= 4:
            c0 = q_arr[1::scale, 1::scale, :3]
            c1 = q_arr[2::scale, 2::scale, :3]
            c2 = q_arr[1::scale, 2::scale, :3]
            c3 = q_arr[2::scale, 1::scale, :3]
            rgb = np.clip((c0 + c1 + c2 + c3) * 0.25, 0, 255).astype(np.uint8)
        else:
            rgb = np.asarray(quad.resize((frame_size, frame_size), Image.BILINEAR).convert("RGB"), dtype=np.uint8)
        orig_arr = np.asarray(orig.convert("RGBA"), dtype=np.uint8)
        rgba = np.zeros((frame_size, frame_size, 4), dtype=np.uint8)
        rgba[..., :3] = rgb
        rgba[..., 3] = orig_arr[..., 3]
        rgba[orig_arr[..., 3] == 0] = 0
        out.append(Image.fromarray(rgba, mode="RGBA"))
    return out


def stylize_frame_group(
    frames: list[Image.Image],
    *,
    base_url: str = DEFAULT_COMFYUI_URL,
    style_prompt: str = "",
    denoise: float = 0.48,
    seed: int = 42,
    frame_size: int = 64,
) -> list[Image.Image]:
    """Stylize 1..4 64x64 RGBA frames as one coherent 2x2 grid through ComfyUI."""
    grid = pack_grid_2x2(frames, frame_size=frame_size)
    buf = io.BytesIO()
    grid.save(buf, format="PNG")
    uploaded = _multipart_upload(base_url, f"kiln_grid_{uuid.uuid4().hex[:8]}.png", buf.getvalue())
    pos = f"{DEFAULT_POSITIVE}, {style_prompt}" if style_prompt.strip() else DEFAULT_POSITIVE
    wf = build_workflow(uploaded, positive_prompt=pos, denoise=denoise, seed=seed)
    stylized = _queue_and_wait(base_url, wf)
    return unpack_grid_2x2(stylized, frames, frame_size=frame_size)


def stylize_atlas(
    staging_dir: Path,
    meta_path: Path,
    *,
    base_url: str = DEFAULT_COMFYUI_URL,
    style_prompt: str = "",
    denoise: float = 0.48,
    seed: int = 42,
) -> Path:
    """Stylize every (anim, direction) group in a SpriteKiln staging atlas in-place."""
    check_server(base_url)
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    atlas_path = staging_dir / meta["meta"]["image"]
    atlas = Image.open(atlas_path).convert("RGBA")
    frames_meta = meta["frames"]
    anims_meta = meta["spritekiln"]["animations"]
    frame_size = int(meta["spritekiln"].get("frame_size", 64))

    for anim_name, anim_info in anims_meta.items():
        for dir_name, dir_info in anim_info["directions"].items():
            fnames = dir_info["frames"]
            for start in range(0, len(fnames), 4):
                chunk_names = fnames[start : start + 4]
                chunk_imgs = []
                boxes = []
                for fn in chunk_names:
                    fr = frames_meta[fn]["frame"]
                    box = (fr["x"], fr["y"], fr["x"] + fr["w"], fr["y"] + fr["h"])
                    boxes.append(box)
                    chunk_imgs.append(atlas.crop(box))
                styled = stylize_frame_group(
                    chunk_imgs,
                    base_url=base_url,
                    style_prompt=style_prompt,
                    denoise=denoise,
                    seed=seed,
                    frame_size=frame_size,
                )
                for im, box in zip(styled, boxes):
                    atlas.paste(im, (box[0], box[1]))

    atlas.save(atlas_path)
    return meta_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Stylize a SpriteKiln atlas via local ComfyUI")
    parser.add_argument("--staging", required=True, type=Path)
    parser.add_argument("--meta", required=True, type=Path)
    parser.add_argument("--comfyui-url", default=DEFAULT_COMFYUI_URL)
    parser.add_argument("--style-prompt", default="")
    parser.add_argument("--denoise", type=float, default=0.48)
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args(argv)
    stylize_atlas(
        args.staging,
        args.meta,
        base_url=args.comfyui_url,
        style_prompt=args.style_prompt,
        denoise=args.denoise,
        seed=args.seed,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
