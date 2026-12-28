#!/usr/bin/env python3
"""Find people who stand still until 47 comes near and then walk a long way, on every map and map variant, so that the
user can decide whether the target pool should prefer them (src/randomizer/core/TargetDecisions.inc). It only proposes:
it writes no decision, and nobody who has a row there is proposed again in that scene.

It reads the game's scripts for people (dramas, their acts, conditions and pins), works out the least that must happen
for each drama to start (Needs), and lists a person when a drama that needs 47 near takes them WALK_M or more from where
they wait, or to a spot that was never set. Left out: who the mod already knows as a good walker, can never be a target,
shares a repository id with somebody else in the scene, or was mostly recorded moving. PROPOSED people come without a
warning, DOUBTFUL ones with at least one; each has a row to paste, its decision left as "?". The row is limited
(OnlyIn, NotIn) when the person stands on some versions of the map: they are there, but no walk was found and the
recordings don't have them as a good walker.

    python3 -I tools/variants/find_approach_targets.py --packages build-variants/deckcopy \\
        --cache build-variants/cache --names third_party/zhmtools/hash_list.txt --logs logs \\
        [--map Dartmoor] [--option harbinger] [--decided]

--packages: the folder that holds the chunk<N> folders. --decided: the people already decided, each with what the tool
would have said, and why it would have missed them. A CHECK line tells where a preferred person's row and the tool
disagree: the row covers a version where they stand, or its limit leaves out one where they walk (the recordings count
here too). The tool can miss a walk, so look for the reason in the scripts before changing the row.

Limits: our own bricks are not read (only the people a fix brick deletes are left out), and only the running game can
tell which actors are role actors, which the target pool also rejects.
"""
import argparse
import collections
import contextlib
import glob
import importlib.util
import math
import os
import re
import sys
import tempfile

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "rpkg"))

import brick_edit as be  # noqa: E402
import build_bricks as bb  # noqa: E402
import scene_audit as sca  # noqa: E402
import sealed_actors as sa  # noqa: E402
import variant_audit as va  # noqa: E402

WALK_M = 15.0        # a walk counts from here
STANDING_M = 10.0    # a recording under this bounding diagonal caught the person standing
STANDING_SHARE = 0.5  # ... in at least this share of the loads that sampled them
FAR_TRIGGER_M = 20.0  # 47 must go this far from the person to set them off: a note
SHORT_WALK_M = 30.0  # a single walk under this that ends at one spot is doubtful
BELOW_M = 3.0        # an act this far below everything within BELOW_NEAR_M lies under the floor
BELOW_NEAR_M = 5.0
OWN_LEVEL_M = 20.0   # ... unless something else is on its level this near
SAME_SPOT_M = 3.0    # acts this close are one spot
RANGE_DEFAULT_M = 5.0  # m_fDistance of a range condition that leaves it out
FOREVER = -1.0       # m_fActTimeout (5 s when an act leaves it out: ZActBehaviorEntity's default, from its CPPT)
LONG_WAIT_S = 60.0   # an opening act or a timer this long that runs by itself is a wait 47 need not sit out

# Properties with no readable name, by crc.
START_CONDITIONS_OLD = 0x44B90171
ACTORS_OLD = 0xEE82ACDC
ROLES_MIAMI = 0x8924D97C  # Miami's dramas and roles keep their own lists
ROLE_PERSON_MIAMI = 0x06FA3024
ROLE_FROM_ACTS = 0xFDB1DBCD
OPERATION = 0x9633CD76
HERO_KEYWORD = 0xD18E3E91
HERO_ITEM = 0x792BC7B7
LINE_OF_CONDITION = 0x4CD5D95C
SIGNAL_CONDITION = 0xE3072BFB
DRAMA_OF_PROXY = 0xEF6E4626
TIMER_MS = 0xA9EBBFD4
CONTROL_OF_PROXY = 0xD5AB91FF
SPATIALS_WATCHED = 0x0C34A104  # a volumetriggerspatial's own list
KEYWORDS_WATCHED = (0x50865424, 0xBF8F8D32)  # a volumetriggerkeyword's, older and newer
OWNER_OF_CONTROL = 0xBA30AA46  # the state a state control lives in
# ZValueBool_Operation_Signal.EEvaluationType
ALL, NONE, ANY, NOT_ALL, ALL_EQUAL, ONE_TRUE = range(6)


def load_mover_tool():
    spec = importlib.util.spec_from_file_location("gen_mover_table", os.path.join(REPO, "scripts",
                                                                                  "gen-mover-table.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gm = load_mover_tool()


# --- What must happen ------------------------------------------------------------------------------------------------

# others: what else is needed, in words; triggers: the entities that tell 47 is near; dramas: those that play on the
# way.
Need = collections.namedtuple("Need", "others triggers dramas")
NOTHING = Need(frozenset(), frozenset(), frozenset())


def every(needs):
    """All of the needs together, or None when one can't happen."""
    out = NOTHING
    for n in needs:
        if n is None:
            return None
        out = Need(*(a | b for a, b in zip(out, n)))
    return out


def cost(need):
    return len(need.others), len(need.triggers)


def cheapest(needs):
    return min((n for n in needs if n is not None), key=cost, default=None)


def within(need, given):
    """Whether need is met once given has happened."""
    return need is not None and need.others <= given.others and need.triggers <= given.triggers


# --- The scene's scripts ---------------------------------------------------------------------------------------------

class Script:
    """The people, dramas, acts and pins of one loaded scene. An entity is its key (brick, index)."""

    def __init__(self, scene, names):
        self.scene, self.names = scene, names
        self.people, self.dramas, self.acts = [], [], []
        self.pins = collections.defaultdict(list)     # (entity, input pin) -> [(entity, output pin)]
        self.setters = collections.defaultdict(list)  # value or state -> the entities that set it
        self.control = {}                             # state -> (its state control, whether it is the first state)
        self.owner = {}                               # state control -> the state it lives in
        self.uses = collections.defaultdict(list)     # screenplay -> its dramas
        self.drama_acts = collections.defaultdict(list)
        for h, b in scene.B.items():
            for i in range(len(b.temp["subEntities"])):
                if not scene.gone(h, i):
                    self._index((h, i))
            self._pins(h, b)
        for a in self.acts:
            for d in self.dramas_over(a):
                self.drama_acts[d].append(a)
        self.cast = {d: self._cast(d) for d in self.dramas}
        self.dramas_of = collections.defaultdict(list)
        for d in self.dramas:
            for p in self.cast[d]:
                self.dramas_of[p].append(d)
        self.ranks = {d: self._outranked_by(d) for d in self.dramas}

    def _index(self, k):
        path, t = self.path(k), self.type(k)
        if sca.is_npc(path):
            self.people.append(k)
        elif t.startswith("act_") and self.refs(k, "m_pActor"):
            self.acts.append(k)
        elif is_drama(t):
            self.dramas.append(k)
            for s in self.refs(k, "m_rDrama"):
                self.uses[s].append(k)
        elif t == "valuebool_set":
            for v in self.refs(k, "m_rValueEntity") + self.refs(k, "m_aValueEntities"):
                self.setters[v].append(k)
        elif t == "state_set":
            for v in self.refs(k, "m_rState"):
                self.setters[v].append(k)
        elif t == "statecontrolproxy":
            for c in self.refs(k, CONTROL_OF_PROXY):
                self.setters[c].append(k)
        elif t == "statecontrol":
            first = self.value(k, "m_nInitialStateIndex")  # unset: none of them is current yet
            self.owner[k] = next(iter(self.refs(k, OWNER_OF_CONTROL)), None)
            for n, s in enumerate(self.refs(k, "m_States")):
                self.control[s] = (k, n == first)

    def _pins(self, h, b):
        # A forwarding hands a drama's own pin on to a value inside it, or an inner entity's pin out to it.
        found = [((h, p["fromID"]), p["fromPinName"], (h, p["toID"]), p["toPinName"])
                 for kind in ("pinConnections", "inputPinForwardings", "outputPinForwardings")
                 for p in b.tblu.get(kind, [])]
        found += [(self.scene.resolve(h, p["fromEntity"]), p["fromPinName"], self.scene.resolve(h, p["toEntity"]),
                   p["toPinName"]) for p in b.tblu.get("pinConnectionOverrides", [])]
        for src, out, dst, into in found:
            if src and dst and not self.scene.gone(*src) and not self.scene.gone(*dst):
                self.pins[dst, into].append((src, out))

    def path(self, k):
        b = self.scene.B[k[0]]
        return self.names.get(b.temp_refs[b.temp["subEntities"][k[1]]["entityTypeResourceIndex"]][1], "")

    def type(self, k):
        """The template's file name without its extension, lower case ("valuebool_basic")."""
        return sca.leaf(self.path(k)).split(".")[0]

    def title(self, k):
        return self.scene.B[k[0]].entity_name(k[1])

    def name(self, k):
        """A person's name in the game, else the entity's."""
        return self.value(k, "m_sActorName") or self.title(k)

    def ident(self, k):
        """The same person in another load of the scene."""
        return k[0], self.scene.B[k[0]].tblu["subEntities"][k[1]]["entityId"]

    def _read(self, k, name):
        return (sca.pcrc if isinstance(name, int) else sca.pvalue)(self.scene, k[0], k[1], name)

    def value(self, k, name):
        return self._read(k, name)[0]

    def refs(self, k, name):
        """The entities a property (one reference or a list, by name or crc) names that the scene keeps."""
        v, ctx = self._read(k, name)
        found = [self.scene.resolve(ctx, r) for r in (v if isinstance(v, list) else [v]) if be.is_ref(r)]
        return [t for t in found if t is not None and not self.scene.gone(*t)]

    def gone_refs(self, k, name):
        """The entities a single reference names that the scene removes."""
        v, ctx = self._read(k, name)
        t = self.scene.resolve(ctx, v) if be.is_ref(v) else None
        return [t] if t is not None and self.scene.gone(*t) else []

    def is_person(self, k):
        return sca.is_npc(self.path(k))

    def is_hero(self, k):
        return self.type(k).startswith(("agent47", "hitman"))

    def parent(self, k):
        p = self.scene.resolve(k[0], self.scene.B[k[0]].temp["subEntities"][k[1]]["logicalParent"])
        return p if p != k else None

    def dramas_over(self, k):
        """The dramas an entity belongs to: the nearest one above it, or those of the screenplay above it."""
        for _ in range(50):
            k = self.parent(k)
            if k is None:
                return []
            if is_drama(self.type(k)):
                return [k]
            if k in self.uses:
                return self.uses[k]
        return []

    def role_people(self, k, seen=()):
        """The people a role, an actor provider or an act stands for."""
        if k in seen:
            return []
        if self.is_person(k):
            return [k]
        seen = seen + (k,)
        named = self.refs(k, "m_rActorProvider") + self.refs(k, "m_aActors") + self.refs(k, ROLE_PERSON_MIAMI) + \
            self.refs(k, ROLE_FROM_ACTS)
        if self.type(k).startswith("act_"):
            named += self.refs(k, "m_pActor")
        return unique(p for n in named for p in self.role_people(n, seen))

    def acts_played(self, role):
        """The acts whose player fills a role, named by the role or by its actor provider."""
        return [a for k in [role] + self.refs(role, "m_rActorProvider") for a in self.refs(k, ROLE_FROM_ACTS)]

    def roles_of(self, d):
        return self.refs(d, "m_aRoles") + self.refs(d, "m_aActors") + self.refs(d, ACTORS_OLD) + \
            self.refs(d, ROLES_MIAMI) + self.refs(d, "m_rActorProvider") + \
            [r for s in self.refs(d, "m_rDrama") for r in self.refs(s, "Roles")]

    def _cast(self, d):
        return unique(p for r in self.roles_of(d) + self.drama_acts[d] for p in self.role_people(r))

    def acts_of(self, d, person):
        return [a for a in self.drama_acts[d] if person in self.role_people(a)]

    def starts_when(self, d):
        return self.refs(d, "m_aStartConditions") + self.refs(d, START_CONDITIONS_OLD)

    def runs_while(self, d):
        return self.refs(d, "m_aEnableConditions") + self.refs(d, "m_EnableConditions")

    def _outranked_by(self, d):
        """Every drama m_aHigherPriority names, through priority nodes and through those dramas' own lists."""
        seen, todo = set(), [d]
        while todo:
            for k in self.refs(todo.pop(), "m_aHigherPriority"):
                if k not in seen:
                    seen.add(k)
                    todo.append(k)
        return seen - {d}

    def outranks(self, a, b):
        """Whether drama a wins over b: by number on the older maps, by list on the newer ones."""
        x, y = self.value(a, "m_nPriority"), self.value(b, "m_nPriority")
        if x is not None or y is not None:
            return (-1 if x is None else x) > (-1 if y is None else y)
        return a in self.ranks[b] and b not in self.ranks[a]

    def best(self, dramas, person=None, at=None):
        """The drama that no other of them outranks. Of several: first one that has the person act at the place they
        load in at (when given), then one with conditions."""
        top = [d for d in dramas if not any(self.outranks(o, d) for o in dramas)] or list(dramas)

        def here(d):
            return at is not None and any(math.dist(q, at) <= SAME_SPOT_M for q in
                                          map(self.spot, self.acts_of(d, person)) if q)
        return min(top, key=lambda d: (not here(d), not (self.starts_when(d) or self.runs_while(d))), default=None)

    def spot(self, a):
        """An act's place, or None when it was never set or is the map's origin; a seat's when only that is set."""
        for k in [a] + self.refs(a, "m_rChair"):
            p = self.scene.pos(*k)
            if p is not None and (abs(p[0]) > 0.01 or abs(p[1]) > 0.01):
                return p
        return None


def is_drama(t):
    return t.endswith("situation") or t.startswith("dramasituation_") or t in TALKS


TALKS = ("dramahelper_talkto", "talktosituation")
PROMPTS = ("setpiece_activator", "setpiecehelpers_activator")
SIGNALS = ("timer", "voidsignal", "signal", "zvoidsignal", "zsignalpipe")


def unique(items):
    return list(dict.fromkeys(items))


class Needs:
    """The least that must happen for a goal, as a least fixpoint over the scene's nodes and pins. Goals:
    ("holds", node, True or False), ("fires", entity, pin), ("starts", drama), ("ends", drama).
    opening None: only what holds as the level loads (nothing has fired, 47 is nowhere near)."""

    def __init__(self, script, where, opening=None):
        self.s, self.where, self.opening = script, where, opening
        self.least, self.users, self.queue, self.goal = {}, collections.defaultdict(set), collections.deque(), None

    def need(self, *goal):
        self.goal = None
        self.get(*goal)
        while self.queue:
            self.goal = g = self.queue.popleft()
            new, old = getattr(self, g[0])(*g[1:]), self.least[g]
            if new is not None and (old is None or cost(new) < cost(old)):
                self.least[g] = new
                self.queue.extend(self.users[g])
        return self.least[goal]

    def get(self, *goal):
        if self.goal is not None:
            self.users[goal].add(self.goal)
        if goal not in self.least:
            self.least[goal] = None
            self.queue.append(goal)
        return self.least[goal]

    def other(self, text):
        return Need(frozenset([text]), frozenset(), frozenset()) if self.opening is not None else None

    def near(self, k):
        return Need(frozenset(), frozenset([k]), frozenset()) if self.opening is not None else None

    # --- boolean nodes ---

    def holds(self, k, v):
        s, t = self.s, self.s.type(k)
        source = s.refs(k, "m_rValueEntity") or s.refs(k, "m_rState")
        if t == "zinvertedcondition":
            return cheapest(self.get("holds", c, not v) for c in s.refs(k, "m_rCondition"))
        if t.startswith(("volumetrigger", "distancetrigger")):
            return self.trigger(k, v)
        if "cansee" in t:
            return self.sees(k, v)
        if t == "zspatialrangecondition":
            return self.close(k, v)
        if t == "zherokeywordcondition":
            return self.dressed(k, v)
        if t in ("state_get", "stateproxy") or (t.startswith("valuebool") and source):
            return cheapest(self.get("holds", c, v) for c in source)
        if t == "state":
            return self.state(k, v)
        if t.startswith(("valuebool_operation", "enableconditions")) or t == "subjectivecondition":
            return self.combined(k, v)
        if t == "timerconditional":  # its condition, held for a while
            return cheapest(self.get("holds", c, v) for c in s.refs(k, "m_pCondition"))
        if t == "zheroitemcondition":
            return NOTHING if not v else self.other("47 must carry %s" % (
                " or ".join(map(s.title, s.refs(k, HERO_ITEM))) or '"%s"' % s.title(k)))
        if t == "zactoralivecondition" and s.refs(k, "m_rActor"):
            return NOTHING if v else self.other("%s must be dead" % s.name(s.refs(k, "m_rActor")[0]))
        if t == "dialoglinecondition" and s.refs(k, LINE_OF_CONDITION):
            lines = [self.get("starts", d) for a in s.refs(k, LINE_OF_CONDITION) for d in s.dramas_over(a)]
            if not v or lines:
                return cheapest(lines) if v else NOTHING
        if t in ("valuebool", "valuebool_basic"):
            return self.stored(k, v)
        if t.startswith(("actstatecondition", "zactbehaviorstate", "actapproach", "zactbehaviorapproach")):
            return self.acting(k, v)
        if is_drama(t) or t == "dramasituationproxy":
            return NOTHING if not v else self.get("fires", k, "OnStart")
        over = s.dramas_over(k) if t.startswith(("act_", "aol_", "dr")) else []
        if over:  # an act, a line or a conversation being played
            return cheapest(self.get("starts", d) for d in over) if v else NOTHING
        if t.startswith(PROMPTS) and v:
            return self.other('47 must use the prompt "%s"' % s.title(k))
        return self.other('"%s" (%s, which the tool can\'t read) must be %s' % (
            s.title(k), t, "true" if v else "false"))

    def combined(self, k, v):
        parts = self.s.refs(k, "m_aValues")
        op = self.s.value(k, OPERATION) or ALL
        yes = [self.get("holds", p, True) for p in parts]
        no = [self.get("holds", p, False) for p in parts]
        if op in (NONE, NOT_ALL):
            op, v = (ANY if op == NONE else ALL), not v
        if op == ALL:
            return every(yes) if v else cheapest(no)
        if op == ANY:
            return cheapest(yes) if v else every(no)
        if op == ONE_TRUE and v:
            return cheapest(every(no[:n] + [y] + no[n + 1:]) for n, y in enumerate(yes))
        if op == ALL_EQUAL and v:
            return cheapest([every(yes), every(no)])
        if op == ALL_EQUAL:
            return cheapest(every([y, n]) for a, y in enumerate(yes) for b, n in enumerate(no) if a != b)
        return every(no)  # ONE_TRUE false: none is

    def stored(self, k, v):
        """A value kept until a pin changes it."""
        ways = [NOTHING] if bool(self.s.value(k, "m_bValue")) == v else []
        pin = "SetTrue" if v else "SetFalse"
        for e in [k] + self.s.setters[k]:
            ways += [self.get("fires", e, pin), self.get("fires", e, "Toggle")]
            # Set to another value as it changes: that value is v by then.
            ways += [self.get("holds", src, v) for src, out in self.s.pins.get((e, "SetValue"), ()) if out == "OnValue"]
        return cheapest(ways)

    def state(self, k, v):
        control, first = self.s.control.get(k, (None, False))
        first = first or bool(self.s.value(k, "m_bIsCurrent"))
        owner = self.s.owner.get(control)
        # A state inside another is current only while that one is.
        ways = [self.get("holds", owner, True) if v and owner else NOTHING] if first == v else []
        if owner and not v:
            ways.append(self.get("holds", owner, False))
        if v:
            ways += [self.get("fires", e, "SetTrue") for e in [k] + self.s.setters[k]]
        elif control:
            ways += [self.get("fires", e, "SetTrue") for o, (c, _) in self.s.control.items() if c == control and o != k
                     for e in [o] + self.s.setters[o]]
        if control:
            ways += [self.get("fires", e, "NextState") for e in [control] + self.s.setters[control]]
        return cheapest(ways)

    def trigger(self, k, v):
        """An area or a distance: 47's, unless it watches named people."""
        s = self.s
        things = [t for name in KEYWORDS_WATCHED for t in s.refs(k, name)]
        if "keyword" in s.type(k):  # an item, a coin say, that has to get in there
            return NOTHING if not v else self.other('%s must be in the area "%s"' % (
                " or ".join(map(s.title, things)) or "something", s.title(k)))
        watched = s.refs(k, "m_TriggerEntities") + s.refs(k, SPATIALS_WATCHED)
        off = s.value(k, "m_bEnabled") is False
        if off and not v:  # nobody is in an area that is switched off
            return NOTHING
        on = self.get("fires", k, "Enable") if off else NOTHING
        if any(s.is_hero(w) for w in watched) or (
                not watched and "spatial" not in s.type(k) and s.value(k, "m_TriggerOnHitman") is not False):
            return NOTHING if not v else every([on, self.near(k)])
        inside = [w for w in watched if gap_to(s, k, self.where(w)) == 0]
        if bool(inside) == v:
            return on
        who = " or ".join(s.name(w) for w in watched) or "somebody"
        return self.other('%s must be %s the area "%s"' % (who, "in" if v else "out of", s.title(k)))

    def sees(self, k, v):
        s = self.s
        target, who = s.refs(k, "m_rEntity"), s.refs(k, "m_rActor")
        gone = s.gone_refs(k, "m_rActor") + s.gone_refs(k, "m_rEntity")
        if not v:
            return NOTHING
        if gone:
            return self.other('"%s" must be true, but this scene removes %s' % (s.title(k), s.name(gone[0])))
        if not target or s.is_hero(target[0]):
            return self.near(k)
        return self.other("%s must see %s" % (s.name(who[0]) if who else "somebody", s.name(target[0])))

    def close(self, k, v):
        s = self.s
        ends = s.refs(k, "m_rSpatial1") + s.refs(k, "m_rSpatial2")
        gone = s.gone_refs(k, "m_rSpatial1") + s.gone_refs(k, "m_rSpatial2")
        if any(s.is_hero(e) for e in ends) and not gone:
            return self.near(k) if v else NOTHING
        if len(ends) == 1 and gone:
            return NOTHING if not v else self.other("%s must be within %.0f m of %s, but this scene removes %s" % (
                s.name(gone[0]), s.value(k, "m_fDistance") or RANGE_DEFAULT_M, s.name(ends[0]), s.name(gone[0])))
        if len(ends) < 2:
            return self.other('"%s" must be %s' % (s.title(k), "true" if v else "false"))
        places = [self.where(e) for e in ends]
        apart = math.dist(*places) if None not in places else None
        reach = s.value(k, "m_fDistance") or RANGE_DEFAULT_M
        if apart is not None and (apart <= reach) == v:
            return NOTHING
        return self.other("%s and %s must be %s %.0f m of each other (they wait %s apart)" % (
            s.name(ends[0]), s.name(ends[1]), "within" if v else "over", reach,
            "%.0f m" % apart if apart is not None else "an unknown distance"))

    def dressed(self, k, v):
        """What 47 wears or carries. Only his own suit is certain."""
        s = self.s
        words = [s.title(w) for w in s.refs(k, "m_rKeyword") + s.refs(k, HERO_KEYWORD)]
        if s.value(k, OPERATION) == NONE:
            v = not v
        suit = "Prof_Agent47" in words
        if suit == v:
            return NOTHING
        return self.other("47 must %s %s" % ("wear or carry" if v else "not wear", " or ".join(words) or
                                             '"%s"' % s.title(k)))

    def acting(self, k, v):
        """Somebody is at, or on the way to, an act: its drama has started."""
        if not v:
            return NOTHING
        ways = [self.get("starts", d) for a in self.s.refs(k, "m_rActBehavior") for d in self.s.dramas_over(a)]
        return cheapest(ways) if self.opening is not None else None

    # --- pins ---

    def fires(self, k, pin):
        s, t = self.s, self.s.type(k)
        if self.opening is None:
            return None
        ways = [self.get("fires", src, out) for src, out in s.pins.get((k, pin), ())]
        if pin in ("OnTrue", "OnFalse", "OnValue"):
            # A change: it had the other value before.
            ways.append(every([self.get("holds", k, True), self.get("holds", k, False)]))
        elif pin in ("PollTrue", "PollFalse"):
            ways += [every([self.get("fires", k, "Poll"), self.get("holds", c, pin == "PollTrue")])
                     for c in s.refs(k, "m_rValueEntity")]
        elif t.startswith(SIGNALS) and pin in ("Out", "TimeOut"):
            gate = [self.get("holds", c, True) for c in s.refs(k, "m_pCondition") + s.refs(k, SIGNAL_CONDITION)]
            inputs = [self.get("fires", k, p) for p in ("In", "Start", "Signal", "Reset") if s.pins.get((k, p))]
            wait = (s.value(k, TIMER_MS) or 0) / 1000
            if inputs:
                ways.append(every(gate + [cheapest(inputs)]))
            elif t.startswith("timer"):  # it runs from the start, unless it is switched off
                if s.value(k, "m_bEnabled") is not False:
                    ways.append(every(gate + ([self.other("%.0f s must pass" % wait)] if wait >= LONG_WAIT_S else [])))
            else:
                ways.append(self.other('"%s" (%s) must send %s' % (s.title(k), t, pin)))
        elif t == "zactordeathentity" and pin == "OnDead":
            ways.append(self.other("%s must die" % (", ".join(map(s.name, s.refs(k, "m_rActor"))) or "somebody")))
        elif t.startswith(PROMPTS):
            ways.append(self.other('47 must use the prompt "%s"' % s.title(k)))
        elif t == "dramasituationproxy":
            ways += [self.get("starts", d) for d in s.refs(k, DRAMA_OF_PROXY)]
        elif is_drama(t) and not ways:
            ways.append(self.get("starts", k))
        elif not ways and pin not in ("SetTrue", "SetFalse", "Toggle", "SetValue", "Enable", "Done", "Stop",
                                      "NextState"):
            # An act, a line or a role tells of its drama; anything else is something we don't know.
            over = s.uses.get(k) or s.dramas_over(k)
            wait = s.value(k, "m_fActTimeout") if pin == "OnActTimeout" else None
            if wait == FOREVER:
                return None
            if wait and wait >= LONG_WAIT_S and any(d in self.opening.values() for d in over):
                return self.other("%.0f s must pass" % wait)
            ways += [self.get("starts", d) for d in over] if over else [
                self.other('"%s" (%s) must send %s' % (s.title(k), t, pin))]
        return cheapest(ways)

    # --- dramas ---

    def starts(self, d):
        s = self.s
        needs = [self.get("holds", c, True) for c in s.starts_when(d) + s.runs_while(d)]
        for role in s.roles_of(d):
            # Whoever plays an act: that act's own drama has to be running first.
            playing = [self.get("starts", o) for a in s.acts_played(role) for o in s.dramas_over(a) if o != d]
            if playing:
                needs.append(cheapest(playing) if self.opening is not None else None)
        if s.type(d) in TALKS:
            needs.append(self.other("47 must talk to %s" % (", ".join(map(s.name, s.cast[d])) or s.title(d))))
        if self.opening is not None:
            for p in s.cast[d]:
                first = self.opening.get(p)
                if first and first != d and s.outranks(first, d):
                    needs.append(self.get("ends", first))
            needs.append(Need(frozenset(), frozenset(), frozenset([d])))
        return every(needs)

    def ends(self, d):
        """Its enable conditions no longer hold, or it is told it's done."""
        s = self.s
        ways = [self.get("holds", c, False) for c in s.runs_while(d)]
        for k in [d] + s.refs(d, "m_rDrama"):
            ways += [self.get("fires", k, p) for p in ("Done", "Stop") if s.pins.get((k, p))]
        return cheapest(ways)


def gap_to(script, trigger, p):
    """How far p is from a trigger's area (0 inside), or None when the area or p has no place."""
    if p is None:
        return None
    gaps = []
    for shape in script.refs(trigger, "m_Boxes") + script.refs(trigger, "m_Spheres"):
        size, w = script.value(shape, "m_vGlobalSize"), script.scene.world(*shape)
        if w is None:
            continue
        if size is None:
            gaps.append(max(0.0, math.dist(p, script.scene.pos(*shape)) - (script.value(shape, "m_fRadius") or 0.0)))
            continue
        off = []
        for col, axis in enumerate("xyz"):
            length = math.sqrt(sum(w[r][col] ** 2 for r in range(3))) or 1.0
            along = sum(w[r][col] * (p[r] - w[r][3]) for r in range(3)) / length
            off.append(max(0.0, abs(along) - size[axis] / 2))
        gaps.append(math.sqrt(sum(x * x for x in off)))
    radius = script.value(trigger, "m_fRadius")
    if not gaps and radius is not None and script.scene.pos(*trigger):
        gaps.append(max(0.0, math.dist(p, script.scene.pos(*trigger)) - radius))
    return min(gaps, default=None)


# --- One person ------------------------------------------------------------------------------------------------------

Walk = collections.namedtuple("Walk", "waits trigger spot distance after warnings notes partners")


class Finder:
    """Reads one loaded scene: who waits where, and what 47 coming near does to them."""

    def __init__(self, script):
        self.s = script
        placed = lambda k: script.scene.pos(*k)  # noqa: E731
        at_load = Needs(script, placed)
        self.opening, self.waits = {}, {}
        for p in script.people:
            able = [d for d in script.dramas_of[p] if at_load.need("starts", d) is not None]
            self.opening[p] = script.best(able, p, placed(p))
            spots = [script.spot(a) for a in (script.acts_of(self.opening[p], p) if able else ())]
            self.waits[p] = next((q for q in spots if q), None) or placed(p)
        self.needs = Needs(script, lambda k: self.waits.get(k) or placed(k), self.opening)
        self.heights = None

    def walk(self, p):
        """(Walk, None), or (None, why not)."""
        s, waits, found, why = self.s, self.waits[p], [], "no drama of theirs starts because 47 is near"
        if waits is None:
            return None, "no place to wait"
        for d in s.dramas_of[p]:
            need = self.needs.need("starts", d) if d != self.opening[p] else None
            if need is None or not need.triggers:
                continue
            acts = s.acts_of(d, p)
            spots = [q for q in map(s.spot, acts) if q]
            far = max(spots, key=lambda q: math.dist(q, waits), default=None)
            if not acts:
                continue
            if far and math.dist(far, waits) < WALK_M:
                why = "47 sets them off, but only %.0f m" % math.dist(far, waits)
                continue
            if any(o != d and s.outranks(o, d) and within(self.needs.need("starts", o), need) and
                   s.acts_of(o, p) and self.stays(o, p) for o in s.dramas_of[p]
                   if o != self.opening[p] and o not in need.dramas and
                   d not in getattr(self.needs.need("starts", o), "dramas", ())):  # that one comes after this walk
                why = "a drama that wins over the walk keeps them"
                continue
            # Of walks that need as much, the one after the fewest other dramas is told.
            found.append(((cost(need), not far, len(need.dramas)), d, need, far))
        if not found:
            return None, why
        _, d, need, far = min(found, key=lambda f: f[0])
        return self.describe(p, d, need, far), None

    def stays(self, d, p):
        """The drama's last act for the person never ends."""
        return self.s.value(self.s.acts_of(d, p)[-1], "m_fActTimeout") == FOREVER

    def describe(self, p, d, need, far):
        s, waits = self.s, self.waits[p]
        after, ends_at_one = self.afterwards(p, d, need)
        distance = math.dist(far, waits) if far else 0.0
        warnings = ["something else is needed: %s" % o for o in sorted(need.others)]
        notes = []
        if not far:
            warnings.append("the walk's spot was never set (it reads as the map's origin): %s" % ", ".join(
                '"%s"' % s.title(a) for a in s.acts_of(d, p)))
        else:
            low = [a for a in s.acts_of(d, p) if s.spot(a) and self.below_floor(a)]
            if low:
                warnings.append("a spot of the walk lies well below the floor: %s" % ", ".join(
                    '"%s" at %s' % (s.title(a), place(s.spot(a))) for a in low))
        if s.value(p, "m_bStartEnabled") is False:
            warnings.append("switched off when the level loads, so the mod can never pick them")
        if far and ends_at_one and distance < SHORT_WALK_M:
            warnings.append("walks once, %.0f m, and then just stands" % distance)
        triggers = sorted((self.trigger(t, p) + (t,) for t in need.triggers), key=lambda x: x[1] or 0)
        for _, gap, t in triggers:
            if s.type(t).startswith("volumetrigger") and gap is None:
                warnings.append('the area 47 must enter, "%s", could not be read (it has no shape)' % s.title(t))
            if gap is not None and gap >= FAR_TRIGGER_M:
                notes.append("47 has to go %.0f m from them" % gap)
        earlier = len(need.dramas - {d} - set(self.opening.values()))
        if earlier:
            notes.append("after %d earlier scene%s" % (earlier, "" if earlier == 1 else "s"))
        partners = {s.ident(q): s.name(q) for o in need.dramas for q in s.cast[o] if q != p}
        return Walk(waits, "; and ".join(x[0] for x in triggers), far, distance, after, warnings, notes, partners)

    def afterwards(self, p, d, need):
        """(what the person does after the walk, whether it ends for good at one new spot)."""
        s = self.s
        spots = distinct(s.spot(a) for a in s.acts_of(d, p))
        if not spots:
            return "unknown", False
        if self.stays(d, p):
            if len(spots) == 1:
                return "stands there for good", True
            return "visits %d spots and stands at the last one for good" % len(spots), False
        first = self.opening[p]
        if self.repeats(d):  # nothing below it gets a turn
            return ("loops between %d spots" % len(spots), False) if len(spots) > 1 else ("stands there for good", True)
        rest = [o for o in s.dramas_of[p] if o != d and s.acts_of(o, p) and (
            within(self.needs.need("starts", o), need) if o != first else
            not within(self.needs.need("ends", first), need))]
        nxt = s.best(rest)
        if nxt is not None:
            later = distinct(s.spot(a) for a in s.acts_of(nxt, p))
            if nxt == first and len(later) < 2:
                return "walks back to where they waited", False
            if len(later) == 1:
                return "then stands at %s for good" % place(later[0]), len(distinct(spots + later)) == 1
            spots = later or spots
        if len(spots) == 1:
            return "stands there for good", True
        return "loops between %d spots" % len(spots), False

    def repeats(self, d):
        """Whether the drama plays again and again: no cooldown, and its conditions outlast 47 being near."""
        s = self.s
        return not s.value(d, "m_nCooldown") and not any(self.live(c) for c in s.starts_when(d) + s.runs_while(d))

    def live(self, k, seen=()):
        """Whether a condition follows 47 as he comes and goes, rather than a value that was set."""
        s, t = self.s, self.s.type(k)
        if k in seen or t in ("valuebool", "valuebool_basic", "state"):
            return False
        if t.startswith(("volumetrigger", "distancetrigger", "zspatialrange")) or "cansee" in t:
            return True
        parts = [c for name in ("m_aValues", "m_rCondition", "m_rValueEntity") for c in s.refs(k, name)]
        return any(self.live(c, seen + (k,)) for c in parts)

    def below_floor(self, act):
        """Whether the act is BELOW_M under everything near it in plan (with nothing near: under everything), and no
        person or other act around it is on its level."""
        s = self.s
        if self.heights is None:
            self.heights = [(k, s.spot(k)) for k in s.acts] + [(k, s.scene.pos(*k)) for k in s.people]
            self.heights = [(k, q) for k, q in self.heights if q]
        me = s.spot(act)
        rest = [q for k, q in self.heights if k != act and math.dist(q, me) > 0.5]
        near = [q for q in rest if math.dist(q[:2], me[:2]) <= BELOW_NEAR_M]
        if any(math.dist(q[:2], me[:2]) <= OWN_LEVEL_M and abs(q[2] - me[2]) <= BELOW_M for q in rest):
            return False
        return bool(rest) and all(q[2] - me[2] > (BELOW_M if near else 0.0) for q in near or rest)

    def trigger(self, t, p):
        """(what 47 does, in words, how far that is from the person or None when it can't be told)."""
        s, waits, kind = self.s, self.waits[p], self.s.type(t)
        if "cansee" in kind:
            who = next(iter(s.refs(t, "m_rActor")), None)
            at = self.needs.where(who) if who else None
            gap, text = math.dist(at, waits) if at else None, "%s sees 47" % (s.name(who) if who else "somebody")
        elif kind == "zspatialrangecondition":
            other = [e for e in s.refs(t, "m_rSpatial1") + s.refs(t, "m_rSpatial2") if not s.is_hero(e)]
            at = self.needs.where(other[0]) if other else None
            gap = math.dist(at, waits) if at else None
            text = "47 comes within %.0f m" % (s.value(t, "m_fDistance") or RANGE_DEFAULT_M)
        else:
            gap, shapes = gap_to(s, t, waits), s.refs(t, "m_Boxes") + s.refs(t, "m_Spheres")
            if gap is None and kind.startswith("volumetrigger"):
                return '47 enters an area that could not be read ("%s")' % s.title(t), None
            at = s.scene.pos(*(shapes[0] if shapes else t))
            text = "47 enters the area" if shapes else "47 comes within %.0f m" % (s.value(t, "m_fRadius") or 0)
        where = "they wait in it" if gap == 0 and "cansee" not in kind else \
            "%.0f m from them" % gap if gap is not None else "unknown distance"
        return "%s at %s, %s (\"%s\")" % (text, place(at), where, s.title(t)), gap


def distinct(spots):
    out = []
    for q in spots:
        if q and all(math.dist(q, o) > SAME_SPOT_M for o in out):
            out.append(q)
    return out


def place(q):
    return "(%.0f, %.0f, %.0f)" % tuple(q) if q else "an unknown place"


# --- The mod's own tables --------------------------------------------------------------------------------------------

ROW = re.compile(r'\s*\{"([^"]+)", "([0-9a-fA-F-]{36})", "((?:[^"\\]|\\.)*)"'
                 r'(?:, TargetDecision::(Prefer|Decline)(?:(?<=Prefer), (OnlyIn|NotIn)\(("\w+"(?:, "\w+")*)\))?)?\}')
NORMAL_MAP = "normal_map"  # what a limit calls the normal map (kNormalMap, MoverTable.h)
GUID = re.compile(r'"([0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12})"')


class Limit(collections.namedtuple("Limit", "rule versions")):
    """The versions of a scene a decision covers (MapVersions, MoverTable.h), "" being the normal map: "OnlyIn" these,
    or everywhere but "NotIn" these."""

    def covers(self, version):
        return (version in self.versions) == (self.rule == "OnlyIn")

    def text(self):
        return "%s(%s)" % (self.rule, ", ".join('"%s"' % (v or NORMAL_MAP) for v in sorted(self.versions)))


EVERY_VERSION = Limit("NotIn", frozenset())


def read_people_rows(path, decided=False):
    """{lower-case scene: {repository id: (name, decision or None, Limit)}} of TargetDecisions.inc or StoryTargets.inc.
    A row that can't be read is a ValueError: its person would be proposed. decided: every row must have a decision."""
    out = collections.defaultdict(dict)
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            m = ROW.match(line)
            if m and (m[4] or not decided):
                named = frozenset("" if v == NORMAL_MAP else v for v in re.findall(r"\w+", m[6] or ""))
                out[m[1].lower()][m[2].lower()] = (m[3], m[4], Limit(m[5], named) if named else EVERY_VERSION)
            elif line.lstrip().startswith("{"):
                raise ValueError("%s line %d is no row {scene, id, name%s}: %s" % (
                    path, n, ', TargetDecision::Prefer or Decline, and after Prefer only: OnlyIn("a", "b") or '
                    'NotIn("a", "b")' if decided else "", line.strip()))
    return out


def option_exclusions(src):
    """{option: the repository ids its definition names}: its notTargets and removed people."""
    with open(os.path.join(src, "Variants.cpp"), encoding="utf-8") as f:
        text = gm.strip_comments(f.read())
    return {m[1]: set(GUID.findall(m[2])) for m in
            re.finditer(r'const VariantOption k\w+\s*\{\s*"(\w+)"(.*?)\};', text, re.S)}


def read_tiers(path):
    """{(lower-case scene, variant): {repository id: tier}} of MoverTable.inc."""
    out = {}
    for (scene, variant), lines in gm.kept_blocks(path).items():
        rows = [m for m in map(gm.ROW.match, lines) if m]
        out[scene.lower(), variant] = {m["repo"].lower(): m["tier"] for m in rows}
    return out


def version_for(tiers, scene, variants):
    """The version whose mover table a load uses: the first variant with one, else the normal map (ChooseMoverTable)."""
    return next((v for v in variants if (scene, v) in tiers), "")


def read_recordings(logs, sources):
    """{(lower-case scene, variant): {repository id: [bounding diagonal of each load that sampled the person]}}, from
    each load's first usable census (a later one may have caught the walk 47 set off); the same load in two logs counts
    once."""
    first = {}
    for path in logs:
        with open(os.devnull, "w") as quiet, contextlib.redirect_stderr(quiet):
            for scene, stamp, actors, _, _, variant, *_ in gm.all_censuses(path, sources):
                if variant is not None and variant not in gm.REMOVED_VARIANTS and \
                        variant not in sources.full_only_options:
                    first.setdefault((scene.lower(), variant, stamp), actors)
    out = collections.defaultdict(lambda: collections.defaultdict(list))
    for (scene, variant, _), actors in first.items():
        for a in actors:
            if a["repo"] and int(a["samples"]) >= gm.MIN_SAMPLES:
                out[scene, variant][a["repo"].lower()].append(float(a["diag"]))
    return out


def mostly_standing(diagonals):
    return sum(d < STANDING_M for d in diagonals) >= STANDING_SHARE * len(diagonals)


# --- Loads -----------------------------------------------------------------------------------------------------------

# label: the option's name ("": the normal map); start: the bricks it loads from; ours: Freelancer's own of them (the
# scene first); tables: the variants whose mover table it may use, best first; story: the contract's mild scene, whose
# story targets count; never: more people who are never targets; deletes: what the fix brick deletes; scenes_of:
# reads the scenes a brick names, for a spec that finds its bricks by them, else None.
Load = collections.namedtuple("Load", "scene label start ours tables story never deletes scenes_of")


def loads_of(args, path, option_names, newest, reader, sources, options, sealed):
    """(the loads of a map's mild scene and of its variants, notes)."""
    start = va.freelancer_start(newest, args.contracts, path)
    scene, notes = path.lower(), []
    out = [Load(scene, "", start, start, [], scene, set(), set(), None)]
    exclusions = option_exclusions(args.src)
    for name in option_names:
        if args.option and name not in args.option:
            continue
        if name in sources.full_only_options:
            v = next(v for v in sources.full if v["option"] == name and not v["appends"])
            spec = va.FULL_SPECS[v["key"]]
            scenes_of = (lambda h: getattr(reader.brick(h), "scenes", None)) \
                if getattr(sca.built_spec(spec), "CLOSURE_BY_SCENES", False) else None
            never = {r.lower() for r in v["never"]}
            out.append(Load(v["scene"].lower(), name, [spec.SCENE] + sca.layer_temps(spec), [],
                            [v["key"]] if v["layer_of"] else [], scene, never, set(), scenes_of))
            continue
        missing = [n for n, _, h in options[name]["bricks"] if h not in newest]
        if any(not n.startswith("outfits_") for n in missing):
            notes.append("%s: NOT SEARCHED: %s in no mounted package" % (name, ", ".join(missing)))
            continue
        if missing:
            notes.append("%s: read without %s, in no mounted package" % (name, ", ".join(missing)))
        fix = va.FIX_SPECS.get(name)
        out.append(Load(scene, name, start + [h for _, _, h in options[name]["bricks"] if h in newest], start,
                        [name] if options[name]["check"] else [], scene,
                        exclusions.get(name, set()) | {r for r, _ in sealed.get(name, [])},
                        {(d[0], d[1]) for d in fix.DELETES} if fix else set(), None))
    return out, notes


def read_load(load, newest, names, reader):
    """(the load's scene, the bricks it could not read, Freelancer's own bricks: its dedicated targets are theirs)."""
    closure = bb.scene_closure(newest, names, load.start, load.scenes_of)
    bricks, unread = va.load(reader, closure, load.start)
    return va.Scene(bricks, load.deletes), unread, va.freelancer_bricks(newest, closure, load.story, load.ours)[0]


# --- Everybody -------------------------------------------------------------------------------------------------------

class Person:
    """What the loads of one scene said about one repository id. loads: {label: the version whose table it uses};
    recorded: the labels whose table has them as a good walker, whether a walk was found there or not."""

    def __init__(self, name):
        self.name, self.loads, self.walks, self.missed, self.dropped = name, {}, {}, {}, {}
        self.recorded = set()

    def standing(self):
        """The labels they are there on, but neither the scripts nor the recordings have them walk."""
        return [x for x in self.loads if x not in self.walks and x not in self.recorded]

    def limit(self):
        """The limit of a row that prefers them where they walk. A version that several loads use counts as walked on
        when one of them has a walk, in the scripts or in the recordings."""
        walks = {self.loads[x] for x in self.walks} | {self.loads[x] for x in self.recorded}
        stands = set(self.loads.values()) - walks
        # A variant added later is most like the normal map.
        return Limit("OnlyIn", frozenset(walks)) if "" in stands else Limit("NotIn", frozenset(stands))


class Tables:
    """What the mod already knows, and what the recordings saw."""

    def __init__(self, src, recordings):
        self.decisions = read_people_rows(os.path.join(src, "TargetDecisions.inc"), decided=True)
        self.story = read_people_rows(os.path.join(src, "StoryTargets.inc"))
        self.tiers = read_tiers(os.path.join(src, "MoverTable.inc"))
        self.recordings = recordings

    def version(self, load):
        return version_for(self.tiers, load.scene, load.tables)

    def recorded_good(self, load, repo):
        return self.tiers.get((load.scene, self.version(load)), {}).get(repo) == "GoodWalker"

    def diagonals(self, scene, versions, repo):
        """How far the recordings of these versions of a scene saw a person move."""
        return [d for v in sorted(versions) for d in self.recordings.get((scene, v), {}).get(repo, [])]

    def why_dropped(self, load, repo, shared, in_mission):
        """Why a person is no proposal under a load, or None."""
        # Where nobody recorded them, the map's other versions are the best guess.
        diagonals = self.diagonals(load.scene, {self.version(load)}, repo) or \
            self.diagonals(load.scene, {v for s, v in self.recordings if s == load.scene}, repo)
        if self.recorded_good(load, repo):
            return "already a good walker"
        if repo in self.story.get(load.story, {}) or repo in load.never or in_mission:
            return "can never be a target"
        if shared:
            return "repository id shared by several people"
        if diagonals and not mostly_standing(diagonals):
            return "recorded moving in %d of %d loads" % (sum(d >= STANDING_M for d in diagonals), len(diagonals))
        return None


def search(load, script, tables, mission, people):
    """Adds what one load says to people ({repository id: Person}). Returns everybody in the load (Script.ident)."""
    finder = Finder(script)
    by_repo = collections.defaultdict(list)
    for p in script.people:
        repo = sa.repo_of(script.scene, *p)
        if repo:
            by_repo[repo].append(p)
    for repo, same in by_repo.items():
        p = same[0]
        person = people.setdefault(repo, Person(script.name(p)))
        person.loads[load.label] = tables.version(load)
        if tables.recorded_good(load, repo):
            person.recorded.add(load.label)
        walk, why = finder.walk(p)
        if walk is None:
            person.missed[load.label] = why
            continue
        person.walks[load.label] = walk
        dropped = tables.why_dropped(load, repo, len(same) > 1, p[0] in mission)
        if dropped:
            person.dropped[load.label] = dropped
    return {script.ident(p) for p in script.people}


def label_text(label):
    return label or "the normal map"


def label_and_record(person, label):
    return label_text(label) + (" (recorded as a good walker there)" if label in person.recorded else "")


def warnings_of(person, walk, labels, present):
    """The walk's own warnings, plus who is missing under which of the scene's loads."""
    out = list(walk.warnings)
    gone = [x for x in labels if x not in person.loads]
    if gone:
        out.append("not there on: %s" % ", ".join(map(label_text, gone)))
    for ident, name in sorted(walk.partners.items(), key=lambda kv: kv[1]):
        gone = [x for x in person.loads if ident not in present[x]]
        if gone:
            out.append("%s, who takes part, is not there on: %s" % (name, ", ".join(map(label_text, gone))))
    return out


def entry(scene, repo, person, tables, labels, present):
    """(doubtful, the lines about one found person)."""
    kept = [x for x in person.walks if x not in person.dropped] or list(person.walks)
    walk = person.walks[kept[0]]
    warnings = warnings_of(person, walk, labels, present)
    diagonals = tables.diagonals(scene, set(person.loads.values()), repo)
    seen = "standing in %d of %d recorded loads" % (sum(d < STANDING_M for d in diagonals), len(diagonals)) \
        if diagonals else "not recorded"
    lines = ["%s" % person.name,
             "    waits at %s" % place(walk.waits),
             "    starts when %s" % walk.trigger,
             "    walks to %s" % ("%s, %.0f m away; %s" % (place(walk.spot), walk.distance, walk.after) if walk.spot
                                  else "a spot that was never set"),
             "    recordings: %s" % seen,
             "    found on: %s" % ("all %d loads" % len(labels) if len(person.walks) == len(labels) > 1 else
                                   ", ".join(map(label_text, person.walks)))]
    notes, unfound = list(walk.notes), [x for x in person.loads if x not in person.walks]
    if person.dropped:
        notes.append("found but left out on: %s" % ", ".join("%s (%s)" % (label_text(x), why)
                                                             for x, why in person.dropped.items()))
    if unfound:
        notes.append("there but not found on: %s" % ", ".join(label_and_record(person, x) for x in unfound))
    shared = [x for x in person.standing() if person.limit().covers(person.loads[x])]
    if shared:
        notes.append("no limit can leave out %s: same mover table as a version they walk on" %
                     ", ".join(map(label_text, shared)))
    lines += ["    WARNING: %s" % w for w in warnings] + ["    note: %s" % n for n in notes]
    return bool(warnings), lines


def paste_row(scene, repo, person):
    limit = person.limit()
    return '{"%s", "%s", "%s", TargetDecision::?%s},' % (scene, repo, person.name.replace('"', "'"),
                                                         ", " + limit.text() if limit.versions else "")


def disagreements(person, limit):
    """Lines about the loads where a preferred person's row and the tool disagree."""
    standing = ["%s (%s)" % (label_text(x), person.missed[x]) for x in person.standing()
                if limit.covers(person.loads[x])]
    walking = [label_text(x) if x in person.walks else label_and_record(person, x) for x in person.loads
               if x not in person.standing() and not limit.covers(person.loads[x])]
    return (["    CHECK: preferred, but no walk was found, on: %s" % ", ".join(standing)] if standing else []) + \
        (["    CHECK: walks, but the row's limit leaves out: %s" % ", ".join(walking)] if walking else [])


def report_scene(scene, people, tables, labels, present):
    """Prints the scene's proposals. Returns how many are (doubtful, proposed)."""
    decided = tables.decisions.get(scene, {})
    groups, counts = {True: [], False: []}, collections.Counter()
    for repo, person in sorted(people.items(), key=lambda kv: kv[1].name):
        if not person.walks:
            continue
        if repo in decided:
            counts["already decided"] += 1
        elif all(x in person.dropped for x in person.walks):
            counts[re.sub(r" in \d+ of .*", "", next(iter(person.dropped.values())))] += 1
        else:
            doubtful, lines = entry(scene, repo, person, tables, labels, present)
            groups[doubtful].append("\n  ".join(lines) + "\n" + paste_row(scene, repo, person))
    print("\n=== %s" % scene)
    if not any(s == scene for s, _ in tables.tiers):
        print("No recorded table: record this scene before a decision can count.")
    print("Loads read: %s" % ", ".join(map(label_text, labels)))
    print("Found but left out: %s" % (", ".join("%d %s" % (n, w) for w, n in counts.most_common()) or "nobody"))
    for doubtful, title in ((False, "PROPOSED"), (True, "DOUBTFUL")):
        print("\n%s: %d" % (title, len(groups[doubtful])))
        for text in groups[doubtful]:
            print("\n  " + text)
    return len(groups[True]), len(groups[False])


def report_decided(scene, people, tables, labels, present):
    """Prints the scene's decided people. Returns a Counter of (decision, "found", "missed" or "to check")."""
    counts = collections.Counter()
    print("\n=== %s" % scene)
    print("Loads read: %s" % ", ".join(map(label_text, labels)))
    for repo, (name, decision, limit) in tables.decisions.get(scene, {}).items():
        person = people.get(repo)
        title = "%s: %s" % (decision.upper(), name)
        if person is not None:  # to catch a row that carries another person's id
            title += "\n    the game calls them: %s" % person.name
        if limit.versions:
            title += "\n    limited: " + limit.text()
        checks = disagreements(person, limit) if person is not None and decision == "Prefer" else []
        if checks:
            title += "\n" + "\n".join(checks)
            counts[decision, "to check"] += 1
        if person is None or not person.walks:
            why = "not in the loads read" if person is None else "; ".join(unique(person.missed.values()))
            there = "\n    there on: %s" % ", ".join(map(label_text, person.loads)) if person is not None else ""
            print("\n  %s\n    MISSED by the script reading: %s%s\n    id %s" % (title, why, there, repo))
            counts[decision, "missed"] += 1
            continue
        doubtful, lines = entry(scene, repo, person, tables, labels, present)
        dropped = all(x in person.dropped for x in person.walks)
        verdict = "MISSED by a filter: %s" % "; ".join(unique(person.dropped.values())) if dropped else \
            "found, %s" % ("DOUBTFUL" if doubtful else "PROPOSED")
        print("\n  %s\n    %s\n  %s\n    id %s" % (title, verdict, "\n  ".join(lines[1:]), repo))
        counts[decision, "missed" if dropped else "found"] += 1
    return counts


def run_map(args, map_name, scenes, names, tables, sources, options, sealed, totals, unread):
    chunk = va.CHUNKS[map_name]
    folders = [os.path.join(args.packages, f) for f in ("chunk%d" % chunk, "chunk0sparse", "chunk0")]
    if not glob.glob(os.path.join(folders[0], "chunk%d*.rpkg" % chunk)):
        print("\n=== %s: SKIPPED: its packages (chunk%d) are not in %s" % (map_name, chunk, args.packages))
        return
    path, option_names = scenes["mild"]
    partly = args.option and not set(option_names) <= set(args.option)
    newest, _ = bb.gp.load_newest(args.cache, args.patch_level, (0, chunk))
    with tempfile.TemporaryDirectory() as tmp:
        reader = va.Reader(argparse.Namespace(json=[], bin=[tmp], deck=unique(folders), cache=args.cache,
                                              patch_level=args.patch_level), chunk, newest)
        loads, notes = loads_of(args, path, option_names, newest, reader, sources, options, sealed)
        found, present = collections.defaultdict(dict), collections.defaultdict(dict)
        for load in loads:
            scene, missing, mission = read_load(load, newest, names, reader)
            present[load.scene][load.label] = search(load, Script(scene, names), tables, mission, found[load.scene])
            for h in missing:
                maps = unread.setdefault("%s (%s)" % (bb.gp_name(h), reader.failed.get(h, "not read")), [])
                if map_name not in maps:
                    maps.append(map_name)
    print("\n##### %s" % map_name)
    for line in notes:
        print(line)
    if partly:
        print("Only some versions were read: the limit of a row to paste knows nothing of the others.")
    for scene, people in found.items():
        report = report_decided if args.decided else report_scene
        result = report(scene, people, tables, list(present[scene]), present[scene])
        totals.update(result if args.decided else {"DOUBTFUL": result[0], "PROPOSED": result[1]})


def parse_args(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--packages", required=True, help="the folder that holds the chunk<N> folders")
    ap.add_argument("--cache", required=True, help="rpkg metadata folder")
    ap.add_argument("--names", required=True, help="hash list (hash.TYPE,path lines)")
    ap.add_argument("--logs", required=True, help="the folder of recordings (FreelancerRandomizer-*.log)")
    ap.add_argument("--map", action="append", help="only this map (repeatable)")
    ap.add_argument("--option", action="append", help="only this map variant, with the normal map (repeatable)")
    ap.add_argument("--decided", action="store_true", help="check the tool against the people already decided")
    ap.add_argument("--contracts", default=os.path.expanduser("~/peacock/contractdata"),
                    help="Peacock's contractdata folder, for the bricks a contract adds to its scene (default: "
                         "%(default)s; without it, the scene's own mission brick)")
    ap.add_argument("--src", default=os.path.join(REPO, "src", "randomizer", "core"),
                    help="the folder of Variants.cpp and the mod's tables (default: this repository's)")
    ap.add_argument("--patch-level", type=int, default=4, help="the highest package patch read (default: %(default)s)")
    args = ap.parse_args(argv)
    for path in (args.packages, args.cache, args.names, args.logs, args.src):
        if not os.path.exists(path):
            ap.error("%s does not exist" % path)
    return ap, args


def main(argv=None):
    ap, args = parse_args(argv)
    maps = {m: s for m, s in va.parse_scenes(args.src).items() if "mild" in s}
    options = va.parse_variants(args.src)[1]
    for m in args.map or []:
        if m not in maps:
            ap.error("unknown map %s (one of: %s)" % (m, ", ".join(sorted(maps))))
    chosen = {m: s for m, s in maps.items() if not args.map or m in args.map}
    for o in args.option or []:
        if not any(o in s["mild"][1] for s in chosen.values()):
            ap.error("%s is no variant of the maps chosen" % o)
    if args.option:
        chosen = {m: s for m, s in chosen.items() if set(args.option) & set(s["mild"][1])}
    sources = gm.Sources(REPO)
    recordings = read_recordings(sorted(glob.glob(os.path.join(args.logs, "FreelancerRandomizer-*.log"))), sources)
    if not recordings:
        ap.error("no usable recording in %s" % args.logs)
    try:
        tables = Tables(args.src, recordings)
    except ValueError as e:
        ap.error(str(e))
    names = bb.load_names(args.names)
    bb.NAMES.update(names)
    sealed = sa.read_rows(os.path.join(args.src, "SealedActors.inc"))
    totals, unread = collections.Counter(), {}  # unread: {brick and why: its maps}
    print("Our own bricks are not read, apart from the people a fix brick deletes.")
    for map_name, scenes in chosen.items():
        run_map(args, map_name, scenes, names, tables, sources, options, sealed, totals, unread)
        sys.stdout.flush()
    if unread:
        print("\n##### Bricks that could not be read")
        for brick, where in unread.items():
            print("%s: %s" % (brick, ", ".join(where)))
    print("\n##### Total: %s" % ", ".join("%s %d" % (" ".join(k) if isinstance(k, tuple) else k, n)
                                          for k, n in sorted(totals.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
