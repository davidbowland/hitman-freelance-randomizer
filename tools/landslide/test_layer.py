#!/usr/bin/env python3
"""Self-test of build_bricks.check_layer (the full Bad Boy's check of mission_caipirinha on the full Icon) and of
build_bricks.check_own_npcs (every full variant's NPCs on its navmesh, off ground it blocks off, clear of its props) on
small synthetic bricks (no game data):
python3 -I tools/landslide/test_layer.py"""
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

TYPES = {
    0x10: "[assembly:/templates/x.template?/zentity.entitytemplate].pc_entitytype",
    0x11: "[assembly:/templates/gameplay/ai2/actors.template?/npcactor.entitytemplate].pc_entitytype",
    0x12: "[assembly:/templates/x.template?/setpiece_evergreen_container_items_safe_unique.entitytemplate]"
          ".pc_entitytype",
    0x13: "[assembly:/_pro/design/setpieces/setpieces_evergreen.template?/exit_evergreen_pushbutton.entitytemplate]"
          ".pc_entitytype",
    0x14: "[assembly:/_pro/design/actor/acts/mr.template?/act_mr_stand_neutral.entitytemplate].pc_entitytype",
    0x15: "[assembly:/_pro/environment/templates/props/furniture/x.template?/old_chair.entitytemplate].pc_entitytype",
    0x16: "[assembly:/_pro/design/support/markup.template?/exit_point.entitytemplate].pc_entitytype",
}
TYPE_INDEX = {h: k for k, h in enumerate(TYPES)}
ROOT = 0xFFFFFFFFFFFFFFFE
MAP = 0x50               # the base brick (mission_copperhead's stand-in)
POOL_NPC, OTHER_NPC, SEQUENCE, GROUP, GROUPED_NPC = 0xD1, 0xD2, 0xD3, 0xD4, 0xD5
SPAWN_TARGETS, SAFE, EXIT = 0xA1, 0xB1, 0xB2
ARGUS, ARGUS_ACT, CHAIR, ESCAPE = 0xE1, 0xE2, 0xE3, 0xE4


def matrix(x, y, z):
    return {"XAxis": {"x": 1.0, "y": 0.0, "z": 0.0}, "YAxis": {"x": 0.0, "y": 1.0, "z": 0.0},
            "ZAxis": {"x": 0.0, "y": 0.0, "z": 1.0}, "Trans": {"x": x, "y": y, "z": z}}


def prop(name, value, typ="SEntityTemplateReference"):
    return {"nPropertyID": name, "value": {"$type": typ, "$val": value}}


def placed(x, y, z):
    return [prop("m_mTransform", matrix(x, y, z), "SMatrix43"), prop("m_eidParent", be.local_ref(0))]


def make(name, ents, scenes, editable=True):
    """A brick: ents are (id, name, type hash, properties, logical parent index or None for the root's child)."""
    temps, tblus = [], []
    for eid, ename, typ, props, parent in ents:
        lp = be.local_ref(-1) if eid == ROOT else be.local_ref(0 if parent is None else parent)
        temps.append({"logicalParent": lp, "entityTypeResourceIndex": TYPE_INDEX[typ], "propertyValues": props,
                      "postInitPropertyValues": [], "platformSpecificPropertyValues": []})
        tblus.append({"logicalParent": dict(lp), "entityTypeResourceIndex": 0, "entityId": eid, "editorOnly": False,
                      "entityName": ename, "propertyAliases": [], "exposedEntities": [], "exposedInterfaces": [],
                      "entitySubsets": []})
    n = len(TYPES)
    temp = {"subType": 2, "blueprintIndexInResourceHeader": n, "rootEntityIndex": 0, "subEntities": temps,
            "propertyOverrides": [], "externalSceneTypeIndicesInResourceHeader": list(range(n + 1, n + 1 + len(scenes)))}
    tblu = {"subType": 2, "rootEntityIndex": 0, "subEntities": tblus,
            "externalSceneTypeIndicesInResourceHeader": list(range(1, 1 + len(scenes))),
            "pinConnections": [], "inputPinForwardings": [], "outputPinForwardings": [], "overrideDeletes": [],
            "pinConnectionOverrides": [], "pinConnectionOverrideDeletes": []}
    temp_refs = [(0x1F, h) for h in TYPES] + [(0x1F, 0x99)] + [(0x1F, h) for h in scenes]
    tblu_refs = [(0x1F, 0x98)] + [(0x1F, h) for h in scenes]
    return be.Brick(name, temp, tblu, temp_refs, tblu_refs, editable)


def base_map():
    return make("map", [
        (ROOT, "Scene", 0x10, [], None),
        (POOL_NPC, "NPC pool", 0x11, placed(1.0, 1.0, 0.0) + [prop("m_sActorName", "Pool One", "ZString")], None),
        (OTHER_NPC, "NPC other", 0x11, placed(2.0, 2.0, 0.0) + [prop("m_sActorName", "Other", "ZString")], None),
        (SEQUENCE, "Exit sequence", 0x10, [], None),
        (GROUP, "Group", 0x10, [], None),
        (GROUPED_NPC, "NPC grouped", 0x11, [prop("m_eidParent", be.local_ref(4)), prop("m_sActorName", "Grouped", "ZString")],
         4),
    ], [], editable=False)


def mission():
    return make("fr_mission_mild_test", [
        (ROOT, "Scene", 0x10, [], None),
        (SPAWN_TARGETS, "Helper_Evergreen_Spawn_Targets", 0x10,
         [prop("m_aActors", [be.ext_ref(0, POOL_NPC), be.ext_ref(0, GROUPED_NPC)],
               "TArray<SEntityTemplateReference>")], None),
    ], [MAP])


def override():
    return make("fr_override_test", [
        (ROOT, "Scene", 0x10, [], None),
        (SAFE, "Safe", 0x12, placed(10.0, 10.0, 0.0), None),
        (EXIT, "Exit_Evergreen_PushButton", 0x13, placed(30.0, 30.0, 0.0) + [prop("m_rSequence",
                                                                                be.ext_ref(0, SEQUENCE))], None),
    ], [MAP])


def layer(chair=(60.0, 60.0, 0.0), act=(50.5, 50.0, 0.0)):
    return make("mission_test_layer", [
        (ROOT, "Scene", 0x10, [], None),
        (ARGUS, "Argus", 0x11, placed(50.0, 50.0, 0.0) + [prop("m_sActorName", "Bartholomew Argus", "ZString")],
         None),
        (ARGUS_ACT, "Act", 0x14, placed(*act), None),
        (CHAIR, "Chair", 0x15, placed(*chair), None),
        (ESCAPE, "Exit_Point", 0x16, placed(70.0, 70.0, 0.0), None),
    ], [MAP])


class BaseSpec:
    NAME, DISPLAY, SPAWN_TARGETS = "base", "The Base", SPAWN_TARGETS


class Spec:
    NAME, DISPLAY = "layer", "The Layer"
    PROP_GAP_M, PROP_GAP_DZ = 1.5, 2.5

    def __init__(self, never=0):
        self.NEVER_TARGETS = [("Bartholomew Argus", "ab3fe438-acd0-49a4-a0f4-690c86a10324", never)]


def run(lay, spec=None):
    built = {"spec": BaseSpec, "mission": mission(), "override": override(), "loaded": {MAP: base_map()},
             "mission_rid": 0x60}
    audit = []
    with contextlib.redirect_stderr(io.StringIO()):
        npcs = bb.check_layer(spec or Spec(), lay, built, TYPES, audit)
    return npcs, audit


class LayerCheckTest(unittest.TestCase):
    def setUp(self):
        bb.NAMES.clear()
        bb.NAMES.update(TYPES)

    def fails(self, lay, text, spec=None):
        with self.assertRaises(SystemExit) as e:
            run(lay, spec)
        self.assertIn(text, str(e.exception))

    def test_a_clean_layer_passes_and_names_its_never_target(self):
        npcs, audit = run(layer())
        self.assertEqual(npcs, {ARGUS: "Bartholomew Argus"})
        self.assertTrue(any("never-target Bartholomew Argus" in line and "%016x" % ARGUS in line for line in audit))
        self.assertTrue(any(line.startswith("layer: exit ") and "exit_point" in line for line in audit))
        self.assertTrue(any("1 acts and 1 props placed" in line and "2 Freelancer spots" in line for line in audit))
        self.assertTrue(audit[-1].endswith("no pool actor, spot or exit is touched"))

    def test_deleting_a_pool_actor_fails(self):
        lay = layer()
        lay.add_override_delete(MAP, POOL_NPC)
        self.fails(lay, "deletes the pool actor 0000000000000050:00000000000000d1")

    def test_deleting_a_pool_actors_group_fails(self):
        lay = layer()
        lay.add_override_delete(MAP, GROUP)
        self.fails(lay, "deletes the pool actor 0000000000000050:00000000000000d5")

    def test_deleting_what_our_brick_names_fails(self):
        lay = layer()
        lay.add_override_delete(MAP, SEQUENCE)
        self.fails(lay, "fr_override_test's")

    def test_deleting_something_else_passes(self):
        lay = layer()
        lay.add_override_delete(MAP, OTHER_NPC)
        _, audit = run(lay)
        self.assertIn("layer: mission_test_layer deletes 1 in 0000000000000050", audit)

    def test_switching_a_pool_actor_off_fails(self):
        lay = layer()
        lay.temp["propertyOverrides"].append({"propertyOwner": be.ext_ref(0, POOL_NPC),
                                              "propertyValue": prop("m_bStartEnabled", False, "bool")})
        self.fails(lay, "switches the pool actor 0000000000000050:00000000000000d1 off")

    def test_another_override_on_a_pool_actor_is_noted(self):
        lay = layer()
        lay.temp["propertyOverrides"].append({"propertyOwner": be.ext_ref(0, POOL_NPC),
                                              "propertyValue": prop("m_sActorName", "Renamed", "ZString")})
        _, audit = run(lay)
        self.assertTrue(any("sets m_sActorName of the pool actor" in line for line in audit))

    def test_a_prop_on_a_spot_fails(self):
        self.fails(layer(chair=(10.5, 10.5, 0.0)), "its prop")

    def test_an_act_on_an_exit_fails(self):
        self.fails(layer(act=(30.3, 30.0, 0.0)), "its act")

    def test_a_prop_on_another_floor_passes(self):
        run(layer(chair=(10.5, 10.5, 5.0)))

    def test_a_listed_never_target_must_be_one_of_its_npcs(self):
        run(layer(), Spec(never=ARGUS))
        self.fails(layer(), "is not one of its NPCs", Spec(never=0xF0))


class FloorLeftOf:
    """A stand-in for navp.NavMesh: floor (island 0) wherever x < edge; snap finds it in rings of step."""

    class Area:
        island = 0

    def __init__(self, edge):
        self.edge = edge

    def snap(self, p, min_clear=0.6, radius=6.0, step=0.25, up=1.5, down=1.5, ok=None):
        d = max(0.0, p[0] - self.edge)
        r = math.ceil(round(d / step, 6)) * step
        if r > radius + 1e-9:
            return None
        return (self.edge - 0.01, p[1], p[2]), self.Area(), 1.0, r


class FloorOnlyLeftOfX100:
    """A stand-in for placement.Placement: navmesh floor wherever x < 100, on the start's island."""
    checked = True
    mesh = FloorLeftOf(100.0)
    home_island = 0


class OwnSpec:
    NAME, DISPLAY, SPAWN_TARGETS = "own", "The Own", SPAWN_TARGETS


GUARD, GUARD_ROLE, GUARD_ACT, SLEEPER, POOLED = 0xF1, 0xF2, 0xF3, 0xF4, 0xF5


def own_brick(act=(20.0, 20.0, 0.0), sleeper=(150.0, 0.0, 0.0), pooled=(5.0, 5.0, 0.0)):
    """Our brick: a start-enabled guard with one act (through his Role), a start-disabled NPC out of the pool and a
    start-disabled one the pool names."""
    off = [prop("m_bStartEnabled", False, "bool")]
    return make("fr_override_own", [
        (ROOT, "Scene", 0x10, [], None),
        (GUARD, "Guard", 0x11, placed(10.0, 10.0, 0.0) + [prop("m_sActorName", "Guard", "ZString")], None),
        (GUARD_ROLE, "Role", 0x10, [prop("m_rActorProvider", be.local_ref(1))], None),
        (GUARD_ACT, "Act", 0x14, placed(*act) + [prop("m_pActor", be.local_ref(2))], None),
        (SLEEPER, "Sleeper", 0x11, placed(*sleeper) + off, None),
        (POOLED, "Pooled", 0x11, placed(*pooled) + off, None),
        (SPAWN_TARGETS, "Helper_Evergreen_Spawn_Targets", 0x10,
         [prop("m_aActors", [be.local_ref(5)], "TArray<SEntityTemplateReference>")], None),
    ], [MAP])


class OwnNpcsTest(unittest.TestCase):
    """build_bricks.check_own_npcs (The Mutiny: Freelancer's guards inside the flashback's cliffs and rocks)."""

    def run_check(self, b, spec=None, base=FloorLeftOf(100.0), props=lambda places: {}):
        audit = []
        bb.check_own_npcs(spec or OwnSpec, [b], TYPES, FloorOnlyLeftOfX100(), audit, base, props)
        return audit

    def fails(self, b, text, **kw):
        with self.assertRaises(SystemExit) as e:
            self.run_check(b, **kw)
        self.assertIn(text, str(e.exception))
        return str(e.exception)

    def test_npcs_on_floor_pass_and_a_sleeper_out_of_the_pool_is_only_counted(self):
        audit = self.run_check(own_brick())
        self.assertEqual(audit[-1], "npcs: fr_override_own: 2 NPCs that start enabled or are in the pool stand and "
                                    "play every act on The Own's navmesh (3 places, the farthest passing 0.00 m from "
                                    "its floor); 1 start disabled out of the pool (never spawned)")
        self.assertEqual(len(audit), 4)  # a line per place

    def test_an_act_past_the_tolerance_fails_where_the_base_navmesh_has_floor(self):
        self.fails(own_brick(act=(101.0, 20.0, 0.0)), "ground the variant blocks off", base=FloorLeftOf(110.0))

    def test_a_vanilla_post_off_both_navmeshes_passes_up_to_the_kept_floor(self):
        audit = self.run_check(own_brick(act=(101.0, 20.0, 0.0)), base=FloorLeftOf(100.0))
        self.assertIn("The Own's floor 1.00 m, the base navmesh's 1.00 m", "\n".join(audit))
        # ... only when the base navmesh is about as far: 0.25 m nearer is still the same post, 0.3 m is not
        self.run_check(own_brick(act=(101.0, 20.0, 0.0)), base=FloorLeftOf(100.25))
        self.fails(own_brick(act=(101.0, 20.0, 0.0)), "at most 0.50 m, or within 0.25 m of the base navmesh's 0.70 m",
                   base=FloorLeftOf(100.3))

    def test_without_the_base_navmesh_the_tolerance_is_strict(self):
        self.run_check(own_brick(act=(100.5, 20.0, 0.0)), base=None)
        self.fails(own_brick(act=(100.6, 20.0, 0.0)), "no vanilla post allowance", base=None)
        audit = self.run_check(own_brick(), base=None, props=None)
        self.assertTrue(any("NOTE: the base map's Freelancer navmesh is not read" in a for a in audit))
        self.assertTrue(any("NOTE: the NPCs' places are not checked against The Own's solid props" in a for a in audit))

    def test_a_small_step_off_ground_the_base_navmesh_has_passes_a_bigger_one_fails(self):
        self.run_check(own_brick(act=(100.25, 20.0, 0.0)), base=FloorLeftOf(110.0))
        self.fails(own_brick(act=(100.3, 20.0, 0.0)), "the variant's floor is 0.30 m away: ground the variant blocks "
                                                       "off", base=FloorLeftOf(110.0))

    def test_a_prop_of_the_variant_on_a_place_fails(self):
        def props(places):
            return {d: ["a rock 0.2 m away"] for d, q in places if q == (20.0, 20.0, 0.0)}
        self.fails(own_brick(), "\"Guard\" act 00000000000000f3 Act (20.00, 20.00, 0.00): The Own's floor 0.00 m, the base "
                                "navmesh's 0.00 m: the variant's solid content on it: a rock 0.2 m away", props=props)

    def test_an_allowance_passes_exactly_its_failing_place(self):
        class Allowed(OwnSpec):
            OWN_NPC_ALLOWANCES = {(GUARD, GUARD_ACT): "looked at in game"}
        audit = self.run_check(own_brick(act=(120.0, 20.0, 0.0)), spec=Allowed)
        self.assertTrue(any(a.startswith("npcs: ALLOWED ") and a.endswith("(OWN_NPC_ALLOWANCES: looked at in game)")
                            for a in audit))
        self.fails(own_brick(), "OWN_NPC_ALLOWANCES (00000000000000f1, 00000000000000f3) names no failing place",
                   spec=Allowed)

    def test_every_failing_place_is_listed(self):
        msg = self.fails(own_brick(act=(120.0, 20.0, 0.0), pooled=(130.0, 5.0, 0.0)), "2 NPC places fail")
        self.assertIn("\"Guard\" act", msg)
        self.assertIn("\"None\" start", msg)

    def test_every_full_variant_has_both_navmeshes_and_freelancers_scene_for_the_check(self):
        full = [s for s in bb.VARIANTS if not getattr(s, "LAYER_OF", None) and not getattr(s, "FIX_PATH", None)]
        self.assertEqual(sorted(s.NAME for s in full),
                         ["author", "icon", "landslide", "marrakesh", "mutiny", "patientzero"])
        for s in full:
            self.assertFalse(hasattr(s, "OWN_NPCS_ON_FLOOR"), s.NAME)  # always on, no opt-in
            self.assertIn(s.FREELANCER_SCENE, [h for h, _ in s.FINGERPRINTS], s.NAME)
            self.assertTrue(getattr(s, "NAVMESH", None) or getattr(s, "CRATE_NAVMESH", None), s.NAME)
            self.assertTrue(s.FREELANCER_NAVMESH, s.NAME)
            # an allowance only for an NPC kept in the pool (one that fails otherwise leaves the pool or the map)
            for npc, _ in getattr(s, "OWN_NPC_ALLOWANCES", {}):
                self.assertIn(npc, s.KEEP_LOCAL_TARGETS, s.NAME)
        import mutiny_spec as m
        self.assertEqual(m.FREELANCER_SCENE, m.SCENE_ROCKY_MILD_POKER[0])
        self.assertIn(m.FREELANCER_SCENE, [h for h, _ in m.FINGERPRINTS])
        self.assertIn((m.FREELANCER_NAVMESH[0],), m.READS)
        # the two militia guards in the west rocks and by the warehouse walls go, each after his drama group
        ids = [eid for eid, _ in m.DELETE_OVERRIDE]
        for group, guard in ((0xEDFB087A1B6C415E, 0xA5257862F8F59893), (0x36952D2EA5F2D3C0, 0xA57C7DBCAC354B44)):
            self.assertLess(ids.index(group), ids.index(guard))

    def test_own_npc_problem(self):
        p = bb.own_npc_problem
        self.assertIsNone(p(0.0, 0.0))
        self.assertIsNone(p(0.5, None))  # the tolerance
        self.assertIsNone(p(1.2, None))  # a seat off both navmeshes
        self.assertIn("blocks off", p(0.35, 0.0))
        self.assertIsNone(p(0.25, 0.0))
        self.assertIn("no navmesh floor", p(None, 0.0))
        self.assertIn("no navmesh floor", p(None, None))
        self.assertIn("solid content", p(0.0, 0.0, ["a rock"]))
        self.assertIsNone(p(0.9, 0.9))  # a vanilla post
        self.assertIn("no vanilla post allowance", p(0.9, "unread"))

    def test_an_act_off_the_navmesh_fails(self):
        with self.assertRaises(SystemExit) as e:
            self.run_check(own_brick(act=(120.0, 20.0, 0.0)))
        self.assertIn("\"Guard\" act", str(e.exception))

    def test_a_pool_actor_off_the_navmesh_fails_though_start_disabled(self):
        with self.assertRaises(SystemExit) as e:
            self.run_check(own_brick(pooled=(130.0, 5.0, 0.0)))
        self.assertIn("\"None\" start", str(e.exception))

    def test_without_the_variants_navmesh_nothing_is_checked(self):
        class Unchecked(FloorOnlyLeftOfX100):
            checked = False
        audit = []
        bb.check_own_npcs(OwnSpec, [own_brick(act=(120.0, 20.0, 0.0))], TYPES, Unchecked(), audit)
        bb.check_own_npcs(OwnSpec, [own_brick(act=(120.0, 20.0, 0.0))], TYPES, None, audit)
        self.assertEqual(audit, [])

    def test_the_mutiny_keeps_mahika_lodi_and_drops_jayant_kannan(self):
        import mutiny_spec as m
        self.assertIn(0x22F9317A98A81A7D, m.KEEP_LOCAL_TARGETS)
        self.assertEqual(list(m.OWN_NPC_ALLOWANCES), [(0x22F9317A98A81A7D, 0xB9C1FF601FC42F83)])
        self.assertIn(0x5DBAA1743A3BD2D0, m.DROP_LOCAL_TARGETS)
        self.assertEqual(len(m.KEEP_LOCAL_TARGETS) + len(m.POOL_ADDITIONS), m.POOL_SIZE)


if __name__ == "__main__":
    unittest.main()
