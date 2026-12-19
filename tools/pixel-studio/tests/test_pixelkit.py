"""Tests for the parts of the pixel studio that need only numpy and Pillow (no model, no GPU).

    tools/pixel-studio/studio.ps1 can't run unittest; use the venv Python directly:
    <rd-flow venv python> -m unittest discover -s tools/pixel-studio/tests -t tools/pixel-studio
Aseprite tests run only when Aseprite is found (MORGANA_ASEPRITE, ASEPRITE_PATH or PATH).
"""

from __future__ import annotations

import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

import numpy as np

from pixelstudio import ops, palettes, paths, score, sheets, studio


def blob(w=64, h=64, box=(20, 20, 44, 44), colour=(200, 40, 40)):
    img = np.zeros((h, w, 4), np.uint8)
    x0, y0, x1, y1 = box
    img[y0:y1, x0:x1, :3] = colour
    img[y0:y1, x0:x1, 3] = 255
    return img


class PaletteTests(unittest.TestCase):
    def test_presets_parse(self):
        for name, cols in palettes.PRESETS.items():
            pal = palettes.parse(cols)
            self.assertEqual(pal.shape, (len(cols), 3), name)
        self.assertEqual(len(palettes.PRESETS["endesga32"]), 32)
        self.assertEqual(len(palettes.PRESETS["pico8"]), 16)

    def test_file_round_trip(self):
        pal = palettes.parse(palettes.PRESETS["sweetie16"])
        with tempfile.TemporaryDirectory() as tmp:
            p = palettes.write_gpl(pal, Path(tmp) / "s.gpl")
            np.testing.assert_array_equal(palettes.read_file(p), pal)
            hexf = Path(tmp) / "s.hex"
            hexf.write_text("\n".join(c[1:] for c in palettes.to_hex(pal)))
            np.testing.assert_array_equal(palettes.read_file(hexf), pal)

    def test_resolve_hex_list_and_game(self):
        self.assertEqual(palettes.resolve("#ff0000, 00ff00").tolist(), [[255, 0, 0], [0, 255, 0]])
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "art-bible.json").write_text(json.dumps({"palette": ["#102030", "#405060"]}))
            self.assertEqual(palettes.resolve("game", tmp).tolist(), [[16, 32, 48], [64, 80, 96]])
            with self.assertRaises(ValueError):
                palettes.resolve("game", None)
        self.assertIsNone(palettes.resolve(None))

    def test_reduce_keeps_real_colours_and_small_accents(self):
        img = blob()
        # 40 near-identical reds (noise) and a small, distinct yellow accent
        rng = np.random.default_rng(1)
        noise = rng.integers(-6, 7, size=(24, 24, 3))
        img[20:44, 20:44, :3] = np.clip(np.array([200, 40, 40]) + noise, 0, 255)
        img[22:24, 22:24, :3] = (250, 230, 40)
        pal = palettes.reduce(img, 4)
        self.assertLessEqual(len(pal), 4)
        used = {tuple(c) for c in palettes.used_colours(img)}
        self.assertTrue(all(tuple(c) in used for c in pal), "reduce must return colours of the image")
        idx, d = palettes.nearest(np.array([[250, 230, 40]]), pal)
        self.assertLess(float(d[0]), 0.01, "the yellow accent must survive")
        out = ops.remap(img, pal)
        self.assertLessEqual(len(palettes.used_colours(out)), 4)


class OpsTests(unittest.TestCase):
    def test_trim_and_place(self):
        img = blob(box=(10, 5, 20, 25))
        self.assertEqual(ops.bbox(img), (10, 5, 20, 25))
        placed = ops.place(img, 32, 32, anchor="bottom")
        self.assertEqual(ops.bbox(placed), (11, 12, 21, 32))
        self.assertEqual(ops.bbox(ops.place(img, 32, 32, anchor="center")), (11, 6, 21, 26))
        with self.assertRaises(ValueError):
            ops.place(img, 8, 8)

    def test_downscale_mode_keeps_palette(self):
        img = blob(box=(0, 0, 64, 64))
        img[::2, ::2, :3] = (10, 10, 10)
        small = ops.downscale_mode(img, 2)
        self.assertEqual(small.shape, (32, 32, 4))
        self.assertTrue({tuple(c) for c in palettes.used_colours(small)} <= {(200, 40, 40), (10, 10, 10)})

    def test_outline_and_orphans(self):
        img = blob()
        out = ops.outline(img, colour=(0, 0, 0))
        self.assertEqual(ops.bbox(out), (19, 19, 45, 45))
        self.assertTrue((out[19, 30, :3] == 0).all() and out[19, 30, 3] == 255)
        self.assertEqual(out[19, 19, 3], 0, "4-neighbour outline leaves the corners open")
        speck = img.copy()
        speck[30, 30, :3] = (0, 255, 0)
        cleaned = ops.remove_orphans(speck)
        self.assertEqual(tuple(cleaned[30, 30, :3]), (200, 40, 40))
        lone = np.zeros_like(img)
        lone[5, 5] = (255, 255, 255, 255)
        self.assertEqual(ops.remove_orphans(lone)[5, 5, 3], 0)

    def test_harden_alpha_and_fit(self):
        img = blob(w=128, h=128, box=(10, 10, 110, 90))
        img[0, 0] = (255, 255, 255, 60)
        hard = ops.harden_alpha(img)
        self.assertEqual(int(hard[0, 0, 3]), 0)
        fitted = ops.fit_to_64(img)
        self.assertEqual(fitted.shape, (64, 64, 4))
        x0, y0, x1, y1 = ops.bbox(fitted)
        self.assertEqual((x1 - x0, y1 - y0), (50, 40))


class ScoreTests(unittest.TestCase):
    def test_flags(self):
        self.assertEqual(score.measure(np.zeros((64, 64, 4), np.uint8))["flags"], ["empty"])
        good = ops.outline(blob(), colour=(40, 10, 10))
        m = score.measure(good, target=(32, 32))
        self.assertNotIn("cut_off", m["flags"])
        self.assertNotIn("weak_outline", m["flags"])
        self.assertEqual(m["subject"], [26, 26])
        cut = blob(box=(0, 20, 30, 40))
        self.assertIn("cut_off", score.measure(cut)["flags"])
        self.assertIn("too_big_for_target", score.measure(good, target=(16, 16))["flags"])
        self.assertIn("weak_outline", score.measure(blob())["flags"])
        pal = palettes.parse(["#0000ff"])
        self.assertIn("off_palette", score.measure(good, palette=pal)["flags"])
        self.assertGreater(m["score"], score.measure(cut)["score"])

    def test_noise_is_relative(self):
        img = ops.outline(blob(), colour=(40, 10, 10))
        img[25, 25, :3] = (255, 255, 255)      # one glint is normal
        self.assertNotIn("noisy", score.measure(img)["flags"])
        rng = np.random.default_rng(0)
        img[20:44, 20:44, :3] = rng.integers(0, 255, (24, 24, 3))
        self.assertIn("noisy", score.measure(img)["flags"])


class StudioTests(unittest.TestCase):
    def test_refs_and_runs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            r1 = studio.new_run_dir("hero", root)
            r2 = studio.new_run_dir("hero", root)
            self.assertEqual((r1.name, r2.name), ("001", "002"))
            for r in (r1, r2):
                ops.save(blob(), r / "c00.png")
                (r / "meta.json").write_text(json.dumps({"model": "m", "caption": "c", "settings": {},
                                                         "candidates": [{"file": "c00.png"}]}))
            p, _ = studio.resolve_ref("hero#0", root)
            self.assertEqual(p.parent.name, "002")
            p, _ = studio.resolve_ref("hero/001#0", root)
            self.assertEqual(p.parent.name, "001")
            with self.assertRaises(IndexError):
                studio.resolve_ref("hero#3", root)
            with self.assertRaises(ValueError):
                studio.resolve_ref("Hero!#0", root)
            with self.assertRaises(ValueError):
                studio.new_run_dir("../escape", root)

    def test_pick_writes_asset_and_provenance(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "runs"
            run = studio.new_run_dir("gem", root)
            ops.save(blob(), run / "c00.png")
            (run / "meta.json").write_text(json.dumps({"model": "rd", "caption": "a gem", "settings": {"seed": 4},
                                                       "candidates": [{"file": "c00.png"}]}))
            game = Path(tmp) / "game"
            dest = game / "assets" / "icons" / "7.png"
            rec = studio.pick("gem#0", str(dest), root=root, game=str(game), size=(32, 32), outline="#101010",
                              colours=4)
            out = ops.load(dest)
            self.assertEqual(out.shape, (32, 32, 4))
            self.assertEqual(rec["asset"], "assets/icons/7.png")
            prov = json.loads((game / "art-provenance.json").read_text())
            self.assertEqual(prov["assets"]["assets/icons/7.png"]["from"], "gem#0")
            self.assertEqual(prov["assets"]["assets/icons/7.png"]["caption"], "a gem")

    def test_contact_sheet(self):
        sheet = sheets.contact_sheet([blob(), blob(32, 48, (4, 4, 28, 44))], ["a", "b"], scale=2, title="t")
        self.assertGreater(sheet.width, 2 * 64)


@unittest.skipUnless(paths.aseprite_exe(), "Aseprite not found")
class AsepriteTests(unittest.TestCase):
    def test_review_extract_mask_and_write_back(self):
        from pixelstudio import aseprite
        with tempfile.TemporaryDirectory() as tmp:
            t = Path(tmp)
            a, b = ops.save(blob(), t / "a.png"), ops.save(blob(colour=(40, 40, 200)), t / "b.png")
            res = aseprite.review([a, b], t / "r.aseprite", ["x", "y"], palettes.resolve("pico8"))
            self.assertEqual(res["frames"], 2)
            img, mask = aseprite.extract(t / "r.aseprite", frame=2)
            np.testing.assert_array_equal(img, ops.load(b))
            self.assertIsNone(mask)
            # a sketch file with a painted mask layer
            aseprite.new_sketch(t / "s.aseprite")
            lua = t / "paint.lua"
            lua.write_text(
                'local spr = app.open(app.params["f"])\n'
                'for _, l in ipairs(spr.layers) do\n'
                '  local img = Image(64, 64, ColorMode.RGB)\n'
                '  if l.name == "sketch" then img:drawImage(Image{ fromFile = app.params["png"] }, Point(0, 0)) end\n'
                '  if l.name == "mask" then for y = 10, 19 do for x = 30, 39 do\n'
                '    img:drawPixel(x, y, Color{ r = 255, g = 0, b = 0, a = 255 }) end end end\n'
                '  spr:newCel(l, 1, img, Point(0, 0))\n'
                'end\nspr:saveAs(app.params["f"])\n')
            subprocess.run([paths.aseprite_exe(), "-b", "--script-param", f"f={t / 's.aseprite'}",
                            "--script-param", f"png={a}", "--script", str(lua)], check=True, capture_output=True)
            img, mask = aseprite.extract(t / "s.aseprite")
            np.testing.assert_array_equal(img, ops.load(a))
            self.assertEqual(int(mask.sum()), 100)
            self.assertTrue(mask[10:20, 30:40].all())
            res = aseprite.write_back(t / "s.aseprite", [b], ["run/001#0"])
            self.assertTrue((t / "s.rd.aseprite").exists())
            img2, _ = aseprite.extract(t / "s.rd.aseprite")
            np.testing.assert_array_equal(img2, img, "rd layers are not part of the sketch")


if __name__ == "__main__":
    unittest.main()
