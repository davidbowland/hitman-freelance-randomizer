"""Where a full variant's moved Freelancer entities go (build_bricks.py, specs with SPOT_MOVES: the full Icon).

A set-only map (The Icon's movie set) has room for few of Freelancer's vanilla spots, so the spec moves the others
(each keeps its id and its randomizer slot) to a nominal place beside one of the map's own acts. Before a position is
written it is judged here, in one of two ways:

- With the map's navmesh (navp.NavMesh, read from the scene's NAVP): each nominal place is snapped to the nearest
  navmesh floor within SNAP_RADIUS in plan and SNAP_DZ in height that has at least the kind's clearance from the mesh
  edge (CLEARANCE) and no map act within ACT_GAP_M; it must be on the island of the variant's default start (islands:
  the connected components of the navmesh's areas); a clue on a table is not snapped (it is
  above the floor) but needs floor within TABLE_BELOW below it and TABLE_PLAN in plan. Entities that stay where they
  are (kept spots, exits, starts) need floor within their radius on that island. A rejected position fails the build.
- Without it (the NAVP not extracted yet): the nominal places as they are, judged by the act-distance reasoning of
  the design: each within ACT_REACH_M of one of the map's acts (3D, height counted twice, as build_bricks.Reach), a
  clue on a table within TABLE_PLAN of the map's own item spawner on that table, and the build says loudly that the
  navmesh check did not run.

A layer variant on this map (the full Bad Boy on the full Icon: badboy_spec.py) adds its own acts; when its bricks are
read, Placement's avoid lists them and the ACT_GAP_M rule (the snap and the final check) treats them as the map's own,
so a moved entity lands just past a layer NPC's act too.

The navmesh's polygons lie above the walking floor (on The Icon's navmesh 0.15 m in the median over 332 acts of
mission_copperhead, 0.09-0.19 m for most, and from 0 to 0.18 m within a few meters; acts and litter stand on the floor
itself). A place snapped onto the navmesh is put back down by the local offset (floor_z: the navmesh floor's height
above the nearest act or litter on the same floor within FLOOR_LOCAL_M, else the median over the nearest acts within
FLOOR_REF_M), so a moved safe, stash or clue lies on the floor, not 0.1-0.2 m above it (the full Bad Boy's town-hall
safe and its clues were seen floating), and never below an act or litter beside it on the same level floor
(FLOOR_BESIDE_M: the town-hall safe's documents, 3.4 cm under the basement floor with the 15 m median).

Either way: the spots themselves (safes, stashes, the supplier) are at least SPOT_GAP_M apart in plan (moved and kept
alike), and no moved entity except a clue on a table is within ACT_GAP_M (plan) of one of the map's acts at its
height, so a map NPC is not pushed off its act. A moved supplier needs more: no act of the map or a layer within
SUPPLIER_GAP_M (plan, SPOT_GAP_DZ in height), since a supplier will not deal while someone is about (the full Icon's
first supplier place, beside an act on the start-area stairs, was busy all the time: icon_spec.py).
"""
import math

CLEARANCE = {"safe": 1.0, "stash": 1.0, "supplier": 1.0, "guard": 1.0, "mule": 0.6, "act": 0.6, "clue": 0.3}
SPOT_KINDS = ("safe", "stash", "supplier")
SNAP_RADIUS = 6.0
SNAP_DZ = 1.5
BACKED_SNAP_M = 0.6  # a moved safe or crate keeps its spec place: navmesh floor within this of it (for its height)
TABLE_BELOW = 1.6  # a car's roof or a counter: up to scene_audit.SURFACE_HEIGHT's 1.5 m
TABLE_PLAN = 1.5
SPOT_GAP_M = 2.0
SPOT_GAP_DZ = 2.5   # spots farther apart in height are on other floors
ACT_GAP_M = 0.8
ACT_GAP_DZ = 1.5
SUPPLIER_GAP_M = 5.0  # no map or layer act this close (plan) to a moved supplier, within SPOT_GAP_DZ in height
ACT_REACH_M = 6.0
# floor_z: the references whose navmesh offset counts (acts, and the floor_refs: litter; their navmesh floor within
# FLOOR_DZ of the place's): the nearest one within FLOOR_LOCAL_M in plan, else the median of the nearest FLOOR_ACTS
# within FLOOR_REF_M; and the offsets allowed (a larger one is an act on a step or a ramp, a negative one an act
# standing on something: Dartmoor's acts 5 cm above its navmesh, which lies on the floor there).
FLOOR_ACTS = 3
FLOOR_REF_M = 15.0
FLOOR_LOCAL_M = 2.0
FLOOR_DZ = 0.5
FLOOR_OFFSET_MIN = 0.0
FLOOR_OFFSET_MAX = 0.35
# A level floor: when the nearest FLOOR_ACTS references on the place's floor (within FLOOR_REF_M) stand within
# FLOOR_LEVEL_SPREAD of one height, and the offset puts the place within FLOOR_LEVEL_DZ of it, the place goes to that
# height (The Icon's town-hall basement: every act and litter at 12.00, its navmesh 0.15-0.25 m above, highest by the
# walls and shelves).
FLOOR_LEVEL_SPREAD = 0.01
FLOOR_LEVEL_DZ = 0.1
# ... and a place is never below a reference within FLOOR_BESIDE_M in plan (and FLOOR_BESIDE_DZ in height) that stands
# on the same level floor (the navmesh under both within FLOOR_SAME_DZ: on a slope the reference is higher by right).
FLOOR_BESIDE_M = 1.0
FLOOR_BESIDE_DZ = 0.3
FLOOR_SAME_DZ = 0.05


class PlacementError(Exception):
    pass


class Point:
    """One entity to place: id, description (for messages), nominal position, kind (CLEARANCE's keys), whether it
    lies on a table (clues), the position of the map entity whose place it borrows (for a table clue: the map's item
    spawner on that table), and the spec's reason."""

    def __init__(self, eid, desc, pos, kind, table=False, why="", anchor=None):
        if kind not in CLEARANCE:
            raise PlacementError("%s: unknown kind %r" % (desc, kind))
        if table and kind != "clue":
            raise PlacementError("%s: only a clue lies on a table" % desc)
        self.eid, self.desc, self.pos, self.kind, self.table, self.why = eid, desc, tuple(pos), kind, table, why
        self.anchor = None if anchor is None else tuple(anchor)


def reach_d(p, q):
    """build_bricks.Reach's distance: 3D with height counted twice."""
    return math.sqrt((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 + (2 * (p[2] - q[2])) ** 2)


def plan_d(p, q):
    return math.hypot(p[0] - q[0], p[1] - q[1])


def fmt(p):
    return "(%.2f, %.2f, %.2f)" % tuple(p)


def table_floor(mesh, island, q, freelancer_mesh=None):
    """(hit, None): the navmesh floor 47 stands on to pick up a clue lying on a surface at q (mesh.snap's hit): on
    island (None: any), within TABLE_PLAN in plan and TABLE_BELOW below; else (None, why). With freelancer_mesh (a spot
    fix's Freelancer navmesh, which the option's replaces), the floor Freelancer's has nearest to q joins the option's
    floor by it on Freelancer's navmesh within LINK_M of q (local_link): a table in a room the option closes is out of
    reach, though the floor outside the room's wall is near (the wall parts them on Freelancer's navmesh too); a table
    the option's props crowd (the navmesh cut round a market stall) is not."""
    hit = mesh.snap(q, min_clear=0.0, radius=TABLE_PLAN, up=0.1, down=TABLE_BELOW)
    if hit is None:
        return None, "no navmesh floor within %.1f m below it and %.1f m in plan" % (TABLE_BELOW, TABLE_PLAN)
    if island is not None and hit[1].island != island:
        return None, "the floor by it is on island %d, not the main one %d" % (hit[1].island, island)
    if freelancer_mesh is not None and freelancer_mesh is not mesh:
        f = freelancer_mesh.snap(q, min_clear=0.0, radius=TABLE_PLAN, up=0.1, down=TABLE_BELOW)
        g = freelancer_mesh.area_at(hit[0], up=0.3, down=0.3)
        if f is not None and g is not None and not local_link(f[1], g[0], q, LINK_M):
            return None, "sealed off: Freelancer's floor by it (%.2f m away, at %s) does not join the option's " \
                "floor by it (%.2f m away) within %.0f m: a wall between" % (f[3], fmt(f[0]), hit[3], LINK_M)
    return hit, None


def floor_under(mesh, q, hit, step=0.25):
    """The navmesh floor point under a clue on a surface at q (hit: table_floor's): the highest floor at most q's
    height within FLOOR_UNDER_SLACK_M farther in plan than the nearest floor (hit's), on hit's island. The navmesh is
    cut round the surface, and the floor nearest in plan may be a lower one beside it (a lawn under a terrace's edge):
    a clue on the terrace's floor in a hole the navmesh leaves would then read as 1 m up, on a table."""
    best = hit[0]
    r = min(TABLE_PLAN, hit[3] + FLOOR_UNDER_SLACK_M)
    n = int(r / step)
    for ix in range(-n, n + 1):
        for iy in range(-n, n + 1):
            if math.hypot(ix * step, iy * step) > r + 1e-6:
                continue
            p = (q[0] + ix * step, q[1] + iy * step, q[2])
            a = mesh.area_at(p, up=0.0, down=TABLE_BELOW)
            if a is not None and (hit[1] is None or a[0].island == hit[1].island) and best[2] < a[1] <= q[2]:
                best = (p[0], p[1], a[1])
    return best


FLOOR_UNDER_SLACK_M = 0.5
LINK_M = 4.0


def local_link(a, b, center, r):
    """Whether navmesh areas a and b join through areas that reach within r of center in plan."""
    seen, todo = {a}, [a]
    while todo:
        x = todo.pop()
        if x is b:
            return True
        for y in x.adj:
            if y is None or y in seen:
                continue
            bx = y.box
            dx = max(bx[0] - center[0], 0.0, center[0] - bx[2])
            dy = max(bx[1] - center[1], 0.0, center[1] - bx[3])
            if math.hypot(dx, dy) <= r:
                seen.add(y)
                todo.append(y)
    return False


DOOR_CUT_M = 1.6  # door_rooms: navmesh edges this close to a door (plan; ACT_GAP_DZ in height) are cut
DOOR_CUT_DZ = 1.5


def door_rooms(mesh, doors):
    """{area: room number}: the navmesh's connected components with every edge whose middle is within DOOR_CUT_M of a
    door's or gate's position (doors: positions) cut, so that each side of a door is a room of its own. A clue lies on
    the side of every door its safe is on: a closed door, a locked gate or a doorway a mission seals with a blocker is
    a boundary the navmesh goes through (Garden Show's closed mansion: its rooms are on the navmesh's one island)."""
    grid = {}
    for d in doors:
        grid.setdefault((int(d[0] // 4.0), int(d[1] // 4.0)), []).append(d)

    def by_door(m):
        cx, cy = int(m[0] // 4.0), int(m[1] // 4.0)
        return any(plan_d(m, d) < DOOR_CUT_M and abs(m[2] - d[2]) < DOOR_CUT_DZ
                   for dx in (-1, 0, 1) for dy in (-1, 0, 1) for d in grid.get((cx + dx, cy + dy), ()))
    rooms = {}
    n = 0
    for a in mesh.areas:
        if a in rooms:
            continue
        n += 1
        rooms[a] = n
        todo = [a]
        while todo:
            x = todo.pop()
            k = len(x.verts)
            for j, b in enumerate(x.adj):
                if b is None or b in rooms:
                    continue
                v0, v1 = x.verts[j], x.verts[(j + 1) % k]
                if by_door(tuple((v0[c] + v1[c]) / 2 for c in range(3))):
                    continue
                rooms[b] = n
                todo.append(b)
    return rooms


def same_room(mesh, rooms, p, q):
    """Whether the navmesh floor at p and at q (snapped within TABLE_PLAN, TABLE_BELOW below) is in one room of
    door_rooms (None: no floor at one of them)."""
    hits = [mesh.snap(x, min_clear=0.0, radius=TABLE_PLAN, up=0.3, down=TABLE_BELOW) for x in (p, q)]
    if hits[0] is None or hits[1] is None:
        return None
    return rooms.get(hits[0][1]) == rooms.get(hits[1][1])


class Placement:
    """mesh: a navp.NavMesh or None; home: the default start's position (its island is the playable one; None: only
    floor_z is used); acts: the map's act positions; avoid: more act positions (a layer's) kept ACT_GAP_M clear but
    not counted as reach; floor_refs: positions of other things lying on the floor (litter), for floor_z only."""

    def __init__(self, mesh, home, acts, avoid=(), floor_refs=()):
        self.mesh = mesh
        self.acts = list(acts)
        self.avoid = list(avoid)
        self.gap_acts = self.acts + self.avoid
        self.home_island = None
        if mesh is not None and home is not None:
            hit = mesh.snap(home, min_clear=0.0, radius=SNAP_RADIUS, up=SNAP_DZ, down=SNAP_DZ)
            if hit is None:
                raise PlacementError("no navmesh floor within %.0f m of the default start %s: the NAVP and the "
                                     "scene do not match" % (SNAP_RADIUS, fmt(home)))
            self.home_island = hit[1].island
        # (act or floor reference, its navmesh floor's height above it) for floor_z: every one with navmesh floor
        # (refs, for the same-floor rule) and those whose offset is allowed (offsets).
        self.floor_refs = list(floor_refs)
        self.refs = []
        if mesh is not None:
            for a in self.gap_acts + self.floor_refs:
                hit = mesh.area_at(a, up=FLOOR_DZ, down=FLOOR_DZ)
                if hit is not None:
                    self.refs.append((tuple(a), hit[1] - a[2]))
        self.offsets = [(a, o) for a, o in self.refs if FLOOR_OFFSET_MIN <= o <= FLOOR_OFFSET_MAX]
        self.default_offset = sorted(o for _, o in self.offsets)[len(self.offsets) // 2] if self.offsets else 0.0

    def floor_z(self, q):
        """The walking floor's height under a navmesh point q: q's height less the navmesh offset of the nearest act
        or floor reference on its floor within FLOOR_LOCAL_M, else the median offset of the nearest FLOOR_ACTS within
        FLOOR_REF_M, else of all of them; set to the height of a level floor (FLOOR_LEVEL_SPREAD) close to that;
        raised to the height of any reference within FLOOR_BESIDE_M that stands on the same level floor above it."""
        near = sorted((plan_d(q, a), a, o) for a, o in self.offsets
                      if plan_d(q, a) < FLOOR_REF_M and abs(a[2] + o - q[2]) < FLOOR_DZ)
        if near and near[0][0] < FLOOR_LOCAL_M:
            z = q[2] - near[0][2]
        elif near:
            offs = sorted(o for _, _, o in near[:FLOOR_ACTS])
            z = q[2] - offs[len(offs) // 2]
        else:
            z = q[2] - self.default_offset
        level = sorted((plan_d(q, a), a[2]) for a, o in self.refs
                       if plan_d(q, a) < FLOOR_REF_M and abs(a[2] + o - q[2]) < FLOOR_DZ)[:FLOOR_ACTS]
        if len(level) == FLOOR_ACTS:
            zs = [h for _, h in level]
            if max(zs) - min(zs) <= FLOOR_LEVEL_SPREAD and abs(z - zs[0]) < FLOOR_LEVEL_DZ:
                z = sorted(zs)[1]
        for a, o in self.refs:
            if plan_d(q, a) < FLOOR_BESIDE_M and abs(a[2] + o - q[2]) < FLOOR_SAME_DZ and \
                    0.0 < a[2] - z < FLOOR_BESIDE_DZ:
                z = a[2]
        return z

    @property
    def checked(self):
        return self.mesh is not None

    def nearest_act(self, p):
        return min(reach_d(p, q) for q in self.acts)

    def act_near(self, q):
        """A map (or layer) act closer than ACT_GAP_M in plan to q at about its height, or None."""
        for a in self.gap_acts:
            if abs(q[2] - a[2]) < ACT_GAP_DZ and plan_d(q, a) < ACT_GAP_M:
                return a
        return None

    def move(self, points, kept_spots=()):
        """{eid: final position} for the moved points, and audit lines; raises PlacementError naming every rejected
        point. kept_spots: [(description, position)] of the spots that stay (for the spot gap). A safe or a crate
        (BACKED_KINDS) stays at the spec's x and y, by a wall; the others snap out to their CLEARANCE."""
        problems, lines, final = [], [], {}
        for p in points:
            if self.mesh is None and p.table:
                # The map's own item spawner on that table is the evidence that it is in reach.
                if p.anchor is None or plan_d(p.pos, p.anchor) > TABLE_PLAN or abs(p.pos[2] - p.anchor[2]) > 0.5:
                    problems.append("%s %s: a clue on a table must be within %.1f m of the map's item spawner on it "
                                    "(%s)" % (p.desc, fmt(p.pos), TABLE_PLAN, "none given" if p.anchor is None else
                                              fmt(p.anchor)))
                    continue
                final[p.eid] = p.pos
                lines.append("%s -> %s (nominal; on a table, %.2f m from the map's item spawner there)" %
                             (p.desc, fmt(p.pos), plan_d(p.pos, p.anchor)))
                continue
            if self.mesh is None:
                if self.acts:
                    d = self.nearest_act(p.pos)
                    if d > ACT_REACH_M:
                        problems.append("%s %s: %.1f m from the nearest act of the map (more than %.0f m)" %
                                        (p.desc, fmt(p.pos), d, ACT_REACH_M))
                        continue
                    lines.append("%s -> %s (nominal; nearest act %.1f m)" % (p.desc, fmt(p.pos), d))
                final[p.eid] = p.pos
                continue
            if p.table:
                hit = self.mesh.snap(p.pos, min_clear=0.0, radius=TABLE_PLAN, up=0.1, down=TABLE_BELOW)
                if hit is None:
                    problems.append("%s %s: a clue on a table needs navmesh floor within %.1f m below it and %.1f m "
                                    "in plan; none" % (p.desc, fmt(p.pos), TABLE_BELOW, TABLE_PLAN))
                    continue
                if hit[1].island != self.home_island:
                    problems.append("%s %s: the floor under it is on island %d, not the start's %d" %
                                    (p.desc, fmt(p.pos), hit[1].island, self.home_island))
                    continue
                final[p.eid] = p.pos
                lines.append("%s -> %s (on a table; floor %.2f m below)" % (p.desc, fmt(p.pos), p.pos[2] - hit[0][2]))
                continue
            if p.kind in BACKED_KINDS:
                # A safe or a crate stands with its back to a wall (moved_problem, judged with its yaw by the
                # caller): its place is the spec's, not pushed out to clearance; only its height comes from the
                # navmesh floor by it (a crate's origin may lie just past the navmesh's end, by the wall).
                hit = self.mesh.snap(p.pos, min_clear=0.0, radius=BACKED_SNAP_M, up=SNAP_DZ, down=SNAP_DZ)
                if hit is None:
                    problems.append("%s %s: no navmesh floor within %.1f m" % (p.desc, fmt(p.pos), BACKED_SNAP_M))
                    continue
                if hit[1].island != self.home_island:
                    problems.append("%s %s: its floor is on island %d, not the start's %d (unreachable)" %
                                    (p.desc, fmt(p.pos), hit[1].island, self.home_island))
                    continue
                q = (p.pos[0], p.pos[1], self.floor_z(hit[0]))
                final[p.eid] = q
                lines.append("%s -> %s (as the spec puts it, by a wall; navmesh floor %.2f m away, %.2f m below it)" %
                             (p.desc, fmt(q), hit[3], hit[0][2] - q[2]))
                continue
            need = CLEARANCE[p.kind]
            # Never onto a map act (ACT_GAP_M): the snap looks past the floor beside one, so a place set next to an
            # act by the design and pushed off a wall does not end up on the act itself.
            hit = self.mesh.snap(p.pos, min_clear=need, radius=SNAP_RADIUS, up=SNAP_DZ, down=SNAP_DZ,
                                 ok=lambda q: self.act_near(q) is None)
            if hit is None:
                problems.append("%s %s: no navmesh floor within %.0f m in plan and %.1f m in height" %
                                (p.desc, fmt(p.pos), SNAP_RADIUS, SNAP_DZ))
                continue
            q, area, clear, dist = hit
            if clear < need:
                problems.append("%s %s: the best floor within %.0f m, %s, is only %.2f m from the mesh's edge (a %s "
                                "needs %.1f m)" % (p.desc, fmt(p.pos), SNAP_RADIUS, fmt(q), clear, p.kind, need))
                continue
            if area.island != self.home_island:
                problems.append("%s %s: snaps to %s on island %d, not the start's %d (unreachable)" %
                                (p.desc, fmt(p.pos), fmt(q), area.island, self.home_island))
                continue
            q = (q[0], q[1], self.floor_z(q))
            final[p.eid] = q
            lines.append("%s -> %s (snapped %.2f m, clearance %.2f m, %.2f m below the navmesh)" % (
                p.desc, fmt(q), dist, clear, hit[0][2] - q[2]))
        # The gaps, on the final positions.
        spots = [(p.desc, final[p.eid]) for p in points if p.kind in SPOT_KINDS and p.eid in final] + list(kept_spots)
        for p in points:
            if p.eid not in final:
                continue
            q = final[p.eid]
            if p.kind in SPOT_KINDS:
                for desc, r in spots:
                    if desc != p.desc and abs(q[2] - r[2]) < SPOT_GAP_DZ and plan_d(q, r) < SPOT_GAP_M:
                        problems.append("%s %s is %.2f m from the spot %s %s (at least %.1f m)" %
                                        (p.desc, fmt(q), plan_d(q, r), desc, fmt(r), SPOT_GAP_M))
            if p.kind == "supplier":
                busy = [a for a in self.gap_acts if abs(q[2] - a[2]) < SPOT_GAP_DZ and plan_d(q, a) < SUPPLIER_GAP_M]
                if busy:
                    a = min(busy, key=lambda a: plan_d(q, a))
                    problems.append("%s %s: %d act(s) of the map within %.1f m, the nearest %.2f m away at %s (a "
                                    "supplier will not deal while someone is about)" %
                                    (p.desc, fmt(q), len(busy), SUPPLIER_GAP_M, plan_d(q, a), fmt(a)))
            if not p.table:
                a = self.act_near(q)
                if a is not None:
                    problems.append("%s %s is %.2f m from a map act at %s (at least %.1f m)" %
                                    (p.desc, fmt(q), plan_d(q, a), fmt(a), ACT_GAP_M))
        if problems:
            raise PlacementError("%d of %d moved entities %s:\n  %s" % (
                len(problems), len(points), "rejected by the navmesh check" if self.mesh is not None else
                "rejected by the act-distance check", "\n  ".join(sorted(set(problems)))))
        return final, lines

    def check_kept(self, desc, pos, radius, down=SNAP_DZ):
        """An entity that stays where it is: navmesh floor within radius in plan (and SNAP_DZ in height; down below
        it, for one on high furniture) on the start's island. Returns a note, or raises PlacementError. Without a
        navmesh: None."""
        if self.mesh is None:
            return None
        hit = self.mesh.snap(pos, min_clear=0.0, radius=radius, up=SNAP_DZ, down=down)
        if hit is None:
            raise PlacementError("%s %s: no navmesh floor within %.1f m in plan" % (desc, fmt(pos), radius))
        if hit[1].island != self.home_island:
            raise PlacementError("%s %s: its floor is on island %d, not the start's %d (unreachable)" %
                                 (desc, fmt(pos), hit[1].island, self.home_island))
        return "floor %.2f m away, clearance %.2f m" % (hit[3], hit[2])


# --- a supply crate's open side ------------------------------------------------------------------------------------
#
# A Freelancer supply crate (setpiece_evergreen_stash_unique: its CollisionBox 1.60 x 0.51 x 0.86 m along its local X,
# Y, Z, about its origin) opens on its local -Y side: 109 of the 112 vanilla crates of seven maps have navmesh floor
# 0.5 to 1.1 m out from -Y, and 105 of them none behind +Y (their back to a wall); in game 47 stands 0.7 m out along
# -Y to open one (Garden Show). A moved crate keeps its vanilla rotation unless its spec gives a
# yaw, so at its new place its open side may face a wall: Garden Show's Stash09 (Dartmoor, moved 3 m west through the
# mansion's wall: its front, out of the room, now against the wall's outside) and The Icon's Fortress stash (Bad Boy,
# the crew entrance), where the player had to squeeze between the wall and the crate.
#
# crate_room is the walkable navmesh straight out from the open side, from the crate's face: the middle of three
# lines across the opening (its middle and 0.3 m to either side; a vanilla crate often stands with one end against a
# side wall or a shelf, which ends the line by that end). The navmesh stops short of walls by the walking
# radius, so the space to a wall is somewhat more; around a vanilla crate it is cut away (the crate is in the level
# the navmesh was made for), so a line's floor may start up to CRATE_CUT_M out and the gap counts as room. A moved
# crate also stands with its back to a wall (backed_problem, below); crate_yaw turns it to the quarter turn of its
# rotation that has its back to a wall and the most room in front.

CRATE_HALF_WIDTH = 0.80   # m, along its local X
CRATE_HALF_DEPTH = 0.26   # m, along its local Y: its face is this far out from its origin
CRATE_FRONT_M = 0.8       # m: at least this much navmesh in front of the open side (crate_problem)
CRATE_ROOM_M = 3.0        # m: the lines stop here
CRATE_STEP_M = 0.05
CRATE_CUT_M = 0.6         # m: a vanilla crate's navmesh is cut around it; its floor may start this far from its face
CRATE_ACROSS = (-0.3, 0.0, 0.3)  # m along its local X: the lines out from the opening (the middle one counts)
# A moved crate stands level: more tilt than this from upright is a problem (The Icon's Fortress stash kept 11.5
# degrees of its vanilla slope on the crew entrance's flat floor until its spec gave it a yaw).
CRATE_TILT_DEG = 3.0


def yaw_of(x_axis):
    """Degrees of a crate's local X from world X about up (its yaw, as brick_edit.set_translation takes it)."""
    return math.degrees(math.atan2(x_axis[1], x_axis[0]))


def crate_front(yaw):
    """The plan direction the open side (local -Y) faces for a crate turned yaw degrees: -(-sin, cos)."""
    r = math.radians(yaw)
    return (math.sin(r), -math.cos(r))


def crate_room(mesh, pos, yaw):
    """Meters of walkable navmesh straight out from the crate's open side (from its face, the middle of the
    CRATE_ACROSS lines' runs; at most CRATE_ROOM_M), at pos's height (a step up or down ends a line)."""
    f = crate_front(yaw)
    across = (f[1], -f[0])  # local X
    runs = []
    for a in CRATE_ACROSS:
        start = (pos[0] + f[0] * CRATE_HALF_DEPTH + across[0] * a, pos[1] + f[1] * CRATE_HALF_DEPTH + across[1] * a)
        r = 0.0
        floor = False
        while r < CRATE_ROOM_M:
            q = (start[0] + f[0] * r, start[1] + f[1] * r, pos[2] + 0.2)
            if mesh.area_at(q, up=0.6, down=0.8) is not None:
                floor = True
            elif floor or r >= CRATE_CUT_M:
                break
            r += CRATE_STEP_M
        runs.append(min(r, CRATE_ROOM_M) if floor else 0.0)
    return round(sorted(runs)[len(runs) // 2], 2)


def crate_fits(mesh, pos, yaw):
    """Whether the crate's front half, turned yaw, lies on the navmesh (points 0.2 m apart over 1.6 x 0.26 m, from its
    origin to its open side): a quarter turn swings its 0.8 m ends where its sides were, toward a wall or a prop the
    navmesh stops short of. Its back half may stand past the navmesh's end: backed to a wall, it does (the navmesh ends
    0.05-0.25 m behind the origin, the walking radius short of the wall)."""
    f = crate_front(yaw)
    across = (f[1], -f[0])
    for k in range(-4, 5):
        for j in (0, 1, 2):
            u, v = k * CRATE_HALF_WIDTH / 4, j * CRATE_HALF_DEPTH / 2
            q = (pos[0] + across[0] * u + f[0] * v, pos[1] + across[1] * u + f[1] * v, pos[2] + 0.2)
            if mesh.area_at(q, up=0.6, down=0.8) is None:
                return False
    return True


def crate_turns(mesh, pos, yaw):
    """[(yaw, room, fits)] for the crate's four quarter turns: kept, half turn (both its footprint as it stands), the
    quarter turns (fits: crate_fits)."""
    out = []
    for d in (0.0, 180.0, 90.0, -90.0):
        y = round((yaw + d + 180.0) % 360.0 - 180.0, 1)
        out.append((y, crate_room(mesh, pos, y), d in (0.0, 180.0) or crate_fits(mesh, pos, y)))
    return out


def crate_yaw(mesh, pos, yaw):
    """The yaw for a moved crate at pos turned yaw now: of its quarter turns that fit and have their back to a wall
    (backed_problem), the one with the most room in front (the first in crate_turns' order on a tie); with none
    backed, the one that fits with the most room. Returns (yaw, room, crate_turns)."""
    turns = crate_turns(mesh, pos, yaw)
    fit = [t for t in turns if t[2]]
    backed = [t for t in fit if backed_problem(mesh, "stash", pos, t[0]) is None]
    best = max(backed or fit, key=lambda t: t[1])  # max keeps the first of equals
    return best[0], best[1], turns


def crate_problem(mesh, pos, yaw):
    """None, or why a moved crate at pos turned yaw is placed wrong: moved_problem's for a stash."""
    return moved_problem(mesh, "stash", pos, yaw)


# --- The placement rules for moved safes, crates and clues (enforced by the build) -----------------------------------
#
# Every rule below comes from playtesting the moved spots in game: each one was broken by a place that passed the
# checks of its day and looked wrong, or played wrong, in the level. A spec that moves a safe, a supply crate or a
# clue (icon_spec.SPOT_MOVES and the other full variants' SPOT_MOVES, spotfix_spec's MOVES) must keep all of them;
# build_bricks (apply_spot_moves, check_crates, check_moved_in_scene) and spot_fix.check stop the build on any break.
#
# 1. A safe's back stands against the level's architecture (a building's wall, a fence, a terrace's wall), never a
#    prop or a hiding spot (scene_audit.wall_problems, behind_zone below). The navmesh ends at a closet or a crate
#    the way it ends at a wall, so the navmesh alone cannot tell them apart: Garden Show's Safe02 stood against a
#    wicker chest, and in game it looked like it belonged to the chest ("That's not a WALL").
# 2. Nothing stands in front of a hiding spot: no moved safe or crate within scene_audit.HIDE_GAP_M of a body
#    container or a bush 47 hides in (wall_problems). Its front is where 47 and the bodies go in and out.
# 3. A crate's back stands against a wall or a solid prop, and its open side faces the most room (backed_problem,
#    front_room, moved_problem; crate_yaw finds the yaw). Crates first placed in open floor stood free in the middle
#    of rooms and lawns, and one faced 90 degrees off the room's long side.
# 4. No stair landings: a safe or a crate stands on level floor, not on a landing between two levels (level_problem).
#    Garden Show's Safe02 once stood on the landing halfway up the back terrace's steps.
# 5. Clues lie on a surface, as IOI's own do, not on the floor (scene_audit.surface_of; a SPOT_MOVES or MOVES clue
#    entry with table=True). A surface is any stable, flat, reachable top: furniture (a table, a desk, a counter, a
#    bed, a seat, a shelf, a case), a vehicle's roof, hood or trunk, a crate, a barrel, a planter, a cart, a low wall, a
#    ledge. The clue rests on top (at its height, not inside or under anything, no shelf over it), measured by the
#    models' bounds (scene_audit.surface_of, measured: a table's top by its bounds, no model's bounds over the clue,
#    such as a mat laid over the table, at least 0.3 m over the highest floor beside it, floor_under; a seat's height
#    from IOI's item on it; playtest of 2026-12-05: documents under Garden Show's lemonade stand mat), 47 reaches it from
#    the main island's navmesh beside it (TABLE_PLAN, TABLE_BELOW: not in a sealed or closed area, nor across a sealed
#    boundary), and it keeps its clearances; nothing that moves holds one (a car that drives off, a physics prop, an
#    NPC's cart). Surfaces are searched up to 30 m from the clue's safe, and no furniture or prop is added for a clue
#    (the user's decision of 2026-12-04: the safe's place matters most, so no safe moves for its clues). Only when no
#    free surface is within 30 m does a clue lie on the floor, and its spec entry says so in floor_why; the build stops
#    on a floor clue without one. In playtesting the clues first placed on the floor round their safes looked out of
#    place next to IOI's, which lie on furniture.
# 6. A clue on the floor lies against a wall: at most CLUE_WALL_M (0.5 m) from its edge to the level's architecture (a
#    building's wall, a fence, a terrace's wall, the rocks; not a prop, a hedge or a vehicle the navmesh goes round),
#    never in open floor or a walkway (clue_walls, scene_audit.clue_floor_problems). Corners (two walls meeting)
#    look the most natural, but at most half of a safe's floor clues lie in one (corner_cap), so they do not all hide
#    in corners; pick_wall_places takes a corner where one is near the clue's old place. It keeps every other rule: in
#    reach on the main island, not sealed off, within 30 m of its safe, its clearances to acts, spots and other clues,
#    not under furniture, no hiding spot within scene_audit.HIDE_GAP_M, not in a doorway or narrowing a passage
#    (clue_in_the_way, as crate_in_the_way). Surfaces still win: this only says where on the floor. In playtesting
#    Garden Show's floor clues, placed 4-14 m round their safes on open floor, lay out in the middle of paths ("Who
#    keeps documents in the middle of a path?").
# 7. Every map and variant leaves at least one security recorder 47 can reach (scene_audit.recorder_findings, run
#    by variant_audit on every option and full variant): floor on the main island at its stand point, not sealed off.
#    Erasing the evidence at any recorder clears all camera footage on the map, so one is enough; with none, once the
#    map is alerted and its cameras are on, 47 cannot erase the footage and the "Destroy Surveillance Recorder" client
#    requirement is impossible. Garden Show closes Dartmoor's mansion, where its only recorder stands.
# 8. A moved recorder (a spot fix's MOVES kind "recorder"; recorder_problem below, spot_fix.check) stands as IOI's do:
#    its recorder and keyboard rest on a surface's top (a table, a counter, a desk: scene_audit.surface_of, as for a
#    clue), with floor at its stand point in front (RECORDER_STAND_M), inside a trespassing area (a recorder belongs to
#    the staff), its back to a wall where the surface allows (a note when not), and its clearances to acts, spots and
#    clues. The template's root is on the floor and its recorder RECORDER_DESK_Z above it, so on a lower top the root
#    goes below the floor; its stand point (an entity of the template no brick can move apart) goes down with it, at
#    most RECORDER_SINK_M.
#
# --- a moved safe's or crate's back to a wall ---------------------------------------------------------------------------
#
# A moved safe or supply crate stands as IOI's own do: its back against a wall or something solid, its front to open
# floor, on level floor at a walking level. Garden Show's first safe places were searched for open floor (1.4 m from the
# navmesh's edge, no prop within 1.2 m), so the safes stood free in the middle of the grounds, one (Safe02) on the
# landing halfway up the back terrace's steps; half the moved crates stood out in the open too (seen in game).
#
# Which side is the back, from IOI's own placements (Freelancer's navmesh of Dartmoor and Sapienza, which has floor
# under the vanilla spots: it was made without them):
# - a supply crate (setpiece_evergreen_stash_unique; CollisionBox 1.60 x 0.51 m about its origin) opens on its local
#   -Y side; its back is local +Y. Behind 38 of 40 vanilla crates the navmesh ends -0.1 to 0.45 m from the origin (most
#   0.05-0.25), across the whole crate.
# - a safe (setpiece_evergreen_container_items_safe_unique): the safe's body is the template's Camera_CollisionBox,
#   0.74 x 0.50 x 1.59 m centered at (-0.23, -1.14) in its frame, and 47 opens it from about its origin
#   (SetPieceHelpers_InteractionSpatialsAndGizmos at (-0.46, -0.25)): its door faces local +Y, its back is local -Y,
#   1.39 m behind the origin. Behind 14 of 16 vanilla safes the navmesh ends 1.0-1.25 m from the origin (the walking
#   radius short of the wall), across the safe's width.
#
# backed_problem: along the back, on OBJECTS' lines across the object's width, the navmesh ends within OBJECTS' edge of
# the origin on every line (no line has floor going on behind it: a gap one could walk into), and past that end is a wall,
# not a drop or a step: no floor within WALL_PROBE_M beyond it that is more than STEP_DZ below the object's floor (a
# ledge, the top of a stair), or between STEP_DZ and WALL_DZ above it (a step up: the foot of a stair), and no floor at
# its own level resuming within SEAM_M (a crack in the navmesh, not a wall). Floor a story higher (a terrace's retaining
# wall) or at the same level farther on (a fence, a thin wall, a solid prop the navmesh goes round) is behind a wall.
# level_problem: the floor under the object and in front of it is level (within FLAT_DZ over LEVEL_FLAT_M: Sapienza's
# streets slope up to 0.2 m in 1 m, a stair's two risers do not), and not a landing: the floor within LANDING_M has no level both LEVEL_DZ above and LEVEL_DZ below it (Garden Show's Safe02 stood
# at 3.1 on a landing between the garden at 1.2 and the terrace at 4.15).
# front_room: the navmesh straight out from the object's front face (crate_room's lines; a safe's from its door face,
# 0.89 m behind its origin), at least FRONT_M; and no other quarter turn backed by a wall has ROOM_MARGIN_M more
# (moved_problem; a crate in a room deeper than wide faced across it, its quarter turn down the room).

OBJECTS = {
    # back: the local Y of the back (+1, -1); body: its footprint (center x, y, half width, half depth) in its frame;
    # edge: where the navmesh may end behind it (m from the origin along the back); lines: across its width (local X)
    "stash": dict(back=1.0, body=(0.0, 0.0, CRATE_HALF_WIDTH, CRATE_HALF_DEPTH), edge=(-0.25, 0.45),
                  lines=(-0.5, 0.0, 0.5), front_lines=CRATE_ACROSS, front=CRATE_FRONT_M),
    "safe": dict(back=-1.0, body=(-0.23, -1.14, 0.37, 0.25), edge=(0.90, 1.35),
                 lines=(-0.53, -0.23, 0.07), front_lines=(-0.43, -0.23, -0.03), front=1.5),
}
BACKED_KINDS = tuple(OBJECTS)
BACK_TARGET = {"stash": 0.15, "safe": 1.10}  # m: where a search puts the navmesh's end behind it (spec searches)
WALL_PROBE_M = 2.0
STEP_DZ = 0.15
WALL_DZ = 1.0
SEAM_M = 0.3
FLAT_DZ = 0.2
LEVEL_FLAT_M = 1.0
LEVEL_DZ = 0.3
LANDING_M = 3.0
ROOM_MARGIN_M = 0.5


def _nav_z(mesh, x, y, z, up=0.6, down=0.8):
    """The navmesh floor's height at (x, y) about the walking floor height z, or None."""
    hit = mesh.area_at((x, y, z + 0.2), up=up, down=down)
    return None if hit is None else hit[1]


def back_dir(kind, yaw):
    """The plan direction of the object's back (OBJECTS' back: a crate's local +Y, a safe's local -Y)."""
    _, ay = _axes(yaw)
    s = OBJECTS[kind]["back"]
    return ay[0] * s, ay[1] * s


def back_yaw(kind, back):
    """The yaw that turns the object's back to the plan direction back (a unit vector)."""
    s = OBJECTS[kind]["back"]
    # local Y = (-sin, cos) = back * s
    return round(math.degrees(math.atan2(-back[0] * s, back[1] * s)), 1)


def back_edges(mesh, kind, pos, yaw, reach=2.5):
    """[(offset across, the navmesh's end behind it in m from the origin, or None: floor all the way to reach)] on
    the kind's OBJECTS lines; a line whose start (CRATE_CUT_M in front of the origin) has no floor: (offset, -inf)."""
    b = back_dir(kind, yaw)
    ax, _ = _axes(yaw)
    out = []
    for a in OBJECTS[kind]["lines"]:
        s, seen, end = -CRATE_CUT_M, False, None
        while s <= reach:
            x, y = pos[0] + b[0] * s + ax[0] * a, pos[1] + b[1] * s + ax[1] * a
            if _floor(mesh, x, y, pos[2]):
                seen = True
            elif seen:
                end = round(s, 2)
                break
            s += CRATE_STEP_M
        out.append((a, end if seen else -math.inf))
    return out


def behind_wall(mesh, kind, pos, yaw, a, end, z0):
    """None, or why what is past the navmesh's end behind the object (on the line at offset a) is no wall."""
    b = back_dir(kind, yaw)
    ax, _ = _axes(yaw)
    return wall_past(mesh, (pos[0] + ax[0] * a, pos[1] + ax[1] * a), b, end, z0)


def wall_past(mesh, start, d, end, z0):
    """None, or why what is past the navmesh's end (end m from start along the plan direction d, on floor at z0) is no
    wall: a drop, a step, or a crack in the navmesh (see above)."""
    s = end + CRATE_STEP_M  # from one step past the end: at the end itself an edge on a sample point reads as floor
    while s <= end + WALL_PROBE_M:
        x, y = start[0] + d[0] * s, start[1] + d[1] * s
        hit = mesh.area_at((x, y, z0), up=3.0, down=3.0)
        if hit is not None:
            dz = hit[1] - z0
            if dz < -STEP_DZ:
                return "floor %.2f m lower %.2f m past the navmesh's end behind it (a drop or a ledge, no wall)" % (
                    -dz, s - end)
            if STEP_DZ < dz < WALL_DZ:
                return "floor %.2f m higher %.2f m past the navmesh's end behind it (a step, no wall)" % (dz, s - end)
            if abs(dz) <= STEP_DZ and s - end < SEAM_M:
                return "the navmesh goes on %.2f m past its end behind it (a crack, no wall)" % (s - end)
        s += CRATE_STEP_M
    return None


def backed_problem(mesh, kind, pos, yaw):
    """None, or why the object (OBJECTS' kind) at pos turned yaw has no wall at its back (see above)."""
    lo, hi = OBJECTS[kind]["edge"]
    edges = back_edges(mesh, kind, pos, yaw)
    z0 = _nav_z(mesh, pos[0], pos[1], pos[2])
    if z0 is None:
        z0 = pos[2] + 0.1
    ends = ", ".join("%.2f" % e if e is not None else "none" for _, e in edges)
    if any(e is None for _, e in edges):
        return "its back (yaw %.0f) has floor going on behind it (the navmesh's end %s m behind the origin): no wall " \
               "there" % (yaw, ends)
    if any(e == -math.inf for _, e in edges):
        return "no navmesh in front of its back (yaw %.0f)" % yaw
    mid = sorted(e for _, e in edges)[1]
    if max(e for _, e in edges) > hi:
        return "its back (yaw %.0f) is off the wall: the navmesh ends %s m behind the origin, past %.2f m" % (
            yaw, ends, hi)
    if mid < lo:
        return "its back (yaw %.0f) is in the wall: the navmesh ends %s m behind the origin, under %.2f m" % (
            yaw, ends, lo)
    for a, e in edges:
        why = behind_wall(mesh, kind, pos, yaw, a, e, z0)
        if why:
            return "its back (yaw %.0f): %s" % (yaw, why)
    return None


def level_problem(mesh, pos, yaw=None, kind=None):
    """None, or why the floor at pos is no level walking floor: uneven within LEVEL_FLAT_M of its front point (the
    origin; a crate's 0.6 m out from its face: its origin may lie past the navmesh's end), or a landing between two
    levels within LANDING_M of that point (see above)."""
    c = pos
    if kind == "stash" and yaw is not None:
        f = crate_front(yaw)
        c = (pos[0] + f[0] * (CRATE_HALF_DEPTH + 0.6), pos[1] + f[1] * (CRATE_HALF_DEPTH + 0.6), pos[2])
    z0 = _nav_z(mesh, c[0], c[1], pos[2])
    if z0 is None:
        return "no navmesh floor in front of it"
    for r in (0.25, 0.5, 0.75, LEVEL_FLAT_M):
        for k in range(16):
            t = k * math.pi / 8
            z = _nav_z(mesh, c[0] + r * math.cos(t), c[1] + r * math.sin(t), pos[2])
            if z is not None and abs(z - z0) > FLAT_DZ:
                return "the floor is not level: %.2f m %s %.2f m from it (a slope or a stair)" % (
                    abs(z - z0), "higher" if z > z0 else "lower", r)
    hi = lo = 0.0
    r = 0.5
    while r <= LANDING_M:
        for k in range(24):
            t = k * math.pi / 12
            hit = mesh.area_at((c[0] + r * math.cos(t), c[1] + r * math.sin(t), z0), up=1.5, down=1.5)
            if hit is not None:
                hi, lo = max(hi, hit[1] - z0), min(lo, hit[1] - z0)
        r += 0.25
    if hi > LEVEL_DZ and lo < -LEVEL_DZ:
        return "a landing: floor %.2f m higher and %.2f m lower within %.1f m (between two levels, a stair)" % (
            hi, -lo, LANDING_M)
    return None


def front_room(mesh, kind, pos, yaw):
    """Meters of walkable navmesh straight out from the object's front face (a crate: crate_room; a safe: from its
    door face, on its front lines), at most CRATE_ROOM_M."""
    if kind == "stash":
        return crate_room(mesh, pos, yaw)
    o = OBJECTS[kind]
    b = back_dir(kind, yaw)
    f = (-b[0], -b[1])
    ax, _ = _axes(yaw)
    face = -(abs(o["body"][1]) - o["body"][3])  # the door face, along the front from the origin (behind it: negative)
    runs = []
    for a in o["front_lines"]:
        start = (pos[0] + f[0] * face + ax[0] * a, pos[1] + f[1] * face + ax[1] * a)
        runs.append(_gap(mesh, pos, start, f))
    return round(sorted(runs)[len(runs) // 2], 2)


def turns_of(mesh, kind, pos, yaw):
    """[(yaw, room, backed problem or None)] of the object's four quarter turns (kept first); a crate's quarter turn
    that does not fit (crate_fits) is not backed."""
    out = []
    for d in (0.0, 180.0, 90.0, -90.0):
        y = round((yaw + d + 180.0) % 360.0 - 180.0, 1)
        why = backed_problem(mesh, kind, pos, y)
        if why is None and kind == "stash" and d in (90.0, -90.0) and not crate_fits(mesh, pos, y):
            why = "a quarter turn does not fit"
        out.append((y, front_room(mesh, kind, pos, y), why))
    return out


def moved_problem(mesh, kind, pos, yaw):
    """None, or why a moved safe or crate at pos turned yaw is placed wrong: no wall at its back (backed_problem), no
    level walking floor (level_problem), under its kind's front room, or another quarter turn with its back to a wall
    has ROOM_MARGIN_M more room in front."""
    why = backed_problem(mesh, kind, pos, yaw)
    if why:
        return why
    why = level_problem(mesh, pos, yaw, kind)
    if why:
        return why
    turns = turns_of(mesh, kind, pos, yaw)
    room = turns[0][1]
    need = OBJECTS[kind]["front"]
    if room < need:
        return "its front (yaw %.0f) has %.2f m of navmesh in front, under %.1f m" % (yaw, room, need)
    best = max((t for t in turns if t[2] is None), key=lambda t: t[1])
    if best[1] >= room + ROOM_MARGIN_M:
        return "its front (yaw %.0f, %.2f m of navmesh in front) faces the tighter side: yaw %.0f, also backed by a " \
               "wall, has %.2f m" % (yaw, room, best[0], best[1])
    return None


# --- a security recorder (rules 7 and 8) ------------------------------------------------------------------------------
#
# setpiece_surveillance_recorder_a (setpiece_surveilliance.template, its root a ZCompositeEntity on the floor), in its
# own frame: the recorder model (Recorder_A_00, its PRIM 0.58 x 0.81 x 0.30 m) at (-0.11, -0.02) and the keyboard
# (Computer_Keyboard_A_00, 0.30 x 0.12 m) at (-0.31, -0.38), both RECORDER_DESK_Z up; its trigger, motion and
# interaction volumes round them, 1.04-1.38 m up; its stand point (SetPieceHelpers_InteractionSpatialsAndGizmos and
# SetPieceHelpers_Activator_NoTool, at its root's height) at RECORDER_STAND, 0.91 m out on its local -Y: it faces
# local -Y, its back is local +Y. Its camera list (m_aCameras) names the cameras by entity, so a moved recorder keeps
# them. The template exposes neither stand-point entity, so a brick cannot move one apart from the root.
RECORDER_DESK_Z = 1.0
RECORDER_CENTER = (-0.11, -0.02)
RECORDER_STAND = (-0.29, -0.91)
RECORDER_FOOT = (-0.44, -0.52, 0.21, 0.29)  # the recorder's and keyboard's footprint: x0, y0, x1, y1 in its frame
# Its stand point needs navmesh floor this close in plan (the navmesh stops a walking radius short of the surface it
# stands at) on the main island.
RECORDER_STAND_M = 0.6
# Its root at most this far below the walking floor (rule 8): its stand point goes down with it. Not yet seen in game:
# the first moved recorder (Garden Show's, 0.25 m down on a 0.75 m table) is the test.
RECORDER_SINK_M = 0.3
# Its back to a wall: no navmesh at its floor's height within this behind its back edge (an open floor there: a note).
RECORDER_BACK_M = 1.5


def recorder_point(pos, yaw, local):
    """The world plan point (x, y) of a point (x, y) of the recorder's frame, the recorder's root at pos turned yaw."""
    ax, ay = _axes(yaw)
    return (pos[0] + ax[0] * local[0] + ay[0] * local[1], pos[1] + ax[1] * local[0] + ay[1] * local[1])


def recorder_stand(pos, yaw):
    """(x, y, z) of the recorder's stand point (at its root's height)."""
    x, y = recorder_point(pos, yaw, RECORDER_STAND)
    return (x, y, pos[2])


def recorder_top(pos, yaw):
    """(x, y, z) of the middle of the recorder model's base: where it rests."""
    x, y = recorder_point(pos, yaw, RECORDER_CENTER)
    return (x, y, pos[2] + RECORDER_DESK_Z)


def recorder_corners(pos, yaw):
    """[(x, y, z)] of the corners of the recorder's and keyboard's footprint, at its desk height."""
    x0, y0, x1, y1 = RECORDER_FOOT
    return [recorder_point(pos, yaw, c) + (pos[2] + RECORDER_DESK_Z,) for c in ((x0, y0), (x1, y0), (x1, y1),
                                                                                (x0, y1))]


def recorder_stand_floor(mesh, island, pos, yaw):
    """(hit, None): the navmesh floor (mesh.snap's hit) on island (None: any) within RECORDER_STAND_M in plan of the
    stand point of a recorder at pos turned yaw, from RECORDER_SINK_M and a margin above it to 0.5 m below; else
    (None, why)."""
    s = recorder_stand(pos, yaw)
    hit = mesh.snap(s, min_clear=0.0, radius=RECORDER_STAND_M, up=RECORDER_SINK_M + 0.3, down=0.5)
    if hit is None:
        return None, "no navmesh floor within %.1f m of its stand point %s" % (RECORDER_STAND_M, fmt(s))
    if island is not None and hit[1].island != island:
        return None, "the floor at its stand point %s is on island %d, not the main one %d" % (fmt(s), hit[1].island,
                                                                                              island)
    return hit, None


def recorder_back(mesh, pos, yaw, floor_z):
    """None when the recorder's back is to a wall, else the m behind its back edge where the navmesh at its floor's
    height (floor_z) goes on: open floor there (on the footprint's middle line and both its sides)."""
    x0, _, x1, y1 = RECORDER_FOOT
    _, ay = _axes(yaw)
    for a in (x0, (x0 + x1) / 2, x1):
        sx, sy = recorder_point(pos, yaw, (a, y1))
        d = CRATE_STEP_M
        while d <= RECORDER_BACK_M:
            if mesh.area_at((sx + ay[0] * d, sy + ay[1] * d, floor_z + 0.2), up=0.3, down=0.4) is not None:
                return round(d, 2)
            d += CRATE_STEP_M
    return None


def recorder_problem(mesh, island, pos, yaw, floor_z):
    """None, or why a moved recorder at pos turned yaw stands wrong on its own (rule 8: the surface, the zone and the
    clearances are the caller's, which has the scene): no floor at its stand point, or its root more than
    RECORDER_SINK_M below the walking floor floor_z (or above it)."""
    hit, why = recorder_stand_floor(mesh, island, pos, yaw)
    if why:
        return why
    sink = floor_z - pos[2]
    if sink > RECORDER_SINK_M + 1e-6:
        return "its root (and its stand point) %.2f m below the walking floor, over %.1f m: too low a surface" % (
            sink, RECORDER_SINK_M)
    if sink < -FLOOR_LEVEL_DZ:
        return "its root (and its stand point) %.2f m above the walking floor: too high a surface" % -sink
    return None


# --- a moved supplier's facing ----------------------------------------------------------------------------------------
#
# A supplier's NPC (its m_rActorProvider, a child of the spot: he turns with it) faces his local -Y, as a crate's open
# side does (IOI's acts agree: Act_FR_Stand_Clean_Window's -Y meets the window, Act_MR_Stand_Lean_Back_Wall's +Y the
# wall). Garden Show's supplier, moved out of the laundry room with his rotation kept, stood on the south terrace
# facing the mansion, 2.1 m of navmesh in front (crate_room's measure; the navmesh stops short of the wall), staring at
# it (seen in game). A moved supplier faces straight out over open floor: the full CRATE_ROOM_M.
SUPPLIER_FRONT_M = CRATE_ROOM_M


def supplier_problem(mesh, pos, yaw):
    """None, or why a supplier NPC at pos, turned yaw (his local X from world X: yaw_of), faces a wall or a prop:
    under SUPPLIER_FRONT_M of navmesh straight in front (crate_room's lines from his front). The message gives the
    other quarter turns' room."""
    room = crate_room(mesh, pos, yaw)
    if room >= SUPPLIER_FRONT_M:
        return None
    turns = [(round((yaw + d + 180.0) % 360.0 - 180.0, 1), d) for d in (180.0, 90.0, -90.0)]
    return "he faces (yaw %.0f) %.2f m of navmesh, under %.1f m: a wall or a prop in front of him (%s)" % (
        yaw, room, SUPPLIER_FRONT_M, ", ".join("turned %+.0f: %.2f m" % (d, crate_room(mesh, pos, y)) for y, d in turns))


# --- a supply crate in the way --------------------------------------------------------------------------------------
#
# A crate's open side may face the room and the crate still stand in the way: Garden Show's Stash05 (Dartmoor), moved
# out of the plant exhibition, stood just inside the greenhouse's north double door, 1.3 m in from the door's line,
# across 1.45 m of its 2 m opening ("you have to walk around it to get inside"). A crate the navmesh was
# made without (a moved one, or a vanilla one on an option's navmesh) is not cut out of it, so the navmesh says nothing
# of it: these checks put its footprint (CRATE_HALF_WIDTH x CRATE_HALF_DEPTH about its origin) against the doors and
# the navmesh round it.
#
# A door's opening: the navmesh along the door's line (its local X, a leaf's width: 64 of Dartmoor's 76 doors and
# gates have floor through along it under Sloth's navmesh, the mansion open; the other way it is often the walk
# through the door), the run of floor there that goes through to both sides, nearest its origin (a double door's
# origin is at one leaf's hinge: Dartmoor's runs 1.05-2.95 m along it, a single door's 0.75-1.25 m), widened by
# DOOR_SIDE_M either side (the navmesh stops short of the frame by the walking radius). A door the navmesh does not
# pass (shut for good, or the edge of an area an option seals off) has no opening. The doorway is the opening,
# DOOR_FRONT_M deep on either side of the door's line (which runs through the middle of the wall: about 1 m clear in
# front of the wall's face): no crate footprint in it.
# A passage: along each of the crate's two axes, the navmesh from each pair of opposite faces out to its edge (the
# narrowest of three lines); the wider of the two gaps is what is left to walk through. Under PASSAGE_M, where the
# floor was at least PASSAGE_M across before the crate (both gaps and the crate) and the wider gap's strip goes on past
# both of the crate's ends (a way through, not a nook), the crate narrows a passage; under PASSAGE_HARD_M (the open
# side's own minimum, CRATE_FRONT_M: about 1.1 m of floor, the navmesh stopping a walking radius short of a wall) it
# is in the way, between the two it is tight (a note: The Reflection's Stash10 leaves 0.80 m in its corridor, The
# Icon's PlaneArea_01 0.85 m, both placed and seen in game before this check).

DOOR_FRONT_M = 1.5     # m: the doorway's depth on either side of the door's line
DOOR_SEARCH_M = 3.0    # m: the opening is looked for this far along the door's line from its origin
DOOR_ORIGIN_M = 1.6    # m: the opening's run passes this close to the door's origin
DOOR_SIDE_M = 0.3      # m: the opening reaches this far past the navmesh's run either side
DOOR_THROUGH_M = 0.6   # m: an opening has floor this far out on both sides of the line
DOOR_DZ = 1.5          # m: a door this far above or below the crate is on another floor
PASSAGE_M = 1.0        # m: a gap a crate leaves in a passage under this is tight
PASSAGE_HARD_M = 0.8   # m: ... and under this, in the way
PASSAGE_PAST_M = 0.6   # m: a gap's strip is a way through when its floor goes on this far past both crate ends


def _floor(mesh, x, y, z):
    return mesh.area_at((x, y, z + 0.2), up=0.6, down=0.8) is not None


# A moved safe's wall (scene_audit.wall_problems): the navmesh's end behind it (backed_problem) is a wall to the
# navmesh, but a closet, a hiding spot or a prop the navmesh goes round ends it as well (Garden Show's Safe02 stood
# against a wicker chest one can hide a body in). What stands in this zone behind it must be the level's architecture:
# in the object's frame, across its width (OBJECTS' lines) with WALL_ZONE_SIDE_M either side, from WALL_ZONE_NEAR_M to
# WALL_ZONE_FAR_M behind its origin (a safe's navmesh ends 0.9-1.35 m behind it; a chest against the wall stands
# 1.3-2.3 m), WALL_ZONE_DZ (below, above) its floor.
WALL_ZONE_SIDE_M = 0.3
WALL_ZONE = {"safe": (0.6, 2.2), "stash": (0.0, 1.2)}
WALL_ZONE_DZ = (-0.3, 2.0)


def behind_zone(kind, pos, yaw, p):
    """True when p stands in the zone behind an object of kind at pos turned yaw (WALL_ZONE)."""
    ax, ay = _axes(yaw)
    v = (p[0] - pos[0], p[1] - pos[1])
    across = v[0] * ax[0] + v[1] * ax[1]
    behind = (v[0] * ay[0] + v[1] * ay[1]) * OBJECTS[kind]["back"]
    lines = OBJECTS[kind]["lines"]
    near, far = WALL_ZONE[kind]
    return min(lines) - WALL_ZONE_SIDE_M <= across <= max(lines) + WALL_ZONE_SIDE_M and near <= behind <= far and \
        WALL_ZONE_DZ[0] <= p[2] - pos[2] <= WALL_ZONE_DZ[1]


def _axes(yaw):
    """(local X, local Y) in plan for a turn of yaw degrees about up."""
    r = math.radians(yaw)
    return (math.cos(r), math.sin(r)), (-math.sin(r), math.cos(r))


def door_opening(mesh, pos, yaw):
    """The door's opening on the navmesh: (u0, u1, axis, normal), its floor's run along axis (a unit plan vector, the
    door's local X) from u0 to u1 meters off its origin, normal the plan direction through it; None when no run of
    floor near the origin goes through (a door the navmesh does not pass: locked for good, or not a way in)."""
    axis, normal = _axes(yaw)
    n = int(round(DOOR_SEARCH_M / CRATE_STEP_M))
    on = []
    for k in range(-n, n + 1):
        u = k * CRATE_STEP_M
        x, y = pos[0] + axis[0] * u, pos[1] + axis[1] * u
        on.append(_floor(mesh, x, y, pos[2]) and
                  _floor(mesh, x + normal[0] * DOOR_THROUGH_M, y + normal[1] * DOOR_THROUGH_M, pos[2]) and
                  _floor(mesh, x - normal[0] * DOOR_THROUGH_M, y - normal[1] * DOOR_THROUGH_M, pos[2]))
    runs, start = [], None
    for k, f in enumerate(on + [False]):
        if f and start is None:
            start = k
        elif not f and start is not None:
            runs.append(((start - n) * CRATE_STEP_M, (k - 1 - n) * CRATE_STEP_M))
            start = None
    # The run nearest the origin; one over the whole search is open floor with no wall, not a doorway.
    near = [(0.0 if u0 <= 0.0 <= u1 else min(abs(u0), abs(u1)), u0, u1) for u0, u1 in runs]
    near = [r for r in near if r[0] <= DOOR_ORIGIN_M and r[2] - r[1] < 2 * DOOR_SEARCH_M - 0.1]
    if not near:
        return None
    _, u0, u1 = min(near)
    return u0 - DOOR_SIDE_M, u1 + DOOR_SIDE_M, axis, normal


def crate_corners(pos, yaw, step=4):
    """Points over the crate's footprint (its outline and middle line), in plan."""
    ax, ay = _axes(yaw)
    out = []
    for k in range(-step, step + 1):
        for j in (-1, 0, 1):
            u, v = k * CRATE_HALF_WIDTH / step, j * CRATE_HALF_DEPTH
            out.append((pos[0] + ax[0] * u + ay[0] * v, pos[1] + ax[1] * u + ay[1] * v))
    return out


def crate_in_doorway(mesh, pos, yaw, door_pos, door_yaw, points=None, what="crate"):
    """None, or why the crate at pos (turned yaw) stands in the door's doorway: part of its footprint within
    DOOR_FRONT_M of the door's line, across its opening (door_opening). points: another footprint (a clue's), what: its
    name in the message."""
    if abs(door_pos[2] - pos[2]) > DOOR_DZ:
        return None
    op = door_opening(mesh, door_pos, door_yaw)
    if op is None:
        return None
    u0, u1, axis, normal = op
    hits = []
    for x, y in (points if points is not None else crate_corners(pos, yaw)):
        dx, dy = x - door_pos[0], y - door_pos[1]
        u, v = dx * axis[0] + dy * axis[1], dx * normal[0] + dy * normal[1]
        if u0 <= u <= u1 and abs(v) <= DOOR_FRONT_M:
            hits.append((abs(v), u))
    if not hits:
        return None
    us = [u for _, u in hits]
    return "its footprint is %.2f m from the door's line, across %.2f m of its %.2f m opening (within %.1f m in " \
           "front of a door: no %s)" % (min(v for v, _ in hits), min(max(us), u1) - max(min(us), u0) + 0.25,
                                        u1 - u0, DOOR_FRONT_M, what)


def _gap(mesh, pos, start, out, limit=CRATE_ROOM_M):
    """Meters of navmesh from start straight along out (a unit plan vector), at pos's height; floor that starts
    within CRATE_CUT_M of the face (the navmesh cut round a vanilla crate) counts from the face."""
    r, floor = 0.0, False
    while r < limit:
        if _floor(mesh, start[0] + out[0] * r, start[1] + out[1] * r, pos[2]):
            floor = True
        elif floor or r >= CRATE_CUT_M:
            break
        r += CRATE_STEP_M
    return min(r, limit) if floor else 0.0


def crate_passage(mesh, pos, yaw, size=None):
    """None, or (why, in the way) when the crate at pos (turned yaw) narrows a passage below PASSAGE_M; in the way:
    below PASSAGE_HARD_M (see above). size: another footprint's (half width, half depth, lines across its sides, lines
    across its ends) (a clue's: CLUE_SIZE)."""
    hw, hd, side_lines, end_lines = size or (CRATE_HALF_WIDTH, CRATE_HALF_DEPTH, (-0.6, 0.0, 0.6), (-0.15, 0.0, 0.15))
    ax, ay = _axes(yaw)
    for name, axis, half, across, half_across, lines in (
            ("its sides", ay, hd, ax, hw, side_lines),
            ("its ends", ax, hw, ay, hd, end_lines)):
        gaps = []
        for sgn in (1.0, -1.0):
            out = (axis[0] * sgn, axis[1] * sgn)
            g = min(_gap(mesh, pos, (pos[0] + out[0] * half + across[0] * a, pos[1] + out[1] * half + across[1] * a),
                         out) for a in lines)
            gaps.append((g, out))
        (g, out), (g2, _) = max(gaps), min(gaps)
        if g >= PASSAGE_M or g + g2 + 2 * half < PASSAGE_M:
            continue
        mid = half + max(g, 0.1) / 2
        ends = [(pos[0] + out[0] * mid + across[0] * s * (half_across + PASSAGE_PAST_M),
                 pos[1] + out[1] * mid + across[1] * s * (half_across + PASSAGE_PAST_M)) for s in (1.0, -1.0)]
        if all(_floor(mesh, x, y, pos[2]) for x, y in ends):
            hard = round(g, 2) < PASSAGE_HARD_M
            return "it narrows a passage across %s to %.2f m of navmesh (%.2f m on the other side; %s %.1f m)" % (
                name, g, g2, "in the way: under" if hard else "tight: under", PASSAGE_HARD_M if hard else PASSAGE_M), \
                hard
    return None


def crate_in_the_way(mesh, pos, yaw, doors):
    """[(door or None, why, in the way)]: the doorways of doors ([(description, position, yaw, ...)]) the crate at pos
    (turned yaw) stands in (crate_in_doorway; each in the way), and the passage it narrows (crate_passage)."""
    out = []
    reach = math.hypot(CRATE_HALF_WIDTH, CRATE_HALF_DEPTH) + DOOR_SEARCH_M + DOOR_FRONT_M
    for d in doors:
        if plan_d(pos, d[1]) > reach:
            continue
        why = crate_in_doorway(mesh, pos, yaw, d[1], d[2])
        if why:
            out.append((d, "in the doorway of %s at %s: %s" % (d[0], fmt(d[1]), why), True))
    narrow = crate_passage(mesh, pos, yaw)
    if narrow:
        out.append((None,) + narrow)
    return out


# --- a floor clue against a wall --------------------------------------------------------------------------------------
#
# A clue that lies on the floor (no free surface within 30 m: rule 5) lies against the level's architecture, never out
# in open floor or a walkway (rule 6). From the clue's edge (CLUE_HALF_M round its middle: a document, a tablet, a
# laptop) to the wall is at most CLUE_WALL_M; the navmesh stops about NAV_WALL_GAP_M short of a wall (the walking
# radius: PASSAGE_HARD_M's 0.8 m of navmesh is about 1.1 m of floor), so the navmesh ends within CLUE_NAV_END_M of the clue's middle toward the wall.
#
# clue_walls: in CLUE_DIRS directions round the clue, on three lines across its width (CLUE_LINES), the navmesh ends
# within CLUE_NAV_END_M on every line and past that end is a wall to the navmesh (wall_past: no drop, no step, no
# crack). What stands there must be the level's architecture, not a prop the navmesh goes round (the scene's part:
# scene_audit.wall_model). A corner is two walls meeting: a wall in a
# direction CORNER_TURN from the nearest one's (one straight wall cannot end the navmesh within CLUE_NAV_END_M that far
# off its normal while the clue is more than 0.2 m off it). A corner looks the most natural, but not every clue lies in
# one: at most CORNER_SHARE of a safe's floor clues (corner_cap, rounded down) are in corners.
CLUE_WALL_M = 0.5        # m: from the clue's edge to the wall, at most
CLUE_HALF_M = 0.15       # m: a clue's half size
NAV_WALL_GAP_M = 0.15    # m: the navmesh stops about this short of a wall
CLUE_NAV_END_M = round(CLUE_WALL_M + CLUE_HALF_M - NAV_WALL_GAP_M, 2)  # 0.5 m: the navmesh's end from its middle
CLUE_DIRS = 16
CLUE_LINES = (-CLUE_HALF_M, 0.0, CLUE_HALF_M)
CLUE_BACK_M = 0.3        # m: a line starts this far behind the clue's middle (a clue just past the navmesh's edge)
CORNER_TURN = (67.5, 112.5)  # degrees off the nearest wall's direction
CORNER_SHARE = 0.5
CORNER_BONUS_M = 2.0     # pick_wall_places: a corner counts this much nearer the clue's old place
# A clue's footprint for crate_passage (half width, half depth, lines across either way) and crate_in_doorway.
CLUE_SIZE = (CLUE_HALF_M, CLUE_HALF_M, (-0.1, 0.0, 0.1), (-0.1, 0.0, 0.1))


def _dir(ang):
    r = math.radians(ang)
    return math.cos(r), math.sin(r)


def clue_walls(mesh, pos):
    """([(direction in degrees, the navmesh's end in m from the clue's middle)] of the directions a wall stands in
    within CLUE_NAV_END_M (see above), nearest first; why there is none: the nearest navmesh end and what is past it)."""
    hit = mesh.snap(pos, min_clear=0.0, radius=CLUE_BACK_M + 0.2, up=0.6, down=0.8)
    z0 = hit[0][2] if hit else pos[2] + 0.1
    walls, near = [], None
    for k in range(CLUE_DIRS):
        ang = k * 360.0 / CLUE_DIRS
        d = _dir(ang)
        across = (-d[1], d[0])
        ends, why = [], None
        for a in CLUE_LINES:
            start = (pos[0] + across[0] * a, pos[1] + across[1] * a)
            s, seen, end = -CLUE_BACK_M, False, None
            while s <= CLUE_NAV_END_M + 1e-9:
                if _floor(mesh, start[0] + d[0] * s, start[1] + d[1] * s, pos[2]):
                    seen = True
                elif seen:
                    end = round(s, 2)
                    break
                s += CRATE_STEP_M
            if end is None:
                why = "floor going on" if seen else "no floor"
                break
            bad = wall_past(mesh, start, d, end, z0)
            if bad:
                why = bad
                break
            ends.append(end)
        if why is None:
            walls.append((ang, round(max(ends), 2)))
        elif why not in ("floor going on", "no floor") and near is None:
            near = why
    walls.sort(key=lambda w: w[1])
    if walls:
        return walls, None
    if near:
        return [], "the navmesh ends within %.2f m of it, but %s" % (CLUE_NAV_END_M, near)
    return [], "the navmesh goes on past %.2f m all round it (open floor or a walkway)" % CLUE_NAV_END_M


def clue_corner(walls):
    """Whether clue_walls' walls make a corner: one CORNER_TURN off the nearest one's direction, nearer than the
    nearest wall's own line would be that way (CORNER_SEAM_M short of it: not the one straight wall seen aslant)."""
    if not walls:
        return False
    a0, e0 = walls[0]
    for a, e in walls[1:]:
        turn = abs((a - a0 + 180.0) % 360.0 - 180.0)
        if CORNER_TURN[0] - 1e-6 <= turn <= CORNER_TURN[1] + 1e-6:
            c = math.cos(math.radians(turn))
            if c <= 1e-6 or e < max(e0, 0.0) / c - CORNER_SEAM_M:
                return True
    return False


CORNER_SEAM_M = 0.1


def corner_cap(n):
    """How many of a safe's n floor clues may lie in corners."""
    return int(n * CORNER_SHARE)


def clue_points(pos, half=CLUE_HALF_M):
    return [(pos[0] + i * half, pos[1] + j * half) for i in (-1, 0, 1) for j in (-1, 0, 1)]


def clue_in_the_way(mesh, pos, yaw, doors):
    """crate_in_the_way for a clue on the floor at pos (yaw: its wall's direction): the doorways it lies in, the passage
    it narrows (CLUE_SIZE)."""
    out = []
    reach = CLUE_HALF_M * 1.5 + DOOR_SEARCH_M + DOOR_FRONT_M
    for d in doors:
        if plan_d(pos, d[1]) > reach:
            continue
        why = crate_in_doorway(mesh, pos, yaw, d[1], d[2], clue_points(pos), "clue")
        if why:
            out.append((d, "in the doorway of %s at %s: %s" % (d[0], fmt(d[1]), why), True))
    narrow = crate_passage(mesh, pos, yaw, CLUE_SIZE)
    if narrow:
        out.append((None,) + narrow)
    return out


def pick_wall_places(clues, places, n_floor, corners, judge, free):
    """{clue: (place, corner)} for floor clues that need a place by a wall: clues: [(clue, its old place)]; places: the
    candidate places; n_floor: the safe's floor clues, corners: how many of them keep a corner already; judge(place):
    None when the place fails the rules, else whether it is a corner (the caller caches it); free(place, placed): the
    gaps to the other clues (placed: the places picked so far), spots and acts. Each clue takes the place nearest its
    old one, a corner CORNER_BONUS_M nearer while the safe's corners are under corner_cap(n_floor); the clues with the
    most to gain from a corner pick first."""
    cap = corner_cap(n_floor)

    def best(old, placed, corner_ok):
        out = None
        for q in sorted(places, key=lambda q: plan_d(q, old)):
            d = plan_d(q, old)
            if out is not None and d - CORNER_BONUS_M > out[0]:
                break
            if not free(q, placed):
                continue
            corner = judge(q)
            if corner is None or (corner and not corner_ok):
                continue
            score = d - (CORNER_BONUS_M if corner else 0.0)
            if out is None or score < out[0]:
                out = (score, q, corner)
        return out

    def gain(old):
        a, b = best(old, [], True), best(old, [], False)
        if a is None or not a[2]:
            return 0.0
        return (b[0] if b else 1e9) - a[0]
    got, placed = {}, []
    for c, old in sorted(clues, key=lambda co: -gain(co[1])):
        b = best(old, placed, corners < cap)
        if b is None:
            continue
        got[c] = (b[1], b[2])
        placed.append(b[1])
        corners += 1 if b[2] else 0
    return got
