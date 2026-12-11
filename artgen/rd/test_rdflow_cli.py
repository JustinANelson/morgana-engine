"""Unit tests for artgen/rd/rdflow_cli.py and assemble_hero_sheet.py (no GPU required)."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import numpy as np
from PIL import Image

RD_DIR = Path(__file__).resolve().parent
if str(RD_DIR) not in sys.path:
    sys.path.insert(0, str(RD_DIR))

import assemble_hero_sheet  # noqa: E402
import aseprite_bridge  # noqa: E402
import rdflow_cli  # noqa: E402
import rdflow_img2img  # noqa: E402
import sheet_polish  # noqa: E402


def _make_sprite(
    box: tuple[int, int, int, int] = (20, 10, 30, 40),
    color: tuple[int, int, int, int] = (200, 50, 50, 255),
) -> Image.Image:
    arr = np.zeros((64, 64, 4), dtype=np.uint8)
    x0, y0, x1, y1 = box
    arr[y0 : y1 + 1, x0 : x1 + 1] = color
    return Image.fromarray(arr, mode="RGBA")


class AlignSpriteTests(unittest.TestCase):
    def test_grounds_bottom_to_y60_and_centers_to_x32(self) -> None:
        src = _make_sprite(box=(10, 10, 20, 30))
        out = rdflow_cli.align_sprite(src)
        arr = np.asarray(out)
        ys, xs = np.where(arr[:, :, 3] == 255)
        self.assertEqual(int(ys.max()), 60)
        self.assertAlmostEqual((int(xs.min()) + int(xs.max())) / 2.0, 32.0, delta=0.5)

    def test_binarizes_alpha_and_zeros_transparent_rgb(self) -> None:
        arr = np.zeros((64, 64, 4), dtype=np.uint8)
        arr[20:30, 20:30] = (100, 150, 200, 200)
        arr[5, 5] = (255, 255, 255, 64)
        out = rdflow_cli.align_sprite(Image.fromarray(arr, mode="RGBA"))
        out_arr = np.asarray(out)
        self.assertEqual(set(np.unique(out_arr[:, :, 3]).tolist()), {0, 255})
        transparent = out_arr[:, :, 3] == 0
        self.assertTrue(np.all(out_arr[transparent, :3] == 0))


class ExtractPaletteAndVerifyTests(unittest.TestCase):
    def test_extracts_unique_opaque_colors_sorted_by_ramp(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            arr = np.zeros((64, 64, 4), dtype=np.uint8)
            arr[10, 10] = (255, 0, 0, 255)
            arr[11, 11] = (24, 20, 32, 255)
            arr[13, 13] = (0, 255, 0, 64)
            png = p / "in.png"
            hex_out = p / "out.hex"
            Image.fromarray(arr, mode="RGBA").save(png)
            count = rdflow_cli.extract_palette(png, hex_out)
            self.assertEqual(count, 2)
            lines = hex_out.read_text(encoding="utf-8").splitlines()
            self.assertEqual(lines[0], "#181420")

    def test_verify_sprite_catches_bad_palette(self) -> None:
        pal = np.array([[0, 0, 0]], dtype=np.uint8)
        aligned = rdflow_cli.align_sprite(_make_sprite(color=(200, 10, 10, 255)))
        errs, _, _ = rdflow_cli.verify_sprite(aligned, palette=pal)
        self.assertTrue(any("outside locked palette" in e for e in errs))


class AssembleHeroSheetTests(unittest.TestCase):
    def test_assembles_23x4_sheet_with_no_horizontal_tears(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            down = p / "down.png"
            left = p / "left.png"
            up = p / "up.png"
            out = p / "sheet.png"
            for path in (down, left, up):
                _make_sprite(box=(20, 18, 44, 60)).save(path)
            rc = assemble_hero_sheet.main(
                ["--down", str(down), "--left", str(left), "--up", str(up), "--out", str(out)]
            )
            self.assertEqual(rc, 0)
            sheet = Image.open(out)
            self.assertEqual(sheet.size, (1472, 256))
            self.assertEqual(sheet.mode, "RGBA")
            arr = np.asarray(sheet)
            self.assertEqual(set(np.unique(arr[:, :, 3]).tolist()), {0, 255})

            # Every grounded cell (all except airborne jump col 19) must have zero interior horizontal tear rows.
            for r in range(4):
                for c in range(23):
                    cell = arr[r * 64 : (r + 1) * 64, c * 64 : (c + 1) * 64, 3]
                    ys = np.where(cell == 255)[0]
                    self.assertGreater(len(ys), 0, f"empty cell ({r},{c})")
                    if c != 19:
                        ymin, ymax = int(ys.min()), int(ys.max())
                        for y in range(ymin, ymax + 1):
                            self.assertTrue(
                                np.any(cell[y] == 255),
                                f"horizontal tear gap at row y={y} in cell ({r},{c})",
                            )

    def test_optional_action_keyframes_override_attack_and_cast(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            down = p / "down.png"
            left = p / "left.png"
            up = p / "up.png"
            atk = p / "atk.png"
            cast = p / "cast.png"
            out_base = p / "base.png"
            out_hybrid = p / "hybrid.png"
            for path in (down, left, up):
                _make_sprite(box=(20, 18, 44, 60), color=(180, 60, 60, 255)).save(path)
            _make_sprite(box=(16, 18, 48, 60), color=(60, 180, 220, 255)).save(atk)
            _make_sprite(box=(22, 14, 42, 58), color=(220, 200, 60, 255)).save(cast)

            assemble_hero_sheet.main(
                ["--down", str(down), "--left", str(left), "--up", str(up), "--out", str(out_base)]
            )
            assemble_hero_sheet.main(
                [
                    "--down", str(down),
                    "--left", str(left),
                    "--up", str(up),
                    "--attack-down", str(atk),
                    "--cast-down", str(cast),
                    "--out", str(out_hybrid),
                ]
            )
            a_base = np.asarray(Image.open(out_base))
            a_hyb = np.asarray(Image.open(out_hybrid))
            # Attack col 7 and cast col 12 on row 0 differ when custom poses are supplied.
            self.assertFalse(np.array_equal(a_base[:64, 7 * 64 : 8 * 64], a_hyb[:64, 7 * 64 : 8 * 64]))
            self.assertFalse(np.array_equal(a_base[:64, 12 * 64 : 13 * 64], a_hyb[:64, 12 * 64 : 13 * 64]))

    def test_optional_walk_and_attack2_keyframes_override_stride_and_combo(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            down = p / "down.png"
            left = p / "left.png"
            up = p / "up.png"
            walk_d = p / "walk_d.png"
            atk2_d = p / "atk2_d.png"
            out_base = p / "base.png"
            out_combo = p / "combo.png"
            for path in (down, left, up):
                _make_sprite(box=(20, 18, 44, 60), color=(180, 60, 60, 255)).save(path)
            _make_sprite(box=(18, 18, 46, 60), color=(80, 200, 120, 255)).save(walk_d)
            _make_sprite(box=(16, 16, 48, 60), color=(220, 120, 240, 255)).save(atk2_d)

            assemble_hero_sheet.main(
                ["--down", str(down), "--left", str(left), "--up", str(up), "--out", str(out_base)]
            )
            assemble_hero_sheet.main(
                [
                    "--down", str(down),
                    "--left", str(left),
                    "--up", str(up),
                    "--walk-down", str(walk_d),
                    "--attack2-down", str(atk2_d),
                    "--out", str(out_combo),
                ]
            )
            a_base = np.asarray(Image.open(out_base))
            a_combo = np.asarray(Image.open(out_combo))
            self.assertFalse(np.array_equal(a_base[:64, 2 * 64 : 3 * 64], a_combo[:64, 2 * 64 : 3 * 64]))
            self.assertFalse(np.array_equal(a_base[:64, 8 * 64 : 9 * 64], a_combo[:64, 8 * 64 : 9 * 64]))


class FakePipeline:
    load_calls = 0

    def __init__(self) -> None:
        self.placement = "prompt reader on cpu, drawing model on cuda (bfloat16)"
        self.timings = {"prompt_s": 0.1, "draw_s": 0.2}

    @classmethod
    def load(cls, **kwargs):
        cls.load_calls += 1
        return cls()

    def __call__(self, caption, n=4, seed=42, transparent=True, palette=None, steps=16, guidance=4.0):
        color = (24, 20, 32, 255)
        if palette is not None and len(palette):
            r, g, b = [int(v) for v in palette[0]]
            color = (r, g, b, 255)
        return [_make_sprite(box=(16, 12, 28, 42), color=color) for _ in range(n)]


class BatchCliTests(unittest.TestCase):
    def test_batch_loads_pipeline_once(self) -> None:
        FakePipeline.load_calls = 0
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            manifest = p / "batch.json"
            manifest.write_text(
                json.dumps(
                    {
                        "defaults": {"num": 2, "seed": 10, "sheet": True, "scale": 2},
                        "jobs": [
                            {"prefix": "a", "prompt": "First subject", "out": str(p / "o1")},
                            {"prefix": "b", "prompt": "Second subject", "out": str(p / "o2")},
                        ],
                    }
                ),
                encoding="utf-8",
            )
            rdflow_cli._ensure_rdflow_on_path()
            with patch("rdflow_cli._ensure_venv"), patch("rdflow.Pipeline", FakePipeline):
                rc = rdflow_cli.main(["--batch", str(manifest)])
            self.assertEqual(rc, 0)
            self.assertEqual(FakePipeline.load_calls, 1)
            self.assertTrue((p / "o1" / "a_sheet.png").is_file())
            self.assertTrue((p / "o2" / "b_sheet.png").is_file())


class Img2ImgPolishAndAsepriteTests(unittest.TestCase):
    def test_to_model_and_from_model_round_trip(self) -> None:
        rdflow_cli._ensure_rdflow_on_path()
        from rdflow.flow import from_model, oklab_to_srgb

        arr = np.zeros((64, 64, 4), dtype=np.uint8)
        arr[20:30, 20:30] = (180, 90, 60, 255)
        x = rdflow_img2img.to_model(arr, "cpu")
        lab, op = from_model(x)
        self.assertTrue(bool(op[25, 25].item()))
        self.assertFalse(bool(op[5, 5].item()))
        rgb = oklab_to_srgb(lab).numpy()
        self.assertTrue(np.allclose(rgb[25, 25], [180, 90, 60], atol=2))

    def test_remove_orphan_pixels_drops_isolated_speckles(self) -> None:
        arr = np.zeros((64, 64, 4), dtype=np.uint8)
        arr[20:40, 20:40] = (120, 120, 180, 255)
        arr[5, 5] = (255, 0, 0, 255)  # 1px orphan
        arr[6, 10:12] = (255, 0, 0, 255)  # 2px orphan
        cleaned = sheet_polish.remove_orphan_pixels(arr, min_component=3)
        self.assertEqual(cleaned[5, 5, 3], 0)
        self.assertEqual(cleaned[6, 10, 3], 0)
        self.assertEqual(cleaned[25, 25, 3], 255)

    def test_analyze_sheet_coherence_reports_ok_on_valid_sheet(self) -> None:
        sprite = np.asarray(_make_sprite(box=(20, 18, 44, 60)), dtype=np.uint8)
        sheet = assemble_hero_sheet.assemble_sheet(sprite, sprite, sprite)
        rep = sheet_polish.analyze_sheet_coherence(sheet)
        self.assertTrue(rep["ok"], rep["errors"])

    def test_analyze_sheet_coherence_flags_disconnected_limb(self) -> None:
        sprite = np.asarray(_make_sprite(box=(20, 18, 44, 60)), dtype=np.uint8)
        sheet = assemble_hero_sheet.assemble_sheet(sprite, sprite, sprite)
        arr = np.asarray(sheet, dtype=np.uint8).copy()
        # Add a 16px detached island in row 0 col 7 (attack frame 1)
        arr[10:14, 7 * 64 + 10 : 7 * 64 + 14] = (200, 50, 50, 255)
        rep = sheet_polish.analyze_sheet_coherence(Image.fromarray(arr, mode="RGBA"))
        self.assertFalse(rep["ok"])
        self.assertTrue(any("disconnected limb" in e for e in rep["errors"]))

    def test_aseprite_round_trip_when_installed(self) -> None:
        exe = aseprite_bridge.resolve_aseprite()
        if exe is None:
            self.skipTest("aseprite.exe not installed")
        sprite = np.asarray(_make_sprite(box=(20, 18, 44, 60)), dtype=np.uint8)
        sheet = assemble_hero_sheet.assemble_sheet(sprite, sprite, sprite)
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            in_png = p / "in.png"
            ase = p / "out.aseprite"
            out_png = p / "roundtrip.png"
            sheet.save(in_png)
            aseprite_bridge.export_to_aseprite(in_png, ase, aseprite_exe=exe)
            self.assertTrue(ase.is_file())
            aseprite_bridge.import_from_aseprite(ase, out_png, aseprite_exe=exe)
            with Image.open(out_png) as rt:
                self.assertEqual(rt.size, (1472, 256))


if __name__ == "__main__":
    unittest.main()
