"""Unit tests for the engine-neutral SpriteKiln -> Aseprite -> 23x4 sheet pipeline."""

import json
import shutil
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

import pipeline


def _write_fake_kiln_output(staging: Path, name: str = "unit", frame_size: int = 64) -> Path:
    anims = [("idle", 2), ("walk", 4), ("attack", 4), ("cast", 4), ("harvest", 4), ("jump", 3), ("hurt", 2)]
    dirs = ["s", "w", "e", "n"]
    max_cols = 4
    rows = len(anims) * len(dirs)
    atlas = Image.new("RGBA", (max_cols * frame_size, rows * frame_size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(atlas)

    frames_meta = {}
    anims_meta = {}
    row_idx = 0
    for anim_name, count in anims:
        anims_meta[anim_name] = {"loop": anim_name in ("idle", "walk"), "directions": {}}
        for d in dirs:
            fnames = []
            for f in range(count):
                x0, y0 = f * frame_size, row_idx * frame_size
                draw.rectangle([x0 + 20, y0 + 14, x0 + 44, y0 + 58], fill=(90 + row_idx * 3, 140, 200, 255))
                key = f"{anim_name}_{d}_{f}"
                frames_meta[key] = {"frame": {"x": x0, "y": y0, "w": frame_size, "h": frame_size}}
                fnames.append(key)
            anims_meta[anim_name]["directions"][d] = {"row": row_idx, "frames": fnames}
            row_idx += 1

    atlas_path = staging / f"{name}.png"
    atlas.save(atlas_path)
    meta_path = staging / f"{name}.json"
    meta_path.write_text(
        json.dumps(
            {
                "frames": frames_meta,
                "meta": {"image": f"{name}.png"},
                "spritekiln": {"animations": anims_meta},
            }
        ),
        encoding="utf-8",
    )
    return meta_path


class PipelineTest(unittest.TestCase):
    def test_pack_engine_sheet_and_ui_heights(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            staging = root / "staging"
            staging.mkdir()
            meta_path = _write_fake_kiln_output(staging)
            out_png = root / "game" / "assets" / "sprites" / "1.png"
            game_json = root / "game" / "game.json"
            game_json.parent.mkdir(parents=True, exist_ok=True)
            game_json.write_text(json.dumps({"sprites": {"uiHeights": {"2": 59}}}), encoding="utf-8")

            sheet, ui_h = pipeline.pack_engine_sheet(staging, meta_path, out_png)
            self.assertEqual(sheet.size, (1472, 256))
            self.assertEqual(ui_h, 45)  # rows 14..58 inclusive

            pipeline.update_ui_heights(root / "game", "1", ui_h)
            updated = json.loads(game_json.read_text(encoding="utf-8"))
            self.assertEqual(updated["sprites"]["uiHeights"]["1"], 45)
            self.assertEqual(updated["sprites"]["uiHeights"]["2"], 59)

            contact = pipeline.render_contact_sheet(out_png, root / "contact.png")
            self.assertTrue(contact.is_file())
            with Image.open(contact) as cim:
                self.assertGreater(cim.width, 1000)

    def test_stylize_hook_contract(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            p = root / "meta.json"
            p.write_text("{}", encoding="utf-8")
            self.assertEqual(pipeline.stylize_frames(root, p, mode="none"), p)
            with self.assertRaises(ConnectionError):
                pipeline.stylize_frames(root, p, mode="comfyui", comfyui_url="http://127.0.0.1:59999")

    @unittest.skipUnless(pipeline.resolve_aseprite_exe(), "aseprite CLI not found")
    def test_aseprite_finish_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            staging = root / "staging"
            staging.mkdir()
            meta_path = _write_fake_kiln_output(staging)
            out_png = root / "sheet.png"
            ase_out = root / "sheet.aseprite"
            pipeline.pack_engine_sheet(staging, meta_path, out_png)
            ran = pipeline.finish_aseprite(out_png, ase_out=ase_out, max_colors=16)
            self.assertTrue(ran)
            self.assertTrue(ase_out.is_file())
            self.assertGreater(ase_out.stat().st_size, 0)

    def test_extract_paperdoll_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            base_png = root / "base.png"
            eq_png = root / "equipped.png"
            doll_png = root / "doll.png"

            base = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
            ImageDraw.Draw(base).rectangle([20, 10, 40, 50], fill=(100, 120, 180, 255))
            base.save(base_png)

            eq = base.copy()
            ImageDraw.Draw(eq).rectangle([38, 24, 52, 34], fill=(220, 225, 235, 255))
            eq.save(eq_png)

            doll = pipeline.extract_paperdoll(base_png, eq_png, doll_png)
            self.assertEqual(doll.getpixel((25, 20)), (0, 0, 0, 0))
            self.assertEqual(doll.getpixel((45, 28)), (220, 225, 235, 255))

            composited = Image.alpha_composite(base, doll)
            self.assertEqual(list(composited.getdata()), list(eq.getdata()))


if __name__ == "__main__":
    unittest.main()
