#!/usr/bin/env python3
"""Surfaces for the moved safes' clues (placement.py's rule 5): for every safe a spec moves, the places on a surface
within RADIUS_M of it where its clues could lie (scene_audit.surface_of with model bounds: furniture an item of
IOI's confirms, or a flat top, such as a table, a counter, a crate, a barrel, a cart, a car's roof), and a pick for
each of its clues, the clues on a surface staying where they are while they pass the surface check (surface_place;
one that fails takes a new place). It prints the picks as spec lines; a clue with no
free surface within RADIUS_M stays on the floor (its spec entry's floor_why says so). No safe moves for its clues, and
nothing is added for them (the user's decision of 2026-12-04).

A pick (clue_points, pick_clues):
- the surface: surface_of passes it, measured (at least SURFACE_HEIGHT's 0.35 m above the highest walking floor beside
  it, placement.floor_under; a table's, a desk's or a counter's top by its model bounds; nothing over it, by origin
  or by bounds: a mat laid over the table; not inside another model), with the main island's
  navmesh floor within placement.TABLE_PLAN in plan and placement.TABLE_BELOW below (47 stands there: not in a sealed
  room, not past a fence);
- CLUE_MIN_M to RADIUS_M from its safe in plan, within CLUE_DZ_M of the safe's height;
- at least CLUE_GAP_M from every other clue (CLUE_GAP_DZ in height), SPOT_GAP_M from every spot (a safe, a crate, the
  supplier, a mule), placement.ACT_GAP_M from every act (an NPC stands there);
- the nearer surfaces first (searched out to 12 m, then 20 m, then RADIUS_M), spread round the safe, the safes taking
  a clue's place each in turn.

A clue with no free surface lies on the floor against a wall (placement's rule 6; WallJudge, pick_wall_places): the
navmesh's boundary sampled WALL_IN_M inward round its safe, a place passing scene_audit.clue_floor_problems (the
wall the level's architecture by the build's own --bin model bounds), in reach, in the safe's room, within FLOOR_DZ_M
of its height, OTHER_SAFE_M from other safes, clear of acts, spots and other clues; the nearest to its old place,
corners scoring placement.CORNER_BONUS_M while under placement.corner_cap, the safes with the fewest places picking
first. An old floor place that passes stays. Give it every --bin folder the build reads, so it judges the walls as
the build does.

The PRIMs of the models round every clue on a surface (the surface, and what may lie over it: measured_things) are
extracted into --prim-out (a --bin folder of the package build: the build's surface_of reads the bounds from there;
build_bricks.model_extents), so the build measures each clue's surface and what covers it as the search did.

    python3 -I tools/variants/clue_surfaces.py --variant gardenshow --cache build-variants/cache \\
        --json build-variants/json --names third_party/zhmtools/hash_list.txt --bin build-variants/audit/dartmoor \\
        ... (every --bin of the build: build-variants/audit/<map>, build-variants/gluttony/raw) \\
        --bin build-variants/spotmoves-raw --deck build-variants/deckcopy/chunk3 \\
        --deck build-variants/deckcopy/chunk0 --deck build-variants/deckcopy/chunk0sparse \\
        --prim-out build-variants/spotmoves-raw
    python3 -I tools/variants/clue_surfaces.py --variant badboy --built build-variants/built ... \\
        --bin build-variants/audit/sapienza --navp build-variants/raw/icon/raw \\
        --deck build-variants/deckcopy/chunk26 ...

--variant badboy reads the full Icon with the full Bad Boy's layer (its props and acts too) from the package build's
bricks (--built) and The Icon's navmesh, for icon_spec's SPOT_MOVES.
"""
import argparse
import math
import os
import re
import shutil
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "rpkg"))

import brick_edit as be  # noqa: E402
import build_bricks as bb  # noqa: E402

sys.modules.setdefault("build_bricks", bb)
import scene_audit as sca  # noqa: E402
import placement as pl  # noqa: E402
import rpkg  # noqa: E402
import spot_fix  # noqa: E402
import spotfix_spec  # noqa: E402
import variant_audit as va  # noqa: E402

RADIUS_M = 30.0
STEPS_M = (12.0, 20.0, RADIUS_M)
CLUE_MIN_M = 3.0
CLUE_DZ_M = 3.0  # its floor about the safe's: not a story up or down
CLUE_GAP_M = 2.0
CLUE_GAP_DZ = 1.5
SPOT_GAP_M = 1.5
STAND_GAP_M = 0.75  # the navmesh ends about 0.3-0.5 m short of a prop it goes round
STAND_UNKNOWN_M = 1.0  # a surface whose bounds are not readable: the floor this close to the clue in plan
# Clues that take their safe's first surface (the user's requests): The Icon's Safe04 Clue05 lay "on a table" by
# ItemSpawner43 before 976b0cf (the spawner is on the ground by the crew entrance's flight cases, 0.04 m above the
# floor: it lay on the floor there too) and on the floor after; it goes onto a surface when one is free (none is:
# icon_spec._CREW_GATE).
FIRST = (0x9876DF95BFF0401C,)
TOP_GRID = (-0.5, 0.0, 0.5)  # a flat top's points: these fractions of its free half sizes along its axes


def top_points(scene, h, i, box):
    """Points on a flat top: its middle and, over a wide top, a grid inside its inset (a vehicle: its roof's middle)."""
    w = scene.world(h, i)
    fr = sca.top_frame(w, box)
    if fr is None:
        return []
    top, half, center, cols = fr
    vehicle = "/vehicles/" in scene_path(scene, h, i).lower()
    room = [half[a] * sca.TOP_VEHICLE_SPAN * 0.8 if vehicle else half[a] - sca.TOP_INSET_M - 0.05 for a in range(2)]
    if min(room) < 0:
        return []
    out = []
    for fx in TOP_GRID:
        for fy in TOP_GRID:
            lx = center[0] + fx * room[0] / cols[0]
            ly = center[1] + fy * room[1] / cols[1]
            out.append((w[0][0] * lx + w[0][1] * ly + w[0][3], w[1][0] * lx + w[1][1] * ly + w[1][3], top))
    return out


def scene_path(scene, h, i):
    b = scene.B[h]
    return bb.NAMES.get(b.temp_refs[b.temp["subEntities"][i]["entityTypeResourceIndex"]][1], "")


def furniture_points(scene, names, h, i, p):
    """Points on furniture (scene_audit.SURFACE_WORDS) by what IOI placed on it: from each item at its height
    toward the furniture's origin."""
    out = []
    for h2, i2, k2, path2, r in sca.near_things(scene, names, p, sca.SURFACE_PLAN_M):
        lf = sca.leaf(path2)
        if k2 == "blocker" or any(w in lf for w in sca.NOT_RESTING_WORDS) or any(w in lf for w in sca.SURFACE_WORDS):
            continue
        if not 0.3 <= r[2] - p[2] <= sca.SURFACE_HEIGHT[1]:
            continue
        d = pl.plan_d(r, p)
        for frac in (0.35, 0.5):
            if d < frac:
                out.append((p[0], p[1], r[2]))
            else:
                out.append((r[0] + (p[0] - r[0]) * frac / d, r[1] + (p[1] - r[1]) * frac / d, r[2]))
    return out


def surface_entity(scene, names, q, on):
    """(brick, index) of the surface surface_of's description names, near q."""
    ent = int(re.search(r" ([0-9a-f]{16}) ", on).group(1), 16)
    for h, i, k, path, p in sca.near_things(scene, names, q, sca.TOP_NEAR_M):
        if scene.B[h].tblu["subEntities"][i]["entityId"] == ent:
            return h, i
    return None


def stand_gap(scene, h, i, box, f):
    """How far in plan the floor point f is from the model's footprint (its bounds box at its world matrix)."""
    inv = sca.inverse3(scene.world(h, i))
    w = scene.world(h, i)
    v = [f[c] - w[c][3] for c in range(3)]
    loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
    cols = [math.sqrt(sum(w[r][c] ** 2 for r in range(3))) for c in range(2)]
    out = [max(box[0][a] - loc[a], 0.0, loc[a] - box[1][a]) * cols[a] for a in range(2)]
    return math.hypot(*out)


def crowded(scene, names, q, skip):
    """Whether a small thing (a cup, a bottle) or an item spawner's place is within scene_audit.SURFACE_CLEAR_M of
    q at its height: no room for a clue there."""
    return any((h, i) not in skip and k in ("small", "item") and pl.plan_d(p, q) < sca.SURFACE_CLEAR_M and
               abs(p[2] - q[2]) < 0.2 for h, i, k, path, p in sca.near_things(scene, names, q, 1.0))


def clashes(scene, names, q, skip):
    """Whether scene_audit.audit (the variant audit's clash check, and the spot fix's in spot_fix.check) would fail
    a clue at q: a prop within CLASH_M of it in plan, CLASH_DZ_LOW to CLASH_DZ_HIGH above it (the surface it lies on
    too, when its origin is that near the top; not a loose thing lying beside it on its surface: beside_clue), or
    inside a collision box or capsule that stops 47."""
    for h, i, k, path, p in sca.near_things(scene, names, q, sca.NEAR_M + 2.5):
        if (h, i) in skip:
            continue
        if k == "prop" and pl.plan_d(p, q) < sca.CLASH_M and sca.CLASH_DZ_LOW <= p[2] - q[2] <= sca.CLASH_DZ_HIGH and \
                not sca.beside_clue(path, pl.plan_d(p, q), p[2] - q[2]):
            return True
        if k == "blocker" and scene.prop(h, i, "m_bCollideHitman")[0] is not False:
            shape = sca.blocker_shape(scene.P[h][i])
            if shape is not None and sca.in_blocker(q, scene.world(h, i), shape, sca.CLUE_BOX_MARGIN)[0]:
                return True
    return False


def clue_points(scene, names, mesh, island, floor_z, center, extent, skip, freelancer_mesh=None, rooms=None,
                avoid=()):
    """[(plan distance, point, surface description)] of the places on a surface within RADIUS_M of center: on a
    surface (surface_of), the floor 47 stands on to reach it on the main island (placement.table_floor; with
    freelancer_mesh, not in a room the option closes), with room for it (crowded) and at most STAND_GAP_M from the
    surface's footprint (no wall between: a table inside a closed house, by its window; bounds not readable:
    STAND_UNKNOWN_M from the clue); with rooms (placement.door_rooms), on its safe's side of every door; clear of the
    clash check (clashes)."""
    out, seen = [], set()
    for h, i, k, path, p in sca.near_things(scene, names, center, RADIUS_M + 2.0):
        if (h, i) in skip or abs(p[2] - center[2]) > CLUE_DZ_M:
            continue
        pts = []
        if sca.is_flat_top(path, k):
            box = extent(h, i)
            if box is not None:
                pts += top_points(scene, h, i, box)
        lf = sca.leaf(path)
        if k in ("prop", "setpiece") and any(w in lf for w in sca.SURFACE_WORDS) and \
                not any(w in lf for w in sca.NOT_SURFACE_WORDS):
            pts += furniture_points(scene, names, h, i, p)
        own = scene.B[h].tblu["subEntities"][i]["entityId"]
        for q in pts:
            q = tuple(round(x, 2) for x in q)
            key = (round(q[0], 1), round(q[1], 1), round(q[2], 1))
            d = pl.plan_d(q, center)
            if key in seen or not CLUE_MIN_M <= d <= RADIUS_M or abs(q[2] - center[2]) > CLUE_DZ_M:
                continue
            on, why = surface_place(scene, names, mesh, island, floor_z, center, q, extent, skip, freelancer_mesh,
                                    rooms, avoid=avoid)
            # A point made on one thing is judged on that thing: the chair's point by a cafe table, with the table's
            # newspaper at its height, hangs over the chair's seat.
            if on and int(re.search(r" ([0-9a-f]{16}) ", on).group(1), 16) == own:
                seen.add(key)
                out.append((d, q, on))
    return sorted(out)


def surface_place(scene, names, mesh, island, floor_z, center, q, extent, skip, freelancer_mesh=None, rooms=None,
                  kept=False, avoid=()):
    """(surface description, None) when a clue of the safe at center may lie at q on a surface (clue_points' rules but
    the distance); else (None, why). The floor under it is placement.floor_under's (the highest beside it), the
    surface's top measured by its model bounds, nothing lying over it (scene_audit.surface_of, measured). kept (a
    clue the spec has there): the clash check is the build's (the variant audit's, on the variant's new things only),
    not this finder's stricter one on every prop, so it is not run. avoid: the places of the props the spec moves
    (PROP_MOVES), which spot_fix.check keeps spot_fix.PROP_GAP_M from every clue."""
    near = [p for p in avoid if pl.plan_d(p, q) < spot_fix.PROP_GAP_M and abs(p[2] - q[2]) < CLUE_GAP_DZ]
    if near:
        return None, "%.2f m from a prop the spec moves (at least %.2f m)" % (pl.plan_d(near[0], q),
                                                                           spot_fix.PROP_GAP_M)
    hit, why = pl.table_floor(mesh, island, q, freelancer_mesh)
    if hit is None:
        return None, why
    if rooms is not None and not pl.same_room(mesh, rooms, center, q):
        return None, "across a door from its safe"
    on, why = sca.surface_of(scene, names, q, floor_z(pl.floor_under(mesh, q, hit)), skip, extent, measured=True,
                            low_floor=floor_z(hit[0]))
    if not on:
        return None, why
    if crowded(scene, names, q, skip):
        return None, "crowded: a small thing or an item spawner within %.2f m at its height" % sca.SURFACE_CLEAR_M
    if not kept and clashes(scene, names, q, skip):
        return None, "the clash check fails it"
    ent = surface_entity(scene, names, q, on)
    box = extent(*ent) if ent else None
    if (box is None and hit[3] > STAND_UNKNOWN_M) or \
            (box is not None and stand_gap(scene, ent[0], ent[1], box, hit[0]) > STAND_GAP_M):
        return None, "the floor 47 stands on is too far from the surface"
    return on, None


def pick_clues(safes, cands, taken, spots, acts):
    """{safe: [(point, surface)]}: for each safe (safes: [(safe id, position, clues wanted)]) up to its wanted number
    of its candidates (cands: {safe id: clue_points'}), nearer ones first (STEPS_M), spread round it; taken: the
    points of the clues that stay, spots: the spots' positions, acts: the acts'."""
    got = {sid: [] for sid, _, _ in safes}

    def free(q):
        placed = taken + [c for v in got.values() for c, _ in v]
        return not any(pl.plan_d(q, c) < CLUE_GAP_M and abs(q[2] - c[2]) < CLUE_GAP_DZ for c in placed) and \
            not any(pl.plan_d(q, s) < SPOT_GAP_M and abs(q[2] - s[2]) < pl.SPOT_GAP_DZ for s in spots) and \
            not any(pl.plan_d(q, a) < pl.ACT_GAP_M and abs(q[2] - a[2]) < pl.ACT_GAP_DZ for a in acts)
    for step in STEPS_M:
        busy = [(sid, center, want) for sid, center, want in safes]
        while busy:  # a clue each in turn: no safe takes the surfaces another one's clues need
            left = []
            for sid, center, want in busy:
                if len(got[sid]) >= want:
                    continue
                angs = [math.atan2(c[1] - center[1], c[0] - center[0]) for c, _ in got[sid]]
                best = None
                for d, q, on in cands[sid]:
                    if d > step or not free(q):
                        continue
                    a = math.atan2(q[1] - center[1], q[0] - center[0])
                    spread = min([abs((a - b + math.pi) % (2 * math.pi) - math.pi) for b in angs] or [math.pi])
                    score = spread * 2.0 - d / 10.0
                    if best is None or score > best[0]:
                        best = (score, q, on)
                if best is not None:
                    got[sid].append((best[1], best[2]))
                    left.append((sid, center, want))
            busy = left
    return got


NEAR_SURFACE_M = 3.0


def reserve_near(safes, members, table, moves, cands, taken, spots, acts):
    """{safe: [(clue, (point, surface))]}: each floor clue's nearest free candidate (cands) within NEAR_SURFACE_M of
    its old place, the nearest pairs first."""
    out = {sid: [] for sid, _ in safes}
    placed = []
    pairs = sorted((pl.plan_d(moves[c]["to"], p), c, sid, p, on) for sid, _ in safes for c in members[sid]
                   if c not in table for d, p, on in cands[sid] if pl.plan_d(moves[c]["to"], p) <= NEAR_SURFACE_M)
    done = set()
    for _, c, sid, p, on in pairs:
        if c in done or not free_place(p, taken + placed, spots, acts):
            continue
        out[sid].append((c, (p, on)))
        placed.append(p)
        done.add(c)
    return out


def assign_picks(clues, picks, moves):
    """{clue: (point, surface)}: a safe's surface picks (pick_clues') shared among the clues that take them, each pick
    to the clue nearest it (the nearest pair first): a clue by a table takes that table (Garden Show's availableSafe02
    Clue05 lay on the floor 2.3 m from a cast-iron table another of its safe's clues took)."""
    out, left = {}, list(range(len(picks)))
    pairs = sorted((pl.plan_d(moves[c]["to"], picks[k][0]), n, k) for n, c in enumerate(clues) for k in left)
    for _, n, k in pairs:
        if clues[n] not in out and k in left:
            out[clues[n]] = picks[k]
            left.remove(k)
    return out


def free_place(q, taken, spots, acts):
    """pick_clues' gaps for a clue at q: CLUE_GAP_M from the clues (taken), SPOT_GAP_M from the spots, ACT_GAP_M from
    the acts."""
    return not any(pl.plan_d(q, c) < CLUE_GAP_M and abs(q[2] - c[2]) < CLUE_GAP_DZ for c in taken) and \
        not any(pl.plan_d(q, s) < SPOT_GAP_M and abs(q[2] - s[2]) < pl.SPOT_GAP_DZ for s in spots) and \
        not any(pl.plan_d(q, a) < pl.ACT_GAP_M and abs(q[2] - a[2]) < pl.ACT_GAP_DZ for a in acts)


COMPASS = ("east", "north-east", "north", "north-west", "west", "south-west", "south", "south-east")
WALL_STEP_M = 0.5  # wall places: along the navmesh's boundary edges this far apart ...
WALL_IN_M = 0.4    # ... this far in from the edge (and from its ends: a corner's place is this far off both walls)
OTHER_SAFE_M = 6.0  # a floor clue's place is at least this far from the other moved safes
FLOOR_DZ_M = 1.2   # a floor clue on its safe's level, a few steps off at most (CLUE_DZ_M lets a surface be a story off)


class WallJudge:
    """Wall places for floor clues (placement's rule 6): places() samples the main island's navmesh boundary round a
    safe, judge() checks one (cached): None when it fails, else whether it is a corner."""

    def __init__(self, scene, names, mesh, island, floor_z, skip, doors, rooms, blockers, extent):
        self.scene, self.names, self.mesh, self.island, self.floor_z = scene, names, mesh, island, floor_z
        self.skip, self.doors, self.rooms, self.blockers, self.extent = skip, doors, rooms, blockers, extent
        self.cache = {}

    def places(self, center):
        out = []
        for v0, v1, a in self.mesh.boundary:
            if a.island != self.island or abs((v0[2] + v1[2]) / 2 - center[2]) > CLUE_DZ_M + 0.5:
                continue
            mx, my = (v0[0] + v1[0]) / 2, (v0[1] + v1[1]) / 2
            ln = math.hypot(v1[0] - v0[0], v1[1] - v0[1])
            if ln < 0.2 or math.hypot(mx - center[0], my - center[1]) > RADIUS_M + ln:
                continue
            t = ((v1[0] - v0[0]) / ln, (v1[1] - v0[1]) / ln)
            n = (-t[1], t[0])
            cx = sum(v[0] for v in a.verts) / len(a.verts)
            cy = sum(v[1] for v in a.verts) / len(a.verts)
            if (cx - mx) * n[0] + (cy - my) * n[1] < 0:
                n = (-n[0], -n[1])
            u = min(WALL_IN_M, ln / 2)
            while u <= ln - min(WALL_IN_M, ln / 2) + 1e-6:
                x, y = v0[0] + t[0] * u + n[0] * WALL_IN_M, v0[1] + t[1] * u + n[1] * WALL_IN_M
                hit = self.mesh.area_at((x, y, (v0[2] + v1[2]) / 2 + 0.2), up=0.6, down=0.8)
                u += WALL_STEP_M
                if hit is None or hit[0].island != self.island:
                    continue
                nav = (x, y, hit[1])
                d = pl.plan_d(nav, center)
                if not CLUE_MIN_M <= d <= RADIUS_M or self.mesh.clearance(nav) < pl.CLEARANCE["clue"]:
                    continue
                out.append((round(x, 2), round(y, 2), round(self.floor_z(nav), 2)))
        return sorted(set(out))

    def judge(self, q, center, strict=True):
        """None when a clue at q fails placement's rule 6 or the clash check, is off the safe's side of a door, in a
        blocker or (strict: a new place) under the clue's clearance from the navmesh's edge; else whether it is a
        corner."""
        key = (q, center, strict)
        if key not in self.cache:
            self.cache[key] = self._judge(q, center, strict)
        return self.cache[key]

    def _judge(self, q, center, strict):
        hit = self.mesh.snap(q, min_clear=pl.CLEARANCE["clue"], radius=0.3, up=0.3, down=0.3)
        if hit is None or hit[1].island != self.island or (strict and hit[2] < pl.CLEARANCE["clue"]):
            return None
        if pl.plan_d(q, center) > RADIUS_M or abs(q[2] - center[2]) > FLOOR_DZ_M:
            return None
        if self.rooms is not None and not pl.same_room(self.mesh, self.rooms, center, q):
            return None
        if in_blocker(self.blockers, q) or clashes(self.scene, self.names, q, self.skip) or \
                crowded(self.scene, self.names, q, self.skip):
            return None
        bad, _, walls, corner, by = sca.clue_floor_problems(self.scene, self.names, self.mesh, q, self.skip,
                                                           self.doors, self.extent)
        return None if bad else corner

    def describe(self, q, center):
        """Where a wall place is: its wall (the architecture model confirming it), a corner, and its way from the
        safe."""
        _, _, walls, corner, by = sca.clue_floor_problems(self.scene, self.names, self.mesh, q, self.skip, self.doors,
                                                         self.extent)
        what = sca.leaf(by[0][2]).replace(".entitytemplate", "") if by else "a wall"
        a = math.degrees(math.atan2(q[1] - center[1], q[0] - center[0]))
        return "%s %s, %.1f m %s of the safe" % ("in a corner against" if corner else "against", what,
                                                 pl.plan_d(q, center), COMPASS[int(round(a / 45.0)) % 8])


class Deck:
    """variant_audit.SurfaceExtents' reader: PRIMs from the --bin folders, else the --deck packages."""

    def __init__(self, args, chunk):
        self.bins, self.args, self.chunk, self.res = list(args.bin or []), args, chunk, None

    def resolver(self):
        if self.res is None and self.args.deck:
            self.res = rpkg.Resolver(self.args.deck, [self.chunk, 0], self.args.cache, vanilla=True,
                                     patch_level=self.args.patch_level)
        return self.res


def measured_things(scene, names, q):
    """{(brick, index)} of the models whose bounds the build's surface check of a clue at q reads (the surface it lies
    on, what may lie over it or hold it: scene_audit.surface_of's measured checks), for save_prims."""
    return {(h, i) for h, i, k, path, p in sca.near_things(scene, names, q, sca.TOP_NEAR_M)
            if k in ("prop", "setpiece", "small")}


def save_prims(ext, newest, scene, things, out_dir):
    """Write the PRIMs of the picked surfaces' models into out_dir (the build reads their bounds there)."""
    os.makedirs(out_dir, exist_ok=True)
    n = 0
    for h, i in things:
        b = scene.B[h]
        for p in ext.prims(b.temp_refs[b.temp["subEntities"][i]["entityTypeResourceIndex"]][1]) or []:
            if sca.find_bin([out_dir], p, "PRIM"):
                continue
            src = sca.find_bin(ext.reader.bins, p, "PRIM")
            dst = os.path.join(out_dir, "%016X.PRIM" % p)
            if src:
                shutil.copyfile(src, dst)
            else:
                hit = ext.reader.resolver().get(p)
                with open(dst, "wb") as f:
                    f.write(hit[0].read(hit[1]))
            n += 1
    return n


def load_gardenshow(args, newest, names):
    spec = spotfix_spec.GardenShow
    label, bricks, fl, own, (nh, mesh, fmesh) = bb.spot_fix_scenes(spec, args, newest, names)[0]
    loaded = dict(bricks)
    loaded.update(spot_fix.audit_brick(spec, bricks, names, sca.Scene))
    scene = sca.Scene(loaded)
    ovh = spec.OVERRIDE[0]
    acts = [p for _, _, p in sca.scene_acts(scene, names)]
    judge = pl.Placement(mesh, None, acts)
    return scene, ovh, spec.MOVES, mesh, spot_fix.main_island(mesh), judge.floor_z, acts, fmesh


def load_badboy(args, newest, names):
    s = sca.SPECS["badboy"]
    base = sca.built_spec(s)
    ours, ovh = sca.load_built(args.built, base)
    loaded = bb.scene_closure(newest, names, [s.SCENE] + [h for b in ours.values() for h in b.scenes if h not in ours] +
                              sca.layer_temps(s), sca.closure_scenes(s, newest, {}, args.json, args.bin))
    bricks = {}
    for h in loaded:
        r = sca.read_brick(h, newest, args.json, args.bin)
        if r is not None:
            bricks[h] = r
    bricks.update(ours)
    scene = sca.Scene(bricks)
    mesh = bb.read_navmesh(base, newest, list(args.navp or []) + list(args.bin or []), base.NAVMESH[0],
                           base.NAVMESH[1], "the clue search")
    acts = [p for _, _, p in sca.scene_acts(scene, names)]
    judge = pl.Placement(mesh, None, acts)
    return scene, ovh, base.SPOT_MOVES, mesh, spot_fix.main_island(mesh), judge.floor_z, acts, None


def blocker_boxes(args, newest, names):
    """The Icon's blockers as build_bricks reads them for SPOT_BLOCKER_CHECK (the set's edges: a clue inside one is past
    a sealed boundary), or [] for a spec without them."""
    s = sca.built_spec(sca.SPECS[args.variant]) if args.variant == "badboy" else None
    if s is None or not getattr(s, "SPOT_BLOCKER_CHECK", False):
        return []
    folders = bb.folder_matrices(bb.json_brick(args, newest, s.LOCATION, "holds the world folders"),
                                 s.LOCATION_WORLD_FOLDERS) if s.LOCATION_WORLD_FOLDERS else {}
    out = []
    for pair, kind in s.BLOCKER_BRICKS:
        out += bb.blocker_boxes(bb.json_brick(args, newest, pair[0], "has blockers"), names, kind, folders, [])
    return out


def in_blocker(blockers, q):
    """build_bricks' SPOT_BLOCKER_CHECK test of a spot at q."""
    return any(bb.inside_box((q[0], q[1], q[2] + up), m, size, 0.25) for _, m, size in blockers for up in (0.1, 0.9))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--variant", required=True, choices=("gardenshow", "badboy"))
    ap.add_argument("--cache", required=True)
    ap.add_argument("--json", action="append", default=[])
    ap.add_argument("--names", required=True)
    ap.add_argument("--bin", action="append", default=[])
    ap.add_argument("--navp", action="append", default=[])
    ap.add_argument("--deck", action="append", default=[])
    ap.add_argument("--built", default="build-variants/built")
    ap.add_argument("--patch-level", type=int, default=4)
    ap.add_argument("--prim-out", help="folder to write the picked surfaces' PRIMs into (a --bin of the build)")
    args = ap.parse_args()
    args.audit = True
    names = bb.load_names(args.names)
    bb.NAMES.update(names)
    chunk = 3 if args.variant == "gardenshow" else 26
    newest, _ = bb.gp.load_newest(args.cache, args.patch_level, (0, chunk))
    if args.variant == "gardenshow":
        scene, ovh, moves, mesh, island, floor_z, acts, fmesh = load_gardenshow(args, newest, names)
    else:
        scene, ovh, moves, mesh, island, floor_z, acts, fmesh = load_badboy(args, newest, names)
    ext = va.SurfaceExtents(Deck(args, chunk), newest)

    def extent(h, i):
        return ext(scene, h, i)
    ov = scene.B[ovh]
    skip = {(ovh, ov.index_of(e)) for e in moves if e in set(ov.ids())}
    w = bb.World(ov.temp)
    safes, members = [], {}
    for eid, m in sorted(moves.items()):
        if m["kind"] != "safe":
            continue
        i = ov.index_of(eid)
        clues = [ov.ids()[v["entityIndex"]] for k, v in sorted(w.P[i].items())
                 if k.startswith("Clue") and be.is_ref(v) and v["externalSceneIndex"] < 0 and v["entityIndex"] >= 0]
        members[eid] = [c for c in clues if c in moves]
        safes.append((eid, tuple(m["to"])))
    spots = [p for d, p in sca.spots(ov, names, scene) if not d.startswith("clue ")]
    # A moved recorder's top (its desk set): spot_fix.recorder_checks keeps clues spot_fix.CLUE_GAP_M off it.
    for eid, m in moves.items():
        if m["kind"] == "recorder":
            w = scene.world(ovh, ov.index_of(eid))
            spots.append(pl.recorder_top(scene.pos(ovh, ov.index_of(eid)), pl.yaw_of((w[0][0], w[1][0], w[2][0]))))
    rooms = pl.door_rooms(mesh, [p for _, p, _, _ in sca.scene_doors(scene, names)])
    avoid = [tuple(m["to"]) for m in getattr(spotfix_spec.GardenShow, "PROP_MOVES", {}).values()] \
        if args.variant == "gardenshow" else []
    # A clue the spec puts on a surface stays there when the surface check passes it (surface_place); else it takes
    # a new place as the floor clues do (Garden Show's availableSafe02 Clue01 lay under a rubber mat, 2026-12-05).
    table = set()
    for sid, q in safes:
        for c in members[sid]:
            if not moves[c].get("table"):
                continue
            on, why = surface_place(scene, names, mesh, island, floor_z, q, tuple(moves[c]["to"]), extent, skip,
                                    fmesh, rooms, kept=True, avoid=avoid)
            if on:
                table.add(c)
            else:
                print("  clue %016X at %s leaves its surface: %s" % (c, pl.fmt(moves[c]["to"]), why))
    taken = [tuple(moves[c]["to"]) for v in members.values() for c in v if c in table]
    want = [(sid, q, sum(1 for c in members[sid] if c not in table)) for sid, q in safes]
    cands = {}
    blockers = blocker_boxes(args, newest, names)
    for sid, q in safes:
        cands[sid] = [c for c in clue_points(scene, names, mesh, island, floor_z, q, extent, skip, fmesh, rooms,
                                             avoid)
                      if not in_blocker(blockers, c[1])]
        print("safe %016X at %s: %d places on a surface within %.0f m (%d of its clues on a surface already)" % (
            sid, pl.fmt(q), len(cands[sid]), RADIUS_M, sum(1 for c in members[sid] if c in table)))
    # A floor clue by a free surface of its safe's (NEAR_SURFACE_M from its old place) takes it before the safes pick
    # in turn (Garden Show's availableSafe02 Clue05 lay on the floor 2.3 m from a cast-iron table, 2026-12-05).
    near = reserve_near(safes, members, table, moves, cands, taken, spots, acts)
    want = [(sid, q, n - len(near[sid])) for sid, q, n in want]
    got = pick_clues(want, cands, taken + [p for v in near.values() for _, (p, _) in v], spots, acts)
    used, on_surface = set(), set()
    for sid, q in safes:
        reserved = dict(near[sid])
        floor = sorted((c for c in members[sid] if c not in table and c not in reserved), key=lambda c: c not in FIRST)
        picked = assign_picks(floor[:len(got[sid])], got[sid], moves)
        picked.update(reserved)
        for c, (p, on) in picked.items():
            print("  clue %016X -> %s on %s, %.1f m from the safe" % (c, pl.fmt(p), on, pl.plan_d(p, q)))
            used |= measured_things(scene, names, p)
        for c in members[sid]:
            if c in table:
                used |= measured_things(scene, names, tuple(moves[c]["to"]))
        for c in floor[len(got[sid]):]:
            print("  clue %016X stays on the floor: no free surface within %.0f m" % (c, RADIUS_M))
        on_surface |= set(picked)
    # The clues left on the floor: against a wall (placement's rule 6). One that keeps the rules stays; the others
    # take a wall place near their old one (pick_wall_places), at most corner_cap of a safe's in corners.
    taken = taken + [p for v in got.values() for p, _ in v]
    doors = sca.scene_doors(scene, names)
    # The walls by the build's own bounds (build_bricks.model_extents: the --bin folders only, not the deck), so the
    # build judges each wall place as the search did: pass the build's --bin folders.
    wall_ext = bb.model_extents(args, newest)
    walls = WallJudge(scene, names, mesh, island, floor_z, skip, doors, rooms, blockers,
                      lambda h, i: wall_ext(scene, h, i))
    plan = []  # (safe id, its place, its floor clues, the ones that move, corners kept)
    kept = []
    for sid, q in safes:
        floor = [c for c in members[sid] if c not in table and c not in on_surface]
        if not floor:
            continue
        keep, move = [], []
        for c in floor:
            old = tuple(moves[c]["to"])
            corner = walls.judge(old, q, strict=False)
            if corner is not None and free_place(old, taken + kept, spots, acts):
                keep.append((c, corner))
                kept.append(old)
            else:
                move.append(c)
        cap = pl.corner_cap(len(floor))
        extra = [c for c, corner in keep if corner][cap:]  # too many kept in corners: the ones past the cap move
        for c in extra:
            kept.remove(tuple(moves[c]["to"]))
        keep = [(c, corner) for c, corner in keep if c not in extra]
        move += extra
        for c, _ in keep:
            old = tuple(moves[c]["to"])
            used |= measured_things(scene, names, old)
            what = walls.describe(old, q)
            print("  clue %016X stays on the floor at %s: %s" % (c, pl.fmt(old), what))
        plan.append((sid, q, floor, move, sum(1 for _, corner in keep if corner)))
    # A wall place is not by another safe (OTHER_SAFE_M: a clue there reads as that one's); the safes with the fewest
    # wall places pick first (Garden Show's east service yard has few, the front drive's clues would take them).
    def own(p, q):
        return all(r == q or pl.plan_d(p, r) >= OTHER_SAFE_M or abs(p[2] - r[2]) > CLUE_GAP_DZ for _, r in safes)
    valid = {sid: [p for p in walls.places(q) if own(p, q) and walls.judge(p, q) is not None]
             for sid, q, _, move, _ in plan if move}
    placed_all = []
    for sid, q, floor, move, corners in sorted(plan, key=lambda x: len(valid.get(x[0], ()))):
        if not move:
            continue

        def free(p, placed):
            return free_place(p, taken + kept + placed_all + placed, spots, acts)
        picks = pl.pick_wall_places([(c, tuple(moves[c]["to"])) for c in move], valid[sid], len(floor), corners,
                                    lambda p, q=q: walls.judge(p, q), free)
        for c in move:
            old = tuple(moves[c]["to"])
            if c not in picks:
                print("  clue %016X at %s: no wall place free within %.0f m of the safe" % (c, pl.fmt(old), RADIUS_M))
                continue
            p, corner = picks[c]
            placed_all.append(p)
            used |= measured_things(scene, names, p)
            what = walls.describe(p, q)
            print("  clue %016X -> %s on the floor, %s%s (was %s, %.1f m off)" % (
                c, pl.fmt(p), what, " [corner]" if corner else "", pl.fmt(old), pl.plan_d(p, old)))
    if args.prim_out:
        print("%d PRIM(s) written to %s" % (save_prims(ext, newest, scene, used, args.prim_out), args.prim_out))


if __name__ == "__main__":
    main()
