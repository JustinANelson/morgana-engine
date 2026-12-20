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


class FakeEngine:
    """Stands in for RD Flow: with a mask, copies the left half into the masked area (a perfect 'same character');
    without a source, draws a figure or a texture. Records the captions it was asked for."""

    def __init__(self):
        self.captions = []

    def draw(self, caption, *, n=4, seed=None, transparent=True, palette=None, steps=16, guidance=4.0, source=None,
             strength=1.0, mask=None):
        from PIL import Image
        self.captions.append(caption)
        seed = 0 if seed is None else seed
        out = []
        for i in range(n):
            if source is not None:
                a = np.asarray(source, np.uint8).copy()
                m = np.asarray(mask, np.uint8) >= 128 if mask is not None else np.ones((64, 64), bool)
                if m[:, :32].any():   # a seam band: fill with a flat colour
                    a[m] = (90, 140, 60, 255)
                else:
                    left = a[:, :32]
                    a[:, 32:][m[:, 32:]] = left[m[:, 32:]]
                    if i % 2:         # every other candidate: legs moved one pixel
                        a[50:, 33:] = a[50:, 32:63].copy()
            elif transparent:
                a = np.zeros((64, 64, 4), np.uint8)
                a[10:54, 6:26] = (200, 60, 40, 255)
                a[10:54, 38:58] = (200, 60, 40, 255)
            else:
                rng = np.random.default_rng(seed + i)
                a = np.full((64, 64, 4), 255, np.uint8)
                a[..., :3] = rng.integers(60, 160, (64, 64, 3))
            out.append(Image.fromarray(a, "RGBA"))
        return out, {"seeds": [seed + i for i in range(n)], "draw_s": 0.0, "prompt_s": 0.0, "model": "fake",
                     "caption_cache": "memory", "steps": steps, "guidance": guidance, "strength": strength,
                     "inpaint": mask is not None, "transparent": transparent}


LOOK = ("The knight wears a red tabard over grey chain mail, a round steel helmet, brown leather boots and carries a "
        "small wooden shield on the left arm.")


class TurnaroundTests(unittest.TestCase):
    def test_caption_names_both_views_and_repeats_the_look(self):
        from pixelstudio import turnaround
        c = turnaround.caption("red knight", LOOK, "", "front", "back")
        self.assertTrue(c.startswith("A front view and a back view of the same red knight"))
        self.assertIn(LOOK, c)
        self.assertIn("facing away from the viewer", c)
        self.assertIn("transparent", c)

    def test_identity_is_zero_for_the_same_colours(self):
        from pixelstudio import turnaround
        a = blob(32, 64, (4, 10, 28, 60))
        self.assertAlmostEqual(turnaround.identity(a, a), 0.0)
        self.assertGreater(turnaround.identity(blob(32, 64, (4, 10, 28, 60), (20, 200, 40)), a), 0.1)

    def test_place_frame_puts_feet_on_the_bottom_row_and_refuses_tall_figures(self):
        from pixelstudio import turnaround
        fig = blob(32, 64, (8, 12, 24, 52))
        cell = turnaround.place_frame(fig, 32, 48)
        self.assertEqual(cell.shape, (48, 32, 4))
        self.assertEqual(ops.bbox(cell)[3], 48)
        with self.assertRaises(ValueError):
            turnaround.place_frame(blob(32, 64, (8, 2, 24, 62)), 32, 48)

    def test_build_sheet_follows_the_state_layout_and_reports_placeholders(self):
        from pixelstudio import turnaround
        fig = blob(32, 64, (8, 20, 24, 60))
        dirs = {r: {"idle": [fig], "walk": [fig] * 4} for r in turnaround.ROWS}
        sheet, ph = turnaround.build_sheet(dirs, (32, 48), {"idle": 2, "walk": 4, "attack": 3})
        self.assertEqual(sheet.shape, (48 * 4, 32 * 9, 4))
        self.assertEqual(ph, ["attack"])

    def test_turnaround_run_writes_an_engine_sheet_and_mirrors_left(self):
        from pixelstudio import turnaround
        with tempfile.TemporaryDirectory() as tmp:
            anchor = np.zeros((64, 64, 4), np.uint8)
            anchor[12:58, 6:20] = (200, 60, 40, 255)     # front view, off centre so a mirror is visible
            anchor[12:30, 6:12] = (240, 220, 180, 255)
            src = Path(tmp) / "anchor.png"
            ops.save(anchor, src)
            eng = FakeEngine()
            meta = turnaround.turnaround_run(eng, {"name": "knight", "anchor": str(src), "subject": "red knight",
                                                   "look": LOOK, "n": 2, "seed": 5, "cell": [32, 48]}, Path(tmp))
            self.assertEqual(len(eng.captions), 5)          # right, back and three walk directions
            self.assertTrue(any("back view facing away" in c for c in eng.captions))
            sheet = ops.load(meta["engine_sheet"])
            self.assertEqual(sheet.shape, (48 * 4, 32 * 6, 4))
            right = sheet[96:144, :32]
            left = sheet[48:96, :32]
            np.testing.assert_array_equal(left, right[:, ::-1])
            self.assertTrue((Path(meta["dir"]) / "walk.gif").exists())
            self.assertEqual(meta["steps"]["back"]["candidates"][0]["identity"], 0.0)
            ref, _ = studio.resolve_ref("knight#0", Path(tmp))
            self.assertEqual(ref.name, "sheet_engine.png")

    def test_actions_follow_the_game_frames_and_jump_lifts_the_idle_frame(self):
        from pixelstudio import turnaround
        with tempfile.TemporaryDirectory() as tmp:
            anchor = np.zeros((64, 64, 4), np.uint8)
            anchor[16:58, 8:22] = (200, 60, 40, 255)
            src = Path(tmp) / "anchor.png"
            ops.save(anchor, src)
            eng = FakeEngine()
            frames = {"idle": 1, "walk": 2, "attack": 4, "jump": 3, "hurt": 2, "ride": 1}
            meta = turnaround.turnaround_run(eng, {"name": "k", "anchor": str(src), "subject": "red knight",
                                                   "look": LOOK, "n": 2, "seed": 1, "cell": [32, 48],
                                                   "frames": frames}, Path(tmp))
            self.assertEqual(meta["settings"]["actions"], ["attack", "jump", "hurt", "ride"])
            self.assertEqual(meta["placeholder_states"], [])
            rode = turnaround.turnaround_run(FakeEngine(), {"name": "r", "anchor": str(src), "subject": "red knight",
                                                            "look": LOOK, "n": 2, "seed": 1, "cell": [32, 48],
                                                            "frames": {"idle": 1, "ride": 2}, "walk": False,
                                                            "actions": ["ride"]}, Path(tmp))
            self.assertEqual(rode["placeholder_states"], [])
            self.assertIn("front_ride", rode["steps"])
            self.assertEqual(len(eng.captions), 5 + 3 * 3)   # views and walks, then attack, hurt and ride in 3 views
            self.assertTrue(any("in the same back view facing away" in c for c in eng.captions))
            sheet = ops.load(meta["engine_sheet"])
            self.assertEqual(sheet.shape, (48 * 4, 32 * 13, 4))
            idle_bottom = ops.bbox(sheet[:48, :32])[3]
            jump_bottoms = [ops.bbox(sheet[:48, 32 * c:32 * (c + 1)])[3] for c in (7, 8, 9)]
            self.assertEqual(idle_bottom, 48)
            self.assertTrue(all(b < 48 for b in jump_bottoms))
            self.assertEqual(min(jump_bottoms), 48 - min(turnaround.JUMP_HEIGHT, 48 - 42))  # capped by the cell
            with self.assertRaises(ValueError):
                turnaround.turnaround_run(eng, {"name": "k", "anchor": str(src), "subject": "x", "look": LOOK,
                                                "actions": ["dance"]}, Path(tmp))

    def test_side_view_facing_is_detected_and_turned_to_face_right(self):
        from pixelstudio import turnaround
        fig = np.zeros((64, 32, 4), np.uint8)
        fig[10:60, 8:24] = (60, 40, 30, 255)           # dark hair and body
        fig[14:22, 8:13] = (240, 200, 170, 255)         # a light face on the left: faces left
        self.assertLess(turnaround.facing_lean(fig), -turnaround.FACING_MIN)
        turned, info = turnaround.face_right(fig)
        self.assertTrue(info["mirrored"])
        self.assertGreater(turnaround.facing_lean(turned), turnaround.FACING_MIN)
        same, info = turnaround.face_right(fig, "right")
        self.assertFalse(info["mirrored"])
        self.assertEqual(info["how"], "given")
        front = np.zeros((64, 32, 4), np.uint8)
        front[10:60, 8:24] = (60, 40, 30, 255)
        front[14:22, 12:20] = (240, 200, 170, 255)      # face in the middle: unclear, kept
        _, info = turnaround.face_right(front)
        self.assertFalse(info["mirrored"])
        self.assertTrue(info["how"].startswith("unclear"))

    def test_back_view_actions_keep_the_body_and_redraw_around_it(self):
        from pixelstudio import turnaround
        ref = np.zeros((64, 32, 4), np.uint8)
        ref[10:60, 8:24] = (40, 120, 40, 255)
        _, mask = turnaround._beside(ref, legs_only=True, waist=0.8, around=True)
        m = np.asarray(mask)[:, 32:] >= 128
        self.assertFalse(m[20, 12])          # the body is kept
        self.assertTrue(m[20, 2])            # the space beside it may change
        self.assertTrue(m[55, 12])           # and the feet
        self.assertTrue(m[62, 12])           # and, for a standing pose, below them
        _, mask = turnaround._beside(ref, legs_only=True, waist=0.8, around=True, floor=True)
        m = np.asarray(mask)[:, 32:] >= 128
        self.assertTrue(m[55, 12])
        self.assertFalse(m[62, 12])          # a crouch or a seated rider never reaches below the feet
        self.assertFalse(m[62, 2])

    def test_turnaround_reads_the_cell_and_frames_from_a_game(self):
        from pixelstudio import turnaround
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp) / "g"
            game.mkdir()
            (game / "game.json").write_text(json.dumps({"sprites": {"cellWidth": 32, "cellHeight": 48,
                                                                    "stateFrames": {"idle": 1, "walk": 4}}}))
            self.assertEqual(turnaround.game_profile(str(game)), ((32, 48), {"idle": 1, "walk": 4}))


class TileTests(unittest.TestCase):
    def test_seam_error_finds_a_hard_join(self):
        from pixelstudio import tiles
        rng = np.random.default_rng(1)
        smooth = np.full((64, 64, 4), 255, np.uint8)
        smooth[..., :3] = rng.integers(100, 120, (64, 64, 3))
        joined = smooth.copy()
        joined[:, 0, :3] = 10
        joined[:, -1, :3] = 250
        self.assertLess(tiles.seam_error(smooth), tiles.SEAM_LIMIT)
        self.assertGreater(tiles.seam_error(joined), tiles.SEAM_LIMIT)

    def test_band_mask_and_cells(self):
        from pixelstudio import tiles
        m = tiles.band_mask(64, 6)
        self.assertEqual(m[0, 32], 255)
        self.assertEqual(m[32, 0], 255)
        self.assertEqual(m[0, 0], 0)
        img = np.arange(64 * 64 * 4, dtype=np.uint32).reshape(64, 64, 4).astype(np.uint8)
        strip = tiles.cells(img, 32)
        self.assertEqual(strip.shape, (32, 128, 4))
        np.testing.assert_array_equal(strip[:, 32:64], img[:32, 32:])

    def test_tile_run_rolls_the_joins_into_the_middle_and_back(self):
        from pixelstudio import tiles
        with tempfile.TemporaryDirectory() as tmp:
            meta = tiles.tile_run(FakeEngine(), {"name": "grass", "n": 2, "seed": 3, "caption":
                                                 "A seamless texture of short grass seen from above, filling the "
                                                 "whole frame edge to edge."}, Path(tmp))
            out = ops.load(Path(meta["dir"]) / "c00.png")
            # the fake seam pass paints the redrawn band flat green: after rolling back it lies along the edges
            self.assertEqual(tuple(out[0, 10, :3]), (90, 140, 60))
            self.assertEqual(tuple(out[10, 0, :3]), (90, 140, 60))
            self.assertNotEqual(tuple(out[20, 20, :3]), (90, 140, 60))
            self.assertIn("seam_after", meta["candidates"][0]["metrics"])
            pick = studio.pick("grass#0", str(Path(tmp) / "t.png"), root=Path(tmp), cells=32)
            self.assertEqual(pick["size"], [128, 32])

    def test_paperdoll_draws_gear_once_per_direction_and_carries_it_to_every_frame(self):
        from pixelstudio import paperdoll
        cw, ch = 32, 48

        def figure(lift=0):
            c = np.zeros((ch, cw, 4), np.uint8)
            c[8 - lift:18 - lift, 11:21] = (200, 160, 120, 255)      # head
            c[18 - lift:46 - lift, 9:23] = (60, 60, 160, 255)        # body
            c[18 - lift:30 - lift, 9:12] = (160, 60, 60, 255)        # one arm: the side view is not symmetric
            return c

        with tempfile.TemporaryDirectory() as tmp:
            sheet = np.zeros((4 * ch, 3 * cw, 4), np.uint8)
            for r in range(4):
                for c, lift in enumerate([0, 0, 3]):                  # idle, walk (same), jump (lifted)
                    f = figure(lift)
                    sheet[r * ch:(r + 1) * ch, c * cw:(c + 1) * cw] = f[:, ::-1] if r == 1 else f
            body = Path(tmp) / "body.png"
            ops.save(sheet, body)
            eng = FakeEngine()
            meta = paperdoll.paperdoll_run(eng, {"name": "helm", "body": str(body), "slot": "head", "n": 2, "seed": 3,
                                                 "item": "a round steel helmet", "subject": "knight", "look": LOOK,
                                                 "cell": [cw, ch], "frames": {"idle": 1, "walk": 1, "jump": 1}},
                                           Path(tmp))
            layer = ops.load(meta["layer"])
            self.assertEqual(layer.shape, sheet.shape)
            idle = layer[:ch, :cw]
            self.assertGreater((idle[..., 3] > 0).sum(), paperdoll.MIN_GEAR)
            self.assertFalse((idle[30:, :, 3] > 0).any())               # only the head slot changes
            self.assertEqual(meta["frames_report"]["down"], ["idle", "same", "moved 0,-3"])
            np.testing.assert_array_equal(layer[:ch, 2 * cw:3 * cw], paperdoll.shift(idle, 0, -3))
            for c in range(3):                                          # left is the right row mirrored, cell by cell
                np.testing.assert_array_equal(layer[ch:2 * ch, c * cw:(c + 1) * cw],
                                              layer[2 * ch:3 * ch, c * cw:(c + 1) * cw][:, ::-1])
            self.assertIn("same", eng.captions[1])                      # side and back drawn beside the geared front
            with self.assertRaises(ValueError):
                paperdoll.paperdoll_run(eng, {"name": "x", "body": str(body), "slot": "sword", "item": "a long sword",
                                              "cell": [cw, ch]}, Path(tmp))

    def test_paperdoll_slots_are_data_engine_names_and_slots_of_your_own(self):
        from pixelstudio import paperdoll
        self.assertEqual(paperdoll.resolve_slot("HELMET"), paperdoll.SLOTS["head"])     # equipment slot id
        self.assertEqual(paperdoll.resolve_slot("TORSO").method, "material")             # engine paperdoll slot
        self.assertEqual(paperdoll.resolve_slot("cloak").name, "back")                    # CLOAK draws at BACK
        self.assertTrue(paperdoll.resolve_slot("legs").checked)
        coat = paperdoll.resolve_slot("torso", band=[0.3, 0.85])                          # a long coat
        self.assertEqual((coat.name, coat.bottom, coat.method), ("torso", 0.85, "material"))
        self.assertFalse(coat.checked)                                                    # overridden: experimental
        hood = paperdoll.resolve_slot("hood", band=[-0.1, 0.4], method="shape", pad=3)
        self.assertEqual((hood.name, hood.top, hood.pad, hood.method, hood.checked), ("hood", -0.1, 3, "shape", False))
        for bad in [dict(slot="WEAPON"), dict(slot="gloves"), dict(slot="sash"), dict(slot="sash", band=[0.5, 0.6]),
                    dict(slot="sash", band=[0.6, 0.5], method="material"), dict(slot="head", method="paint"),
                    dict(slot="head", pad=20), dict(slot="bad name!", band=[0.5, 0.6], method="shape")]:
            with self.assertRaises(ValueError, msg=str(bad)):
                paperdoll.resolve_slot(bad["slot"], bad.get("band"), bad.get("pad"), bad.get("method"))

    def test_paperdoll_draws_an_item_of_a_game_in_a_slot_of_its_own(self):
        from pixelstudio import paperdoll
        cw, ch = 32, 48
        with tempfile.TemporaryDirectory() as tmp:
            game = Path(tmp) / "game"
            (game / "data" / "items").mkdir(parents=True)
            for d in [{"id": 7, "name": "Iron Helm", "description": "A sturdy riveted helm.", "type": "HELMET",
                       "paperdollSpriteId": 12},
                      {"id": 8, "name": "Leather Belt", "description": "Worn at the waist.", "type": "MISC",
                       "equipSlot": "BELT", "paperdollSpriteId": 13},
                      {"id": 9, "name": "Apple", "type": "CONSUMABLE"}]:
                (game / "data" / "items" / f"item_{d['id']:03d}.json").write_text(json.dumps(d), encoding="utf-8")
            helm = paperdoll.game_item(str(game), 7)
            self.assertEqual((helm["paperdoll_slot"], helm["sprite_id"]), ("HEAD", 12))
            self.assertEqual(paperdoll.item_phrase(helm), "an iron helm, a sturdy riveted helm")
            self.assertEqual(paperdoll.game_item(str(game), 8)["paperdoll_slot"], "ACCESSORY")   # a custom slot
            with self.assertRaises(ValueError):
                paperdoll.game_item(str(game), 99)
            fig = np.zeros((ch, cw, 4), np.uint8)
            fig[8:18, 11:21] = (200, 160, 120, 255)
            fig[18:46, 9:23] = (60, 60, 160, 255)
            fig[18:30, 9:12] = (160, 60, 60, 255)
            sheet = np.zeros((4 * ch, 2 * cw, 4), np.uint8)
            for r in range(4):
                for c in range(2):
                    sheet[r * ch:(r + 1) * ch, c * cw:(c + 1) * cw] = fig[:, ::-1] if r == 1 else fig
            body = Path(tmp) / "body.png"
            ops.save(sheet, body)
            base = {"body": str(body), "game": str(game), "n": 2, "seed": 1, "subject": "knight", "look": LOOK,
                    "cell": [cw, ch], "frames": {"idle": 1, "walk": 1}}
            with self.assertRaises(ValueError):                                       # an accessory needs a slot
                paperdoll.paperdoll_run(FakeEngine(), dict(base, name="belt", item_id=8), Path(tmp))
            with self.assertRaises(ValueError):                                       # an apple is not equipment
                paperdoll.paperdoll_run(FakeEngine(), dict(base, name="apple", item_id=9), Path(tmp))
            eng = FakeEngine()
            meta = paperdoll.paperdoll_run(eng, dict(base, name="belt", item_id=8, slot="belt", band=[0.6, 0.7],
                                                     method="shape"), Path(tmp))
            self.assertEqual(meta["slot_spec"], {"name": "belt", "band": [0.6, 0.7], "pad": 2, "method": "shape",
                                                 "checked": False})
            self.assertTrue(meta["experimental"])
            self.assertEqual(Path(meta["target"]), game / "assets" / "paperdolls" / "13.png")
            self.assertIn("a leather belt, worn at the waist", eng.captions[0])
            layer = ops.load(meta["layer"])[:ch, :cw]
            ys = np.nonzero((layer[..., 3] > 0).any(axis=1))[0]
            fh = 46 - 8
            self.assertGreaterEqual(ys[0], 8 + round(0.6 * fh) - 2)                   # only the band (and its pad)
            self.assertLessEqual(ys[-1], 8 + round(0.7 * fh) + 2)
            self.assertEqual(meta["frames_report"]["down"], ["idle", "same"])
            helm_meta = paperdoll.paperdoll_run(FakeEngine(), dict(base, name="helm", item_id=7), Path(tmp))
            self.assertEqual(helm_meta["slot"], "head")
            self.assertFalse(helm_meta["experimental"])

    def test_clothing_follows_the_body_colours_it_covered_into_other_poses(self):
        from pixelstudio import paperdoll
        skin, tunic, mail = (230, 180, 150, 255), (150, 120, 80, 255), (120, 130, 150, 255)
        idle = np.zeros((48, 32, 4), np.uint8)
        idle[6:16, 11:21] = skin                                         # head
        idle[16:34, 9:23] = tunic                                        # tunic
        idle[34:46, 11:21] = (60, 40, 30, 255)                           # legs
        layer = np.zeros_like(idle)
        layer[16:34, 9:23] = mail                                        # the shirt drawn over the tunic
        layer[15, 12:20] = (240, 190, 160, 255)                          # and the chin re-shaded by the drawing
        region = paperdoll.slot_mask(idle, "torso")
        covered, table, touched = paperdoll.material(layer, idle, region)
        self.assertIn(tunic[:3], covered)
        self.assertNotIn(skin[:3], touched)                              # head colours never spread
        pose = np.zeros_like(idle)                                       # an action: the arm swings out
        pose[6:16, 11:21] = skin
        pose[16:34, 9:23] = (152, 121, 82, 255)                          # the tunic, in a shade of its own
        pose[18:22, 23:30] = (152, 121, 82, 255)
        pose[34:46, 11:21] = (60, 40, 30, 255)
        rr = np.nonzero(region.any(axis=1))[0]
        worn = paperdoll.dress(pose, covered, table, (rr[0], rr[-1] + 1), None, idle, layer)
        self.assertEqual(tuple(worn[20, 26]), mail)                      # the sleeve that moved is mail too
        self.assertEqual(tuple(worn[25, 15]), mail)
        self.assertFalse(worn[10, 15, 3])                                # the face is left alone
        self.assertFalse(worn[40, 15, 3])                                # and the legs
        tight = paperdoll.covered_mask(pose, idle, touched, (rr[0], rr[-1] + 1))
        self.assertTrue(tight[20, 26])
        self.assertFalse(tight[10, 15])
        # greaves that cover only the shins: the trousers are touched, not covered, so a pose takes the steel only
        # where the idle had it nearby, and never the model's re-shading of the trousers
        trousers, steel, shade = (60, 40, 30, 255), (170, 180, 200, 255), (70, 48, 36, 255)
        legs_idle = np.zeros_like(idle)
        legs_idle[34:46, 11:21] = trousers
        greaves = np.zeros_like(idle)
        greaves[40:46, 11:21] = steel
        greaves[34:36, 11:21] = shade
        stride = legs_idle.copy()
        stride[40:46, 21] = trousers                                     # a leg moved out one px
        rows = (34, 46)
        partly = paperdoll.dress(stride, set(), {}, rows, None, legs_idle, greaves, 0, 0, {trousers[:3]},
                                 np.array([steel[:3]], np.uint8))
        self.assertEqual(tuple(partly[42, 21]), steel)                   # the shin that moved keeps its steel
        self.assertFalse(partly[34, 15, 3])                              # re-shading is not carried
        self.assertFalse(partly[37, 15, 3])                              # the thigh (3 px up) stays bare
        # each gear colour may vary by its own tolerance
        own = np.array([mail[:3]], np.uint8)
        near = np.zeros_like(idle)
        near[0, 0] = (125, 135, 155, 255)
        self.assertEqual(paperdoll.core_pixels(near, own, np.array([0.001])), 0)
        self.assertEqual(paperdoll.core_pixels(near, own, np.array([0.09])), 1)

    def test_paperdoll_tells_gear_from_redrawn_hair_by_its_own_colours(self):
        from pixelstudio import paperdoll
        body = np.zeros((48, 32, 4), np.uint8)
        body[8:18, 11:21] = (150, 90, 40, 255)                           # brown hair
        helmet = np.zeros_like(body)
        helmet[6:14, 10:22] = (150, 155, 165, 255)                       # steel
        hair = np.zeros_like(body)
        hair[8:18, 11:21] = (120, 70, 30, 255)                           # a redrawn, darker head of hair
        own = paperdoll.gear_colours(helmet, body)
        self.assertEqual(len(own), 1)
        self.assertEqual(paperdoll.core_pixels(helmet, own), 96)
        self.assertEqual(paperdoll.core_pixels(hair, own), 0)

    def test_tall_run_grows_a_figure_down_with_a_caption_per_step(self):
        from pixelstudio import tiles
        with tempfile.TemporaryDirectory() as tmp:
            top = np.zeros((64, 64, 4), np.uint8)
            top[8:, 16:48] = (120, 120, 130, 255)
            src = Path(tmp) / "top.png"
            ops.save(top, src)
            eng = FakeEngine()
            mid = "The middle of a stone golem, continuing above and below the frame."
            legs = "The legs and feet of a stone golem, continuing above the top of the frame."
            meta = tiles.tall_run(eng, {"name": "golem", "from": str(src), "captions": [mid, legs], "height": 128,
                                        "n": 2, "seed": 1}, Path(tmp))
            self.assertEqual(eng.captions, [mid, legs, legs])  # step 1 for both, then step 2 once per candidate
            out = ops.load(Path(meta["dir"]) / "c00.png")
            self.assertEqual(out.shape, (128, 64, 4))
            np.testing.assert_array_equal(out[:64 - tiles.TALL_OVERLAP], top[:64 - tiles.TALL_OVERLAP])
            self.assertEqual(len(meta["candidates"]), 2)
            with self.assertRaises(ValueError):
                tiles.tall_run(eng, {"name": "g", "caption": mid, "height": 128}, Path(tmp))   # no top
            with self.assertRaises(ValueError):
                tiles.tall_run(eng, {"name": "g", "from": str(src), "caption": mid, "height": 100}, Path(tmp))

    def test_extend_run_grows_a_scene_and_measures_every_join(self):
        from pixelstudio import tiles
        with tempfile.TemporaryDirectory() as tmp:
            eng = FakeEngine()
            meta = tiles.extend_run(eng, {"name": "hills", "width": 160, "wrap": True, "n": 2, "seed": 1, "caption":
                                          "A wide landscape of green hills continuing past both sides of the "
                                          "frame."}, Path(tmp))
            pano = ops.load(Path(meta["dir"]) / "c00.png")
            self.assertEqual(pano.shape, (64, 160, 4))
            self.assertEqual(len(meta["joins"]), 3)          # joins at 64, 96 and 128
            self.assertIsNotNone(meta["wrap_error"])
            with self.assertRaises(ValueError):
                tiles.extend_run(eng, {"name": "x", "width": 100, "caption": "a wide landscape of green hills"},
                                 Path(tmp))


if __name__ == "__main__":
    unittest.main()
