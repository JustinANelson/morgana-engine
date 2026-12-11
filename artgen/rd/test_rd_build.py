"""Unit tests for rdbuild (no GPU, no model): run with

    python artgen/rd/test_rd_build.py -v

Aseprite round-trip tests run only when Aseprite is installed.
"""

from __future__ import annotations

import json
import math
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

from rdbuild import imageops as io  # noqa: E402
from rdbuild.imageops import binarize  # noqa: E402
from rdbuild.build import build, frame_rows, BuildResult, update_game_ui_heights, visible_height  # noqa: E402
from rdbuild.finish import finish, fit_icon  # noqa: E402
from rdbuild.lint import lint  # noqa: E402
from rdbuild.rig import COLUMNS, PART_IDS, ROWS, Rig, auto_parts, labels_to_rgba, rgba_to_labels, render_row  # noqa: E402
from rdbuild.score import facing, identity_distance, score, symmetry  # noqa: E402
from rdbuild.spec import Project, load_asset  # noqa: E402

SKIN = (238, 192, 160)
HAIR = (70, 50, 90)
COAT = (40, 44, 70)
DARK = (20, 16, 26)
STEEL = (220, 226, 236)
BOOT = (80, 50, 36)
SCARF = (214, 69, 69)


def figure(view: str = "front", height: int = 50, foot: int = 60) -> np.ndarray:
    """A small synthetic figure: head, scarf tail, coat, legs and two blades (one blade in profile)."""
    a = io.blank()
    top = foot - height + 1
    cx = 32
    def rect(x0, y0, x1, y1, c):
        a[y0:y1 + 1, x0:x1 + 1, :3] = c
        a[y0:y1 + 1, x0:x1 + 1, 3] = 255
    head_h = int(height * 0.4)
    rect(cx - 8, top, cx + 7, top + head_h - 1, HAIR)
    hx = cx - 9 if view == "left" else cx - 5
    rect(hx, top + 5, hx + 9, top + head_h - 2, SKIN)
    body_top = top + head_h
    leg_y = top + int(height * 0.72)
    rect(cx - 6, body_top, cx + 5, leg_y - 1, COAT)
    rect(cx - 12, body_top + 1, cx - 7, leg_y + 2, COAT)       # arm l
    rect(cx + 6, body_top + 1, cx + 11, leg_y + 2, COAT)       # arm r
    rect(cx + 6, body_top, cx + 12, body_top + 1, SCARF)       # scarf tail
    rect(cx - 5, leg_y, cx - 1, foot, BOOT)
    rect(cx, leg_y, cx + 4, foot, BOOT)
    edge = io.outline_pixels(a)
    a[edge, :3] = DARK
    for i in range(12):                                         # blades, diagonal and thin, out of the hands
        y = leg_y + 2 + i // 2
        if view != "left":
            a[y, cx - 13 - i] = (*STEEL, 255)
            a[y, cx - 13 - i + 1] = (*DARK, 255)
        a[y, cx + 12 + i] = (*STEEL, 255)
        a[y, cx + 12 + i - 1] = (*DARK, 255)
    return a


def make_project(root: Path, *, mirror_right: bool = True, palette: bool = True) -> Project:
    (root / "art-specs" / "rd" / "assets").mkdir(parents=True)
    (root / "art-specs" / "palettes").mkdir(parents=True)
    style = {"kinds": {"hero": {"views": {"front": "Front view.", "left": "Faces left.", "right": "Faces right.",
                                          "back": "Back view."},
                                "rendering": "Dark outline.", "targets": {"height": 50, "heightTolerance": 2,
                                                                          "footY": 60, "centerX": 32, "maxColors": 40}}}}
    (root / "art-specs" / "rd" / "style.json").write_text(json.dumps(style))
    spec = {"name": "hero", "kind": "hero", "subject": "A test hero", "identity": ["They wear a navy coat"],
            "mirrorRight": mirror_right, "attack": "twin", "palette": ["hero.hex"],
            "output": {"type": "sheet", "spriteId": 7, "paperdolls": {"weapon": 70}, "hidePaperdolls": [71]},
            "partColours": {"accessory": ["#d64545"]},
            "keyframes": {"down": {"pose": "stands"}, "left": {"pose": "stands"}, "right": {"pose": "stands"},
                          "up": {"pose": "stands"}}}
    (root / "art-specs" / "rd" / "assets" / "hero.json").write_text(json.dumps(spec))
    project = Project(root)
    raw = root / "art-src" / "rd" / "hero" / "raw"
    for k, v in (("down", "front"), ("left", "left"), ("up", "back")):
        io.save_rgba(figure(v), raw / f"{k}.png")
    if palette:
        cols = np.unique(np.concatenate([io.colours(figure("front")), io.colours(figure("left"))]), axis=0)
        extra = np.asarray([[66, 240, 234], [255, 236, 236], [255, 236, 160]], np.uint8)
        (root / "art-specs" / "palettes" / "hero.hex").write_text(
            "\n".join(io.to_hex(c) for c in np.concatenate([cols, extra])))
    game = root / "game"
    (game / "assets").mkdir(parents=True)
    (game / "game.json").write_text('{\n    "sprites": {\n        "uiHeights": {\n            "3": 40\n        }\n    }\n}\n')
    return project


class ImageOpsTest(unittest.TestCase):
    def test_rotsprite_keeps_colours_and_size(self):
        a = figure()
        r = io.rotsprite(a, 37, (32, 40))
        self.assertEqual(r.shape, a.shape)
        self.assertTrue(set(map(tuple, io.colours(r).tolist())) <= set(map(tuple, io.colours(a).tolist())))
        self.assertTrue(set(np.unique(r[..., 3]).tolist()) <= {0, 255})

    def test_rotsprite_zero_is_identity(self):
        a = figure()
        self.assertTrue(np.array_equal(io.rotsprite(a, 0, (10, 10)), a))

    def test_rotsprite_90_moves_a_point_clockwise(self):
        a = io.blank()
        a[40, 32] = (255, 0, 0, 255)          # below the pivot
        r = io.rotsprite(a, 90, (32.5, 32.5))
        ys, xs = np.nonzero(r[..., 3])
        self.assertTrue(xs.mean() < 32)       # clockwise on screen: below -> left

    def test_anchor_puts_feet_and_centre(self):
        a = io.shift(figure(), 5, -3)
        b = io.anchor(a, 60, 32)
        self.assertEqual(io.bbox(b)[3], 60)
        self.assertAlmostEqual(io.body_center_x(b), 32, delta=1)

    def test_remove_orphans(self):
        a = figure()
        a[2, 2] = (255, 255, 255, 255)
        b, n = io.remove_orphans(a)
        self.assertEqual(b[2, 2, 3], 0)
        self.assertGreaterEqual(n, 1)

    def test_remap_palette_only_uses_palette(self):
        a = figure()
        pal = np.asarray([[0, 0, 0], [255, 255, 255], [200, 50, 50]], np.uint8)
        b, worst = io.remap_palette(a, pal)
        self.assertTrue(set(map(tuple, io.colours(b).tolist())) <= set(map(tuple, pal.tolist())))
        self.assertGreater(worst, 0)

    def test_reduce_2x(self):
        a = figure()
        b = io.reduce_2x(a)
        self.assertEqual(b.shape, (32, 32, 4))
        self.assertTrue(set(map(tuple, io.colours(b).tolist())) <= set(map(tuple, io.colours(a).tolist())))


class FinishAndScoreTest(unittest.TestCase):
    def test_finish_rescales_small_misses_and_flags_large_ones(self):
        t = {"height": 50, "heightTolerance": 2, "footY": 60, "centerX": 32}
        out, rep = finish(figure(height=54), t)
        self.assertIsNotNone(rep.rescaled)
        b = io.bbox(out)
        self.assertLessEqual(abs((b[3] - b[1] + 1) - 50), 2)
        _, rep2 = finish(figure(height=40), t)
        self.assertTrue(rep2.needs_regen)

    def test_fit_icon_sizes(self):
        a = figure()
        i64, _ = fit_icon(a, 64, 0.8)
        i32, _ = fit_icon(a, 32, 0.8)
        self.assertEqual(i64.shape[:2], (64, 64))
        self.assertEqual(i32.shape[:2], (32, 32))

    def test_symmetry_and_facing(self):
        self.assertGreater(symmetry(figure("front")), symmetry(figure("left")))
        # a head whose mass sits on its left (a three-quarter turn to the left) above a body
        a = io.blank()
        for i, y in enumerate(range(10, 30)):
            a[y, 20:20 + max(4, 20 - i)] = (*HAIR, 255)
        a[30:60, 24:34] = (*COAT, 255)
        self.assertEqual(facing(a), "left")
        self.assertEqual(facing(io.mirror(a)), "right")

    def test_identity_distance(self):
        self.assertAlmostEqual(identity_distance(figure(), figure()), 0.0)
        other = figure()
        other[other[..., 3] == 255, :3] = (0, 200, 0)
        self.assertGreater(identity_distance(other, figure()), 0.5)

    def test_score_penalises_wrong_view(self):
        t = {"height": 50, "heightTolerance": 2}
        good = score(figure("left"), view="left", targets=t)
        bad = score(figure("front"), view="left", targets=t)
        self.assertLess(good.penalty, bad.penalty)


class RigTest(unittest.TestCase):
    def test_auto_parts_finds_every_part(self):
        labels = auto_parts(figure(), "front", {"accessory": ["#d64545"]})
        present = {k for k, v in PART_IDS.items() if (labels == v).any()}
        for p in ("head", "torso", "arm_l", "arm_r", "leg_l", "leg_r", "weapon_l", "weapon_r", "accessory"):
            self.assertIn(p, present)
        self.assertTrue(((labels > 0) == (figure()[..., 3] == 255)).all())

    def test_labels_round_trip(self):
        labels = auto_parts(figure(), "front")
        self.assertTrue(np.array_equal(rgba_to_labels(labels_to_rgba(labels), figure()), labels))

    def test_row_has_23_frames_and_no_new_colours_except_effects(self):
        img = figure()
        rig = Rig(img, auto_parts(img, "front"), "down", attack="twin")
        frames = render_row(rig)
        self.assertEqual(len(frames), COLUMNS)
        base = set(map(tuple, io.colours(img).tolist())) | {rig.accent, (255, 236, 160), (255, 214, 214)}
        for f in frames:
            self.assertIsNotNone(io.bbox(f))
            self.assertTrue(set(map(tuple, io.colours(f).tolist())) <= base)

    def test_idle_feet_do_not_move(self):
        img = figure()
        frames = render_row(Rig(img, auto_parts(img, "front"), "down"))
        self.assertEqual(io.bbox(frames[0])[3], io.bbox(frames[1])[3])

    def test_weapon_split_partitions_the_frame(self):
        img = figure()
        rig = Rig(img, auto_parts(img, "front"), "down")
        body = render_row(rig, exclude={"weapon_l", "weapon_r"})[0]
        weap = render_row(rig, only={"weapon_l", "weapon_r"})[0]
        self.assertFalse(((body[..., 3] == 255) & (weap[..., 3] == 255)).any())
        self.assertTrue(np.array_equal(io.over(body, weap)[..., 3], img[..., 3]))


class SpecBuildLintTest(unittest.TestCase):
    def test_caption_order_and_stale_detection(self):
        with tempfile.TemporaryDirectory() as td:
            p = make_project(Path(td))
            a = load_asset(p.asset_path("hero"), p)
            cap = a.caption("left")
            self.assertTrue(cap.startswith("A test hero stands. They wear a navy coat. Faces left."))
            self.assertIn("The background is transparent.", cap)
            lock = a.lock()
            lock["keyframes"]["left"] = {"caption_sha": "old"}
            a.save_lock(lock)
            self.assertEqual(a.stale_keys(), ["left"])

    def test_palette_waits_for_the_assets_own_file(self):
        with tempfile.TemporaryDirectory() as td:
            p = make_project(Path(td), palette=False)
            self.assertIsNone(load_asset(p.asset_path("hero"), p).palette())

    def test_build_writes_owned_files_and_passes_lint(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            p = make_project(root)
            a = load_asset(p.asset_path("hero"), p)
            game = root / "game"
            res = build(a, game, update_ui_heights=True)
            self.assertEqual(res.errors, [])
            sheet = io.load_rgba(game / "assets" / "sprites" / "7.png")
            self.assertEqual(sheet.shape[:2], (256, 1472))
            self.assertTrue((game / "assets" / "paperdolls" / "70.png").is_file())
            hidden = io.load_rgba(game / "assets" / "paperdolls" / "71_b7.png")
            self.assertFalse(hidden[..., 3].any())
            gj = json.loads((game / "game.json").read_text())
            self.assertEqual(gj["sprites"]["uiHeights"]["7"], visible_height(sheet))
            self.assertEqual(gj["sprites"]["uiHeights"]["3"], 40)
            r = lint(a, game)
            self.assertEqual(r.errors, [], r.errors)

    def test_overrides_replace_frames_and_report_drift(self):
        with tempfile.TemporaryDirectory() as td:
            p = make_project(Path(td))
            a = load_asset(p.asset_path("hero"), p)
            res = BuildResult(a.name)
            body, _ = frame_rows(a, res)
            edit = body["left"][3].copy()
            edit[10, 10] = (255, 0, 255, 255)
            io.save_rgba(edit, a.overrides_dir / "left_03.png")
            (a.overrides_dir / "manifest.json").write_text(json.dumps({"left_03.png": "stale"}))
            res2 = BuildResult(a.name)
            body2, _ = frame_rows(a, res2)
            self.assertTrue(np.array_equal(body2["left"][3], edit))
            self.assertTrue(any("override" in n for n in res2.notes))

    def test_lint_flags_procedural_spec_claiming_the_id(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            p = make_project(root)
            (root / "art-specs" / "heroes.json").write_text(json.dumps({"bodies": [{"id": 7}], "gear": [{"id": 70}]}))
            a = load_asset(p.asset_path("hero"), p)
            build(a, root / "game")
            errs = lint(a, root / "game").errors
            self.assertTrue(any("sheet" in e for e in errs))
            self.assertTrue(any("paperdoll 70" in e for e in errs))

    def test_update_ui_heights_keeps_other_entries(self):
        with tempfile.TemporaryDirectory() as td:
            g = Path(td)
            (g / "game.json").write_text('{"a": 1, "sprites": {"uiHeights": {"2": 50}}, "z": 2}')
            update_game_ui_heights(g, {9: 44})
            d = json.loads((g / "game.json").read_text())
            self.assertEqual(d["sprites"]["uiHeights"], {"2": 50, "9": 44})
            self.assertEqual(d["z"], 2)


def synthetic_poses(step: float = 4.0) -> dict:
    """Poses in the artgen hero-poses format: the rest stance in every frame, except that walk frames 0 and 2 move
    one ankle forward and lift the knee (as a stride does), and attack frames swing the main blade round."""
    from rdbuild.rig import CLIPS

    def rest() -> dict:
        j = {"hip": [32, 36, 0], "chest": [32, 22, 0], "head": [32, 14, 1],
             "shoulder0": [26, 22, 0], "shoulder1": [38, 22, 0], "elbow0": [24, 29, 1], "elbow1": [40, 29, 1],
             "hand0": [23, 36, 2], "hand1": [41, 36, 2], "hipJoint0": [29, 38, 0], "hipJoint1": [35, 38, 0],
             "knee0": [29, 48, 1], "knee1": [35, 48, 1], "ankle0": [29, 58, 0], "ankle1": [35, 58, 0],
             "tip0": [16, 44, 2], "tip1": [48, 44, 2]}
        return {k: list(map(float, v)) for k, v in j.items()}

    rows = {}
    for view in ("down", "left", "right", "up"):
        clips = {}
        for clip, n in CLIPS:
            frames = []
            for f in range(n):
                j = rest()
                if clip == "walk" and f % 2 == 0:
                    side = f // 2
                    j[f"ankle{side}"][0] -= step
                    j[f"knee{side}"][0] -= step / 2
                    j[f"knee{side}"][1] -= 1
                if clip == "attack":
                    a = math.radians(-60 + 60 * f)
                    j["tip0"] = [23 + 13 * math.sin(a), 36 + 13 * math.cos(a), 2.0]
                frames.append(j)
            clips[clip] = frames
        rows[view] = clips
    return {"cell": [64, 64], "frames": dict(CLIPS), "rows": rows}


class MotionTest(unittest.TestCase):
    def rig(self, view: str = "left"):
        from rdbuild.motion import MotionRig

        img = figure("left" if view in ("left", "right") else "front")
        return img, MotionRig(img, auto_parts(img, view), view, synthetic_poses())

    def test_ik_reaches_and_clamps(self):
        from rdbuild.motion import _ik

        a = np.array([0.0, 0.0])
        j, e = _ik(a, np.array([0.0, 10.0]), 6, 6, np.array([1.0, 5.0]), np.array([1.0, 0.0]))
        self.assertAlmostEqual(float(np.linalg.norm(e - [0, 10])), 0, places=3)
        self.assertAlmostEqual(float(np.linalg.norm(j - a)), 6, places=3)
        self.assertGreater(j[0], 0)                       # bends to the pole's side
        _, e2 = _ik(a, np.array([0.0, 30.0]), 6, 6, np.array([1.0, 5.0]), np.array([1.0, 0.0]))
        self.assertLessEqual(float(np.linalg.norm(e2)), 12.0)

    def test_every_clip_has_its_frames_and_rest_is_the_keyframe(self):
        img, r = self.rig("down")
        frames = r.all_frames()
        for clip, n in __import__("rdbuild.rig", fromlist=["CLIPS"]).CLIPS:
            self.assertEqual(len(frames[clip]), n)
        idle = frames["idle"][0].image
        # the rest pose changes nothing but gap filling
        self.assertLessEqual(int((idle[..., 3] != binarize(img)[..., 3]).sum()), 6)

    def test_walk_moves_the_feet_and_keeps_them_on_the_ground(self):
        img, r = self.rig("left")
        walk = r.clip("walk")
        ground = io.bbox(img)[3]
        for mf in walk:
            self.assertLessEqual(io.bbox(mf.image)[3], ground + 1)
            self.assertGreaterEqual(io.bbox(mf.image)[3], ground - 2)
        lower = slice(int(ground) - 10, int(ground) + 1)
        self.assertGreater(int((walk[0].image[lower, :, 3] != walk[1].image[lower, :, 3]).sum()), 10)

    def test_weapons_are_a_separate_layer_and_turn(self):
        img, r = self.rig("down")
        att = r.clip("attack")
        for mf in att:
            wm = mf.weapons[..., 3] == 255
            self.assertTrue(wm.any())
            self.assertTrue(np.array_equal(mf.weapons[wm], mf.image[wm]))
        self.assertFalse(np.array_equal(att[0].weapons, att[3].weapons))

    def test_a_lunge_up_the_screen_keeps_the_feet_on_the_ground(self):
        from rdbuild.motion import MotionRig

        poses = synthetic_poses()
        for fr in poses["rows"]["up"]["attack"]:
            for v in fr.values():
                v[1] -= 5                                  # the whole poser moves up the screen (away from us)
        img = figure("front")
        r = MotionRig(img, auto_parts(img, "up"), "up", poses)
        lab = auto_parts(img, "up")
        body0 = img.copy()
        body0[np.isin(lab, [PART_IDS["weapon_l"], PART_IDS["weapon_r"]])] = 0
        ground = io.bbox(body0)[3]
        for mf in r.clip("attack"):
            body = mf.image.copy()
            body[mf.weapons[..., 3] == 255] = 0          # a swinging blade may dip below the feet
            self.assertEqual(io.bbox(body)[3], ground)

    def test_blades_stay_in_the_hands(self):
        img, r = self.rig("left")
        for mf in r.clip("attack"):
            wm = mf.weapons[..., 3] == 255
            body = (mf.image[..., 3] == 255) & ~wm
            near = np.zeros_like(body)
            for dy in range(-2, 3):
                for dx in range(-2, 3):
                    near |= np.roll(np.roll(body, dy, 0), dx, 1)
            from rdbuild.rig import _components
            for comp in _components(wm):
                self.assertTrue((comp & near).any(), "a blade floats free of the body")

    def test_twin_front_attack_raises_then_cuts_across_the_body(self):
        from rdbuild.motion import MotionRig, effects

        img = figure("front")
        lab = auto_parts(img, "down")
        r = MotionRig(img, lab, "down", synthetic_poses(), attack="twin")
        frames = r.all_frames()
        att = frames["attack"]
        # wind-up: the blades are raised from where they rest
        rest = np.nonzero(frames["idle"][0].weapons[..., 3])[0].min()
        wy = np.nonzero(att[0].weapons[..., 3])[0]
        self.assertLess(wy.min(), rest - 2)
        before = [mf.image.copy() for mf in att]
        effects(r, Rig(img, lab, "down", attack="twin"), frames)
        for i in (1, 2):
            changed = np.any(att[i].image != before[i], axis=-1)
            over_body = changed & (before[i][..., 3] == 255)
            self.assertGreater(int(over_body.sum()), 5, "the cut is drawn across the body")
        self.assertFalse(np.any(att[0].image != before[0]))

    def test_smear_follows_the_blade_tip(self):
        from rdbuild.motion import _sweep

        out = np.zeros((64, 64, 4), np.uint8)
        weapons = np.zeros_like(out)
        g = (32.0, 32.0)
        _sweep(out, weapons, (g, (32.0, 20.0)), (g, (20.0, 32.0)), 0, (250, 250, 250), (60, 240, 230), False)
        ys, xs = np.nonzero(out[..., 3])
        self.assertTrue(len(xs) > 8)
        r = np.hypot(xs + 0.5 - 32, ys + 0.5 - 32)
        self.assertTrue(np.all((r > 8) & (r < 13.5)), "the smear runs along the tip's arc")
        self.assertTrue(np.all((xs <= 32) & (ys <= 32)), "and only through the quarter the blade turned through")

    def test_legs_split_along_the_gap_between_them(self):
        from rdbuild.rig import anatomy, leg_split, mask

        img = figure("front")
        an = anatomy(img)
        crotch, split = leg_split(mask(img), an)
        self.assertLessEqual(crotch, an.ymax)
        lab = auto_parts(img, "front")
        l, r = lab == PART_IDS["leg_l"], lab == PART_IDS["leg_r"]
        self.assertTrue(l.any() and r.any())
        self.assertLess(np.nonzero(l)[1].max(), np.nonzero(r)[1].min() + 1)

    def test_profile_walk_steps_out_then_passes(self):
        img, r = self.rig("left")
        walk = r.clip("walk")
        self.assertEqual(len(walk), 4)

        def spread(mf):
            low = mf.image[-6:, :, 3] == 255                  # the boots: the bottom rows
            xs = np.nonzero(low.any(0))[0]
            return xs.max() - xs.min()

        self.assertGreater(spread(walk[0]), spread(walk[1]))   # contact wider than passing
        self.assertGreater(spread(walk[2]), spread(walk[3]))
        ground = io.bbox(img)[3]
        for mf in walk:
            body = mf.image.copy()
            body[mf.weapons[..., 3] == 255] = 0
            self.assertEqual(io.bbox(body)[3], ground)         # some foot is always on the ground

    def test_one_handed_keys_resolve_to_the_weapon_hand(self):
        from rdbuild.motion import CHOP_DOWN, CHOP_LEFT, resolve_hands

        k = resolve_hands(CHOP_DOWN, "l", "down")[0]
        self.assertEqual(k["l"][0], -CHOP_DOWN[0]["main"][0])  # mirrored facing the camera
        self.assertEqual(k["l"][2], -CHOP_DOWN[0]["main"][2])
        self.assertIn("r", k)
        side = resolve_hands(CHOP_LEFT, "l", "left")[1]
        self.assertEqual(side["l"], CHOP_LEFT[1]["main"])      # kept as written in profile
        self.assertEqual(side["cut"], {"l": 0})

    def test_a_chop_raises_the_weapon_then_strikes_low(self):
        from rdbuild.motion import MotionRig

        img = figure("left")                                    # one blade, in the screen-right hand
        lab = auto_parts(img, "left")
        r = MotionRig(img, lab, "left", synthetic_poses(), attack="chop")
        att = r.clip("attack")
        rest = np.nonzero(r.clip("idle")[0].weapons[..., 3])[0]
        raised = np.nonzero(att[0].weapons[..., 3])[0]
        struck = np.nonzero(att[2].weapons[..., 3])[0]
        self.assertLess(raised.min(), rest.min() - 4)
        self.assertGreater(struck.max(), raised.max())

    def test_fill_gaps_closes_pockets_but_not_the_outside(self):
        from rdbuild.motion import fill_gaps

        a = figure()
        a[30, 30] = 0                                   # a one-pixel tear inside the coat
        b = fill_gaps(a)
        self.assertEqual(b[30, 30, 3], 255)
        self.assertEqual(b[0, 0, 3], 0)

    def test_build_with_motion_uses_the_poses(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            p = make_project(root)
            spec_path = p.asset_path("hero")
            spec = json.loads(spec_path.read_text())
            spec["motion"] = "poses.json"
            spec_path.write_text(json.dumps(spec))
            a = load_asset(spec_path, p)
            a.motion_path.parent.mkdir(parents=True, exist_ok=True)
            a.motion_path.write_text(json.dumps(synthetic_poses(step=6.0)))
            res = build(a, root / "game")
            self.assertEqual(res.errors, [])
            sheet = io.load_rgba(root / "game" / "assets" / "sprites" / "7.png")
            walk0 = sheet[64:128, 2 * 64:3 * 64]
            walk1 = sheet[64:128, 3 * 64:4 * 64]
            self.assertFalse(np.array_equal(walk0, walk1))
            self.assertEqual(lint(a, root / "game").errors, [])

    def test_missing_motion_file_is_an_error(self):
        from rdbuild.spec import SpecError

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            p = make_project(root)
            spec_path = p.asset_path("hero")
            spec = json.loads(spec_path.read_text())
            spec["motion"] = "missing.json"
            spec_path.write_text(json.dumps(spec))
            with self.assertRaises(SpecError):
                build(load_asset(spec_path, p), root / "game")


class AsepriteRoundTripTest(unittest.TestCase):
    def setUp(self):
        from rdbuild.aseprite import AsepriteMissing, find_aseprite
        try:
            find_aseprite()
        except AsepriteMissing:
            self.skipTest("Aseprite not installed")

    def test_export_then_read_is_lossless(self):
        from rdbuild.aseprite import export_sheet, read_layers
        img = figure()
        rows = {r: render_row(Rig(img, auto_parts(img, "front"), r)) for r in ROWS}
        with tempfile.TemporaryDirectory() as td:
            out = Path(td) / "t.aseprite"
            export_sheet(out, {"reference": rows, "body": rows})
            back = read_layers(out)
            self.assertEqual(len(back["body"]), COLUMNS * len(ROWS))
            for i in (0, 5, 30, 91):
                r, c = divmod(i, COLUMNS)
                self.assertTrue(np.array_equal(back["body"][i], rows[ROWS[r]][c]), i)


class PipelineCommandTest(unittest.TestCase):
    def test_new_status_and_prepare(self):
        from rdbuild.cli import main

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            make_project(root)
            self.assertEqual(main(["new", "knight", "--project", str(root), "--sprite", "5", "--weapon", "9",
                                   "--attack", "chop", "--heroes", "art-specs/heroes.json", "--body", "5"]), 0)
            spec = json.loads((root / "art-specs" / "rd" / "assets" / "knight.json").read_text(encoding="utf-8"))
            self.assertEqual(spec["output"], {"type": "sheet", "spriteId": 5, "paperdolls": {"weapon": 9}})
            self.assertEqual(spec["motion"], {"heroes": "art-specs/heroes.json", "body": 5, "file": "poses.json"})
            self.assertEqual(main(["new", "knight", "--project", str(root), "--sprite", "5"]), 1)   # no overwrite
            a = load_asset(root / "art-specs" / "rd" / "assets" / "knight.json")
            self.assertEqual(a.motion_source, (root / "art-specs" / "heroes.json", 5))
            self.assertEqual(a.motion_path, root / "art-src" / "rd" / "knight" / "poses.json")
            from rdbuild.cli import _steps

            self.assertEqual([n for n, done in _steps(a) if not done], ["picks", "poses", "parts", "joints"])
            self.assertEqual(main(["prepare", "knight", "--project", str(root)]), 0)   # stops at the picks
            self.assertFalse(a.motion_path.exists())


if __name__ == "__main__":
    unittest.main()
