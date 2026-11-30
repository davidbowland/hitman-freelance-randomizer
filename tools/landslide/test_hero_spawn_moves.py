#!/usr/bin/env python3
"""Self-test of a spec's MOVE_HERO_SPAWNS (build_bricks.apply_hero_spawn_moves, moved_hero_spawns, start_front):
a start of a loaded brick that stays but stands somewhere else, by an m_mTransform override in our override brick,
judged at its new place by the start checks and the start-company check (landslide_audit.Scene), and the Icon's one
move; on small synthetic bricks (no game data):
python3 -I tools/landslide/test_hero_spawn_moves.py"""
import os
import sys
import types

sys.dont_write_bytecode = True  # no __pycache__ next to the tools
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import brick_edit as be  # noqa: E402
import build_bricks as bb  # noqa: E402
import icon_spec  # noqa: E402
import landslide_audit as la  # noqa: E402
import navp  # noqa: E402
import placement as pl  # noqa: E402
from test_brick_edit import LOC, OTHER, entity, prop, sample  # noqa: E402

MARKUP = 0x00DE
START, SEQDIR, PERCH, OLD_START = 0x71, 0x72, 0x73, 0x74
SPAWN_T = la.HERO_SPAWN_TYPE


def transform(x, y, z, yaw_x=(1.0, 0.0)):
    return prop("m_mTransform", {"XAxis": {"x": yaw_x[0], "y": yaw_x[1], "z": 0.0},
                                 "YAxis": {"x": -yaw_x[1], "y": yaw_x[0], "z": 0.0},
                                 "ZAxis": {"x": 0.0, "y": 0.0, "z": 1.0},
                                 "Trans": {"x": x, "y": y, "z": z}}, "SMatrix43")


def markup(seqdir=True):
    """root(0); Start(1), a hero spawn on the roof at (10, 0, 5) facing -Y (yaw 0), its parent the root; SeqDir(2),
    its intro (m_rSpawner); Perch(3), a spatial; OldStart(4), a hero spawn hung off Perch."""
    ents = [
        entity(0xFFFFFFFFFFFFFFFE, "Scene", None),
        entity(START, "Start", 0, [transform(10.0, 0.0, 5.0), prop("m_eidParent", be.local_ref(0))]),
        entity(SEQDIR, "SeqDir", 0, [prop("m_rSpawner", be.local_ref(1))] if seqdir else []),
        entity(PERCH, "Perch", 0, [transform(1.0, 1.0, 0.0)]),
        entity(OLD_START, "OldStart", 0, [transform(0.0, 0.0, 0.0), prop("m_eidParent", be.local_ref(3))]),
    ]
    temp = {"subType": 2, "blueprintIndexInResourceHeader": 2, "rootEntityIndex": 0,
            "subEntities": [t for t, _ in ents], "propertyOverrides": [],
            "externalSceneTypeIndicesInResourceHeader": []}
    tblu = {"subType": 2, "rootEntityIndex": 0, "subEntities": [b for _, b in ents],
            "externalSceneTypeIndicesInResourceHeader": [],
            "pinConnections": [], "inputPinForwardings": [], "outputPinForwardings": [], "overrideDeletes": [],
            "pinConnectionOverrides": [], "pinConnectionOverrideDeletes": []}
    for i in (2, 3):  # SeqDir and Perch are not hero spawns: type 1
        temp["subEntities"][i]["entityTypeResourceIndex"] = 1
    b = be.Brick("markup", temp, tblu, [(0x1F, SPAWN_T), (0x1F, 0x0D30), (0x1F, 0x0D31)], [(0x1F, 0x0D32)],
                 editable=False)
    b.hash = MARKUP
    return b


def spec_of(items, deletes=()):
    return types.SimpleNamespace(DISPLAY="X", HERO_SPAWN_TYPE=SPAWN_T, MOVE_HERO_SPAWNS={MARKUP: items},
                                 DELETE_HERO_SPAWNS={MARKUP: list(deletes)} if deletes else {})


def override(delete_seqdir=True):
    ov = sample()
    ov.set_external_scenes([LOC, OTHER, MARKUP])
    if delete_seqdir:
        ov.add_override_delete(MARKUP, SEQDIR)
    return ov


MOVE = (START, "Start", (12.5, -3.25, 1.5), None, "one floor down")


class MoveTest(unittest.TestCase):
    def test_the_move_is_an_m_mTransform_override_keeping_the_rotation(self):
        ov, audit = override(), []
        bb.apply_hero_spawn_moves(spec_of([MOVE]), ov, {MARKUP: markup()}, audit)
        hits = [p for p in ov.temp["propertyOverrides"] if p["propertyOwner"]["entityID"] == START]
        self.assertEqual(len(hits), 1)
        self.assertEqual(ov.scenes[hits[0]["propertyOwner"]["externalSceneIndex"]], MARKUP)
        v = hits[0]["propertyValue"]
        self.assertEqual((v["nPropertyID"], v["value"]["$type"]), ("m_mTransform", "SMatrix43"))
        m = v["value"]["$val"]
        self.assertEqual(m["Trans"], {"x": 12.5, "y": -3.25, "z": 1.5})
        self.assertEqual(m["XAxis"], {"x": 1.0, "y": 0.0, "z": 0.0})
        self.assertIn("moves markup's", audit[0])
        self.assertIn("from (10.00, 0.00, 5.00) to (12.50, -3.25, 1.50): one floor down", audit[0])
        ov.validate()

    def test_a_yaw_turns_it_level_in_float32(self):
        ov, audit = override(), []
        bb.apply_hero_spawn_moves(spec_of([(START, "Start", (68.61, -6.82, 27.93), 90.0, "x")]), ov,
                                  {MARKUP: markup()}, audit)
        m = ov.temp["propertyOverrides"][-1]["propertyValue"]["value"]["$val"]
        self.assertAlmostEqual(m["XAxis"]["x"], 0.0, places=6)
        self.assertAlmostEqual(m["XAxis"]["y"], 1.0, places=6)
        self.assertAlmostEqual(m["YAxis"]["x"], -1.0, places=6)
        self.assertEqual(m["Trans"]["x"], be.f32(68.61))
        self.assertAlmostEqual(pl.yaw_of((m["XAxis"]["x"], m["XAxis"]["y"])), 90.0, places=4)
        self.assertIn("turned to yaw 90", audit[0])

    def test_refuses_a_start_whose_intro_stays(self):
        with self.assertRaises(SystemExit) as e:
            bb.apply_hero_spawn_moves(spec_of([MOVE]), override(delete_seqdir=False), {MARKUP: markup()}, [])
        self.assertIn("SeqDir", str(e.exception))
        self.assertIn("DELETE_HERO_SPAWNS", str(e.exception))
        # No intro names it: nothing to delete.
        bb.apply_hero_spawn_moves(spec_of([MOVE]), override(delete_seqdir=False), {MARKUP: markup(seqdir=False)}, [])

    def test_refuses_what_is_not_a_world_placed_start_of_that_name(self):
        for item, why in (((START, "Other", (0, 0, 0), None, "x"), "not \"Other\""),
                          ((PERCH, "Perch", (0, 0, 0), None, "x"), "not a hero spawn"),
                          ((OLD_START, "OldStart", (0, 0, 0), None, "x"), "hangs off another entity")):
            with self.assertRaises(SystemExit) as e:
                bb.apply_hero_spawn_moves(spec_of([item]), override(), {MARKUP: markup()}, [])
            self.assertIn(why, str(e.exception))

    def test_refuses_a_deleted_start_or_one_moved_twice(self):
        ov = override()
        ov.add_override_delete(MARKUP, START)
        with self.assertRaises(SystemExit) as e:
            bb.apply_hero_spawn_moves(spec_of([MOVE]), ov, {MARKUP: markup()}, [])
        self.assertIn("deletes", str(e.exception))
        with self.assertRaises(SystemExit) as e:
            bb.apply_hero_spawn_moves(spec_of([MOVE, MOVE]), override(), {MARKUP: markup()}, [])
        self.assertIn("already overridden", str(e.exception))

    def test_the_checks_see_the_new_place(self):
        ov = override()
        bb.apply_hero_spawn_moves(spec_of([MOVE]), ov, {MARKUP: markup()}, [])
        b = markup()
        w = bb.World(b.temp)
        self.assertEqual(w.pos(1), (10.0, 0.0, 5.0))
        moved = bb.moved_hero_spawns(spec_of([MOVE]), ov, MARKUP, b, w)
        self.assertEqual(list(moved), [1])
        self.assertAlmostEqual(moved[1], 0.0)
        self.assertEqual(w.pos(1), (12.5, -3.25, 1.5))
        self.assertEqual(bb.World(b.temp).pos(1), (10.0, 0.0, 5.0))  # the vanilla brick is untouched
        # The spec moves it, our override does not: the build stops.
        with self.assertRaises(SystemExit):
            bb.moved_hero_spawns(spec_of([MOVE]), override(), MARKUP, markup(), bb.World(markup().temp))
        self.assertEqual(bb.moved_hero_spawns(spec_of([MOVE]), ov, OTHER, b, w), {})

    def test_the_start_company_check_judges_the_new_place(self):
        ov = override()
        bb.apply_hero_spawn_moves(spec_of([MOVE]), ov, {MARKUP: markup()}, [])
        ov.hash = 0x00EF
        starts = la.hero_starts(la.Scene({MARKUP: markup(), ov.hash: ov}), bricks={MARKUP})
        self.assertEqual([(d.split()[-1], p) for d, _, p, _ in starts if "Start" in d and "Old" not in d],
                         [("Start", (12.5, -3.25, 1.5))])
        starts = la.hero_starts(la.Scene({MARKUP: markup()}), bricks={MARKUP})
        self.assertIn((10.0, 0.0, 5.0), [p for _, _, p, _ in starts])

    def test_a_moved_start_must_not_face_a_wall(self):
        # A hall along x, y 0..10: 47 at (5, 1, 0) faces his local -Y; yaw 0 faces -y (the wall 1 m out).
        mesh = navp.NavMesh(navp.build([(1, [(0, 0, 0.0), (10, 0, 0.0), (10, 10, 0.0), (0, 10, 0.0)], [None] * 4)]))
        place = types.SimpleNamespace(checked=True, mesh=mesh)
        with self.assertRaises(SystemExit) as e:
            bb.start_front(spec_of([]), place, "the start", (5.0, 1.0, 0.0), 0.0)
        self.assertIn("faces (yaw 0)", str(e.exception))
        self.assertIn("yaw -180: 3.00 m", str(e.exception))
        self.assertIn("3.00 m of navmesh in front", bb.start_front(spec_of([]), place, "s", (5.0, 1.0, 0.0), 180.0))
        self.assertEqual(bb.start_front(spec_of([]), None, "s", (5.0, 1.0, 0.0), 0.0), ", facing NOT CHECKED")

    def test_dropping_inert_overrides_refuses_a_moved_start(self):
        ov = override()
        bb.apply_hero_spawn_moves(spec_of([MOVE]), ov, {MARKUP: markup()}, [])
        with self.assertRaises(SystemExit) as e:
            bb.drop_inert_overrides(spec_of([MOVE]), ov, {(MARKUP, START)}, [])
        self.assertIn("MOVE_HERO_SPAWNS", str(e.exception))


class IconTest(unittest.TestCase):
    def test_the_cafe_tower_start_goes_one_floor_down_without_its_intro(self):
        moves = icon_spec.MOVE_HERO_SPAWNS[icon_spec.AGENCYMARKUP_LOCATION]
        self.assertEqual([(m[0], m[1]) for m in moves], [(0x30CE1392198234CB, "Cafe_Tower_HeroSpawn")])
        _, _, pos, yaw, _ = moves[0]
        self.assertEqual(pos, (68.61, -6.82, 27.93))
        self.assertEqual(yaw, 10.0)
        deleted = [eid for eid, _, _ in icon_spec.DELETE_HERO_SPAWNS[icon_spec.AGENCYMARKUP_LOCATION]]
        self.assertIn(0x4D6EB681FB373117, deleted)  # HeroSpawnSeqDir_TownHallTower, its roof intro
        self.assertNotIn(0x30CE1392198234CB, deleted)
        self.assertIn(icon_spec.AGENCYMARKUP_LOCATION, icon_spec.OVERRIDE_SCENES)
        # Its two roof NPCs are no longer allowed on it.
        self.assertFalse(any(k[0] == 0x30CE1392198234CB for k in icon_spec.START_COMPANY_ALLOWANCES))


if __name__ == "__main__":
    unittest.main()
