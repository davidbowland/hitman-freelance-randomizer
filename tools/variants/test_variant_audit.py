#!/usr/bin/env python3
"""Self-test of variant_audit.py (the clash audit of every map variant): reading Variants.cpp and FullVariant.cpp,
and its checks beyond scene_audit's (left in place, on the set, Freelancer's references and exits into what an
option deletes), on small synthetic bricks (no game data):
python3 -I tools/variants/test_variant_audit.py"""
import os
import sys

sys.dont_write_bytecode = True
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import brick_edit as be  # noqa: E402
import scene_audit as sca  # noqa: E402
import variant_audit as va  # noqa: E402
from test_scene_props import ROOT, brick, matrix, prop  # noqa: E402

LOCB, OPTB, FLB, OFFB = 0x0B01, 0x0B02, 0x0B03, 0x0B04
PROP = {0x0E10: "[assembly:/_pro/environment/templates/props/x.template?/crate.entitytemplate].pc_entitytype"}
EXITS = {0x0E30: "[assembly:/_pro/design/setpieces/evergreen.template?/exit_evergreen_usekey.entitytemplate]"
                 ".pc_entitytype"}


def location():
    """A room at (10, 0, 5) with a truck at (0, 0, 0) in it, a car at (5, 0, 0) and an exit sequence whose track
    names the car."""
    return brick("location", [
        (ROOT, "Scene", None, []),
        (0x10, "Room", 0, [prop("m_mTransform", matrix(10.0, 0.0, 5.0), "SMatrix43")]),
        (0x11, "Truck", 1, [prop("m_eidParent", be.local_ref(1)), prop("m_mTransform", matrix(0, 0, 0), "SMatrix43")]),
        (0x12, "Car", 1, [prop("m_eidParent", be.local_ref(1)), prop("m_mTransform", matrix(5, 0, 0), "SMatrix43")]),
        (0x13, "Car_Exit", 0, []),
        (0x14, "EntityTrack_Car", 4, [prop("m_targetEntity", be.local_ref(3))]),
    ], [])


def option(deletes=()):
    """A tent 0.3 m from location's truck; it deletes what it is given."""
    return brick("option", [
        (ROOT, "Scene", None, []),
        (0x21, "Tent", 0, [prop("m_eidParent", be.ext_ref(0, 0x10)),
                           prop("m_mTransform", matrix(0.3, 0.0, 0.0), "SMatrix43")]),
    ], [LOCB], deletes=[be.ext_ref(0, e) for e in deletes])


def freelancer():
    """Freelancer's brick: a clue at the tent's place, a button starting location's Car_Exit, a reference to the car
    and a pool (m_aActors) naming it too."""
    b = brick("freelancer", [
        (ROOT, "Scene", None, []),
        (0x31, "Exit_Evergreen_PushButton_03", 0, [prop("m_mTransform", matrix(14.0, 1.0, 5.0), "SMatrix43")]),
        (0x32, "Setpiece_Clue", 0, [prop("m_eidParent", be.ext_ref(0, 0x10)),
                                    prop("m_mTransform", matrix(0.35, 0.0, 0.0), "SMatrix43")]),
        (0x33, "Watcher", 0, [prop("m_rTarget", be.ext_ref(0, 0x12))]),
        (0x34, "Pool", 0, [prop("m_aActors", [be.ext_ref(0, 0x12)], "TArray<SEntityTemplateReference>")]),
    ], [LOCB])
    b.tblu["pinConnectionOverrides"] = [{"fromEntity": be.local_ref(1), "toEntity": be.ext_ref(0, 0x13),
                                         "fromPinName": "Exit", "toPinName": "StartExitSequence"}]
    return b


class ParseVariants(unittest.TestCase):
    def test_every_map_option_and_full_version(self):
        maps, options, full = va.parse_variants(os.path.join(os.path.dirname(os.path.dirname(HERE)), "src", "core"))
        self.assertEqual(len(maps), 18)
        self.assertEqual(set(va.CHUNKS), set(maps) | set(va.NO_VARIANT_SCENES))
        # parse_scenes adds the maps with no variants (New York), with no options.
        scenes = va.parse_scenes(os.path.join(os.path.dirname(os.path.dirname(HERE)), "src", "core"))
        self.assertEqual(set(scenes), set(va.CHUNKS))
        self.assertEqual(scenes["New York"]["mild"][1], [])
        self.assertTrue(scenes["New York"]["mild"][0].endswith("scene_raccoon_mild_blackjack.entity"))
        for m in maps.values():
            for _, opts in m.values():
                for o in opts:
                    self.assertTrue(options[o]["bricks"], o)
        self.assertEqual(full["gluttony"], "gluttony")
        self.assertEqual(full["lighting_copperhead"], "icon")
        # Every spec is some option's full version, but the full Marrakesh night's: no option of its own (the plain
        # marrakesh_night was removed), only the full Entertainer's base, audited through it.
        self.assertNotIn("marrakesh", set(full.values()))
        self.assertNotIn("marrakesh_night", options)
        self.assertEqual(full["the_entertainer"], "entertainer")
        self.assertEqual(set(full.values()) | {"marrakesh"}, set(va.FULL_SPECS))
        # a parenthesis after the contract in its comment
        self.assertEqual(options["the_fugitive"]["contract"], "HOKKAIDO/ELUSIVE/THEFUGITIVE")
        self.assertNotIn("the_vector", options)  # removed: it loaded the Sniper Assassin mode
        self.assertNotIn("the_vector", maps["Colorado"]["mild"][1])
        self.assertEqual(options["the_rage"]["contract"], "CHONGQING/ELUSIVE/THERAGE")
        self.assertIsNone(options["gluttony"]["contract"])
        self.assertEqual([b[0] for b in options["the_splitter"]["bricks"]], ["scenario_lambic", "sound_lambic"])
        self.assertIn("the_guru", maps["Sapienza"]["hot"][1])
        self.assertNotIn("landslide", maps["Sapienza"]["hot"][1])
        # Ambrose Island: The Mutiny, a full version on mild only (its showdown row offers nothing).
        self.assertEqual(full["the_mutiny"], "mutiny")
        self.assertEqual(maps["Ambrose Island"]["mild"][1], ["the_mutiny"])
        self.assertEqual(maps["Ambrose Island"]["hot"][1], [])
        self.assertEqual(options["the_mutiny"]["contract"], "AMBROSE/ELUSIVE/THEMUTINY_ASSIGNMENT")


class Checks(unittest.TestCase):
    def test_left_in_place(self):
        loc, opt, fl = location(), option(), freelancer()
        ours = sca.Scene({LOCB: loc, FLB: fl, OPTB: opt})
        official = sca.Scene({LOCB: loc, OPTB: opt, OFFB: brick("official", [(ROOT, "Scene", None, [])], [LOCB],
                                                                  deletes=[be.ext_ref(0, 0x11)])})
        props = va.option_props(ours, PROP, {OPTB})
        clashes, notes = va.left_in_place(ours, official, PROP, props, {OPTB})
        self.assertEqual(len(clashes), 1)
        self.assertIn("Truck", clashes[0])
        self.assertIn("deleted by the official scene", clashes[0])
        # what the official scene keeps is no finding
        clashes, notes = va.left_in_place(ours, sca.Scene({LOCB: loc, OPTB: opt}), PROP, props, {OPTB})
        self.assertEqual(clashes + notes, [])

    def test_on_the_set(self):
        loc, opt, fl = location(), option(), freelancer()
        sc = sca.Scene({LOCB: loc, FLB: fl, OPTB: opt})
        names = dict(PROP)
        lines = va.on_the_set(sc, names, va.option_props(sc, names, {OPTB}), {FLB})
        self.assertTrue(any("Setpiece_Clue" in x and "Tent" in x for x in lines))

    def test_exit_whose_car_the_option_deletes(self):
        loc, fl = location(), freelancer()
        base = sca.Scene({LOCB: loc, FLB: fl})
        sc = sca.Scene({LOCB: loc, FLB: fl, OPTB: option(deletes=[0x12])})
        exits = va.broken_exits(sc, base, PROP, {FLB})
        self.assertEqual(len(exits), 1)
        self.assertIn("Exit_Evergreen_PushButton_03 starts", exits[0])
        self.assertIn("EntityTrack_Car m_targetEntity", exits[0])
        self.assertEqual(va.broken_exits(sca.Scene({LOCB: loc, FLB: fl, OPTB: option()}), base, PROP, {FLB}), [])
        named = va.dangling(sc, base, PROP, {FLB})
        self.assertEqual(len(named), 1)
        self.assertIn("Watcher m_rTarget", named[0])
        self.assertNotIn("m_aActors", named[0])  # the pool: the mod's variant check handles it

    def test_exit_the_option_deletes(self):
        def fl_with(button):
            # a key exit under a group of its own brick, logically under location's room too (another brick's
            # entity, as override_meyer's exits under scenario_fox's Exit locations); the button only when asked
            ents = [(ROOT, "Scene", None, []), (0x36, "Exits", 0, [])] + ([(0x31, "Exit_Evergreen_PushButton_03", 0, [
                prop("m_mTransform", matrix(14.0, 1.0, 5.0), "SMatrix43")])] if button else []) + [
                (0x35, "Exit_Evergreen_UseKey", 1, [prop("m_eidParent", be.ext_ref(0, 0x10)),
                                                    prop("m_mTransform", matrix(1.0, 0.0, 0.0), "SMatrix43")])]
            b = brick("freelancer", ents, [LOCB])
            b.temp_refs.append((0x1F, 0x0E30))  # both exits are exit_evergreen_* instances, whatever their names
            for e in b.temp["subEntities"][2:]:
                e["entityTypeResourceIndex"] = len(b.temp_refs) - 1
            return b, len(ents) - 1

        def deleting(*refs):
            return brick("option", [(ROOT, "Scene", None, [])], [LOCB, FLB], deletes=list(refs))
        loc = location()
        for button, left in ((True, "1 of Freelancer's 2 exits left)"), (False, "NO Freelancer exit")):
            fl, key = fl_with(button)
            fl.temp["subEntities"][key]["logicalParent"] = be.ext_ref(0, 0x10)
            base = va.Scene({LOCB: loc, FLB: fl})
            self.assertEqual(va.deleted_exits(va.Scene({LOCB: loc, FLB: fl, OPTB: option()}), base, {FLB}, EXITS),
                             [])
            # its logical parent in another brick deleted: the exit stays (as Lust's eight in game)
            self.assertEqual(va.deleted_exits(va.Scene({LOCB: loc, FLB: fl, OPTB: option(deletes=[0x10])}), base,
                                              {FLB}, EXITS), [])
            # the exit itself deleted
            lines = va.deleted_exits(va.Scene({LOCB: loc, FLB: fl, OPTB: deleting(be.ext_ref(1, 0x35))}), base,
                                     {FLB}, EXITS)
            self.assertEqual(len(lines), 1)
            self.assertIn("Exit_Evergreen_UseKey", lines[0])
            self.assertIn(left, lines[0])
            # its logical parent in its own brick deleted: it goes with it
            fl, key = fl_with(button)
            base = va.Scene({LOCB: loc, FLB: fl})
            lines = va.deleted_exits(va.Scene({LOCB: loc, FLB: fl, OPTB: deleting(be.ext_ref(1, 0x36))}), base,
                                     {FLB}, EXITS)
            self.assertEqual(len(lines), 1)
            self.assertIn("Exit_Evergreen_UseKey", lines[0])

    def test_exit_whose_sequence_the_option_deletes(self):
        loc, fl = location(), freelancer()
        fl.temp_refs.append((0x1F, 0x0E30))
        fl.temp["subEntities"][1]["entityTypeResourceIndex"] = len(fl.temp_refs) - 1
        base = va.Scene({LOCB: loc, FLB: fl})
        self.assertEqual(va.gone_sequences(va.Scene({LOCB: loc, FLB: fl, OPTB: option()}), base, {FLB}, EXITS), [])
        lines = va.gone_sequences(va.Scene({LOCB: loc, FLB: fl, OPTB: option(deletes=[0x13])}), base, {FLB}, EXITS)
        self.assertEqual(len(lines), 1)
        self.assertIn("Exit_Evergreen_PushButton_03 starts", lines[0])
        self.assertIn("Car_Exit", lines[0])
        self.assertIn("StartExitSequence", lines[0])

    def test_territory_by_name(self):
        b = brick("override", [(ROOT, "Scene", None, []), (0x41, "Other", 0, []),
                               (0x42, sca.TERRITORY_NAME, 0, [prop("availableStash01", be.local_ref(1))])], [])
        self.assertEqual(sca.territory_index(b), 2)

    def test_territory_by_numbered_name_or_type(self):
        # Isle of Sgail's override_whist names it Helper_Evergreen_CPD_TerritorySetupRandomizer_01
        b = brick("override", [(ROOT, "Scene", None, []), (0x41, "Other", 0, []),
                               (0x42, sca.TERRITORY_NAME + "_01", 0, [])], [])
        self.assertEqual(sca.territory_index(b), 2)
        # by its template, whatever its name
        b = brick("override", [(ROOT, "Scene", None, []), (0x41, "Other", 0, []), (0x42, "Renamed", 0, [])], [])
        b.temp_refs.append((0x1F, sca.TERRITORY_TYPE))
        b.temp["subEntities"][2]["entityTypeResourceIndex"] = len(b.temp_refs) - 1
        self.assertEqual(sca.territory_index(b), 2)
        with self.assertRaises(be.BrickError):
            sca.territory_index(brick("override", [(ROOT, "Scene", None, []), (0x41, "Other", 0, [])], []))


class Sealed(unittest.TestCase):
    def test_start_the_option_cuts_off(self):
        import navp
        sq = lambda x, y: [(x, y, 0), (x + 4, y, 0), (x + 4, y + 4, 0), (x, y + 4, 0)]  # noqa: E731
        # Freelancer's: three squares in a row, one island
        fl = navp.NavMesh(navp.build([(1, sq(0, 0), [None, 1, None, None]), (1, sq(4, 0), [None, 2, None, 0]),
                                      (1, sq(8, 0), [None, None, None, 1])]))
        # the option's: the first two, a gap, then the third on its own (walled off), and nothing at x 12+
        opt = navp.NavMesh(navp.build([(1, sq(0, 0), [None, 1, None, None]), (1, sq(4, 0), [None, None, None, 0]),
                                       (2, sq(8, 0), [None] * 4)]))
        places = [("start a", (2, 2, 0)), ("start b", (10, 2, 0)), ("exit c", (40, 2, 0)), ("stash d", (10, 2, 0)),
                  ("clue e (of safe f)", (11, 2, 0))]
        lines = va.sealed(places, fl, opt)
        self.assertEqual(len(lines), 1)
        self.assertIn("start b at (10.0, 2.0, 0.0): on the option's navmesh island 2", lines[0])
        gone = navp.NavMesh(navp.build([(1, sq(0, 0), [None] * 4)]))
        lines = va.sealed(places, fl, gone)
        self.assertEqual(len(lines), 1)
        self.assertIn("start b at (10.0, 2.0, 0.0): floor", lines[0])
        # a stash, safe, supplier or mule spot, or a safe's clue, in the walled-off part: unreachable
        lines = va.sealed(places, fl, opt, va.SEALED_SPOTS)
        self.assertEqual(len(lines), 2)
        self.assertIn("stash d at (10.0, 2.0, 0.0): on the option's navmesh island 2", lines[0])
        self.assertIn("clue e (of safe f) at (11.0, 2.0, 0.0): on the option's navmesh island 2", lines[1])


class DeletedStarts(unittest.TestCase):
    def test_where_the_start_fix_puts_47(self):
        def spawns(b, idx):
            b.temp_refs.append((0x1F, sca.HERO_SPAWN_TYPE))
            for i in idx:
                b.temp["subEntities"][i]["entityTypeResourceIndex"] = len(b.temp_refs) - 1
            return b
        fl = spawns(brick("freelancer", [
            (ROOT, "Scene", None, []),
            (0x51, "Start_Bar", 0, [prop("m_mTransform", matrix(0, 0, 0), "SMatrix43")]),
            (0x52, "Start_Roof", 0, [prop("m_mTransform", matrix(50, 0, 0), "SMatrix43")])], []), [1, 2])
        opt = spawns(brick("option", [
            (ROOT, "Scene", None, []),
            (0x61, "Opt_Bar", 0, [prop("m_mTransform", matrix(1, 0, 0), "SMatrix43")]),
            (0x62, "Opt_Default", 0, [prop("m_mTransform", matrix(100, 0, 0), "SMatrix43"),
                                      prop("m_bDefaultHeroSpawn", True, "bool")])], [FLB],
            deletes=[be.ext_ref(0, 0x51), be.ext_ref(0, 0x52)]), [1, 2])
        sc = sca.Scene({FLB: fl, OPTB: opt})
        # not in the mod's KnownDeletedSpawns: the option's default spawn, wherever it is
        lines = va.deleted_starts(sc, {FLB}, {OPTB})
        self.assertEqual(len(lines), 2)
        self.assertIn("Start_Bar -> ", lines[0])
        self.assertIn("Opt_Default (default)", lines[0])
        self.assertIn("NOT where", lines[0])
        # a known deleted spawn: the kept spawn on its spot
        known = va.KNOWN_DELETED_SPAWNS
        va.KNOWN_DELETED_SPAWNS = {0x51}
        try:
            lines = va.deleted_starts(sc, {FLB}, {OPTB})
        finally:
            va.KNOWN_DELETED_SPAWNS = known
        self.assertIn("Opt_Bar, 1.0 m away (same spot)", lines[0])
        self.assertIn("Start_Roof -> ", lines[1])
        self.assertIn("Opt_Default", lines[1])


RULE_T, ZONE_T, BOX_T, NPC_T, ACT_T = 0x0E40, 0x0E41, 0x0E42, 0x0E43, 0x0E44
KINDS = dict(PROP)
KINDS.update({
    RULE_T: "[modules:/ztrespassingruleentity.class].pc_entitytype",
    ZONE_T: "[assembly:/templates/gameplay/disguise.template?/disguisezone.entitytemplate].pc_entitytype",
    BOX_T: "[assembly:/templates/gameplay/disguise.template?/disguisezonevolume.entitytemplate].pc_entitytype",
    NPC_T: "[assembly:/templates/gameplay/ai2/actors.template?/npcactor.entitytemplate].pc_entitytype",
    ACT_T: "[assembly:/_pro/design/actor/acts/mr.template?/act_mr_stand_pace_calm.entitytemplate].pc_entitytype"})


def typed(b, types):
    """Give b's entities {index: type hash} their types."""
    for i, t in types.items():
        b.temp_refs.append((0x1F, t))
        b.temp["subEntities"][i]["entityTypeResourceIndex"] = len(b.temp_refs) - 1
    return b


def rule_brick(name, deep=True, enabled=True, at=(0.0, 0.0, 1.5)):
    """A trespassing rule over a zone of one 4 x 4 x 3 m box centered at `at` (its floor at at's z - 1.5)."""
    return typed(brick(name, [
        (ROOT, "Scene", None, []),
        (0x71, "Rule", 0, [prop("m_bDeepTrespassing", deep, "bool"),
                           prop("m_Zones", [be.local_ref(2)], "TArray<SEntityTemplateReference>")]),
        (0x72, "Bedroom zone", 0, [prop("m_Boxes", [be.local_ref(3)], "TArray<SEntityTemplateReference>")] +
         ([] if enabled else [prop("m_bEnabled", False, "bool")])),
        (0x73, "Bedroom box", 0, [prop("m_mTransform", matrix(*at), "SMatrix43"),
                                  prop("m_vGlobalSize", {"x": 4.0, "y": 4.0, "z": 3.0}, "SVector3")])], []),
        {1: RULE_T, 2: ZONE_T, 3: BOX_T})


SHAPE_T, PROF_T = 0x0E46, 0x0E47
KINDS[SHAPE_T] = "[assembly:/templates/gameplay/disguise.template?/disguisezonevolumeshape.entitytemplate].pc_entitytype"
KINDS[PROF_T] = "[assembly:/templates/gameplay/professions.template?/profession.entitytemplate].pc_entitytype"
# An L-shaped floor plan, 6 m along x and y, its inner corner at (3, 3): (4, 4) is outside it, (1, 5) inside.
L_SHAPE = [(0.0, 0.0), (6.0, 0.0), (6.0, 3.0), (3.0, 3.0), (3.0, 6.0), (0.0, 6.0)]


def polygon_brick(name, deep=False, at=(-3.0, -3.0, 60.0), height=15.0, order=2, suit=False, json_keys=False,
                  enabled=True):
    """A trespassing rule over a zone with no boxes and one polygon volume (L_SHAPE, its base at `at`; height None:
    unset), as scenario_gecko's penthouse zones, with its allowed professions: a guard's, and 47's suit when asked.
    json_keys: the shape's unnamed properties keyed by their crc as an integer (ResourceTool's JSON), not "0x..."."""
    def key(crc):
        return crc if json_keys else "0x%08X" % crc
    shape = [prop("m_mTransform", matrix(*at), "SMatrix43"),
             prop(key(sca.SHAPE_POINTS), [{"x": x, "y": y, "z": 0.0} for x, y in L_SHAPE], "TArray<SVector3>")]
    if height is not None:
        shape.append(prop(key(sca.SHAPE_HEIGHT), height, "float32"))
    if order is not None:
        shape.append(prop(key(0xB9DE2CFC), order, "int32"))
    profs = [be.local_ref(4)] + ([be.local_ref(5)] if suit else [])
    return typed(brick(name, [
        (ROOT, "Scene", None, []),
        (0x71, "F456 Zone Rules 2", 0, [prop("m_bDeepTrespassing", deep, "bool"),
                                        prop("m_Zones", [be.local_ref(2)], "TArray<SEntityTemplateReference>"),
                                        prop("m_AllowedProfessions", profs, "TArray<SEntityTemplateReference>")]),
        (0x72, "F456 Penthouse 2", 0, [prop("m_VolumeShapes", [be.local_ref(3)], "TArray<SEntityTemplateReference>")] +
         ([] if enabled else [prop("m_bEnabled", False, "bool")])),
        (0x73, "DisguiseZoneVolumeShape", 0, shape),
        (0x74, "Prof_Golden_Guard_Penthouse", 0, []),
        (0x75, sca.SUIT_PROFESSION, 0, [])], []),
        {1: RULE_T, 2: ZONE_T, 3: SHAPE_T, 4: PROF_T, 5: PROF_T})


class Polygons(unittest.TestCase):
    def test_in_polygon(self):
        self.assertTrue(sca.in_polygon(1.0, 5.0, L_SHAPE))
        self.assertTrue(sca.in_polygon(5.0, 1.0, L_SHAPE))
        self.assertFalse(sca.in_polygon(4.0, 4.0, L_SHAPE))  # the notch
        self.assertFalse(sca.in_polygon(-0.1, 1.0, L_SHAPE))

    def test_zone_polygon_volume(self):
        for json_keys in (False, True):
            zones = sca.trespass_zones(va.Scene({OPTB: polygon_brick("gecko", json_keys=json_keys)}), KINDS, {OPTB})
            self.assertEqual(len(zones), 1)
            (name, w, shape), = zones[0][4]
            self.assertEqual(shape, sca.ZonePolygon(tuple(L_SHAPE), 15.0, 2))
            self.assertEqual(zones[0].allowed, ("Prof_Golden_Guard_Penthouse",))
            self.assertFalse(zones[0].suit)
            # inside in plan, from its base (and VOLUME_DZ_LOW under it) to its height above it
            for q, inside in (((-2.0, 2.0, 62.2), True), ((1.0, 1.0, 60.0), False), ((-2.0, 2.0, 59.75), True),
                              ((-2.0, 2.0, 59.5), False), ((-2.0, 2.0, 74.9), True), ((-2.0, 2.0, 75.2), False)):
                hits = sca.zones_at(q, zones)
                self.assertEqual(bool(hits), inside, q)
                if hits:
                    self.assertEqual(hits[0][3], "F456 Penthouse 2")
                    self.assertEqual(hits[0][4], ["DisguiseZoneVolumeShape (polygon)"])
                    self.assertEqual(hits[0].allowed, ("Prof_Golden_Guard_Penthouse",))
        # the polygon in the shape's own frame: turned 90 degrees, the notch is elsewhere
        zones = sca.trespass_zones(va.Scene({OPTB: polygon_brick("gecko", at=(0.0, 0.0, 0.0))}), KINDS, {OPTB})
        self.assertTrue(sca.zones_at((1.0, 5.0, 0.0), zones))
        b = polygon_brick("gecko", at=(0.0, 0.0, 0.0))
        b.temp["subEntities"][3]["propertyValues"][0]["value"]["$val"] = matrix(0.0, 0.0, 0.0, 90.0)
        zones = sca.trespass_zones(va.Scene({OPTB: b}), KINDS, {OPTB})
        self.assertFalse(sca.zones_at((1.0, 5.0, 0.0), zones))
        self.assertTrue(sca.zones_at((-1.0, 5.0, 0.0), zones))

    def test_unset_height_and_order(self):
        zones = sca.trespass_zones(va.Scene({OPTB: polygon_brick("gecko", height=None, order=None, at=(0, 0, 0))}),
                                  KINDS, {OPTB})
        self.assertEqual(zones[0][4][0][2].height, sca.SHAPE_DEFAULT_HEIGHT)
        self.assertIsNone(zones[0][4][0][2].order)
        self.assertTrue(sca.zones_at((1.0, 1.0, 1.4), zones))
        self.assertFalse(sca.zones_at((1.0, 1.0, 1.6), zones))

    def test_dubai_bodyguard_spot(self):
        """scenario_gecko's "F456 Penthouse 2" (a polygon zone only) holds Setpiece_Hips_Stand_Bodyguard's hero point:
        guards saw 47 there in his suit (in game, 2026-12-02). Its shape's points as the game has them."""
        pts = [(-12.0, -37.0), (2.0, -37.0), (2.0, -20.0), (-12.0, -20.0)]
        b = polygon_brick("gecko", at=(0.0, 0.0, 61.0))
        b.temp["subEntities"][3]["propertyValues"][1]["value"]["$val"] = [{"x": x, "y": y, "z": 0.0} for x, y in pts]
        zones = sca.trespass_zones(va.Scene({OPTB: b}), KINDS, {OPTB})
        hits = sca.zones_at((-15.54 + 4.0, -31.49, 62.20), zones)
        self.assertEqual([z[3] for z in hits], ["F456 Penthouse 2"])
        # the start-company check reads the polygons too: an NPC 6 m off in it is on the start
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(6.0, 0, 0)),
                       OFFB: polygon_brick("rule", at=(-1.0, -1.0, 0.0))})
        problems = sca.start_company_check(sc, KINDS)[1]
        self.assertEqual(len(problems), 1)
        self.assertIn("in a trespassing area \"F456 Penthouse 2\"", problems[0])


class Trespassing(unittest.TestCase):
    PLACES = [("start fl House", (0.5, 0.5, 0.0)), ("start fl Garden", (10.0, 0.0, 0.0)),
              ("safe fl Safe08", (-1.0, 1.0, 0.0)), ("clue fl Documents", (0.0, 0.0, 0.5))]

    def test_start_in_the_options_hostile_area_is_a_note(self):
        opt = rule_brick("option")
        sc = va.Scene({OPTB: opt})
        clashes, notes = va.zone_findings(self.PLACES, va.trespass_zones(sc, KINDS, {OPTB}), [])
        # trespassing alone never fails a start (Freelancer starts 47 in such places): a note, as is a safe in it
        self.assertEqual(clashes, [])
        self.assertEqual(len(notes), 2)
        self.assertIn("start fl House at (0.50, 0.50, 0.00): inside a HOSTILE (deep trespassing) area "
                      "\"Bedroom zone\" (Bedroom box)", notes[0])
        self.assertIn("under Freelancer: no trespassing area", notes[0])
        self.assertIn("safe fl Safe08", notes[1])

    def test_trespassing_off_at_load_and_freelancers_own(self):
        sc = va.Scene({OPTB: rule_brick("option", deep=False)})
        base = va.Scene({FLB: rule_brick("freelancer", deep=False)})
        clashes, notes = va.zone_findings(self.PLACES, va.trespass_zones(sc, KINDS, {OPTB}),
                                          va.trespass_zones(base, KINDS, {FLB}))
        self.assertEqual(clashes, [])
        self.assertIn("inside a trespassing area", notes[0])
        self.assertIn("under Freelancer: Bedroom zone", notes[0])
        sc = va.Scene({OPTB: rule_brick("option", enabled=False)})
        clashes, notes = va.zone_findings(self.PLACES, va.trespass_zones(sc, KINDS, {OPTB}), [])
        self.assertEqual(clashes, [])
        self.assertTrue(any("start fl House" in x and "(off at load)" in x for x in notes))
        # the rule's area elsewhere: nothing
        sc = va.Scene({OPTB: rule_brick("option", at=(30.0, 0.0, 1.5))})
        self.assertEqual(va.zone_findings(self.PLACES, va.trespass_zones(sc, KINDS, {OPTB}), []), ([], []))


SPAWN_T = sca.HERO_SPAWN_TYPE
KINDS[SPAWN_T] = "[assembly:/_pro/design/setpieces/herospawn.template?/herospawn.entitytemplate].pc_entitytype"
ROLE_T = 0x0E45
KINDS[ROLE_T] = "[assembly:/_pro/design/actor/spsystem.template?/role.entitytemplate].pc_entitytype"


def starts_brick(name, hidden=False):
    """Freelancer's starts: House at (0, 0, 0) (hidden when asked) and Garden at (20, 0, 0)."""
    return typed(brick(name, [
        (ROOT, "Scene", None, []),
        (0x61, "House_HeroSpawn", 0, [prop("m_mTransform", matrix(0.0, 0.0, 0.0), "SMatrix43")] +
         ([prop("m_bHide", True, "bool")] if hidden else [])),
        (0x62, "Garden_HeroSpawn", 0, [prop("m_mTransform", matrix(20.0, 0.0, 0.0), "SMatrix43")])], []),
        {1: SPAWN_T, 2: SPAWN_T})


def npc_brick(name, npc_at=(5.0, 0.0, 0.0), act_at=(0.9, 0.0, 0.0), enabled=True, through_role=True):
    """An NPC (up at load unless asked) and its smoking act, played through a Role naming it in m_aActors (as
    mission_copperhead's do) or straight by m_pActor; an act nobody plays 0.5 m from the House start; an NPC upstairs
    over the House start."""
    actor = be.local_ref(3) if through_role else be.local_ref(1)
    return typed(brick(name, [
        (ROOT, "Scene", None, []),
        (0x81, "CHAR_Smoker", 0, [prop("m_mTransform", matrix(*npc_at), "SMatrix43"),
                                  prop("m_sActorName", "Doroteo", "ZString")] +
         ([] if enabled else [prop("m_bStartEnabled", False, "bool")])),
        (0x82, "Act_Smoke", 0, [prop("m_mTransform", matrix(*act_at), "SMatrix43"), prop("m_pActor", actor)]),
        (0x83, "Role_Smoker", 0, [prop("m_aActors", [be.local_ref(1)], "TArray<SEntityTemplateReference>")]),
        (0x84, "Act_Nobody", 0, [prop("m_mTransform", matrix(0.5, 0.0, 0.0), "SMatrix43")]),
        (0x85, "CHAR_Upstairs", 0, [prop("m_mTransform", matrix(0.3, 0.0, 3.0), "SMatrix43")])], []),
        {1: NPC_T, 2: ACT_T, 3: ROLE_T, 4: ACT_T, 5: NPC_T})


class Company(unittest.TestCase):
    def test_npcs_act_by_a_hidden_start(self):
        for role in (True, False):
            sc = sca.Scene({FLB: starts_brick("fl", hidden=True), OPTB: npc_brick("opt", through_role=role)})
            lines, problems, used = sca.start_company_check(sc, KINDS)
            self.assertEqual(len(problems), 1, problems)
            # the hidden start counts (the game may still pick it); the NPC by its act (0.9 m), not its start (5 m);
            # an act nobody plays and an NPC a floor up do not count
            self.assertIn("start 0000000000000B03 0000000000000061 House_HeroSpawn (hidden) at (0.00, 0.00, 0.00): NPC 0000000000000B02 "
                          "0000000000000081 CHAR_Smoker \"Doroteo\" act 0000000000000082 Act_Smoke at (0.90, 0.00, "
                          "0.00), 0.90 m (within 3.0 m)", problems[0])
            self.assertIn("2 starts (1 hidden) against 2 NPCs up at load or pooled", lines[-1])

    def test_start_disabled_npc_only_when_pooled(self):
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", enabled=False)})
        self.assertEqual(sca.start_company_check(sc, KINDS)[1], [])
        self.assertEqual(len(sca.start_company_check(sc, KINDS, pooled={(OPTB, 1)})[1]), 1)

    def test_wider_in_a_trespassing_area_and_trespass_alone_passes(self):
        far = dict(npc_at=(30.0, 0.0, 0.0), act_at=(6.0, 0.0, 0.0))
        # 6 m away: passes outside a trespassing area...
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", **far)})
        self.assertEqual(sca.start_company_check(sc, KINDS)[1], [])
        # ... fails inside one (START_TRESPASS_NPC_M) ...
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", **far), OFFB: rule_brick("rule")})
        problems = sca.start_company_check(sc, KINDS)[1]
        self.assertEqual(len(problems), 1)
        self.assertIn("in a HOSTILE area \"Bedroom zone\"", problems[0])
        self.assertIn("6.00 m (within 8.0 m, trespassing)", problems[0])
        # ... not when the area is off at load, nor 9 m away; and a trespassing area with nobody near passes
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", **far),
                        OFFB: rule_brick("rule", enabled=False)})
        self.assertEqual(sca.start_company_check(sc, KINDS)[1], [])
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(9.0, 0, 0)),
                       OFFB: rule_brick("rule")})
        self.assertEqual(sca.start_company_check(sc, KINDS)[1], [])

    def test_allowances_and_freelancers_own(self):
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt")})
        lines, problems, used = sca.start_company_check(sc, KINDS, allowances={(0x61, 0x81): "looked at"})
        self.assertEqual(problems, [])
        self.assertEqual(used, {(0x61, 0x81)})
        self.assertTrue(any(x.startswith("starts: ALLOWED ") and "looked at" in x for x in lines))
        # an allowance that names no finding stops the build (unless the caller checks several scenes)
        _, problems, _ = sca.start_company_check(sc, KINDS, allowances={(0x62, 0x81): "stale"})
        self.assertEqual(len(problems), 2)
        self.assertIn("START_COMPANY_ALLOWANCES (0000000000000062, 0000000000000081) names no start", problems[1])
        self.assertEqual(len(sca.start_company_check(sc, KINDS, allowances={(0x62, 0x81): "x"}, unused=False)[1]), 1)
        # what Freelancer's own scene has too is a note (an appended option's check: va.start_company)
        clashes, notes = va.start_company(sc, KINDS, sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt")}))
        self.assertEqual(clashes, [])
        self.assertTrue(any("as under Freelancer" in x for x in notes))
        clashes, _ = va.start_company(sc, KINDS, sca.Scene({FLB: starts_brick("fl")}))
        self.assertEqual(len(clashes), 1)

    def test_the_builds_check_stops_and_takes_the_pool(self):
        """build_bricks.check_start_company: a finding stops the build; the pool (pool_keys) brings a start-disabled
        NPC in."""
        import build_bricks as bb
        mission = typed(brick("mission", [(ROOT, "Scene", None, []),
                                          (0x91, "Targets", 0, [prop("m_aActors", [be.ext_ref(0, 0x81)],
                                                                     "TArray<SEntityTemplateReference>")])], [OPTB]),
                        {})
        sc = sca.Scene({FLB: starts_brick("fl"), OPTB: npc_brick("opt", enabled=False), 0x0B05: mission})
        pool = bb.pool_keys(sc, 0x0B05, 0x91)
        self.assertEqual(pool, {(OPTB, 1)})
        audit = []
        bb.check_start_company("t", "T", sc, KINDS, set(), {}, audit)  # not pooled: start disabled, never there
        with self.assertRaises(SystemExit) as e:
            bb.check_start_company("t", "T", sc, KINDS, pool, {}, audit)
        self.assertIn("T: 1 starts with an NPC on them", str(e.exception))
        audit = []
        bb.check_start_company("t", "T", sc, KINDS, pool, {(0x61, 0x81): "kept"}, audit)
        self.assertTrue(any("ALLOWED" in x for x in audit))


class Extent(unittest.TestCase):
    def content(self, yaw=0.0):
        """A fridge whose model runs 0 to 1.0 m along its x and 0 to 0.7 m along its y from its origin (a corner), and
        a safe 0.91 m from the origin, inside it; a start 1.4 m off, outside it."""
        opt = brick("option", [(ROOT, "Scene", None, []),
                               (0x91, "Kitchen_Fridge", 0, [prop("m_mTransform", matrix(0.0, 0.0, 0.0, yaw),
                                                                 "SMatrix43")])], [])
        sc = va.Scene({OPTB: opt})
        return sc, [(OPTB, 1, "prop", PROP[0x0E10], (0.0, 0.0, 0.0), "new")]

    PLACES = [("safe fl Safe08", (0.87, 0.26, 0.0)), ("start fl House", (1.4, 0.0, 0.0)),
              ("clue fl Documents", (0.65, 0.3, 0.0))]
    BOX = ((0.0, 0.0, 0.0), (1.0, 0.7, 1.8))

    def test_place_inside_the_props_model(self):
        sc, content = self.content()
        # origin only (no extent): 0.91 m is no clash
        clashes, notes = sca.audit(sc, content, self.PLACES)
        self.assertEqual(clashes, [])
        clashes, notes = sca.audit(sc, content, self.PLACES, extent=lambda h, i: self.BOX)
        self.assertEqual(len(clashes), 1)
        self.assertIn("safe fl Safe08", clashes[0])
        self.assertIn("inside its model's bounds (1.00 x 0.70 x 1.80 m", clashes[0])
        # a tree's crown (more than EXTENT_MAX_M across): its box is mostly air, only its origin counts
        tree = ((-4.0, -4.0, 0.0), (4.0, 4.0, 9.0))
        clashes, _ = sca.audit(sc, content, self.PLACES, extent=lambda h, i: tree)
        self.assertEqual(clashes, [])
        # turned 180 degrees the model runs the other way: the safe is outside it
        sc, content = self.content(180.0)
        clashes, _ = sca.audit(sc, content, self.PLACES, extent=lambda h, i: self.BOX)
        self.assertEqual(clashes, [])

    def test_unknown_extent_widens_the_radius(self):
        sc, content = self.content()
        clashes, notes = sca.audit(sc, content, self.PLACES, extent=lambda h, i: None)
        self.assertEqual(len(clashes), 1)
        self.assertIn("safe fl Safe08", clashes[0])
        self.assertIn("extent unknown", clashes[0])
        self.assertFalse(any("start fl House" in x for x in clashes))  # 1.4 m: a note
        self.assertFalse(any("clue " in x for x in clashes))  # clues keep the origin check

    def test_prim_bounds_and_inverse(self):
        import struct
        data = struct.pack("<I", 8) + b"\0" * 4 + b"\0" * 20 + struct.pack("<6f", -0.5, -0.4, 0.0, 0.5, 0.4, 1.8)
        lo, hi = va.prim_bounds(data)
        for got, want in zip(lo + hi, (-0.5, -0.4, 0.0, 0.5, 0.4, 1.8)):
            self.assertAlmostEqual(got, want, places=5)
        self.assertIsNone(va.prim_bounds(b"\0\0"))
        w = va.bb.matrix(matrix(3.0, 4.0, 0.0, 90.0))
        w = [[w[r][c] * (2.0 if c < 3 else 1.0) for c in range(4)] for r in range(3)]  # scaled 2x
        inside, loc = sca.in_extent((3.0, 5.0, 0.5), w, ((-0.5, -0.5, 0.0), (0.5, 0.5, 1.0)))
        self.assertTrue(inside)
        self.assertAlmostEqual(loc[0], 0.5)
        self.assertAlmostEqual(loc[1], 0.0)
        self.assertAlmostEqual(loc[2], 0.25)


SRC = os.path.join(os.path.dirname(os.path.dirname(HERE)), "src", "core")


def blend_fl():
    """Freelancer's setpieces: Bench at (0, 0, 0), Lean at (20, 0, 0), Deckchair at (40, 0, 0), Railing at
    (60, 0, 0)."""
    return brick("fl", [(ROOT, "Scene", None, [])] + [
        (eid, name, 0, [prop("m_mTransform", matrix(x, 0.0, 0.0), "SMatrix43")])
        for eid, name, x in ((0xA1, "Bench", 0.0), (0xA2, "Lean", 20.0), (0xA3, "Deckchair", 40.0),
                             (0xA4, "Railing", 60.0))], [])


def spot(eid, name, x):
    return {"map": "Testmap", "key": "test", "brick": "fl.brick", "id": eid, "name": name, "grade": "Clean",
            "hero": (x, 0.0, 0.0)}


SPOTS = [spot(0xA1, "Bench", 0.0), spot(0xA2, "Lean", 20.0), spot(0xA3, "Deckchair", 40.0),
         spot(0xA4, "Railing", 60.0)]


def verdicts(found):
    return {s["name"]: reasons for s, reasons, _ in found}


class Blend(unittest.TestCase):
    def run_blend(self, own_bricks, shared=None, rule="strict", navs=None, spots=None):
        """blend_findings with Freelancer's blend_fl (and shared, bricks both scenes load) and the option's own."""
        base = {FLB: blend_fl()}
        base.update(shared or {})
        scene = dict(base)
        scene.update(own_bricks)
        return va.blend_findings(va.Scene(scene), va.Scene(base), KINDS, set(own_bricks), spots or SPOTS, navs, None,
                                 rule)

    def test_the_table_parses(self):
        spots = va.blend_places(SRC)
        self.assertGreater(len(spots), 40)
        self.assertEqual(spots[0]["map"], "Sapienza")
        self.assertEqual(spots[0]["id"], 0x04f8e7c87277c122)
        self.assertEqual(spots[0]["hero"], (-135.29, -0.85, 0.35))
        self.assertTrue(all(s["grade"] in ("Clean", "TrespassOk", "NpcProbeOnly", "UntestedProbeOnly") for s in spots))
        self.assertEqual(len({s["id"] for s in spots}), len(spots))

    def test_full_variants_appends_or_swaps(self):
        fv = va.full_variants(SRC)
        swaps = {k for k, v in fv.items() if not v["appends"]}
        self.assertEqual(swaps, {"landslide", "author", "icon", "marrakesh", "badboy", "patientzero", "entertainer",
                                 "mutiny"})
        self.assertEqual(fv["reflection"], {"option": "reflection", "appends": True})
        self.assertEqual(fv["marrakesh"]["option"], "")
        # the same split as the audit's own (main: a full version with a fix spec or a fix path is run as appended)
        for k, v in fv.items():
            s = va.FULL_SPECS[k]
            self.assertEqual(v["appends"], s.NAME in va.FIX_SPECS or bool(getattr(s, "FIX_PATH", None)), k)

    def test_initializer_items(self):
        self.assertEqual(va.initializer_items('\n "a, b", {1, 2}, // c, d\n f(x, y), "e" "f",\n true\n'),
                         ['"a, b"', "{1, 2}", "f(x, y)", '"e" "f"', "true"])

    def test_clean_spots_keep(self):
        found = self.run_blend({OPTB: brick("option", [(ROOT, "Scene", None, [])], [FLB])})
        self.assertEqual(verdicts(found), {"Bench": [], "Lean": [], "Deckchair": [], "Railing": []})
        self.assertEqual(va.blend_line(*found[0]), "BLEND keep 00000000000000a1 Bench")

    def test_deleted_moved_scripted_and_missing(self):
        opt = brick("option", [
            (ROOT, "Scene", None, []),
            (0xB1, "Walker", 0, [prop("m_rTarget", be.ext_ref(0, 0xA3))]),
        ], [FLB], deletes=[be.ext_ref(0, 0xA1)], overrides=[{
            "propertyOwner": be.ext_ref(0, 0xA2),
            "propertyValue": {"nPropertyID": "m_mTransform", "value": {"$type": "SMatrix43",
                                                                         "$val": matrix(25.0, 0.0, 0.0)}}}])
        found = self.run_blend({OPTB: opt}, spots=SPOTS + [spot(0xAF, "Gone", 80.0)])
        v = verdicts(found)
        self.assertEqual(v["Bench"], ["deleted by the option"])
        self.assertEqual(v["Lean"][0], "moved 5.00 m")
        self.assertIn("overrides its m_mTransform", v["Lean"][1])
        self.assertEqual(len(v["Deckchair"]), 1)
        self.assertIn("scripted by the option: ", v["Deckchair"][0])
        self.assertIn("Walker m_rTarget", v["Deckchair"][0])
        self.assertEqual(v["Railing"], [])
        self.assertEqual(v["Gone"], ["not in Freelancer's scene"])
        self.assertTrue(va.blend_line(*found[0]).startswith("BLEND drop 00000000000000a1 Bench: deleted"))

    def test_new_npc_strict_and_share(self):
        # the smoker's act 2 m from the bench: the strict rule (3 m) drops it, the share rule (0.7 m) keeps it
        near = {OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(2.0, 0.0, 0.0))}
        v = verdicts(self.run_blend(near))
        self.assertEqual(len(v["Bench"]), 1)
        self.assertIn("new NPC 2.00 m away (within 3.0 m)", v["Bench"][0])
        self.assertIn("Doroteo, act", v["Bench"][0])
        self.assertEqual(verdicts(self.run_blend(near, rule="share"))["Bench"], [])
        on = {OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(0.5, 0.0, 0.0))}
        self.assertIn("within 0.7 m", verdicts(self.run_blend(on, rule="share"))["Bench"][0])
        # 4 m: kept, a note
        found = self.run_blend({OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(4.0, 0.0, 0.0))})
        self.assertEqual(found[0][1], [])
        self.assertTrue(any(x.startswith("nearest new NPC up at load 4.00 m") for x in found[0][2]))
        # an NPC Freelancer's scene has there too is no news; one not up at load is a note
        self.assertEqual(verdicts(self.run_blend({}, shared=near))["Bench"], [])
        found = self.run_blend({OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(2.0, 0.0, 0.0),
                                                enabled=False)})
        self.assertEqual(found[0][1], [])
        self.assertTrue(any("not up at load" in x for x in found[0][2]))
        with self.assertRaises(ValueError):
            self.run_blend(near, rule="loose")

    def test_trespassing_widens_and_hostile_drops(self):
        far = {OPTB: npc_brick("opt", npc_at=(30.0, 0.0, 0.0), act_at=(6.0, 0.0, 0.0))}
        self.assertEqual(verdicts(self.run_blend(far))["Bench"], [])
        # Freelancer's own trespassing area (on at load) over the bench: 8 m
        tres = {OFFB: rule_brick("rule", deep=False)}
        v = verdicts(self.run_blend(far, shared=tres))
        self.assertIn("within 8.0 m, trespassing area", v["Bench"][0])
        self.assertEqual(verdicts(self.run_blend(far, shared={OFFB: rule_brick("rule", deep=False, enabled=False)}))[
            "Bench"], [])
        # the option's own hostile area: dropped, nobody near or not; its trespassing area alone: a note
        v = verdicts(self.run_blend({OFFB: rule_brick("rule", deep=True)}))
        self.assertEqual(v["Bench"], ['in the option\'s hostile area "Bedroom zone"'])
        found = self.run_blend({OFFB: rule_brick("rule", deep=False)})
        self.assertEqual(found[0][1], [])
        self.assertIn('in the option\'s trespassing area "Bedroom zone" (under Freelancer: none)', found[0][2][0])

    def test_prop_on_it(self):
        crate = brick("option", [(ROOT, "Scene", None, []),
                                 (0xC1, "Crate", 0, [prop("m_mTransform", matrix(20.3, 0.0, 0.0), "SMatrix43")])], [])
        v = verdicts(self.run_blend({OPTB: crate}))
        self.assertEqual(len(v["Lean"]), 1)
        self.assertTrue(v["Lean"][0].startswith("prop on it: "))
        self.assertIn("Crate", v["Lean"][0])
        self.assertEqual(v["Bench"], [])

    def test_sealed_off(self):
        import navp
        sq = lambda x, y: [(x, y, 0), (x + 4, y, 0), (x + 4, y + 4, 0), (x, y + 4, 0)]  # noqa: E731
        fl = navp.NavMesh(navp.build([(1, sq(0, 0), [None, 1, None, None]), (1, sq(4, 0), [None, 2, None, 0]),
                                      (1, sq(8, 0), [None, None, None, 1])]))
        opt = navp.NavMesh(navp.build([(1, sq(0, 0), [None, 1, None, None]), (1, sq(4, 0), [None, None, None, 0]),
                                       (2, sq(8, 0), [None] * 4)]))
        spots = [spot(0xA1, "Bench", 2.0), spot(0xA2, "Lean", 10.0)]
        for s in spots:
            s["hero"] = (s["hero"][0], 2.0, 0.0)
        v = verdicts(self.run_blend({OPTB: brick("option", [(ROOT, "Scene", None, [])], [])}, navs=(fl, opt),
                                    spots=spots))
        self.assertEqual(v["Bench"], [])
        self.assertEqual(len(v["Lean"]), 1)
        self.assertIn("sealed: on the option's navmesh island 2", v["Lean"][0])


class BaseBlend(unittest.TestCase):
    """--base-blend: the spots against Freelancer's own scene's trespassing areas for 47's suit."""

    def found(self, shared, spots=None):
        base = {FLB: blend_fl()}
        base.update(shared)
        return {s["name"]: (v, r, n) for s, v, r, n in va.base_blend_findings(va.Scene(base), KINDS, spots or SPOTS)}

    def test_clean_spot_in_a_trespassing_area_for_the_suit_fails(self):
        # the polygon zone over the bench (at the origin), its guard only
        f = self.found({OFFB: polygon_brick("gecko", at=(-1.0, -1.0, 0.0))})
        verdict, reasons, notes = f["Bench"]
        self.assertEqual(verdict, "FAIL")
        self.assertEqual(len(reasons), 1)
        self.assertIn('trespassing area "F456 Penthouse 2" (DisguiseZoneVolumeShape (polygon)): suit NOT allowed',
                      reasons[0])
        self.assertEqual(f["Lean"], ("ok", [], []))

    def test_trespass_ok_grade_hostile_and_allowed(self):
        spots = [dict(SPOTS[0], grade="TrespassOk"), dict(SPOTS[1], grade="NpcProbeOnly", hero=(0.0, 1.0, 0.0))]
        f = self.found({OFFB: polygon_brick("gecko", at=(-1.0, -1.0, 0.0))}, spots)
        self.assertEqual(f["Bench"][0], "TRESPASS-OK")
        self.assertEqual(f["Lean"][0], "FAIL")  # probe-only spots are graded as Clean ones
        # a hostile area fails a TrespassOk spot too
        f = self.found({OFFB: polygon_brick("gecko", deep=True, at=(-1.0, -1.0, 0.0))}, spots)
        self.assertEqual(f["Bench"][0], "FAIL")
        self.assertIn("HOSTILE area", f["Bench"][1][0])
        # the suit allowed, or the area off at load: ok, a note
        for b in (polygon_brick("gecko", deep=True, suit=True, at=(-1.0, -1.0, 0.0)),
                  polygon_brick("gecko", enabled=False, at=(-1.0, -1.0, 0.0))):
            verdict, reasons, notes = self.found({OFFB: b})["Bench"]
            self.assertEqual((verdict, reasons), ("ok", []))
            self.assertEqual(len(notes), 1)
        self.assertIn("suit allowed", self.found({OFFB: polygon_brick("gecko", suit=True, at=(-1.0, -1.0, 0.0))})[
            "Bench"][2][0])
        # a box zone counts as before (rule_brick allows nobody)
        self.assertEqual(self.found({OFFB: rule_brick("rule", deep=False)})["Bench"][0], "FAIL")

    def test_missing_spot_and_the_table(self):
        f = va.base_blend_findings(va.Scene({FLB: blend_fl(), OFFB: polygon_brick("gecko", at=(-1.0, -1.0, 0.0))}),
                                   KINDS, SPOTS + [spot(0xAF, "Gone", 80.0)])
        self.assertEqual(f[-1][1:3], ("FAIL", ["not in Freelancer's scene"]))
        lines = va.base_blend_table([("Testmap", {"mild": f, "hot": f[:1]})])
        self.assertEqual(len(lines), 2)
        self.assertTrue(lines[0].startswith("FAIL        Testmap          00000000000000a1 Bench"))
        self.assertIn("mild FAIL, hot FAIL", lines[0])
        self.assertIn("Gone", lines[1])
        self.assertIn("mild FAIL", lines[1])


class FreelancerStart(unittest.TestCase):
    def test_contract_bricks_join_the_scene(self):
        import json
        import tempfile
        scene = "assembly:/_pro/scenes/missions/hokkaido/scene_snowcrane_mild_shogi.entity"
        mission = "assembly:/_pro/scenes/missions/hokkaido/mission_mild_shogi.brick"
        sh, mh = va.rid("[%s].pc_entitytemplate" % scene), va.rid("[%s].pc_entitytype" % mission)
        newest = {sh: {}, mh: {}}
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "SNUG", "MILD"))
            with open(os.path.join(d, "SNUG", "MILD", "SHOGI.json"), "w") as f:
                json.dump({"Metadata": {"ScenePath": scene}, "Data": {"Bricks": [mission]}}, f)
            self.assertEqual(va.freelancer_start(newest, d, scene), [sh, mh])
        # no contractdata: the scene folder's mission brick, when mounted
        self.assertEqual(va.freelancer_start(newest, None, scene), [sh, mh])
        self.assertEqual(va.freelancer_start({sh: {}}, None, scene), [sh])
        ours, ov = va.freelancer_bricks(newest, {sh, mh}, scene, [sh, mh])
        self.assertIn(mh, ours)


if __name__ == "__main__":
    unittest.main()
