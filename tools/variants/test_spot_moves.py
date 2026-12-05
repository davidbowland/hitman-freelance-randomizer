#!/usr/bin/env python3
"""Self-test of build_bricks.apply_spot_moves (the full Icon's moves) on a small synthetic override brick (no game
data): python3 -I tools/variants/test_spot_moves.py"""
import contextlib
import io
import math
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the tools
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import brick_edit as be  # noqa: E402
import build_bricks as bb  # noqa: E402
import navp  # noqa: E402
import placement as pl  # noqa: E402

# Type hashes of the synthetic brick, and their names (as the hash list gives them).
TYPES = {
    0x10: "[assembly:/templates/x.template?/scene.entitytemplate].pc_entitytype",
    0x11: "[assembly:/templates/x.template?/helper_evergreen_cpd_territorysetuprandomizer.entitytemplate].pc_entitytype",
    0x12: "[assembly:/templates/x.template?/setpiece_evergreen_container_items_safe_unique.entitytemplate].pc_entitytype",
    0x13: "[assembly:/templates/x.template?/setpiece_evergreen_scannable_safeclue_documents_unique.entitytemplate]"
          ".pc_entitytype",
    0x14: "[assembly:/templates/x.template?/setpiece_evergreen_moneymulesetup_unique.entitytemplate].pc_entitytype",
    0x15: "[assembly:/templates/acts.template?/act_mr_sit_ground_edge.entitytemplate].pc_entitytype",
    0x16: "[assembly:/templates/acts.template?/act_mr_stand_think_100cm.entitytemplate].pc_entitytype",
    0x17: "[assembly:/templates/x.template?/approachpathpoint.entitytemplate].pc_entitytype",
    0x18: "[assembly:/templates/x.template?/setpiece_evergreen_stash_unique.entitytemplate].pc_entitytype",
}
TYPE_INDEX = {h: k for k, h in enumerate(TYPES)}
TERRITORY = 0xA1
SAFE, CLUE, MULE, SIT_ACT, STAND_ACT, POINT = 0xB1, 0xB2, 0xC1, 0xC2, 0xC3, 0xC4


def matrix(x, y, z):
    return {"XAxis": {"x": 1.0, "y": 0.0, "z": 0.0}, "YAxis": {"x": 0.0, "y": 1.0, "z": 0.0},
            "ZAxis": {"x": 0.0, "y": 0.0, "z": 1.0}, "Trans": {"x": x, "y": y, "z": z}}


def prop(name, value, typ="SEntityTemplateReference"):
    return {"nPropertyID": name, "value": {"$type": typ, "$val": value}}


def placed(x, y, z):
    return [prop("m_mTransform", matrix(x, y, z), "SMatrix43"), prop("m_eidParent", be.local_ref(0))]


def sample():
    ents = [
        (0xFFFFFFFFFFFFFFFE, "Scene", 0x10, []),
        (TERRITORY, "Territory", 0x11, [prop("availableSafe01", be.local_ref(2)),
                                        prop("availableMule01", be.local_ref(4))]),
        (SAFE, "Safe", 0x12, placed(-60.0, 90.0, 5.0) + [prop("Clue01", be.local_ref(3))]),
        (CLUE, "Clue", 0x13, placed(-58.0, 92.0, 5.0)),
        (MULE, "Mule", 0x14, [prop("m_mTransform", matrix(-85.0, 112.0, 2.0), "SMatrix43"),
                              prop("acts", [be.local_ref(5), be.local_ref(6)], "TArray<SEntityTemplateReference>")]),
        (SIT_ACT, "Act_Sit", 0x15, placed(-78.0, 122.0, 2.0) +
         [prop("m_aApproachPath", [be.local_ref(7)], "TArray<SEntityTemplateReference>")]),
        (STAND_ACT, "Act_Stand", 0x16, placed(-58.0, 121.0, 4.0)),
        (POINT, "ApproachPathPoint", 0x17, placed(-80.0, 118.0, 2.0)),
    ]
    temps, tblus = [], []
    for eid, name, typ, props in ents:
        parent = be.local_ref(0) if eid != 0xFFFFFFFFFFFFFFFE else be.local_ref(-1)
        temps.append({"logicalParent": parent, "entityTypeResourceIndex": TYPE_INDEX[typ], "propertyValues": props,
                      "postInitPropertyValues": [], "platformSpecificPropertyValues": []})
        tblus.append({"logicalParent": dict(parent), "entityTypeResourceIndex": 0, "entityId": eid, "editorOnly": False,
                      "entityName": name, "propertyAliases": [], "exposedEntities": [], "exposedInterfaces": [],
                      "entitySubsets": []})
    n = len(TYPES)
    temp = {"subType": 2, "blueprintIndexInResourceHeader": n, "rootEntityIndex": 0, "subEntities": temps,
            "propertyOverrides": [], "externalSceneTypeIndicesInResourceHeader": []}
    tblu = {"subType": 2, "rootEntityIndex": 0, "subEntities": tblus, "externalSceneTypeIndicesInResourceHeader": [],
            "pinConnections": [], "inputPinForwardings": [], "outputPinForwardings": [], "overrideDeletes": [],
            "pinConnectionOverrides": [], "pinConnectionOverrideDeletes": []}
    return be.Brick("override", temp, tblu, [(0x1F, h) for h in TYPES] + [(0x1F, 0x99)], [(0x1F, 0x98)])


def base():
    """The map's brick: two acts, the anchors."""
    ents = [(0xFFFFFFFFFFFFFFFE, "Scene", []), (0xD1, "Map act 1", placed(80.0, -20.0, 12.0)),
            (0xD2, "Map act 2", placed(38.0, -60.0, 12.8))]
    temp = {"subType": 2, "blueprintIndexInResourceHeader": 0, "rootEntityIndex": 0, "propertyOverrides": [],
            "externalSceneTypeIndicesInResourceHeader": [],
            "subEntities": [{"logicalParent": be.local_ref(-1), "entityTypeResourceIndex": 0, "propertyValues": p,
                             "postInitPropertyValues": [], "platformSpecificPropertyValues": []} for _, _, p in ents]}
    tblu = {"subType": 2, "rootEntityIndex": 0, "externalSceneTypeIndicesInResourceHeader": [], "pinConnections": [],
            "inputPinForwardings": [], "outputPinForwardings": [], "overrideDeletes": [],
            "pinConnectionOverrides": [], "pinConnectionOverrideDeletes": [],
            "subEntities": [{"logicalParent": be.local_ref(-1), "entityTypeResourceIndex": 0, "entityId": e,
                             "editorOnly": False, "entityName": n, "propertyAliases": [], "exposedEntities": [],
                             "exposedInterfaces": [], "entitySubsets": []} for e, n, _ in ents]}
    return be.Brick("map", temp, tblu, [(0x1F, 0x50)], [(0x1F, 0x51)], False)


class Spec:
    NAME, DISPLAY, TERRITORY = "test", "The Test", TERRITORY
    NAVMESH = (0x00E920F30DEF45C1, "test.navp")

    def __init__(self, **kw):
        self.SPOT_MOVES = {
            SAFE: dict(kind="safe", to=(81.0, -21.5, 12.0), anchor=0xD1, why="x"),
            CLUE: dict(kind="clue", to=(79.0, -21.5, 12.0), anchor=0xD1, why="x"),
            MULE: dict(kind="mule", to=(38.0, -62.0, 12.8), anchor=SIT_ACT, why="x"),
            SIT_ACT: dict(kind="act", to=(38.0, -62.0, 12.8), anchor=0xD2, why="x"),
            STAND_ACT: dict(kind="act", to=(40.0, -60.0, 12.8), anchor=0xD2, why="x"),
        }
        self.RETYPE = {SIT_ACT: ("act_mr_sit_ground_edge", "act_mr_stand_think_100cm", STAND_ACT)}
        self.DELETE_APPROACH_POINTS = [POINT]
        self.RIGID = {}
        for k, v in kw.items():
            setattr(self, k, v)


def run(spec, brick=None):
    brick = brick or sample()
    m = base()
    placement = pl.Placement(None, (0.0, 0.0, 0.0), [(80.0, -20.0, 12.0), (38.0, -60.0, 12.8)])
    audit = []
    with contextlib.redirect_stderr(io.StringIO()):
        moved = bb.apply_spot_moves(spec, brick, m, placement, audit)
    return brick, moved, audit


class SpotMovesTest(unittest.TestCase):
    def setUp(self):
        bb.NAMES.clear()
        bb.NAMES.update(TYPES)

    def test_moves_retypes_and_drops_the_approach_path(self):
        b, moved, audit = run(Spec())
        self.assertEqual(moved, {SAFE, CLUE, MULE, SIT_ACT, STAND_ACT})
        self.assertEqual(b.get(SAFE, "m_mTransform")["Trans"], {"x": 81.0, "y": -21.5, "z": 12.0})
        self.assertEqual(b.get(MULE, "m_mTransform")["Trans"], {"x": 38.0, "y": -62.0, "z": be.f32(12.8)})
        self.assertEqual(bb.type_leaf(b, b.index_of(SIT_ACT)), "act_mr_stand_think_100cm.entitytemplate")
        self.assertNotIn("m_aApproachPath", bb.props(b.temp["subEntities"][b.index_of(SIT_ACT)]))
        with self.assertRaises(be.BrickError):
            b.index_of(POINT)
        self.assertTrue(any("NOT navmesh-checked" in line for line in audit))
        self.assertTrue(any("WARNING" in line for line in audit))
        b.validate()

    def test_refuses_a_safe_moved_without_its_clue(self):
        spec = Spec()
        del spec.SPOT_MOVES[CLUE]
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("but not its clue", str(e.exception))

    def test_refuses_a_mule_act_left_behind(self):
        spec = Spec()
        del spec.SPOT_MOVES[STAND_ACT]
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("but not its act", str(e.exception))

    def test_refuses_a_kind_that_is_not_the_template(self):
        spec = Spec()
        spec.SPOT_MOVES[SAFE] = dict(spec.SPOT_MOVES[SAFE], kind="stash")
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("not a stash", str(e.exception))

    def test_refuses_an_orphan_clue(self):
        spec = Spec()
        del spec.SPOT_MOVES[SAFE]
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("belongs to no moved safe or mule", str(e.exception))

    def test_refuses_a_wrong_retype(self):
        spec = Spec(RETYPE={SIT_ACT: ("act_mr_sit_bench", "act_mr_stand_think_100cm", STAND_ACT)})
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("not a act_mr_sit_bench", str(e.exception))

    def test_refuses_an_unknown_anchor(self):
        spec = Spec()
        spec.SPOT_MOVES[SAFE] = dict(spec.SPOT_MOVES[SAFE], anchor=0xEEEE)
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("anchor", str(e.exception))

    def test_refuses_a_place_the_check_rejects(self):
        spec = Spec()
        spec.SPOT_MOVES[SAFE] = dict(spec.SPOT_MOVES[SAFE], to=(0.0, 0.0, 0.0))  # far from every act
        with self.assertRaises(SystemExit) as e:
            run(spec)
        self.assertIn("rejected by the act-distance check", str(e.exception))

    def test_refuses_an_approach_point_still_used(self):
        spec = Spec()
        b = sample()
        b.temp["subEntities"][b.index_of(STAND_ACT)]["propertyValues"].append(
            prop("m_rKeep", be.local_ref(b.index_of(POINT))))
        with self.assertRaises(SystemExit) as e:
            run(spec, b)
        self.assertIn("approach points", str(e.exception))

    def test_no_moves_leave_the_brick_alone(self):
        b, moved, audit = run(Spec(SPOT_MOVES={}))
        self.assertEqual(moved, set())
        self.assertEqual(audit, [])
        self.assertEqual(b.temp, sample().temp)


STASH_A, STASH_B = 0xE1, 0xE2


def crate_brick(a=(5.0, 1.2, 0.0), yaw=180.0):
    """An override with two slots' supply crates against the wall y = 0: A at a turned yaw, B at (15, 1.2) turned
    180 (yaw 180: the open side, local -Y, toward +Y)."""
    def turned(x, y, z, deg):
        c, s_ = math.cos(math.radians(deg)), math.sin(math.radians(deg))
        m = matrix(x, y, z)
        m["XAxis"], m["YAxis"] = {"x": c, "y": s_, "z": 0.0}, {"x": -s_, "y": c, "z": 0.0}
        return [prop("m_mTransform", m, "SMatrix43"), prop("m_eidParent", be.local_ref(0))]
    b = sample()
    for eid, name, pos, deg in ((STASH_A, "Stash_A", a, yaw), (STASH_B, "Stash_B", (15.0, 1.2, 0.0), 180.0)):
        b.temp["subEntities"].append({"logicalParent": be.local_ref(0), "entityTypeResourceIndex": TYPE_INDEX[0x18],
                                      "propertyValues": turned(*pos, deg), "postInitPropertyValues": [],
                                      "platformSpecificPropertyValues": []})
        b.tblu["subEntities"].append({"logicalParent": be.local_ref(0), "entityTypeResourceIndex": 0, "entityId": eid,
                                      "editorOnly": False, "entityName": name, "propertyAliases": [],
                                      "exposedEntities": [], "exposedInterfaces": [], "entitySubsets": []})
    terr = b.temp["subEntities"][b.index_of(TERRITORY)]["propertyValues"]
    terr.append(prop("availableStash01", be.local_ref(b.index_of(STASH_A))))
    terr.append(prop("availableStash02", be.local_ref(b.index_of(STASH_B))))
    terr.append(prop("availableStash03", be.local_ref(b.index_of(STASH_B))))
    return b


def floor(y0):
    """A room 20 m wide whose floor starts y0 m from the crates' wall (y = 0) and runs to y = 10."""
    return navp.NavMesh(navp.build([(1, [(0, y0, 0.0), (20, y0, 0.0), (20, 10, 0.0), (0, 10, 0.0)], [None] * 4)]))


class CrateSpec(Spec):
    FREELANCER_NAVMESH = (0x008980F97BE736B2, "freelancer.navp")


class CrateCheckTest(unittest.TestCase):
    """build_bricks.check_crates: every slot's supply crate, moved or not, opens toward floor on the variant's
    navmesh; one that stays is judged against Freelancer's navmesh at the same place."""

    def setUp(self):
        bb.NAMES.clear()
        bb.NAMES.update(TYPES)

    def check(self, b, variant, freelancer, spec=None):
        audit = []
        bb.check_crates(spec or CrateSpec(SPOT_MOVES={}), b, (variant, freelancer), audit)
        return audit

    def test_open_floor_passes_and_lists_every_crate_once(self):
        audit = self.check(crate_brick(), floor(0.4), floor(0.4))
        self.assertEqual(len([x for x in audit if "Stash_A" in x]), 1)
        self.assertIn("(availableStash02, availableStash03)", [x for x in audit if "Stash_B" in x][0])
        self.assertIn("2 supply crates checked", audit[-1])

    def test_a_vanilla_crate_the_variant_hems_in_stops_the_build(self):
        # The variant's dressing takes the floor in front (it starts 2.5 m out); Freelancer's has 3 m there.
        with self.assertRaises(SystemExit) as e:
            self.check(crate_brick(), floor(4.0), floor(0.4))
        msg = str(e.exception)
        self.assertIn("2 supply crate(s)", msg)
        self.assertIn("Stash_A (availableStash01)", msg)
        self.assertIn("0.00 m of The Test's navmesh in front, 3.00 m under Freelancer's", msg)

    def test_a_crate_as_cramped_under_freelancer_is_only_noted(self):
        audit = self.check(crate_brick(), floor(4.0), floor(4.0))
        self.assertIn("the navmesh cut round it as under Freelancer", [x for x in audit if "Stash_A" in x][0])

    def test_a_moved_crate_must_face_open_floor_and_stand_level(self):
        spec = CrateSpec(SPOT_MOVES={STASH_A: dict(kind="stash", to=(5.0, 1.2, 0.0), anchor=0xD1, why="x")})
        # Moved 1.2 m from the wall, facing it (yaw 0: its open side to -Y), its back to a wall: the navmesh ends 0.2 m
        # behind it at y = 1.4, and runs 0.64 m out from its open side, to y = 0.3.
        ledge = navp.NavMesh(navp.build([(1, [(0, 0.3, 0.0), (20, 0.3, 0.0), (20, 1.4, 0.0), (0, 1.4, 0.0)],
                                          [None] * 4)]))
        with self.assertRaises(SystemExit) as e:
            self.check(crate_brick(yaw=0.0), ledge, ledge, spec)
        self.assertIn("Stash_A (availableStash01) at (5.00, 1.20, 0.00) (moved): its front (yaw 0) has 0.65 m of "
                      "navmesh in front, under 0.8 m", str(e.exception))
        self.assertNotIn("Stash_B", str(e.exception))
        # In the open room, facing the wall: its back to the room's floor.
        with self.assertRaises(SystemExit) as e:
            self.check(crate_brick(yaw=0.0), floor(0.4), floor(0.4), spec)
        self.assertIn("(moved): its back (yaw 0) has floor going on behind it", str(e.exception))
        self.assertIn("placement.crate_yaw finds yaw=-180.0 (3.00 m in front)", str(e.exception))
        # Its back 0.17 m from the navmesh's end at y = 0.4, its open side to the room.
        audit = self.check(crate_brick(a=(5.0, 0.57, 0.0), yaw=180.0), floor(0.4), floor(0.4), spec)
        self.assertIn("(moved) opens toward", [x for x in audit if "Stash_A" in x][0])
        b = crate_brick(a=(5.0, 0.57, 0.0), yaw=180.0)
        z = b.temp["subEntities"][b.index_of(STASH_A)]["propertyValues"][0]["value"]["$val"]
        z["ZAxis"], z["YAxis"] = {"x": 0.0, "y": -0.2, "z": 0.98}, {"x": 0.0, "y": -0.98, "z": -0.2}
        with self.assertRaises(SystemExit) as e:
            self.check(b, floor(0.4), floor(0.4), spec)
        self.assertIn("tilted", str(e.exception))

    def test_every_spec_holds_a_moved_crate_to_the_wall_rule(self):
        # No spec is let off (there is no opt-in): a moved crate in the middle of the open room, with plenty of floor
        # in front of it, fails for having no wall behind it.
        spec = CrateSpec(SPOT_MOVES={STASH_A: dict(kind="stash", to=(5.0, 5.0, 0.0), anchor=0xD1, why="x")})
        with self.assertRaises(SystemExit) as e:
            self.check(crate_brick(a=(5.0, 5.0, 0.0), yaw=0.0), floor(0.4), floor(0.4), spec)
        self.assertIn("Stash_A (availableStash01) at (5.00, 5.00, 0.00) (moved): its back (yaw 0) has floor going on "
                      "behind it", str(e.exception))

    def test_no_freelancer_navmesh_no_check(self):
        self.assertIsNone(bb.crate_meshes(Spec(), None, {}, None))
        audit = []
        bb.check_crates(Spec(), crate_brick(), None, audit)
        self.assertEqual(audit, [])


class SceneOv:
    """Our override in a fake scene: entities 0.. at the given places and yaws; with clues, the first entity (a safe)
    names the others as its Clue01... (build_bricks.clue_owners)."""

    def __init__(self, ents, clues=False):
        self.ents = ents  # [(entity id, position, yaw)]
        self.tblu = {"subEntities": [{"entityId": e} for e, _, _ in ents]}
        refs = [{"nPropertyID": "Clue%02d" % k, "value": {"$val": be.local_ref(k)}} for k in range(1, len(ents))]
        self.temp = {"subEntities": [{"entityTypeResourceIndex": 0, "propertyValues": refs if clues and k == 0 else [],
                                      "postInitPropertyValues": []} for k in range(len(ents))]}
        self.temp_refs = [(0, 0)]

    def index_of(self, eid):
        return [e for e, _, _ in self.ents].index(eid)

    def describe(self, i):
        return "%016x" % self.ents[i][0]

    def entity_name(self, i):
        return "e%d" % i


class FakeScene:
    def __init__(self, ov, things):
        self.B = {0x01: ov, 0x02: SceneOv([(0x900 + k, p, 0.0) for k, (_, p) in enumerate(things)])}
        import scene_audit as sca
        self._things = [(0x02, k, sca.kind_of(path), path, p) for k, (path, p) in enumerate(things)]

    def world(self, h, i):
        _, p, yaw = self.B[h].ents[i]
        (cx, sx), _ = pl._axes(yaw)
        return [[cx, -sx, 0.0, p[0]], [sx, cx, 0.0, p[1]], [0.0, 0.0, 1.0, p[2]]]

    @staticmethod
    def gone(h, i):
        return False


class FlatPlacement:
    checked = True

    class mesh:
        @staticmethod
        def snap(q, **kw):
            return ((q[0], q[1], 0.15), None, 1.0, 0.0)

        @staticmethod
        def area_at(p, **kw):
            return None

    @staticmethod
    def floor_z(p):
        return 0.0


def env_path(folder, name):
    return "[assembly:/_pro/environment/templates/%s.template?/%s.entitytemplate].pc_entitytype" % (folder, name)


class RoomPlacement(FlatPlacement):
    """A 20 m square room (-10 to 10 on both axes) whose navmesh lies 0.15 m above its floor."""
    mesh = navp.NavMesh(navp.build([(1, [(-10.0, -10.0, 0.15), (10.0, -10.0, 0.15), (10.0, 10.0, 0.15),
                                         (-10.0, 10.0, 0.15)], [None] * 4)]))


WALL = env_path("kits/castle/mansion_a", "a_ext_wall_3x7_window_a_frame")
CHEST = "[assembly:/_pro/design/setpieces/setpieces_containers.template?/setpiece_container_body_chest_wicker_a" \
    ".entitytemplate].pc_entitytype"
TABLE = env_path("props/furniture/terrasse_furniture_a", "table_garden_wicker_a")
CUP = env_path("props/kitchen/cups_a", "cup_coffee_a")
BENCH = env_path("props/furniture/park_a", "bench_park_a")
# RoomPlacement's room's walls: a wall piece every 3 m along each side, 0.3 m past the navmesh's end.
ROOM_WALLS = [(WALL, (x, y, 0.0)) for u in range(-9, 10, 3)
              for x, y in ((u, -10.3), (u, 10.3), (-10.3, u), (10.3, u))]


class MovedInScene(unittest.TestCase):
    """build_bricks.check_moved_in_scene: placement's rules 1, 2 and 5 on a full variant's SPOT_MOVES in its scene."""

    def check(self, moves, ents, things, placement=FlatPlacement, boxes=None):
        """boxes: {index in things: model bounds} (the build's model_extents; the others unreadable)."""
        spec = type("S", (), {"SPOT_MOVES": moves, "DISPLAY": "The Test"})
        audit = []
        boxes = boxes or {}
        with contextlib.redirect_stderr(io.StringIO()):
            bb.check_moved_in_scene(spec, FakeScene(SceneOv(ents, clues=True), things), {}, 0x01, placement, audit,
                                    extents=lambda sc, h, j: boxes.get(j) if h == 0x02 else None)
        return audit

    def test_a_safe_against_a_wall_with_its_clue_on_a_table_passes(self):
        audit = self.check({SAFE: dict(kind="safe"), CLUE: dict(kind="clue", table=True)},
                           [(SAFE, (0.0, 0.0, 0.0), 0.0), (CLUE, (5.0, 0.0, 0.75), 0.0)],
                           [(WALL, (-0.2, -1.6, 1.0)), (TABLE, (5.0, 0.0, 0.0)), (CUP, (5.3, 0.1, 0.75))])
        self.assertTrue(any("lies on" in x and "table_garden_wicker_a" in x for x in audit), audit)

    def test_a_safe_against_a_hiding_spot_fails(self):
        with self.assertRaises(SystemExit) as e:
            self.check({SAFE: dict(kind="safe")}, [(SAFE, (0.0, 0.0, 0.0), 0.0)], [(CHEST, (0.33, -1.86, 0.0))])
        self.assertIn("a hiding spot", str(e.exception))

    def test_a_crate_in_front_of_a_hiding_spot_fails(self):
        with self.assertRaises(SystemExit) as e:
            self.check({SAFE: dict(kind="stash")}, [(SAFE, (0.0, 0.0, 0.0), 0.0)], [(CHEST, (0.0, -1.2, 0.0))])
        self.assertIn("a hiding spot 1.20 m away", str(e.exception))

    def test_a_floor_clue_needs_its_reason(self):
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue")}, [(CLUE, (9.6, 0.0, 0.0), 0.0)], ROOM_WALLS, RoomPlacement)
        self.assertIn("a clue on the floor without floor_why", str(e.exception))
        audit = self.check({CLUE: dict(kind="clue", floor_why="none near")}, [(CLUE, (9.6, 0.0, 0.0), 0.0)],
                           ROOM_WALLS, RoomPlacement)
        self.assertTrue(any("on the floor" in x and "none near" in x for x in audit), audit)

    def test_a_floor_clue_lies_against_a_wall(self):
        # placement's rule 6: by the room's wall at x = 10 it passes; in the middle of the room it fails.
        audit = self.check({CLUE: dict(kind="clue", floor_why="x")}, [(CLUE, (9.6, 0.0, 0.0), 0.0)],
                           [(WALL, (10.3, 0.0, 0.0))], RoomPlacement)
        self.assertTrue(any("lies against a wall, the navmesh's end 0.40 m away" in x for x in audit), audit)
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", floor_why="x")}, [(CLUE, (5.0, 0.0, 0.0), 0.0)], ROOM_WALLS,
                       RoomPlacement)
        self.assertIn("not against a wall (at most 0.5 m from its edge): the navmesh goes on past 0.50 m all round it "
                      "(open floor or a walkway)", str(e.exception))
        # The navmesh's end with no architecture there (a lawn's edge) is no wall.
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", floor_why="x")}, [(CLUE, (9.6, 0.0, 0.0), 0.0)], [], RoomPlacement)
        self.assertIn("not against a wall: no model of the level's architecture where the navmesh ends", str(e.exception))

    def test_a_floor_clue_against_a_prop_or_under_one_fails(self):
        # The navmesh's end is a wicker table there, not the level's architecture (though a wall stands behind it).
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", floor_why="x")}, [(CLUE, (9.6, 0.0, 0.0), 0.0)],
                       [(TABLE, (10.4, 0.1, 0.0))] + ROOM_WALLS, RoomPlacement)
        self.assertIn("not against a wall: the navmesh ends at", str(e.exception))
        self.assertIn("table_garden_wicker_a", str(e.exception))
        # Under a bench (its origin 0.3 m off, 0.4 m up), and in front of a chest one hides bodies in.
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", floor_why="x")}, [(CLUE, (9.6, 0.0, 0.0), 0.0)],
                       [(BENCH, (9.5, 0.3, 0.4)), (CHEST, (9.0, 1.5, 0.0))] + ROOM_WALLS, RoomPlacement)
        self.assertIn("under ", str(e.exception))
        self.assertIn("a hiding spot 1.62 m away", str(e.exception))

    def test_a_safe_s_floor_clues_are_not_all_in_corners(self):
        # Two floor clues of one safe, both in the room's corners: corner_cap(2) = 1.
        ents = [(SAFE, (0.0, -8.9, 0.0), 0.0), (CLUE, (9.6, 9.6, 0.0), 0.0), (MULE, (-9.6, 9.6, 0.0), 0.0)]
        moves = {SAFE: dict(kind="safe"), CLUE: dict(kind="clue", floor_why="x"),
                 MULE: dict(kind="clue", floor_why="x")}
        with self.assertRaises(SystemExit) as e:
            self.check(moves, ents, ROOM_WALLS, RoomPlacement)
        self.assertIn("2 of its 2 floor clues lie in corners (at most 1", str(e.exception))
        ents[2] = (MULE, (1.5, 9.6, 0.0), 0.0)
        audit = self.check(moves, ents, ROOM_WALLS, RoomPlacement)
        self.assertTrue(any("lies against a wall (a corner)" in x for x in audit), audit)

    def test_a_table_clue_under_a_mat_fails(self):
        # The build's check measures the surface by the model bounds: Garden Show's documents at 3.98 on a metal
        # table's top (3.99) under a rubber mat laid over it at 4.00 fail; at the mat's top they pass.
        metal = env_path("props/furniture/tables_metal_a", "table_metal_plain_1m_b")
        mat = env_path("props/industrial/floor_covers_a", "rubber_floor_cover_a")
        things = [(metal, (5.0, 0.0, 0.0)), (CUP, (5.0, -0.3, 1.0)), (mat, (6.69, 0.0, 1.01))]
        boxes = {0: ((-0.5, -0.5, 0.0), (0.5, 0.04, 1.0)), 2: ((-2.0, -1.0, 0.0), (2.0, 1.0, 0.003))}
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", table=True)}, [(CLUE, (5.0, 0.0, 0.99), 0.0)], things, boxes=boxes)
        self.assertIn("not on a surface: under", str(e.exception))
        self.assertIn("rubber_floor_cover_a", str(e.exception))
        audit = self.check({CLUE: dict(kind="clue", table=True)}, [(CLUE, (5.0, 0.0, 1.01), 0.0)], things,
                           boxes=boxes)
        self.assertTrue(any("lies on" in x and "table_metal_plain_1m_b" in x for x in audit), audit)

    def test_a_table_clue_at_floor_height_fails(self):
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", table=True)}, [(CLUE, (5.0, 0.0, 0.05), 0.0)],
                       [(TABLE, (5.0, 0.0, 0.0)), (CUP, (5.3, 0.1, 0.05))])
        self.assertIn("above the walking floor", str(e.exception))

    def test_a_table_clue_off_any_table_fails(self):
        with self.assertRaises(SystemExit) as e:
            self.check({CLUE: dict(kind="clue", table=True)}, [(CLUE, (5.0, 0.0, 0.75), 0.0)], [])
        self.assertIn("not on a surface", str(e.exception))


class CluePicks(unittest.TestCase):
    """clue_surfaces.reserve_near and assign_picks: a floor clue by a free surface takes it."""

    def test_a_floor_clue_by_a_table_takes_it(self):
        import clue_surfaces as cs
        # Garden Show's availableSafe02: Clue05 on the floor 2.3 m from a cast-iron table, Clue04 farther off.
        moves = {5: dict(to=(-37.17, 39.29, 4.0)), 4: dict(to=(-47.75, 49.95, 3.9))}
        table, wicker = ((-37.5, 37.0, 5.0), "Table_Cast_Iron_1m_B"), ((-37.71, 54.53, 4.54), "table_garden_wicker_b")
        cands = {1: [(12.7, table[0], table[1]), (15.5, wicker[0], wicker[1])]}
        near = cs.reserve_near([(1, (-48.45, 43.39, 3.94))], {1: [4, 5]}, set(), moves, cands, [], [], [])
        self.assertEqual(near, {1: [(5, table)]})
        # Shared picks go to the nearest clues, not in list order.
        self.assertEqual(cs.assign_picks([4, 5], [table, wicker], moves), {5: table, 4: wicker})


class EverySpecsClues(unittest.TestCase):
    def test_every_moved_clue_lies_on_a_surface_or_says_why_not(self):
        # placement's rule 5, on the specs themselves: the build checks the surface; this pins the field.
        import spotfix_spec
        specs = [(s.NAME, getattr(s, "SPOT_MOVES", {})) for s in bb.VARIANTS] + \
            [(s.NAME, dict(getattr(s, "MOVES", {}))) for s in spotfix_spec.SPECS]
        for name, moves in specs:
            for eid, m in moves.items():
                if m["kind"] == "clue":
                    with self.subTest(spec=name, clue="%016x" % eid):
                        self.assertTrue(m.get("table") or m.get("floor_why"))


if __name__ == "__main__":
    unittest.main()
