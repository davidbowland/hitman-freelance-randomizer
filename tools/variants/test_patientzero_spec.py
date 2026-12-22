#!/usr/bin/env python3
"""Self-test of the full Patient Zero's spec (tools/variants/patientzero_spec.py) without game data: its resource ids
against the path formula, its tables' shape (the 42 slots, the story switch loaded by our override, the
starts):
python3 -I tools/variants/test_patientzero_spec.py (build_bricks.py checks the tables against the bricks)"""
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ next to the tools
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import build_bricks as bb  # noqa: E402
import gen_package_inc as gp  # noqa: E402
import patientzero_spec as spec  # noqa: E402


class PatientZeroSpec(unittest.TestCase):
    def test_new_ids_follow_the_path_formula(self):
        self.assertEqual(gp.rid("[%s].pc_entitytype" % spec.MISSION_PATH), spec.MISSION_IDS[0])
        self.assertEqual(gp.rid("[%s].pc_entityblueprint" % spec.MISSION_PATH), spec.MISSION_IDS[1])
        self.assertEqual(gp.rid("[%s].pc_entitytype" % spec.OVERRIDE_PATH), spec.OVERRIDE_IDS[0])
        self.assertEqual(gp.rid("[%s].pc_entityblueprint" % spec.OVERRIDE_PATH), spec.OVERRIDE_IDS[1])

    def test_vanilla_ids_follow_the_path_formula(self):
        self.assertEqual(gp.rid("[%s].pc_entitytemplate" % spec.SCENE_PATH), spec.SCENE)
        for (temp, tblu), name in zip((spec.SRC_MISSION, spec.SRC_OVERRIDE), spec.SRC_NAMES):
            self.assertEqual(gp.rid("[%s%s.brick].pc_entitytype" % (spec.HOKKAIDO, name)), temp)
            self.assertEqual(gp.rid("[%s%s.brick].pc_entityblueprint" % (spec.HOKKAIDO, name)), tblu)
        self.assertEqual(gp.rid("[%smission_flu.brick].pc_entitytype" % spec.HOKKAIDO), spec.MISSION_FLU[0])
        self.assertEqual(gp.rid("[%s_scene_flu.navp].pc_navp" % spec.HOKKAIDO), spec.NAVMESH[0])

    def test_never_targets_are_never_in_the_pool(self):
        self.assertEqual(sorted(spec.NEVER_IN_POOL), sorted(e for e, _, _ in spec.NEVER_TARGETS))

    def test_pool_shape(self):
        # The 42 slots: the dedicated targets, the kept hotel actors and the outbreak's people; at least a third the
        # outbreak's own; none listed twice, none a never-target.
        kept = len(spec.KEEP_LOCAL_TARGETS) + len(spec.KEEP_SCENE_TARGETS)
        self.assertEqual(kept + len(spec.POOL_ADDITIONS), spec.POOL_SIZE)
        outbreak = [a for a in spec.POOL_ADDITIONS if a[0] == "base"]
        self.assertGreaterEqual(len(outbreak) * 3, spec.POOL_SIZE)
        ids = spec.KEEP_LOCAL_TARGETS + [e for _, e in spec.KEEP_SCENE_TARGETS] + [a[1] for a in spec.POOL_ADDITIONS]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertFalse(set(ids) & set(spec.NEVER_IN_POOL))
        self.assertEqual(set(spec.KEEP_SCENE_NAMES), {e for _, e in spec.KEEP_SCENE_TARGETS})
        for key, _ in spec.KEEP_SCENE_TARGETS:
            self.assertIn(key, spec.POOL_BRICKS)

    def test_story_switch(self):
        # IOI's Contracts-mode switch is loaded by our override, not appended to the contract: the swap stays one
        # brick (the package's tables and the mod's swap expect that).
        pair, _ = spec.STORY_SWITCH
        self.assertEqual(pair, spec.CONTRACTCREATION_FLU)
        self.assertIn(pair[0], spec.OVERRIDE_SCENES)
        self.assertNotIn(pair[0], spec.MISSION_SCENES)
        prints = {h for h, _ in spec.FINGERPRINTS}
        self.assertIn(spec.CONTRACTCREATION_FLU[0], prints)
        self.assertIn(spec.OVERRIDE_CONSTANTJEFF[0], prints)
        self.assertEqual(gp.rid("[%scontractcreation_flu.brick].pc_entitytype" % spec.HOKKAIDO), pair[0])

    def test_starts_and_raised_spots(self):
        self.assertIn(spec.MISSION_FLU[0], spec.HERO_SPAWN_REQUIRED)
        for _, (below, why) in spec.KEPT_RAISED.items():
            self.assertLessEqual(below, 2.0)
            self.assertTrue(why)

    def test_property_overrides_name_our_overrides_external_scenes(self):
        for ov in spec.PROPERTY_OVERRIDES:
            for scene in (ov["owner"][0], ov["value"][0]):
                self.assertIn(scene, spec.OVERRIDE_SCENES)

    def test_apply_property_overrides(self):
        # On a synthetic owner brick: the old value is checked, the override lands on our copy.
        import brick_edit as be
        import test_brick_edit as tbe
        own, ours, loc = 0x00BB, tbe.sample(), 0x00AA
        src = tbe.sample()  # its Keeper (0x33) m_rTarget names its local Sibling (0x44)

        class Spec:
            PROPERTY_OVERRIDES = [{"owner": (own, 0x33, "Keeper"), "property": "m_rTarget",
                                   "type": "SEntityTemplateReference", "was": (own, 0x44, "Sibling"),
                                   "value": (loc, 0x76, "Ninja"), "why": "test"}]
        audit = []
        bb.apply_property_overrides(Spec, ours, lambda h: src if h == own else None, audit)
        p = ours.temp["propertyOverrides"][-1]
        self.assertEqual(p["propertyOwner"], be.ext_ref(ours.scene_index(own), 0x33))
        self.assertEqual(p["propertyValue"]["value"]["$val"], be.ext_ref(ours.scene_index(loc), 0x76))
        self.assertIn("not checked", audit[-1])
        Spec.PROPERTY_OVERRIDES[0]["was"] = (own, 0x22, "Leaf")
        with self.assertRaises(SystemExit):
            bb.apply_property_overrides(Spec, tbe.sample(), lambda h: src if h == own else None, [])

    def test_fingerprints(self):
        hashes = [h for h, _ in spec.FINGERPRINTS]
        self.assertEqual(len(hashes), len(set(hashes)))
        self.assertNotIn(spec.MISSION_IDS[0], hashes)

    def test_the_navmesh_is_fingerprinted(self):
        # The spot moves need the outbreak's navmesh.
        self.assertIn(spec.NAVMESH[0], [h for h, _ in spec.FINGERPRINTS])


if __name__ == "__main__":
    unittest.main()
