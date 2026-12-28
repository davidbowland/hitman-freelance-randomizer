#!/usr/bin/env python3
"""Self-test of find_approach_targets.py (who starts a long walk when 47 comes near) on small made-up scenes, tables and
logs, no game data: python3 -I tools/variants/test_find_approach_targets.py"""
import contextlib
import io
import os
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import brick_edit as be  # noqa: E402
import find_approach_targets as fat  # noqa: E402
import variant_audit as va  # noqa: E402
from test_scene_props import entity, matrix, prop  # noqa: E402

BRICK = 0x0C01
SCENE = "assembly:/maps/scene_town_mild_x.entity"
ANY, NONE = 2, 1


def guid(n):
    return "0f504ad2-5557-989e-0000-%012x" % n


class World:
    """A brick built up entity by entity; every method returns the new entity's index."""

    def __init__(self):
        self.ents, self.types, self.pins, self.forwards, self.deletes = [], [], [], [], set()
        self.add("zentity", "Scene", parent=None)
        self.hero = self.add("agent47_default", "47", at=(500, 500, 0))

    def add(self, kind, name, parent=0, at=None, **props):
        if kind not in self.types:
            self.types.append(kind)
        values = [prop("m_mTransform", matrix(*map(float, at)), "SMatrix43")] if at is not None else []
        for key, v in props.items():
            key = {"op": "0x%08X" % fat.OPERATION, "keyword": "0x%08X" % fat.HERO_KEYWORD,
                   "item": "0x%08X" % fat.HERO_ITEM, "owner": "0x%08X" % fat.OWNER_OF_CONTROL,
                   "interval": "0x%08X" % fat.TIMER_MS, "watched": "0x%08X" % fat.SPATIALS_WATCHED,
                   "enters": "0x%08X" % fat.KEYWORDS_WATCHED[0], "players": "0x%08X" % fat.ROLE_FROM_ACTS}.get(key, key)
            values.append(prop(key, v))
        temp, tblu = entity(0x100 + len(self.ents), name, parent, values)
        temp["entityTypeResourceIndex"] = self.types.index(kind)
        self.ents.append((temp, tblu))
        return len(self.ents) - 1

    def refs(self, *ids):
        return [be.local_ref(i) for i in ids]

    def person(self, name, at, n=None, **props):
        return self.add("npcactor", name, at=at, m_sActorName=name, RepositoryId=guid(n or len(self.ents)), **props)

    def drama(self, name, who, spots, priority=0, start=(), enable=(), timeout=10.0, **props):
        """A drama of one person or several (the acts are the first one's), with acts at spots (None: never set)."""
        who = who if isinstance(who, (list, tuple)) else [who]
        roles = [self.add("role", "Role", m_rActorProvider=be.local_ref(p)) for p in who]
        d = self.add("dramasituation", name, m_aRoles=self.refs(*roles), m_nPriority=priority,
                     m_aStartConditions=self.refs(*start), m_aEnableConditions=self.refs(*enable), **props)
        for q in spots:
            self.add("act_stand", "Act of " + name, parent=d, at=q, m_pActor=be.local_ref(roles[0]),
                     m_fActTimeout=timeout)
        return d

    def area(self, name, at, size=10.0, kind="volumetriggercharacter", **props):
        box = self.add("zboxvolumeentity", "Box", at=at, m_vGlobalSize={"x": size, "y": size, "z": 4.0})
        return self.add(kind, name, m_Boxes=self.refs(box), **props)

    def flag(self, name, first=False):
        return self.add("valuebool_basic", name, m_bValue=first)

    def pin(self, src, out, dst, into, forward=False):
        (self.forwards if forward else self.pins).append(
            {"fromID": src, "toID": dst, "fromPinName": out, "toPinName": into})

    def script(self):
        paths = {n + 1: "[assembly:/t/%s.entitytemplate].pc_entitytype" % t for n, t in enumerate(self.types)}
        temp = {"subType": 2, "blueprintIndexInResourceHeader": 1, "rootEntityIndex": 0,
                "subEntities": [t for t, _ in self.ents], "propertyOverrides": [],
                "externalSceneTypeIndicesInResourceHeader": []}
        tblu = {"subType": 2, "rootEntityIndex": 0, "subEntities": [b for _, b in self.ents],
                "externalSceneTypeIndicesInResourceHeader": [], "pinConnections": self.pins,
                "inputPinForwardings": self.forwards, "outputPinForwardings": [], "overrideDeletes": [],
                "pinConnectionOverrides": [], "pinConnectionOverrideDeletes": []}
        brick = be.Brick("made_up", temp, tblu, [(0x1F, h) for h in paths], [(0x1F, 1)], editable=False)
        return fat.Script(va.Scene({BRICK: brick}, self.deletes), paths)

    def walk(self, person):
        return fat.Finder(self.script()).walk((BRICK, person))


def town(**props):
    """(world, person): somebody who waits at (10, 10) for good."""
    w = World()
    p = w.person("Ann", (10, 10, 0), **props)
    w.drama("Wait", p, [(10, 10, 0)], timeout=fat.FOREVER)
    return w, p


class FoundTest(unittest.TestCase):
    def test_a_drama_that_starts_when_47_is_near(self):
        w, p = town()
        w.drama("Call", p, [(50, 10, 0), (50, 30, 0)], priority=10, start=[w.area("Near", (10, 10, 0))])
        walk, _ = w.walk(p)
        self.assertEqual((walk.waits, walk.spot), ((10, 10, 0), (50, 30, 0)))
        self.assertAlmostEqual(walk.distance, 44.7, places=1)
        self.assertEqual((walk.warnings, walk.notes), ([], []))
        self.assertIn("back to where they waited", walk.after)

    def test_waiting_that_ends_when_a_reveal_is_done(self):
        w = World()
        p, q = w.person("Ann", (10, 10, 0)), w.person("Bob", (11, 10, 0))
        waiting = w.flag("Not revealed yet", True)
        w.drama("Wait", p, [(10, 10, 0)], priority=20, enable=[waiting], timeout=fat.FOREVER)
        w.drama("Routine", p, [(40, 10, 0), (40, 40, 0), (10, 40, 0)])
        reveal = w.drama("Reveal", [p, q], [], priority=30, start=[w.area("Near", (10, 10, 0))])
        w.pin(reveal, "OnDone", waiting, "SetFalse")
        walk, _ = w.walk(p)
        self.assertEqual((walk.spot, walk.after), ((40, 40, 0), "loops between 3 spots"))
        self.assertEqual(walk.warnings, [])
        self.assertIn("Bob", walk.partners.values())

    def test_a_pin_forwarded_into_the_drama_ends_the_waiting(self):
        w = World()
        p = w.person("Ann", (10, 10, 0))
        waiting = w.flag("Waiting", True)
        wait = w.drama("Wait", p, [(10, 10, 0)], priority=20, enable=[waiting], timeout=fat.FOREVER)
        w.drama("Routine", p, [(60, 10, 0)])
        w.pin(w.area("Near", (10, 10, 0)), "OnTrue", wait, "SetFalse")
        self.assertIsNone(w.walk(p)[0])  # nothing hands the drama's pin on yet
        w.pin(wait, "SetFalse", waiting, "SetFalse", forward=True)
        self.assertEqual(w.walk(p)[0].spot, (60, 10, 0))

    def test_a_short_an_outranked_and_an_unconditional_walk_are_not_found(self):
        for spot, priority, why in (((20, 10, 0), 10, "only 10 m"),      # too short
                                    ((60, 10, 0), -5, "47 is near")):    # the waiting wins and never ends
            w, p = town()
            w.drama("Call", p, [spot], priority=priority, start=[w.area("Near", (10, 10, 0))])
            walk, reason = w.walk(p)
            self.assertIsNone(walk)
            self.assertIn(why, reason)
        # A walk that needs nothing is no walk 47 sets off.
        w, p = town()
        w.drama("Round", p, [(60, 10, 0)], priority=10)
        self.assertIsNone(w.walk(p)[0])

    def test_a_scene_that_wins_only_hides_the_walk_when_it_never_ends(self):
        """An act with no timeout ends by the game's own default."""
        for timeout, hidden in ((fat.FOREVER, True), (None, False), (10.0, False)):
            w, p = town()
            near = w.area("Near", (10, 10, 0))
            w.drama("Greet", p, [(11, 10, 0)], priority=20, start=[near], timeout=timeout)
            w.drama("Call", p, [(60, 10, 0)], priority=10, start=[near])
            self.assertEqual(w.walk(p)[0] is None, hidden, timeout)

    def test_newer_maps_rank_by_list(self):
        w = World()
        p = w.person("Ann", (10, 10, 0))
        call = w.drama("Call", p, [(60, 10, 0)], priority=None, start=[w.area("Near", (10, 10, 0))])
        node = w.add("zprioritynode", "Node", m_aHigherPriority=w.refs(call))
        w.drama("Wait", p, [(10, 10, 0)], priority=None, timeout=fat.FOREVER, m_aHigherPriority=w.refs(node))
        w.ents[node][0]["propertyValues"].append(prop("m_aHigherPriority", w.refs(call, node)))  # a cycle
        self.assertEqual(w.walk(p)[0].spot, (60, 10, 0))

    def test_a_talk_that_takes_whoever_plays_another_act(self):
        """Its role is filled from an act of a drama that isn't on yet, so it isn't how the person starts."""
        w = World()
        p, q = w.person("Ann", (10, 10, 0)), w.person("Bob", (90, 10, 0))
        far = w.drama("Far loop", p, [(80, 10, 0)], enable=[w.flag("Later")])
        talk = w.drama("Talk", q, [], priority=30)
        played = w.add("zactorproviderapproach", "Provider", players=w.refs(w.script().drama_acts[BRICK, far][0][1]))
        w.ents[talk][0]["propertyValues"].append(prop("m_aActors", w.refs(
            w.add("role", "Role", m_rActorProvider=be.local_ref(played)))))
        w.drama("Wait", p, [(10, 10, 0)], priority=20, timeout=fat.FOREVER)
        finder = fat.Finder(w.script())
        self.assertEqual(finder.s.title(finder.opening[BRICK, p]), "Wait")

    def test_the_next_walk_of_a_chain_is_told(self):
        w, p = town()
        flag = w.flag("Done")
        w.drama("Last", p, [(200, 10, 0)], priority=30, start=[flag], timeout=fat.FOREVER)
        first = w.drama("First", p, [(60, 10, 0)], priority=20, start=[w.area("Near", (10, 10, 0))])
        w.pin(first, "OnDone", flag, "SetTrue")
        walk = w.walk(p)[0]
        self.assertEqual((walk.spot, walk.notes), ((60, 10, 0), []))

    def test_scenes_before_the_walk_are_counted(self):
        w, p = town()
        flag = w.flag("Done")
        talk = w.drama("Talk", p, [], priority=20, start=[w.area("Near", (10, 10, 0))])
        w.pin(talk, "OnDone", flag, "SetTrue")
        w.drama("Walk", p, [(60, 10, 0)], priority=30, start=[flag])
        self.assertEqual(w.walk(p)[0].notes, ["after 1 earlier scene"])


class NeedTest(unittest.TestCase):
    """What must happen for a condition, seen through the warnings of the drama that waits for it."""

    def setUp(self):
        self.w, self.p = town()
        self.near = self.w.area("Near", (10, 10, 0))
        self.guard = self.w.add("zherokeywordcondition", "Is guard",
                                keyword=be.local_ref(self.w.add("prof_guard", "Prof_Guard")))

    def needs(self, *start):
        self.w.drama("Call", self.p, [(60, 10, 0)], priority=10, start=start)
        walk, _ = self.w.walk(self.p)
        return walk and walk.warnings and walk.warnings[0]

    def op(self, op, *parts):
        return self.w.add("valuebool_operation", "Op", op=op, m_aValues=self.w.refs(*parts))

    def test_and_needs_both(self):
        self.assertIn("Prof_Guard", self.needs(self.op(0, self.near, self.guard)))

    def test_or_takes_the_cheapest(self):
        self.assertEqual(self.needs(self.op(ANY, self.near, self.op(0, self.near, self.guard))), [])

    def test_none_of_holds_when_no_part_does(self):
        self.assertEqual(self.needs(self.near, self.op(NONE, self.guard)), [])
        self.assertIsNone(self.needs(self.op(NONE, self.near)))

    def test_parts_that_differ_take_two_parts(self):
        """One part can't be both true and false; two can differ."""
        same, seen = 4, self.w.flag("Seen")
        self.w.pin(self.near, "OnTrue", seen, "SetTrue")
        self.assertIsNone(self.needs(self.near, self.w.add("zinvertedcondition", "Differ", m_rCondition=be.local_ref(
            self.op(same, seen)))))
        self.setUp()
        self.assertEqual(self.needs(self.near, self.w.add("zinvertedcondition", "Differ", m_rCondition=be.local_ref(
            self.op(same, self.near, self.w.flag("Never"))))), [])

    def test_an_inverted_condition_holds_when_its_own_does_not(self):
        no_guard = self.w.add("zinvertedcondition", "Not guard", m_rCondition=be.local_ref(self.guard))
        self.assertEqual(self.needs(self.near, no_guard), [])

    def test_a_value_set_by_a_pin(self):
        flag = self.w.flag("Seen")
        self.w.pin(self.near, "OnTrue", flag, "SetTrue")
        self.assertEqual(self.needs(flag), [])

    def test_a_value_set_through_a_setter(self):
        flag = self.w.flag("Seen")
        setter = self.w.add("valuebool_set", "Set", m_rValueEntity=be.local_ref(flag))
        self.w.pin(self.near, "OnTrue", setter, "SetTrue")
        self.assertEqual(self.needs(flag), [])

    def test_a_value_nobody_sets_never_comes(self):
        self.assertIsNone(self.needs(self.near, self.w.flag("Dead end")))

    def test_an_unknown_template_is_something_else(self):
        self.assertIn("Phase of the moon", self.needs(self.near, self.w.add("zmoon", "Phase of the moon")))

    def test_a_cycle_ends(self):
        a, b = self.w.flag("A"), self.w.flag("B")
        self.w.pin(a, "OnTrue", b, "SetTrue")
        self.w.pin(b, "OnTrue", a, "SetTrue")
        self.assertIsNone(self.needs(self.near, a))
        self.w.pin(self.near, "OnTrue", a, "SetTrue")
        self.assertEqual(self.w.walk(self.p)[0].warnings, [])

    def test_an_earlier_scene_that_needs_a_disguise(self):
        flag = self.w.flag("Talked")
        first = self.w.drama("Talk", self.p, [], priority=20, start=[self.near, self.guard])
        self.w.pin(first, "OnDone", flag, "SetTrue")
        self.assertIn("Prof_Guard", self.needs(flag))

    def test_somebody_else_must_be_close(self):
        def close(x):
            other = self.w.person("Cat", (x, 10, 0))
            return self.w.add("zspatialrangecondition", "Together", m_rSpatial1=be.local_ref(self.p),
                              m_rSpatial2=be.local_ref(other), m_fDistance=5.0)
        self.assertEqual(self.needs(self.near, close(13)), [])
        self.setUp()
        text = self.needs(self.near, close(40))
        self.assertIn("Cat", text)
        self.assertIn("30 m apart", text)

    def test_somebody_the_scene_removes_must_be_close(self):
        gone = self.w.person("Zed", (12, 10, 0))
        close = self.w.add("zspatialrangecondition", "Together", m_rSpatial1=be.local_ref(self.p),
                           m_rSpatial2=be.local_ref(gone), m_fDistance=5.0)
        self.w.deletes.add((BRICK, self.w.ents[gone][1]["entityId"]))
        self.assertIn("this scene removes Zed", self.needs(self.near, close))

    def test_47_near_somebody_the_scene_removes(self):
        """47 can't come close to, or be seen by, a person this version of the map leaves out."""
        for kind, props in (("zspatialrangecondition", ("m_rSpatial1", "m_rSpatial2")),
                            ("zactorcanseecondition", ("m_rActor", "m_rEntity"))):
            self.setUp()
            gone = self.w.person("Zed", (12, 10, 0))
            self.check(self.w.add(kind, "Near Zed", **dict(zip(props, map(be.local_ref, (gone, self.w.hero))))), None)
            self.w.deletes.add((BRICK, self.w.ents[gone][1]["entityId"]))
            self.assertIn("this scene removes Zed", self.w.walk(self.p)[0].warnings[0])

    def test_nobody_is_in_an_area_that_is_switched_off(self):
        """It reads as empty although nothing ever switches it on, even with somebody standing there."""
        for x in (10, 90):  # Cat stands in it, or elsewhere
            self.setUp()
            cat = self.w.person("Cat", (x, 10, 0))
            off = self.w.area("Off", (10, 10, 0), m_bEnabled=False, m_TriggerEntities=self.w.refs(cat))
            self.check(self.w.add("zinvertedcondition", "Empty", m_rCondition=be.local_ref(off)), None)

    def test_what_holds_as_the_level_loads(self):
        """Everybody is alive and 47 carries nothing special; the opposite is something else."""
        for flipped, wanted in ((False, None), (True, "Cat must be dead")):
            self.setUp()
            cat = self.w.person("Cat", (90, 10, 0))
            alive = self.w.add("zactoralivecondition", "Cat lives", m_rActor=be.local_ref(cat))
            dead = self.w.add("zinvertedcondition", "Cat is dead", m_rCondition=be.local_ref(alive))
            self.check(dead if flipped else alive, wanted)
        for flipped, wanted in ((False, "carry Fugu fish"), (True, None)):
            self.setUp()
            fish = self.w.add("zitem", "Fugu fish")
            item = self.w.add("zheroitemcondition", "Has it", item=be.local_ref(fish))
            lacks = self.w.add("zinvertedcondition", "Lacks it", m_rCondition=be.local_ref(item))
            self.check(lacks if flipped else item, wanted)

    def check(self, condition, wanted):
        """wanted: part of the warning that condition and 47 near give, or None for no warning."""
        text = self.needs(self.near, condition)
        if wanted is None:
            self.assertEqual(text, [])
        else:
            self.assertIn(wanted, text)

    def test_only_a_named_first_state_is_current_at_load(self):
        """A control names its first state; when it names none, no state is current until something sets one."""
        for first, wanted in ((0, []), (None, None)):
            self.setUp()
            state = self.w.add("state", "Garage")
            props = {} if first is None else {"m_nInitialStateIndex": first}
            self.w.add("statecontrol", "Rooms", m_States=self.w.refs(state), **props)
            self.assertEqual(self.needs(self.near, state), wanted)

    def test_a_state_inside_another(self):
        """An inner state is current only while the one around it is, even as the first of its control."""
        outer, inner = self.w.add("state", "Evacuated"), self.w.add("state", "At school")
        self.w.add("statecontrol", "Where", m_States=self.w.refs(inner), owner=be.local_ref(outer),
                   m_nInitialStateIndex=0)
        self.assertIsNone(self.needs(self.near, inner))
        self.w.pin(self.near, "OnTrue", outer, "SetTrue")
        self.assertEqual(self.w.walk(self.p)[0].warnings, [])

    def test_a_long_timer_is_something_else_unless_47_starts_it(self):
        flag = self.w.flag("Time's up")
        self.w.pin(self.w.add("timer", "Backup", interval=900000), "TimeOut", flag, "SetTrue")
        self.assertIn("900 s must pass", self.needs(self.near, flag))
        after = self.w.add("timersimple", "Delay", interval=900000)  # 47 sets this one off
        self.w.pin(self.near, "OnTrue", after, "In")
        self.w.pin(after, "Out", flag, "SetTrue")
        self.assertEqual(self.w.walk(self.p)[0].warnings, [])

    def test_an_area_that_watches_a_thing(self):
        ball = self.w.add("keyword_item_poolball", "Keyword_ITEM_POOLBALL")
        goal = self.w.area("Goal", (10, 10, 0), kind="volumetriggerkeyword", enters=self.w.refs(ball))
        self.assertIn('Keyword_ITEM_POOLBALL must be in the area "Goal"', self.needs(self.near, goal))

    def test_a_spatial_area_watches_its_own_list(self):
        cat = self.w.person("Cat", (90, 10, 0))
        corner = self.w.area("Corner", (10, 10, 0), kind="volumetriggerspatial", watched=self.w.refs(cat))
        self.assertIn('Cat must be in the area "Corner"', self.needs(self.near, corner))

    def test_a_spatial_area_that_watches_47(self):
        corner = self.w.area("Corner", (10, 10, 0), kind="volumetriggerspatial", watched=self.w.refs(self.w.hero))
        self.assertEqual(self.needs(corner), [])

    def test_an_area_that_watches_somebody_else(self):
        other = self.w.person("Cat", (90, 10, 0))
        watch = self.w.area("Cat's corner", (10, 10, 0), m_TriggerEntities=self.w.refs(other))
        self.assertIn('Cat must be in the area "Cat\'s corner"', self.needs(self.near, watch))


class WarningTest(unittest.TestCase):
    def one(self, spots, near=(10, 10, 0), timeout=10.0, person=None, extra=None):
        w, p = town(**(person or {}))
        if extra:
            extra(w)
        w.drama("Call", p, spots, priority=10, start=[w.area("Near", near)], timeout=timeout)
        return w.walk(p)[0]

    def test_a_spot_that_was_never_set(self):
        for spot in (None, (0, 0, 0)):
            walk = self.one([spot])
            self.assertIsNone(walk.spot)
            self.assertIn("never set", walk.warnings[0])

    def test_an_unset_spot_never_counts_as_the_walk(self):
        self.assertEqual(self.one([(0, 0, 0), (10, 60, 0)]).spot, (10, 60, 0))

    def test_a_spot_below_the_floor(self):
        def floor(w):
            w.person("Dan", (61, 10, 0))
        self.assertIn("below the floor", self.one([(60, 10, -5)], extra=floor).warnings[0])
        self.assertEqual(self.one([(60, 10, -2)], extra=floor).warnings, [])

        def cellar(w):  # a real lower floor holds somebody
            floor(w)
            w.person("Eve", (70, 10, -5))
        self.assertEqual(self.one([(60, 10, -5)], extra=cellar).warnings, [])

    def test_switched_off_at_load(self):
        self.assertIn("switched off", self.one([(60, 10, 0)], person={"m_bStartEnabled": False}).warnings[0])

    def test_one_short_walk(self):
        self.assertIn("just stands", self.one([(30, 10, 0)], timeout=fat.FOREVER).warnings[0])
        self.assertEqual(self.one([(60, 10, 0)], timeout=fat.FOREVER).warnings, [])
        self.assertEqual(self.one([(30, 10, 0)]).warnings, [])  # walks back

    def test_a_far_trigger_is_a_note(self):
        walk = self.one([(60, 10, 0)], near=(10, 60, 0))
        self.assertEqual(walk.warnings, [])
        self.assertEqual(walk.notes, ["47 has to go 45 m from them"])

    def test_an_area_with_no_shape(self):
        w, p = town()
        w.drama("Call", p, [(60, 10, 0)], priority=10, start=[w.add("volumetriggercharacter", "Lost")])
        walk, _ = w.walk(p)
        self.assertIn('"Lost", could not be read', walk.warnings[0])
        self.assertNotIn("(0, 0, 0)", walk.trigger)

    def test_missing_on_a_variant(self):
        person = fat.Person("Ann")
        person.loads = {"": "", "fair": "fair"}
        walk = fat.Walk((0, 0, 0), "", (9, 9, 0), 40.0, "", ["own"], [], {(1, 2): "Bob"})
        present = {"": {(1, 2)}, "fair": set(), "rain": {(1, 2)}}
        out = fat.warnings_of(person, walk, ["", "fair", "rain"], present)
        self.assertEqual(out, ["own", "not there on: rain", "Bob, who takes part, is not there on: fair"])


def actor(repo, diagonal, samples=37):
    return ('[1] roles census: "Ann" 35503eb8cb258912 [eAT_Civilian] outfit x brick 00AA11BB22CC33DD mover: '
            '%d samples in all, '
            'traveled 90.0 m, max displacement 20.0 m, diagonal %.1f m, 12 cells; repo %s' % (samples, diagonal, repo))


def census(stamp, when, *actors, scene=SCENE):
    return ["[1] roles census begin (%s): %s (mild mission)" % (when, scene)] + list(actors) + [
        "[%s] roles census summary (%s): %d actors over 37 samples: 1 movers" % (stamp, when, len(actors))]


class TablesTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = tmp.name
        self.sources = fat.gm.Sources(fat.REPO)

    def write(self, name, *lines):
        path = os.path.join(self.dir, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        return path

    def tables(self, *logs, decided=(), good=(), story=()):
        mixed = SCENE.replace("maps", "Maps").replace("town", "Town")  # Variants.cpp and the tables mix cases
        self.write("TargetDecisions.inc", *['{"%s", "%s", "Ann", TargetDecision::Decline},' % (mixed, r)
                                            for r in decided])
        self.write("StoryTargets.inc", *['{"%s", "%s", "Ann"}, // x' % (mixed, r) for r in story])
        self.write("MoverTable.inc", "// scene: %s" % mixed,
                   *['{"%s", "%s", MoverTier::GoodWalker}, // "Ann" [x]' % (mixed, r) for r in good])
        return fat.Tables(self.dir, fat.read_recordings(logs, self.sources))

    def load(self, **kw):
        return fat.Load(SCENE, "", [], [], [], SCENE, set(), set(), None)._replace(**kw)

    def report(self, tables, decided=False):
        w, p = town(n=1)
        w.drama("Call", p, [(60, 10, 0)], priority=10, start=[w.area("Near", (10, 10, 0))])
        people = {}
        present = {"": fat.search(self.load(), w.script(), tables, set(), people)}
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            result = (fat.report_decided if decided else fat.report_scene)(SCENE, people, tables, [""], present)
        return result, out.getvalue()

    def test_a_person_nobody_recorded_is_proposed(self):
        result, text = self.report(self.tables())
        self.assertEqual(result, (0, 1))
        self.assertIn("not recorded", text)
        self.assertIn('{"%s", "%s", "Ann", TargetDecision::?},' % (SCENE, guid(1)), text)

    def test_a_pasted_row_counts(self):
        """The printed row, with the decision filled in, keeps the person from being proposed, indented or not."""
        text = self.report(self.tables())[1]
        row = next(x for x in text.split("\n") if x.startswith("{"))
        for pasted in (row, "    " + row):
            self.write("TargetDecisions.inc", pasted.replace("?", "Decline"))
            self.assertEqual(self.report(fat.Tables(self.dir, {}))[0], (0, 0))

    def test_decided_shows_the_name_the_game_gives_the_id(self):
        self.tables()
        self.write("TargetDecisions.inc", '{"%s", "%s", "Bob, waiter", TargetDecision::Prefer},' % (SCENE, guid(1)))
        text = self.report(fat.Tables(self.dir, {}), decided=True)[1]
        self.assertIn("PREFER: Bob, waiter\n    the game calls them: Ann\n", text)

    def test_a_story_target_with_a_quoted_nickname_is_left_out(self):
        self.tables()
        self.write("StoryTargets.inc", r'{"%s", "%s", "Ann \"Ace\" Lee"}, // x' % (SCENE, guid(1)))
        self.assertEqual(self.report(fat.Tables(self.dir, {}))[0], (0, 0))

    def test_a_row_that_does_not_parse_is_an_error(self):
        good = '{"%s", "%s", "Ann", TargetDecision::Prefer},' % (SCENE, guid(1))
        for bad in (good.replace("Prefer", "?"), good.replace("Prefer", "Perfer"), '  {"%s", "Ann"},' % SCENE,
                    good.replace("Prefer", 'Decline, NotIn("fair")'), good.replace("Prefer", 'Prefer, In("fair")'),
                    good.replace("Prefer", "Prefer, NotIn()"), good.replace("Prefer", "Prefer, NotIn(fair)")):
            self.write("TargetDecisions.inc", "// rows", good, bad)
            with self.assertRaisesRegex(ValueError, r'TargetDecisions.inc line 3 .*OnlyIn\("a", "b"\)'):
                fat.Tables(self.dir, {})

    def test_loads_where_the_person_is_there_but_not_found(self):
        tables, person = self.tables(), fat.Person("Ann")
        walk = fat.Walk((0, 0, 0), "", (9, 9, 0), 40.0, "", [], [], {})
        person.loads, person.walks = {"": "", "fair": "fair"}, {"": walk}
        present = {"": set(), "fair": set()}
        lines = fat.entry(SCENE, guid(1), person, tables, ["", "fair"], present)[1]
        self.assertIn("    note: there but not found on: fair", lines)
        person.walks["fair"] = walk
        lines = fat.entry(SCENE, guid(1), person, tables, ["", "fair"], present)[1]
        self.assertIn("    found on: all 2 loads", lines)
        self.assertFalse([x for x in lines if "note" in x])

    def printed_for_ann(self, walks, decision=None, recorded=("", "fair", "rain"), decided=True, good=()):
        """What the finder prints about Ann, who is on the normal map, on fair and on rain, and walks on walks.
        decision: what her row says after her name; recorded: the versions with a mover table; good: those of them
        that have her as a good walker."""
        self.tables()
        self.write("MoverTable.inc", *[x for v in recorded for x in (
            "// scene: %s%s" % (SCENE, " (variant %s)" % v if v else ""),
            '{"%s", "%s", MoverTier::%s%s}, // "x" [x]' % (SCENE, guid(1 if v in good else 7), "GoodWalker" if v in good
                                                           else "Stopper", ', "%s"' % v if v else ""))])
        if decision:
            self.write("TargetDecisions.inc", '{"%s", "%s", "Ann", TargetDecision::%s},' % (SCENE, guid(1), decision))
        tables, people, present = fat.Tables(self.dir, {}), {}, {}
        for label in ("", "fair", "rain"):
            w, p = town(n=1)
            if label in walks:
                w.drama("Call", p, [(60, 10, 0)], priority=10, start=[w.area("Near", (10, 10, 0))])
            load = self.load(label=label, tables=[label] if label else [])
            present[label] = fat.search(load, w.script(), tables, set(), people)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            (fat.report_decided if decided else fat.report_scene)(SCENE, people, tables, list(present), present)
        return out.getvalue()

    def proposed(self, walks, **kw):
        """The end of the row to paste for somebody who walks on walks."""
        text = self.printed_for_ann(walks, decided=False, **kw)
        return next(x for x in text.split("\n") if x.startswith("{")).split('"Ann", ')[1]

    def test_a_proposed_row_is_limited_to_where_they_walk(self):
        self.assertEqual(self.proposed(["", "fair", "rain"]), "TargetDecision::?},")
        self.assertEqual(self.proposed(["", "rain"]), 'TargetDecision::?, NotIn("fair")},')
        self.assertEqual(self.proposed([""]), 'TargetDecision::?, NotIn("fair", "rain")},')
        # Standing on the normal map, they likely stand on a variant added later too.
        self.assertEqual(self.proposed(["fair"]), 'TargetDecision::?, OnlyIn("fair")},')
        self.assertEqual(self.proposed(["fair", "rain"]), 'TargetDecision::?, OnlyIn("fair", "rain")},')

    def test_a_proposed_limit_never_names_a_version_without_a_table(self):
        self.assertEqual(self.proposed([""], recorded=("", "rain")), 'TargetDecision::?, NotIn("rain")},')
        self.assertEqual(self.proposed(["fair"], recorded=("", "rain")), 'TargetDecision::?, NotIn("rain")},')
        text = self.printed_for_ann([""], recorded=("", "rain"), decided=False)
        self.assertIn("note: no limit can leave out fair", text)

    def test_a_version_that_recorded_them_as_a_good_walker_is_no_place_they_stand(self):
        self.assertEqual(self.proposed([""], good=["fair"]), 'TargetDecision::?, NotIn("rain")},')
        self.assertEqual(self.proposed([""], good=["fair", "rain"]), "TargetDecision::?},")
        self.assertEqual(self.proposed(["fair"], good=["rain"]), 'TargetDecision::?, OnlyIn("fair", "rain")},')
        text = self.printed_for_ann([""], good=["fair"], decided=False)
        self.assertIn("note: there but not found on: fair (recorded as a good walker there), rain\n", text)
        text = self.printed_for_ann([""], "Prefer", good=["fair"])
        self.assertIn("CHECK: preferred, but no walk was found, on: rain (no drama", text)
        text = self.printed_for_ann([""], 'Prefer, NotIn("rain")', good=["fair"])
        self.assertNotIn("CHECK", text)
        text = self.printed_for_ann([""], 'Prefer, OnlyIn("normal_map")', good=["fair"])
        self.assertIn("CHECK: walks, but the row's limit leaves out: fair (recorded as a good walker there)\n", text)

    def test_a_pasted_limit_agrees_with_the_finder(self):
        for walks in (["", "rain"], ["fair"], ["", "fair", "rain"]):
            row = self.proposed(walks)
            text = self.printed_for_ann(walks, row[len("TargetDecision::"):-2].replace("?", "Prefer"))
            self.assertNotIn("CHECK", text)
            self.assertIn("PREFER", text)

    def test_preferred_where_they_do_not_walk(self):
        for decision in ("Prefer", 'Prefer, NotIn("fair")', 'Prefer, OnlyIn("normal_map", "rain")'):
            text = self.printed_for_ann(["", "fair"], decision)
            self.assertIn("CHECK: preferred, but no walk was found, on: rain (no drama of theirs starts", text)
        self.assertIn("on: the normal map (no drama", self.printed_for_ann(["fair"], 'Prefer, NotIn("rain")'))
        self.assertIn("on: fair (no drama", self.printed_for_ann([], 'Prefer, OnlyIn("fair")'))  # no walk anywhere
        self.assertNotIn("CHECK", self.printed_for_ann(["", "fair"], "Decline"))

    def test_a_limit_that_leaves_out_a_walk(self):
        text = self.printed_for_ann(["", "fair", "rain"], 'Prefer, NotIn("fair")')
        self.assertIn("CHECK: walks, but the row's limit leaves out: fair\n", text)
        text = self.printed_for_ann(["", "fair", "rain"], 'Prefer, OnlyIn("fair")')
        self.assertIn("CHECK: walks, but the row's limit leaves out: the normal map, rain\n", text)

    def test_a_version_without_a_table_follows_the_normal_map(self):
        text = self.printed_for_ann(["", "fair", "rain"], 'Prefer, NotIn("normal_map")', recorded=("", "rain"))
        self.assertIn("CHECK: walks, but the row's limit leaves out: the normal map, fair\n", text)

    def test_every_version_read_is_accounted_for(self):
        """Ann walks on the normal map (where the recordings know it already) and on fair, stands on rain, and is not
        there on snow."""
        tables = self.tables(good=[guid(1)])
        tables.tiers[SCENE, "fair"] = tables.tiers[SCENE, "rain"] = {}
        people, present = {}, {}
        for label in ("", "fair", "rain", "snow"):
            w, p = town(n=1 if label != "snow" else 2)
            if label in ("", "fair"):
                w.drama("Call", p, [(60, 10, 0)], priority=10, start=[w.area("Near", (10, 10, 0))])
            present[label] = fat.search(self.load(label=label, tables=[label] if label else []), w.script(), tables,
                                        set(), people)
        lines = fat.entry(SCENE, guid(1), people[guid(1)], tables, list(present), present)[1]
        for line in ("    found on: the normal map, fair",
                     "    note: found but left out on: the normal map (already a good walker)",
                     "    note: there but not found on: rain", "    WARNING: not there on: snow"):
            self.assertIn(line, lines)

    def test_a_decided_person_with_no_walk_is_accounted_for(self):
        self.assertIn("there on: the normal map, fair, rain\n", self.printed_for_ann([], "Decline"))
        self.assertIn("Loads read: the normal map, fair, rain\n", self.printed_for_ann([], "Decline"))

    def test_who_is_left_out(self):
        moving = self.write("FreelancerRandomizer-1.log", *census("2", "complete", actor(guid(1), 40.0)))
        standing = self.write("FreelancerRandomizer-2.log", *census("3", "complete", actor(guid(1), 2.0)))
        for tables, count in ((self.tables(decided=[guid(1)]), 0), (self.tables(good=[guid(1)]), 0),
                              (self.tables(story=[guid(1)]), 0), (self.tables(moving), 0),
                              (self.tables(standing), 1), (self.tables(standing, moving), 1)):
            self.assertEqual(self.report(tables)[0], (0, count))

    def test_a_decided_person_is_counted_as_found_or_missed(self):
        result, text = self.report(self.tables(decided=[guid(1)]), decided=True)
        self.assertEqual(result, {("Decline", "found"): 1})
        result, text = self.report(self.tables(decided=[guid(1)], good=[guid(1)]), decided=True)
        self.assertEqual(result, {("Decline", "missed"): 1})
        self.assertIn("already a good walker", text)

    def test_moving_on_one_version_says_nothing_of_another(self):
        self.tables()
        lines = []
        for header, tag in (("", ""), (" (variant fair)", ', "fair"')):
            lines += ["// scene: %s%s" % (SCENE, header),
                      '{"%s", "%s", MoverTier::Walker%s}, // "Bob" [x]' % (SCENE, guid(2), tag)]
        self.write("MoverTable.inc", *lines)
        fair = {guid(1): [40.0, 45.0], guid(2): [40.0]}
        tables = fat.Tables(self.dir, {(SCENE, ""): {guid(1): [2.0]}, (SCENE, "fair"): fair})
        self.assertIsNone(tables.why_dropped(self.load(), guid(1), False, False))
        self.assertEqual(tables.why_dropped(self.load(tables=["fair"]), guid(1), False, False),
                         "recorded moving in 2 of 2 loads")
        # Unless there is no recording of them there.
        self.assertEqual(tables.why_dropped(self.load(), guid(2), False, False), "recorded moving in 1 of 1 loads")

    def test_never_targets_of_a_load(self):
        tables = self.tables()
        self.assertIsNone(tables.why_dropped(self.load(), guid(1), False, False))
        self.assertTrue(tables.why_dropped(self.load(never={guid(1)}), guid(1), False, False))
        self.assertTrue(tables.why_dropped(self.load(), guid(1), True, False))
        self.assertTrue(tables.why_dropped(self.load(), guid(1), False, True))

    def test_the_table_a_load_uses(self):
        tiers = {(SCENE, ""): "normal", (SCENE, "fair"): "fair"}
        self.assertEqual(fat.version_for(tiers, SCENE, ["fair"]), "fair")
        self.assertEqual(fat.version_for(tiers, SCENE, ["rain"]), "")
        self.assertEqual(fat.version_for(tiers, "elsewhere", ["fair"]), "")

    def test_a_load_counts_once_and_by_its_first_census(self):
        first = census("2", "complete", actor(guid(1), 2.0), actor(guid(2), 5.0, samples=1))
        later = census("9", "whole mission, 400 s", actor(guid(1), 80.0))
        a = self.write("FreelancerRandomizer-1.log", *(first + later))
        b = self.write("FreelancerRandomizer-1.prev.log", *first)
        c = self.write("FreelancerRandomizer-2.log", *census("7", "complete", actor(guid(1), 30.0)))
        seen = fat.read_recordings([a, b, c], self.sources)
        self.assertEqual({k: dict(v) for k, v in seen.items()}, {(SCENE, ""): {guid(1): [2.0, 30.0]}})
        self.assertTrue(fat.mostly_standing([2.0, 30.0]))
        self.assertFalse(fat.mostly_standing([2.0, 30.0, 30.0]))


class LoadsTest(unittest.TestCase):
    def test_an_option_is_skipped_for_a_missing_brick_unless_it_is_an_outfit(self):
        """Made-up options: one with a missing outfit brick, one missing its crowd; paths come out in lower case."""
        with tempfile.TemporaryDirectory() as src:
            with open(os.path.join(src, "Variants.cpp"), "w", encoding="utf-8") as f:
                f.write('const VariantOption kFair {"fair", {&kFairBrick}, 5, true, {"%s"}}; // Ann\n' % guid(1))
            args = fat.argparse.Namespace(src=src, option=None, contracts=None)
            options = {"fair": {"bricks": [("fair", "", 7), ("outfits_fair", "", 8)], "check": True},
                       "rain": {"bricks": [("crowd_rain", "", 9)], "check": False},
                       "night": {"bricks": [("tod_night", "", 7)], "check": False}}
            sources = fat.argparse.Namespace(full_only_options=set(), full=[])
            loads, notes = fat.loads_of(args, "assembly:/Maps/Scene_Town.entity", ["fair", "rain", "night"],
                                        {7: {}}, None, sources, options, {"fair": [(guid(2), "")]})
        self.assertEqual([(x.scene, x.label, x.tables) for x in loads],
                         [("assembly:/maps/scene_town.entity", "", []),
                          ("assembly:/maps/scene_town.entity", "fair", ["fair"]),
                          ("assembly:/maps/scene_town.entity", "night", [])])
        self.assertEqual(loads[1].never, {guid(1), guid(2)})
        self.assertEqual(loads[1].start[-1], 7)
        self.assertTrue(notes[0].startswith("fair: read without outfits_fair"))
        self.assertTrue(notes[1].startswith("rain: NOT SEARCHED"))


if __name__ == "__main__":
    unittest.main()
