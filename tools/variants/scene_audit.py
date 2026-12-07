#!/usr/bin/env python3
"""The clash audit of Sapienza's full variants (the full Landslide, the full Author, the full Icon, and the full Bad Boy:
the Icon with its layer, mission_caipirinha): everything the variant's scene places that Freelancer's mild Sapienza
does not, against every place Freelancer spawns something or
puts 47, from the package build's bricks (build-variants/built) and the vanilla bricks of both scenes, read as
ResourceTool JSON (--json) or straight from the extracted binaries (--bin, tools/rpkg/entity.py).

Freelancer's places (our copies of mission_mild_bingo and override_bingo) were made for normal Sapienza: the bricks
scene_costaltown_mild_bingo loads. A full variant loads its own scene instead (Landslide's _scene_mamba, The Author's
scene_ebola, The Icon's _scene_copperhead) with our two bricks. Its content is checked against the Freelancer scene,
entity by entity: a placed entity of the variant's scene counts as new when its brick is not loaded by Freelancer's
scene, or when Freelancer's scene deletes it (a vanilla Freelancer brick such as mission01 deletes it and the variant
does not), or when it stands somewhere else (a variant brick moves it: a transform or parent override). Everything
else is what Freelancer's places were made with.

The places: every spot a territory slot of our override names (stashes, safes, the supplier, money mules), the clues
of those safes, every hero spawn the variant's scene keeps (not deleted, not hidden), and Freelancer's exit buttons
(Exit_Evergreen_PushButton*) in our two bricks. A place clashes when something new and solid is on it:
- a prop (the environment's props, vehicles, distraction set pieces, a mission's own prop templates) within CLASH_M
  in plan and CLASH_DZ_LOW..CLASH_DZ_HIGH in height of the place's origin (props stand on their origins; a supply
  crate is about 0.9 x 0.5 x 0.5 m); for a clue, not a loose thing lying level with it on its surface at least
  SURFACE_FREE_M off (beside_clue: a newspaper on its table);
- a collision box or capsule (m_bCollideHitman not false) that holds the place (BOX_MARGIN in plan);
- with the scenes' navmeshes (their NAVP in a --bin folder): a prop within NAV_CLASH_M of a place that has floor under
  Freelancer's navmesh and none under the variant's (IOI bake solid props into the navmesh, so a big one, such as a
  bed, cuts the floor at a place its origin is more than CLASH_M from). Every place whose floor the variant's
  navmesh lost, or whose clearance dropped, is listed too.
Within NEAR_M anything new that is placed (a prop, a set piece, an item spawner) is listed as a note. A spec's
CLASH_ACCEPTED ({(brick, entity id): why}) lists clashes looked at and left (an exit button by its car's door).

The privacy check: a supplier will not deal while someone is about, and a safe or a stash (a supply crate) with an NPC
standing on it is no use. So every act of every brick the variant's scene loads (our bricks and a layer's included)
that stands within SUPPLIER_PRIVACY_M (plan; SUPPLIER_PRIVACY_DZ in height) of a supplier spot, inside the supplier's
private volume (privateVolume: its m_vGlobalSize box, VOLUME_DZ_LOW of slack below for an act on the floor under it),
or within SPOT_PRIVACY_M (plan; SPOT_PRIVACY_DZ) of a safe or stash spot is listed as BUSY; the spot's own NPC's acts
(the supplier's, a safe's guard's) do not count. A finding that Freelancer's own scene has too (the same act at the
same place by a spot at the same place) is a note, not a finding: vanilla Freelancer plays with it.

World positions chain m_eidParent across every read brick of the scene (location included, its folders with their
own transforms), with every loaded brick's m_mTransform and m_eidParent property overrides applied (later bricks in
hash order win; no two read bricks override the same entity's place differently on Sapienza); an entity is gone when a
loaded brick deletes it or one of its logical parents. Bricks with neither JSON nor binary are listed as not read.

    python3 -I tools/variants/scene_audit.py --json build-variants/json --bin <extracted folder> ... \\
        --built build-variants/built --cache build-variants/cache --names third_party/zhmtools/hash_list.txt \\
        [--variant landslide --variant author --variant icon --variant badboy]

The --bin folders hold what has no JSON: the bricks only one scene loads and the four navmeshes, extracted with
tools/rpkg/rpkg.py extract; --missing prints their hashes by chunk.

Per variant it prints two runs: our override brick as built, and with the spec's DELETE_SCENE_PROPS added (the same
once the package is rebuilt with them); the privacy check runs on the first (as built).
"""
import argparse
import collections
import glob
import json
import math
import os
import re
import sys
import zlib

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "rpkg"))

import author_spec  # noqa: E402
import badboy_spec  # noqa: E402
import brick_edit as be  # noqa: E402
import build_bricks as bb  # noqa: E402
import entity  # noqa: E402
import icon_spec  # noqa: E402
import navp  # noqa: E402
import placement as pl  # noqa: E402
import landslide_spec as spec  # noqa: E402  (the default variant)

# The full Bad Boy is a layer on the full Icon (its LAYER_OF): the Icon's built bricks and scene, plus LAYER_BRICKS.
SPECS = {"landslide": spec, "author": author_spec, "icon": icon_spec, "badboy": badboy_spec}

CLASH_M = 0.6
CLASH_DZ_LOW = -0.3
CLASH_DZ_HIGH = 1.2
NEAR_M = 1.5
NEAR_DZ = 2.5
SAME_M = 0.05  # a shared entity this close to its place under Freelancer has not moved (or is a copy)
NAV_DROP_M = 0.25  # navmesh_notes: a clearance drop this large, to under NAV_LOW_M, is listed
NAV_LOW_M = 0.6
NAV_CLASH_M = 1.0  # a solid prop this close to a place whose navmesh floor the variant lost is a clash
# A prop's real extent (audit's extent): a place (not a clue) inside the bounding box of its model (its PRIMs' bounds,
# in its own frame) with EXTENT_MARGIN in plan, from EXTENT_DZ_BELOW under the box's bottom (the crate or 47 standing
# under it) to EXTENT_TOP_M under its top (a place on top of it is on it, not in it), clashes, wherever its origin is:
# A Bitter Pill's Kitchen_Fridge_C_00 held Whittleton's Safe_Unique_08 with its origin 0.91 m away.
EXTENT_MARGIN = 0.1
EXTENT_DZ_BELOW = 0.5
EXTENT_TOP_M = 0.1
# ... only for a model up to this across in plan: a bigger one's box is mostly air (a tree's crown, a tent, an arch;
# Embrace of the Serpent's jungle trees "held" Santa Fortuna's Supplier02 7 m from their trunks): only its origin
# counts (CLASH_M), as before.
EXTENT_MAX_M = 3.0
# A prop whose model is not readable (not in the copied packages): its origin within this in plan (CLASH_DZ_LOW ..
# CLASH_DZ_HIGH in height) clashes, "extent unknown": a fridge's or a wardrobe's origin is at a corner or the back,
# about 1 m from the far side of its footprint (the fridge above).
UNKNOWN_EXTENT_M = 1.0
# The privacy check: no NPC act this close to a supplier (plan; height) or inside its private volume (VOLUME_DZ_LOW of
# slack below the box: an act stands on the floor its bottom face is about level with), nor this close to a safe or
# a stash (plan; height). The supplier's distance is the one build_bricks' placement keeps a moved supplier to.
SUPPLIER_PRIVACY_M = pl.SUPPLIER_GAP_M
SUPPLIER_PRIVACY_DZ = pl.SPOT_GAP_DZ
SPOT_PRIVACY_M = 2.0
SPOT_PRIVACY_DZ = pl.ACT_GAP_DZ
VOLUME_DZ_LOW = 0.3
FREELANCER_SCENE = 0x004B6755A8F753FA  # scene_costaltown_mild_bingo.entity, the contract's scene
HERO_SPAWN_TYPE = 0x00F3EA8B2DB49189  # herospawn.entitytemplate

SPOT_KINDS = (("setpiece_evergreen_stash_unique", "stash"), ("setpiece_evergreen_container_items_safe", "safe"),
              ("helper_evergreen_supplierpackage", "supplier"), ("setpiece_evergreen_moneymulesetup", "mule"))


def leaf(path):
    return path.split("?/")[-1].split("/")[-1].split("]")[0].lower() if path else ""


# Small loose things (tableware, books, food, litter, crumpled paper, cables on the floor, stickers) and effects (a
# smoke plane's geometry: no collision): nothing solid; notes only.
SMALL = ("/_pro/effects/", "_crumbled", "/props/utensils/", "/props/wires/", "/props/food/", "/props/trash/",
         "/props/accessories/", "book", "can_soda", "litter", "glass_", "bottle", "decal", "extension_cord",
         "wirebundle", "sticker", "napkin", "carpet_", "rug_")
# Physics volumes: solid although invisible (a mission's blocker round a stack of props, an invisible wall).
BLOCKERS = ("collisionvolumes.template?/collisionbox.entitytemplate", "collisionvolumes.template?/collisioncapsule")
BOX_MARGIN = 0.3  # a place this close to a collision box counts as in it (a supply crate is about 0.9 x 0.5 m)
CLUE_BOX_MARGIN = 0.0  # a safe clue (a tablet, a laptop: scanned from where 47 stands) only when the box holds it


def kind_of(path):
    """"prop" for placed geometry (the environment's props, vehicles, distraction set pieces such as a fuse box, a
    mission's own prop templates such as The Icon's copperhead_props), "small" for loose small props, "blocker" for a
    collision box or capsule, "item" for an item spawner, "act", "setpiece" (other set pieces), or "logic" (classes,
    markup, sound, volumes, blend-in points, activators)."""
    t = (path or "").lower()
    lf = leaf(t)
    if "zitemspawner" in t:
        return "item"
    if lf.startswith("act_") or "/acts" in t or lf.startswith("crowdactivity"):
        return "act"
    if any(s in t for s in BLOCKERS):
        return "blocker"
    if "/environment/" in t or "/vehicles/" in t or ".prim]" in t or "setpieces_distractions" in t or \
            "_props.template?/" in t:
        return "small" if any(s in t for s in SMALL) else "prop"
    if lf.startswith("setpiece_"):
        return "setpiece"  # a blend-in point, an activator socket: nothing solid, but it has a prompt or a use
    return "logic"


def prop_value(d, name):
    """A property by name, also when the binary reader only had its crc (entity.py names a few)."""
    if name in d:
        return d[name]
    return d.get("0x%08X" % zlib.crc32(name.encode()))


def in_box(q, w, size, margin=BOX_MARGIN):
    """(inside, place in the box's frame): a place q (a crate standing on it: CLASH_DZ_LOW..CLASH_DZ_HIGH) against a
    box of full size (x, y, z) centered on the world matrix w, with margin (BOX_MARGIN) in plan."""
    v = [q[k] - w[k][3] for k in range(3)]
    loc = [sum(w[r][c] * v[r] for r in range(3)) for c in range(3)]
    inside = abs(loc[0]) <= size[0] / 2 + margin and abs(loc[1]) <= size[1] / 2 + margin and \
        loc[2] + CLASH_DZ_LOW < size[2] / 2 and loc[2] + CLASH_DZ_HIGH > -size[2] / 2
    return inside, loc


def blocker_shape(d):
    """("box", full size) of a collision box (m_vBoxSize), ("capsule", (radius, length)) of a collision capsule
    (m_fCapsuleRadius, m_vCapsuleLength: taken along its local z), or None."""
    s = prop_value(d, "m_vBoxSize")
    if isinstance(s, dict) and "x" in s:
        return "box", (s["x"], s["y"], s["z"])
    r, ln = prop_value(d, "m_fCapsuleRadius"), prop_value(d, "m_vCapsuleLength")
    if isinstance(r, (int, float)):
        return "capsule", (r, ln if isinstance(ln, (int, float)) else 0.0)
    return None


def in_blocker(q, w, shape, margin=BOX_MARGIN):
    """(inside, place in the blocker's frame, what): in_box for a box; for a capsule, whether the crate's vertical
    span at q comes within its radius (plus margin) of its axis segment."""
    what, dims = shape
    if what == "box":
        inside, loc = in_box(q, w, dims, margin)
        return inside, loc, "size %.2f x %.2f x %.2f" % dims
    v = [q[k] - w[k][3] for k in range(3)]
    loc = [sum(w[r][c] * v[r] for r in range(3)) for c in range(3)]
    r, ln = dims
    up = [w[2][c] for c in range(3)]  # the world's up in the capsule's frame
    best = None
    for k in range(13):  # the crate's vertical span, sampled
        dz = CLASH_DZ_LOW + (CLASH_DZ_HIGH - CLASH_DZ_LOW) * k / 12
        pt = [loc[c] + up[c] * dz for c in range(3)]
        t = max(-ln / 2, min(ln / 2, pt[2]))
        d = math.sqrt(pt[0] ** 2 + pt[1] ** 2 + (pt[2] - t) ** 2)
        best = d if best is None else min(best, d)
    return best <= r + margin, loc, "radius %.2f, length %.2f, %.2f m from its axis" % (r, ln, best)


def inverse3(w):
    """The inverse of a world matrix's 3x3 part (rotation and scale), or None when it is singular."""
    a = [[w[r][c] for c in range(3)] for r in range(3)]
    det = (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
           a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))
    if abs(det) < 1e-9:
        return None
    inv = [[0.0] * 3 for _ in range(3)]
    for r in range(3):
        for c in range(3):
            m = [[a[i][j] for j in range(3) if j != r] for i in range(3) if i != c]
            inv[r][c] = ((-1) ** (r + c)) * (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det
    return inv


def in_extent(q, w, box):
    """(inside, place in the prop's frame): a place q against a prop's model bounds box ((min x, y, z), (max x, y, z))
    in its own frame, the prop at world matrix w (scale included): inside with EXTENT_MARGIN in plan, from
    EXTENT_DZ_BELOW under its bottom to EXTENT_TOP_M under its top."""
    inv = inverse3(w)
    if inv is None:
        return False, None
    v = [q[k] - w[k][3] for k in range(3)]
    loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
    lo, hi = box
    inside = lo[0] - EXTENT_MARGIN <= loc[0] <= hi[0] + EXTENT_MARGIN and \
        lo[1] - EXTENT_MARGIN <= loc[1] <= hi[1] + EXTENT_MARGIN and \
        lo[2] - EXTENT_DZ_BELOW <= loc[2] <= hi[2] - EXTENT_TOP_M
    return inside, loc


def extent_reach(w, box):
    """How far in plan the box's corners reach from the prop's origin (world matrix w, scale included)."""
    lo, hi = box
    best = 0.0
    for x in (lo[0], hi[0]):
        for y in (lo[1], hi[1]):
            best = max(best, math.hypot(w[0][0] * x + w[0][1] * y, w[1][0] * x + w[1][1] * y))
    return best


def find_bin(dirs, h, typ):
    hits = []
    for d in dirs:
        hits += glob.glob(os.path.join(d, "*%016X.%s" % (h, typ)))
    return sorted(hits)[0] if hits else None


def read_brick(h, newest, json_dirs, bin_dirs):
    """The vanilla brick of TEMP hash h (read only) from --json, else from the binaries in --bin; None when either
    file is missing."""
    tb = [r for _, r in newest[h]["refs"] if newest.get(r, {}).get("type") == "TBLU"]
    if len(tb) != 1:
        return None
    t = bb.find_json(json_dirs, h, "TEMP")
    u = bb.find_json(json_dirs, tb[0], "TBLU")
    for typ, reader in (("TEMP", entity.read_temp), ("TBLU", entity.read_tblu)):
        if (t if typ == "TEMP" else u) is not None:
            continue
        path = find_bin(bin_dirs, h if typ == "TEMP" else tb[0], typ)
        if path is None:
            return None
        with open(path, "rb") as f:
            js = reader(f.read(), path)
        if typ == "TEMP":
            t = js
        else:
            u = js
    b = be.Brick(bb.gp_name(h), t, u, newest[h]["refs"], newest[tb[0]]["refs"], editable=False)
    b.hash = h
    return b


class Scene:
    """Bricks loaded together ({TEMP hash: Brick}, in load order): world positions across bricks, with every loaded
    brick's m_mTransform and m_eidParent property overrides applied (later bricks win), and every delete (an entity is
    gone when it or one of its logical parents is deleted)."""

    def __init__(self, bricks, extra_deletes=()):
        """extra_deletes: more (brick hash, entity id) deletes, as a brick loaded after these would make them."""
        self.B = bricks
        self.P = {h: [bb.props(e) for e in b.temp["subEntities"]] for h, b in bricks.items()}
        self.idx = {h: {e["entityId"]: i for i, e in enumerate(b.tblu["subEntities"])} for h, b in bricks.items()}
        self.ov = {}  # (brick, index) -> {property: (value, the brick whose scenes its references index)}
        self.conflicts = []  # (brick, index), property, two bricks that place it differently (the load order decides)
        self.deletes = set(extra_deletes)
        for h, b in bricks.items():
            for r in b.tblu["overrideDeletes"]:
                if r["externalSceneIndex"] >= 0:
                    self.deletes.add((b.scenes[r["externalSceneIndex"]], r["entityID"]))
            for o in b.temp["propertyOverrides"]:
                key = self.resolve(h, o["propertyOwner"])
                if key is not None:
                    pv = o["propertyValue"]
                    had = self.ov.setdefault(key, {}).get(pv["nPropertyID"])
                    if had is not None and had[1] != h and had[0] != pv["value"]["$val"] and \
                            pv["nPropertyID"] in ("m_mTransform", "m_eidParent"):
                        self.conflicts.append((key, pv["nPropertyID"], had[1], h))
                    self.ov[key][pv["nPropertyID"]] = (pv["value"]["$val"], h)
        self.dels = {(h, self.idx[h][eid]) for h, eid in self.deletes if h in bricks and eid in self.idx[h]}
        self.cache, self.gone_cache = {}, {}
        self.unplaced = {}  # (brick, brick it hangs off) -> count

    def resolve(self, ctx, ref):
        """(brick, index) an entity reference of brick ctx names, or None (an unread brick, a missing id)."""
        if ref is None:
            return None
        if ref["externalSceneIndex"] >= 0:
            sc = self.B[ctx].scenes[ref["externalSceneIndex"]]
            i = self.idx.get(sc, {}).get(ref["entityID"])
            return None if i is None else (sc, i)
        return (ctx, ref["entityIndex"]) if ref["entityIndex"] >= 0 else None

    def prop(self, h, i, name):
        """(value, context brick) of a property, the last override first."""
        o = self.ov.get((h, i), {})
        if name in o:
            return o[name]
        return self.P[h][i].get(name), h

    def gone(self, h, i, depth=0):
        k = (h, i)
        if k in self.gone_cache:
            return self.gone_cache[k]
        g = k in self.dels
        if not g and depth < 200:
            lp = self.B[h].temp["subEntities"][i]["logicalParent"]
            p = self.resolve(h, lp)
            g = p is not None and p != k and self.gone(p[0], p[1], depth + 1)
        self.gone_cache[k] = g
        return g

    def world(self, h, i, depth=0):
        k = (h, i)
        if k in self.cache:
            return self.cache[k]
        b = self.B[h]
        if i == b.temp["rootEntityIndex"] or depth > 96:
            return bb.IDENT
        m, _ = self.prop(h, i, "m_mTransform")
        local = bb.matrix(m) if isinstance(m, dict) and "Trans" in m else bb.IDENT
        par, ctx = self.prop(h, i, "m_eidParent")
        w = None
        if not be.is_ref(par) or (par["externalSceneIndex"] < 0 and par["entityIndex"] < 0):
            w = local
        else:
            p = self.resolve(ctx, par)
            if p is None:
                if par["externalSceneIndex"] >= 0:
                    sc = self.B[ctx].scenes[par["externalSceneIndex"]]
                    self.unplaced[(h, sc)] = self.unplaced.get((h, sc), 0) + 1
            else:
                pw = self.world(p[0], p[1], depth + 1)
                w = bb.mul(pw, local) if pw is not None else None
        self.cache[k] = w
        return w

    def pos(self, h, i):
        w = self.world(h, i)
        return None if w is None else (w[0][3], w[1][3], w[2][3])


TERRITORY_NAME = "Helper_Evergreen_CPD_TerritorySetupRandomizer"
TERRITORY_TYPE = bb.gp.rid("[assembly:/_pro/design/setpieces/setpieces_evergreen.template?/"
                           "helper_evergreen_cpd_territorysetuprandomizer.entitytemplate].pc_entitytype")


def territory_index(ov):
    """The index of the override brick's territory randomizer (the entity whose available* slots name every stash,
    safe, supplier and money mule spot): the one entity of its template, else the one named TERRITORY_NAME (or
    TERRITORY_NAME_<n>: Isle of Sgail's override_whist calls it ..._01)."""
    hits = [i for i, e in enumerate(ov.temp["subEntities"])
            if ov.temp_refs[e["entityTypeResourceIndex"]][1] == TERRITORY_TYPE]
    if len(hits) != 1:
        hits = [i for i, e in enumerate(ov.tblu["subEntities"])
                if re.fullmatch(re.escape(TERRITORY_NAME) + r"(_\d+)?", e["entityName"])]
    if len(hits) != 1:
        raise be.BrickError("%s has %d territory randomizers (%s)" % (ov.name, len(hits), TERRITORY_NAME))
    return hits[0]


def slot_spots(ov, scene=None):
    """{entity index: [slot properties]} of the spots the territory slots of our override brick name (local entities
    only). With a scene, a slot a later brick overrides (a spot fix's re-point: spot_fix.py) names what the override
    names, when that is an entity of ov."""
    ti = territory_index(ov)
    h = getattr(ov, "hash", None)
    slots = {}
    for k, v in sorted(bb.props(ov.temp["subEntities"][ti]).items()):
        if not (k.startswith("available") and isinstance(v, dict) and v.get("externalSceneIndex", 0) < 0):
            continue
        i = v["entityIndex"]
        if scene is not None and h is not None and h in scene.B:
            sv, ctx = scene.prop(h, ti, k)
            r = scene.resolve(ctx, sv) if be.is_ref(sv) else None
            if r is None or r[0] != h:
                continue
            i = r[1]
        slots.setdefault(i, []).append(k)
    return slots


def spots(ov, names, scene=None):
    """[(description, position)] of every place a territory slot of our override brick can spawn, and its safes'
    clues. Positions from the scene (cross-brick parents and overrides) when given, else from the brick alone."""
    w = bb.World(ov.temp)
    h = getattr(ov, "hash", None)

    def pos(i):
        return scene.pos(h, i) if scene is not None else w.pos(i)
    slots = slot_spots(ov, scene)
    out = []
    for i, ks in sorted(slots.items()):
        t = leaf(names.get(ov.temp_refs[ov.temp["subEntities"][i]["entityTypeResourceIndex"]][1], ""))
        kind = next((n for p, n in SPOT_KINDS if t.startswith(p)), "spot")
        out.append(("%s %s (%s)" % (kind, ov.describe(i), ", ".join(ks)), pos(i)))
        if kind == "safe":
            for k, v in sorted(w.P[i].items()):
                if k.startswith("Clue") and be.is_ref(v) and v["externalSceneIndex"] < 0 and v["entityIndex"] >= 0:
                    out.append(("clue %s (of %s)" % (ov.describe(v["entityIndex"]), ov.describe(i)),
                                pos(v["entityIndex"])))
    return out


def starts_and_exits(scene, ours, start_bricks=None, exit_prefix="Exit_Evergreen_PushButton"):
    """[(description, position)] of every hero spawn of the scene that is not gone or hidden (m_bHide), and of
    Freelancer's exit buttons in our bricks (ours: their hashes; entities named exit_prefix*, none when it is None).
    start_bricks: when given, only these bricks' hero spawns count (an appended layer's own starts are not
    Freelancer's)."""
    out = []
    for h, b in scene.B.items():
        for i, e in enumerate(b.temp["subEntities"]):
            t = b.temp_refs[e["entityTypeResourceIndex"]][1]
            name = b.entity_name(i)
            if t == HERO_SPAWN_TYPE and (start_bricks is None or h in start_bricks):
                what = "start"
            elif h in ours and exit_prefix is not None and name.startswith(exit_prefix):
                what = "exit"
            else:
                continue
            if scene.gone(h, i) or scene.prop(h, i, "m_bHide")[0] is True:
                continue
            p = scene.pos(h, i)
            if p is not None:
                out.append(("%s %s %s" % (what, bb.gp_name(h) if h not in ours else b.name, b.describe(i)), p))
    return out


def placed_index(scene, names, skip=()):
    """{(type hash, grid cell): [world position]} of every placed entity of the scene that is not gone (the copy
    check of new_content)."""
    idx = {}
    for h, b in scene.B.items():
        if h in skip:
            continue
        for i, e in enumerate(b.temp["subEntities"]):
            t = b.temp_refs[e["entityTypeResourceIndex"]][1]
            if kind_of(names.get(t, "")) in ("logic", "act") or scene.gone(h, i):
                continue
            p = scene.pos(h, i)
            if p is not None:
                idx.setdefault((t, round(p[0]), round(p[1]), round(p[2])), []).append(p)
    return idx


def is_copy(idx, t, p):
    """Whether an entity of type t stands at p (within SAME_M) in the indexed scene."""
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                for q in idx.get((t, round(p[0]) + dx, round(p[1]) + dy, round(p[2]) + dz), ()):
                    if math.dist(p, q) < SAME_M:
                        return True
    return False


def new_content(scene, base, names, skip, base_index=None):
    """[(brick, index, kind, path, position, why)] of what the scene places that base (Freelancer's scene) does not:
    entities of bricks base does not load, entities base deletes, and entities that stand elsewhere in base; an
    entity of the same type at the same place in base (a variant brick's copy of one it deletes, such as
    scenario_ebola's copies of location's church collision boxes) is no news. skip: bricks left out (ours: they are
    Freelancer's own). base_index: placed_index(base, names), when already made."""
    if base_index is None:
        base_index = placed_index(base, names)
    out = []
    for h in sorted(scene.B):
        if h in skip:
            continue
        b = scene.B[h]
        shared = h in base.B
        for i in range(len(b.temp["subEntities"])):
            t = b.temp_refs[b.temp["subEntities"][i]["entityTypeResourceIndex"]][1]
            path = names.get(t, "")
            kind = kind_of(path)
            if kind in ("logic", "act") or i == b.temp["rootEntityIndex"] or scene.gone(h, i):
                continue
            p = scene.pos(h, i)
            if p is None:
                continue
            why = "new"
            if shared:
                if base.gone(h, i):
                    why = "deleted under Freelancer"
                else:
                    q = base.pos(h, i)
                    if q is not None and math.dist(p, q) < SAME_M:
                        continue
                    why = "moved (under Freelancer at %s)" % ("(%.2f, %.2f, %.2f)" % q if q else "no place")
            if is_copy(base_index, t, p):
                continue
            out.append((h, i, kind, path, p, why))
    return out


def beside_clue(path, dp, dz):
    """Whether a prop (its template path; dp, dz from a clue's place) lies beside the clue on the surface they share,
    not over or round it: a loose thing (not furniture, a flat top or a vehicle: SURFACE_WORDS, TOP_WORDS) level with
    it (SURFACE_DZ_M) and at least SURFACE_FREE_M off in plan. The origin clash check (CLASH_M) is for a crate or a safe
    standing on the floor: a newspaper on a 0.8 m cafe table is never 0.6 m from every place on it (Garden Show's
    table_cast_iron_1m_b, 2.3 m from availableSafe02 Clue05's wall place, offered no place, 2026-12-05)."""
    lf = leaf(path)
    return abs(dz) <= SURFACE_DZ_M and dp >= SURFACE_FREE_M and "/vehicles/" not in (path or "").lower() and \
        not any(w in lf for w in SURFACE_WORDS) and not any(w in lf for w in TOP_WORDS)


def audit(scene, content, places, accepted=None, no_floor=(), extent=None, npcs=False):
    """(clash lines, note lines) for the new content against the places. accepted: {(brick, entity id): why} of
    clashes looked at and left (the spec's CLASH_ACCEPTED), listed first among the notes. no_floor: descriptions of
    places whose navmesh floor the variant lost (navmesh_notes): there a solid prop within NAV_CLASH_M clashes too (a
    big one, such as a bed, whose origin is farther than CLASH_M from what it covers). extent: a function (brick,
    index) -> the prop's model bounds in its frame ((min x, y, z), (max x, y, z)), or None when they are not readable;
    with it a prop also clashes with a place (not a clue: clues lie on tables) inside its bounds (in_extent), and one
    whose bounds are unknown with a place within UNKNOWN_EXTENT_M of its origin ("extent unknown"); a model more than
    EXTENT_MAX_M across in plan keeps the origin check only. npcs: the places are NPCs' starts and acts
    (build_bricks.check_own_npcs), so a blocker that stops NPCs only (m_bCollideHitman false) holds them too."""
    accepted = accepted or {}
    no_floor = set(no_floor)
    clashes, notes = [], []
    for h, i, kind, path, p, why in content:
        if scene.gone(h, i):
            continue
        b = scene.B[h]
        shape = blocker_shape(scene.P[h][i]) if kind == "blocker" else None
        reach = (max(shape[1]) / 2 if shape[0] == "box" else shape[1][0] + shape[1][1] / 2) if shape else 0.0
        box = w = None
        if kind == "prop" and extent is not None:
            box = extent(h, i)
            w = scene.world(h, i)
            if box is not None and max(box[1][k] - box[0][k] for k in range(2)) > EXTENT_MAX_M:
                box = w = None  # too big for its box to mean anything: the origin check only
            if box is not None and w is not None:
                reach = max(0.0, extent_reach(w, box) + EXTENT_MARGIN - NEAR_M)
        for desc, q in places:
            if q is None:
                continue
            dp, dz = math.hypot(p[0] - q[0], p[1] - q[1]), p[2] - q[2]
            if dp > NEAR_M + reach or abs(dz) > NEAR_DZ + reach:
                continue
            line = "%s: %s %016x \"%s\" (%s, %s; %s) at (%.2f, %.2f, %.2f): %.2f m in plan, %+.2f m up" % (
                desc, bb.gp_name(h), b.tblu["subEntities"][i]["entityId"], b.entity_name(i), kind, leaf(path), why,
                p[0], p[1], p[2], dp, dz)
            clash = kind == "prop" and dp < CLASH_M and CLASH_DZ_LOW <= dz <= CLASH_DZ_HIGH and \
                not (desc.startswith("clue ") and beside_clue(path, dp, dz))
            if kind == "prop" and not clash and desc in no_floor and dp < NAV_CLASH_M and \
                    CLASH_DZ_LOW <= dz <= CLASH_DZ_HIGH:
                clash = True
                line += "; the variant's navmesh has no floor at the place"
            if kind == "prop" and extent is not None and not desc.startswith("clue ") and w is not None:
                if box is not None:
                    inside, loc = in_extent(q, w, box)
                    if inside:
                        clash = True
                        line += "; inside its model's bounds (%.2f x %.2f x %.2f m; the place at (%.2f, %.2f, " \
                                "%.2f) in its frame)" % (tuple(box[1][k] - box[0][k] for k in range(3)) + tuple(loc))
                    elif not clash and (dp > NEAR_M or abs(dz) > NEAR_DZ):
                        continue  # only within its bounds' reach
                elif dp < UNKNOWN_EXTENT_M and CLASH_DZ_LOW <= dz <= CLASH_DZ_HIGH:
                    if not clash:
                        line += "; extent unknown (its model is not readable here): origin within %.1f m" % \
                            UNKNOWN_EXTENT_M
                    clash = True
            if kind == "blocker":
                if shape is None:
                    line += ", size not read"
                else:
                    clash, loc, what = in_blocker(q, scene.world(h, i), shape,
                                                  CLUE_BOX_MARGIN if desc.startswith("clue ") else BOX_MARGIN)
                    if not clash and dp > NEAR_M:
                        continue
                    line += ", %s, the place at (%.2f, %.2f, %.2f) in its frame" % ((what,) + tuple(loc))
                    if scene.prop(h, i, "m_bCollideHitman")[0] is False:
                        clash = clash and npcs  # it stops NPCs only
                        line += ", m_bCollideHitman false"
            eid = b.tblu["subEntities"][i]["entityId"]
            if clash and (h, eid) in accepted:
                clash = False
                line = "ACCEPTED " + line + ": " + accepted[(h, eid)]
            (clashes if clash else notes).append(line)
    return clashes, notes


def actor_of(scene, h, i):
    """(brick, index) of the NPC an act plays for: its m_pActor, through a Role's m_rActorProvider; or None."""
    v, ctx = scene.prop(h, i, "m_pActor")
    if not be.is_ref(v):
        return None
    k = scene.resolve(ctx, v)
    if k is None:
        return None
    p, c2 = scene.prop(k[0], k[1], "m_rActorProvider")
    if be.is_ref(p):
        return scene.resolve(c2, p) or k
    return k


def actors_of(scene, h, i):
    """[(brick, index)] of the NPCs an act may play for: its m_pActor, through a Role's m_rActorProvider (actor_of) or
    its m_aActors (mission_copperhead's roles name their NPCs so: Doroteo Milani's smoking act on the canteen roof)."""
    v, ctx = scene.prop(h, i, "m_pActor")
    if not be.is_ref(v):
        return []
    k = scene.resolve(ctx, v)
    if k is None:
        return []
    p, c2 = scene.prop(k[0], k[1], "m_rActorProvider")
    if be.is_ref(p):
        return [scene.resolve(c2, p) or k]
    many, c3 = scene.prop(k[0], k[1], "m_aActors")
    if isinstance(many, list) and many:
        return [x for x in (scene.resolve(c3, r) for r in many if be.is_ref(r)) if x is not None]
    return [k]


def privacy_places(ov, names, scene):
    """[(kind, entity id, description, position, own NPCs {(brick, index)}, private volumes [(world matrix, size)])]
    of every supplier, safe and stash spot a territory slot of our override brick (ov, its hash in ov.hash) names.
    A supplier's own NPCs: its m_rActorProvider and exclusionList; a safe's: its guards (safeEnabled pins)."""
    h = ov.hash
    slots = slot_spots(ov, scene)
    out = []
    for i, ks in sorted(slots.items()):
        t = leaf(names.get(ov.temp_refs[ov.temp["subEntities"][i]["entityTypeResourceIndex"]][1], ""))
        kind = next((n for p, n in SPOT_KINDS if t.startswith(p)), None)
        if kind not in ("supplier", "safe", "stash"):
            continue
        q = scene.pos(h, i)
        if q is None:
            continue
        own, vols = set(), []
        if kind == "supplier":
            refs = [scene.prop(h, i, "m_rActorProvider")] + [(r, scene.prop(h, i, "exclusionList")[1]) for r in
                                                             scene.prop(h, i, "exclusionList")[0] or []]
            for r, ctx in refs:
                k = scene.resolve(ctx, r) if be.is_ref(r) else None
                if k is not None:
                    own.add(k)
            vr, ctx = scene.prop(h, i, "privateVolume")
            for r in vr or []:
                k = scene.resolve(ctx, r) if be.is_ref(r) else None
                size = scene.prop(k[0], k[1], "m_vGlobalSize")[0] if k else None
                w = scene.world(k[0], k[1]) if k else None
                if isinstance(size, dict) and w is not None:
                    vols.append((w, (size["x"], size["y"], size["z"])))
        elif kind == "safe":
            own |= {(h, p["toID"]) for p in ov.tblu["pinConnections"]
                    if p["fromID"] == i and p["fromPinName"] == "safeEnabled"}
        out.append((kind, ov.tblu["subEntities"][i]["entityId"], "%s %s (%s)" % (kind, ov.describe(i), ", ".join(ks)),
                    q, own, vols))
    return out


def scene_acts(scene, names):
    """[(brick, index, world position)] of every act of the scene's read bricks that is not gone and has a place."""
    out = []
    for h, b in scene.B.items():
        for i, e in enumerate(b.temp["subEntities"]):
            if kind_of(names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")) != "act" or scene.gone(h, i):
                continue
            p = scene.pos(h, i)
            if p is not None and (abs(p[0]) > 0.01 or abs(p[1]) > 0.01):
                out.append((h, i, p))
    return out


# --- Vehicles: no spot, act, NPC or start inside a parked vehicle -----------------------------------------------------
#
# A place a variant moves can land in a vehicle that no collision box marks (a car's collision is its model's), which
# neither the blocker check nor the clash audit catches: the clash audit counts only what the variant's scene places
# that Freelancer's does not (a parked car of location is in both), and a prop only by its origin (CLASH_M) when its
# model is not readable, while a car's origin is mid-car, 2 m from its ends. So every vehicle of the scene (an entity
# whose template is under /vehicles/: cars, vans, trucks, scooters, bicycles, the movie set's cars), wherever its
# brick, is a box: its model's bounds (the extent function's, scene_audit.audit's) when readable, else VEHICLE_SIZES'
# footprint for its kind, centered on its origin with the length along its local y, from VEHICLE_BELOW under its
# origin to its height above it. Few models are readable from the local package copies (vehicles' meshes are mostly in
# chunk0 and chunk1); those that are lie along y: minhatsu_yoyo_family_a_00 is 4.5 m along y and 2.0 m along x, its
# origin 0.08 m off center, and the longtail boats 9.1 m along y and 2.8 m along x, their origin 1 m off center. A place inside a box (VEHICLE_MARGIN in plan) is a finding:
# a territory spot or clue, an act or an NPC of the given bricks (ours), and every hero spawn of the scene, hidden ones
# included. Exit buttons are left out (a car exit stands by its car's door), and so are the NPCs that never spawn (a
# spec's DROP_LOCAL_TARGETS: dedicated targets left in the brick, disabled, out of the pool) with their acts. A finding
# Freelancer's own scene has too (the same place by the same vehicle, neither moved) is a note: vanilla Freelancer
# plays with it.
VEHICLE_MARGIN = 0.3
VEHICLE_BELOW = 0.5
# (words of the template's file name, (length, width, height) in m); the first match wins; a vehicle that matches none
# is a car (VEHICLE_CAR).
VEHICLE_SIZES = (
    (("bicycle", "bike_"), (1.8, 0.6, 1.1)),
    (("scooter", "moped", "vespa", "motorbike", "motorcycle"), (2.0, 0.8, 1.3)),
    (("tractor",), (2.6, 1.3, 1.5)),
    (("van_", "_van", "minibus"), (5.5, 2.1, 2.5)),
    (("truck", "tigre", "semi", "goliath", "apc", "apv", "bus_", "trailer", "lorry"), (9.0, 2.6, 3.5)),
    (("seaplane", "plane", "helicopter"), (10.0, 10.0, 3.0)),
    # the longtail boats' model (Ambrose Island's, read from the Deck's chunk28): 2.8 m across x, 9.1 m along y
    (("boat", "longtail", "yacht", "ship"), (9.0, 2.8, 2.1)),
)
VEHICLE_CAR = (4.8, 2.0, 1.8)


def is_vehicle(path):
    return "/vehicles/" in (path or "").lower()


def vehicle_box(path, model=None):
    """((min x, y, z), (max x, y, z)) of a vehicle in its own frame, and where it comes from ("model" bounds or the
    "approximate" footprint of VEHICLE_SIZES)."""
    if model is not None:
        return model, "model"
    lf = leaf(path)
    length, width, height = next((size for words, size in VEHICLE_SIZES if any(w in lf for w in words)), VEHICLE_CAR)
    return ((-width / 2, -length / 2, 0.0), (width / 2, length / 2, height)), "approximate"


def scene_vehicles(scene, names, extent=None):
    """[(brick, index, world matrix, box, source)] of every vehicle of the scene that is not gone and has a place.
    extent: (scene, brick, index) -> model bounds or None (variant_audit.SurfaceExtents: geometry only, not a car's 4 m oil
    leak plane)."""
    out = []
    for h, b in scene.B.items():
        for i, e in enumerate(b.temp["subEntities"]):
            path = names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")
            if not is_vehicle(path) or scene.gone(h, i):
                continue
            w = scene.world(h, i)
            if w is None or (abs(w[0][3]) < 0.01 and abs(w[1][3]) < 0.01):
                continue
            box, source = vehicle_box(path, extent(scene, h, i) if extent else None)
            out.append((h, i, w, box, source))
    return out


def in_vehicle(q, w, box, margin=VEHICLE_MARGIN):
    """(inside, place in the vehicle's frame): q inside the box (margin in plan, VEHICLE_BELOW under its bottom)."""
    inv = inverse3(w)
    if inv is None:
        return False, None
    v = [q[k] - w[k][3] for k in range(3)]
    loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
    lo, hi = box
    inside = lo[0] - margin <= loc[0] <= hi[0] + margin and lo[1] - margin <= loc[1] <= hi[1] + margin and \
        lo[2] - VEHICLE_BELOW <= loc[2] <= hi[2]
    return inside, loc


def vehicle_places(scene, names, bricks, skip_npcs=()):
    """[(key, description, position)] of the places the vehicle check judges: the territory spots and clues of the
    override among bricks (the spots a slot names), every act and NPC of bricks, and every hero spawn of the scene.
    Left out: the NPCs of skip_npcs (entity ids of NPCs that never spawn), a spot no slot names (re-pointed away: it
    never spawns) and the NPCs placed on it, and the acts only these play. key: (kind, entity id), the same for our
    copy of a brick and its source."""
    out = []
    for h in bricks:
        b = scene.B.get(h)
        if b is None:
            continue
        idle = set()  # indices of what never spawns
        try:
            territory_index(b)
        except be.BrickError:
            pass
        else:
            for desc, q in spots(b, names, scene):
                if q is not None:  # "<kind> <entity id> <name> ..."
                    out.append((("spot", int(desc.split(" ")[1], 16)), desc, q))
            named = set(slot_spots(b, scene))
            for i, e in enumerate(b.temp["subEntities"]):
                lf = leaf(names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], ""))
                if i not in named and any(lf.startswith(prefix) for prefix, _ in SPOT_KINDS):
                    idle.add(i)
        for i, e in enumerate(b.temp["subEntities"]):
            path = names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")
            what = "act" if kind_of(path) == "act" else "npc" if is_npc(path) else None
            if what is None or scene.gone(h, i):
                continue
            eid = b.tblu["subEntities"][i]["entityId"]
            if what == "npc":
                par = scene.P[h][i].get("m_eidParent")
                if eid in skip_npcs or (be.is_ref(par) and par["externalSceneIndex"] < 0 and par["entityIndex"] in idle):
                    idle.add(i)
                    continue
        for i, e in enumerate(b.temp["subEntities"]):
            path = names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")
            what = "act" if kind_of(path) == "act" else "npc" if is_npc(path) else None
            if what is None or i in idle or scene.gone(h, i):
                continue
            if what == "act":
                actors = actors_of(scene, h, i)
                if actors and all((a == h and j in idle) or scene.B[a].tblu["subEntities"][j]["entityId"] in skip_npcs
                                  for a, j in actors):
                    continue
            p = scene.pos(h, i)
            if p is not None and (abs(p[0]) > 0.01 or abs(p[1]) > 0.01):
                out.append(((what, b.tblu["subEntities"][i]["entityId"]), "%s %s %s" % (what, b.name, b.describe(i)),
                            p))
    for desc, (h, i), p, _ in hero_starts(scene):
        out.append((("start", scene.B[h].tblu["subEntities"][i]["entityId"]), desc, p))
    return out


def vehicle_findings(scene, names, bricks, extent=None, skip_npcs=()):
    """[(place key, place position, vehicle (brick, entity id), vehicle position, line)] of every place
    (vehicle_places) inside a vehicle (scene_vehicles, in_vehicle). extent: scene_vehicles'."""
    cars = scene_vehicles(scene, names, extent)
    out = []
    for key, desc, q in vehicle_places(scene, names, bricks, skip_npcs):
        for h, i, w, box, source in cars:
            reach = max(abs(x) for x in box[0][:2] + box[1][:2]) * 1.5 + VEHICLE_MARGIN
            if abs(w[0][3] - q[0]) > reach or abs(w[1][3] - q[1]) > reach:
                continue
            inside, loc = in_vehicle(q, w, box)
            if not inside:
                continue
            b = scene.B[h]
            eid = b.tblu["subEntities"][i]["entityId"]
            size = tuple(box[1][k] - box[0][k] for k in range(3))
            line = "%s at %s is inside %s %016x \"%s\" (%s) at (%.2f, %.2f, %.2f): %s bounds %.1f x %.1f x %.1f m " \
                   "(length along its y), the place at (%.2f, %.2f, %.2f) in its frame, %.2f m from its origin in " \
                   "plan" % ((desc, "(%.2f, %.2f, %.2f)" % q, bb.gp_name(h), eid, b.entity_name(i),
                              leaf(names.get(b.temp_refs[b.temp["subEntities"][i]["entityTypeResourceIndex"]][1], "")),
                              w[0][3], w[1][3], w[2][3], source) + size + tuple(loc) +
                             (math.hypot(q[0] - w[0][3], q[1] - w[1][3]),))
            out.append((key, q, (h, eid), (w[0][3], w[1][3], w[2][3]), line))
    return out


def vehicle_check(scene, names, bricks, extent=None, base=None, base_bricks=(), skip_npcs=()):
    """(audit lines, problems) of the vehicle check: vehicle_findings on the scene for the places of bricks (ours;
    skip_npcs: vehicle_places'); base: Freelancer's own scene, whose findings for the places of base_bricks (the
    sources of ours) are what vanilla Freelancer plays with: the same place (key) at the same position by the same
    vehicle at the same position is a line, not a problem. extent: scene_vehicles'."""
    found = vehicle_findings(scene, names, bricks, extent, skip_npcs)
    vanilla = vehicle_findings(base, names, base_bricks, extent, skip_npcs) if base is not None and found else []
    lines, problems = [], []
    for key, q, car, cq, line in found:
        if any(k == key and c == car and math.dist(q, x) < SAME_M and math.dist(cq, y) < SAME_M
               for k, x, c, y, _ in vanilla):
            lines.append("vehicles: as under Freelancer: %s" % line)
        else:
            problems.append(line)
    cars = scene_vehicles(scene, names, extent)
    lines.append("vehicles: %d places against %d vehicles (%d by model bounds, the rest by their kind's footprint): "
                 "%d inside one, %d of them as under Freelancer" % (
                     len(vehicle_places(scene, names, bricks, skip_npcs)), len(cars), sum(1 for c in cars if c[4] == "model"),
                     len(found), len(found) - len(problems)))
    return lines, problems


# --- Start company: no NPC there to spot 47 the moment he spawns ------------------------------------------------------
#
# Every variant's scene (full swaps, layers, appended options and their fix bricks) keeps hero spawns the game may put
# 47 on, hidden ones (m_bHide) included: The Icon's Cafe_Tower roof start is hidden by agencymarkup_copperhead and the
# game still picked it (2026-11-29), with two of mission_copperhead's NPCs on it who spotted 47 within 7 s (since moved
# one floor down: icon_spec.py MOVE_HERO_SPAWNS). A start
# fails when an NPC that is up at load (m_bStartEnabled not false) or that the target pool can bring up (pooled) has its
# start or one of its acts within START_NPC_M in plan and START_NPC_DZ in height of it (A Bitter Pill's target Galen
# Vholes stands 0.91 m from Whittleton's Evergreen_Spawn_House; Doroteo Milani smokes 0.64 m from the Cafe_Tower).
# Inside an area of an enabled trespassing rule (47 starts in his own suit, which is no rule's allowed profession) the
# radius is START_TRESPASS_NPC_M: there the NPC need not bump into 47, only see him. 8 m is about what 47 can cover in
# the few seconds a suspicious NPC takes to spot a trespasser in plain view (walking at about 1.5 m/s, 5 s; a sprint
# draws attention itself), and the Cafe_Tower's guard Giuseppe Monaldo (1.65 m, his phone act) spotted him within 7 s;
# beyond it 47 has the time to step out of view. The tools have no line-of-sight data (no occlusion geometry is read),
# so a radius it is: a wall between the two is not seen, and a finding there is for a spec's allowance. A start in a
# trespassing area with nobody near never fails: Freelancer starts 47 in such places as it is.
START_NPC_M = 3.0
START_NPC_DZ = 2.0
START_TRESPASS_NPC_M = 8.0
TRESPASS_RULE = "ztrespassingruleentity.class"


def pvalue(scene, h, i, name):
    """(value, context brick) of a property by name, or by its crc when the reader only had that (pcrc)."""
    v, ctx = scene.prop(h, i, name)
    if v is None:
        v, ctx = pcrc(scene, h, i, zlib.crc32(name.encode()))
    return v, ctx


def is_npc(path):
    """An NPC actor template (npcactor.entitytemplate and its kin under actors.template)."""
    t = (path or "").lower()
    return leaf(t).startswith("npcactor") or "/actors.template?/" in t


# A zone's volumes are its boxes (m_Boxes: disguisezonevolume, m_vGlobalSize centered on the box) and its polygons
# (m_VolumeShapes, 0x12364C28: disguisezonevolumeshape, a ZVolumeShapeEntity with a ZOrderedEntity aspect): a 2D
# polygon (SHAPE_POINTS, x and y in the shape's own frame) extruded SHAPE_HEIGHT up from the shape's origin, or
# SHAPE_DEFAULT_HEIGHT when unset (ZVolumeShapeEntity's default, from its CPPT; Miami's "Hotel Back Alley" has none).
# Dubai's Setpiece_Hips_Stand_Bodyguard (scenario_gecko's "F4 Zone Default" and "F456 Penthouse 2", polygons only
# there) put guards on 47 in his suit in game (2026-12-02). SHAPE_ORDER is ZOrderedEntity's m_order (0xB9DE2CFC: 0, 1,
# 2 or unset), an order among overlapping shapes, not an include/exclude flag: Dartmoor's estate-wide "Premises" is 0,
# the "Mansion F0 F1" and "Greenhouse" inside it 1, the "Lawyers room" inside the mansion 2; Dubai's penthouse floors
# are 2 over the floor-wide F4 zones (unset). Every shape is read as part of its zone, whatever its order.
VOLUME_SHAPES = "m_VolumeShapes"
SHAPE_POINTS = 0xBAAE0ED2
SHAPE_HEIGHT = 0xF4E2B1D5
SHAPE_ORDER = "m_order"
SHAPE_DEFAULT_HEIGHT = 1.5
# The trespassing rule's professions allowed in its zones (entity references to the profession entities), and the
# one 47's suit is: a rule that lists it lets 47 in his suit be there.
ALLOWED_PROFESSIONS = "m_AllowedProfessions"
SUIT_PROFESSION = "Prof_Agent47"
ZonePolygon = collections.namedtuple("ZonePolygon", "points height order")


def pcrc(scene, h, i, crc):
    """(value, context brick) of a property known only by its crc: "0x%08X" from the binary reader, an integer (or
    its decimal text) from ResourceTool's JSON."""
    for key in ("0x%08X" % crc, crc, str(crc)):
        v, ctx = scene.prop(h, i, key)
        if v is not None:
            return v, ctx
    return None, h


class Zone(tuple):
    """(rule description, deep, note, zone name, volumes) of trespass_zones, with .allowed: the names of the rule's
    allowed professions (None for one not read) and .suit: whether 47's suit is one of them."""

    def __new__(cls, items, allowed=()):
        z = tuple.__new__(cls, items)
        z.allowed = tuple(allowed)
        z.suit = SUIT_PROFESSION in z.allowed
        return z


def rule_professions(scene, h, i):
    """[name or None] of a trespassing rule's m_AllowedProfessions (None for an entity not in a read brick)."""
    refs, ctx = pvalue(scene, h, i, ALLOWED_PROFESSIONS)
    out = []
    for r in refs or []:
        x = scene.resolve(ctx, r) if be.is_ref(r) else None
        out.append(scene.B[x[0]].entity_name(x[1]) if x is not None else None)
    return out


def zone_volumes(scene, z):
    """[(name, world matrix, (x, y, z) size or ZonePolygon)] of a zone's boxes and polygons that the scene keeps."""
    out = []
    brefs, bctx = pvalue(scene, z[0], z[1], "m_Boxes")
    for br in brefs or []:
        x = scene.resolve(bctx, br) if be.is_ref(br) else None
        if x is None or scene.gone(*x):
            continue
        w, size = scene.world(*x), scene.prop(x[0], x[1], "m_vGlobalSize")[0]
        if w is not None and isinstance(size, dict):
            out.append((scene.B[x[0]].entity_name(x[1]), w, (size["x"], size["y"], size["z"])))
    srefs, sctx = pvalue(scene, z[0], z[1], VOLUME_SHAPES)
    for sr in srefs or []:
        x = scene.resolve(sctx, sr) if be.is_ref(sr) else None
        if x is None or scene.gone(*x):
            continue
        w, pts = scene.world(*x), pcrc(scene, x[0], x[1], SHAPE_POINTS)[0]
        if w is None or not pts or len(pts) < 3:
            continue
        hgt = pcrc(scene, x[0], x[1], SHAPE_HEIGHT)[0]
        out.append((scene.B[x[0]].entity_name(x[1]), w, ZonePolygon(
            tuple((p["x"], p["y"]) for p in pts), SHAPE_DEFAULT_HEIGHT if hgt is None else hgt,
            pvalue(scene, x[0], x[1], SHAPE_ORDER)[0])))
    return out


def trespass_zones(scene, names, bricks):
    """[Zone (rule description, deep, note, zone name, [(volume name, world matrix, size or ZonePolygon)])] of the
    trespassing rules (ZTrespassingRuleEntity) of these bricks that the scene keeps: each of its zones (m_Zones) with
    the zone's volumes (zone_volumes: its boxes and its polygons); note is "off at load" when the rule or the zone has
    m_bEnabled false; .allowed the rule's allowed professions."""
    out = []
    for h in sorted(bricks):
        b = scene.B.get(h)
        if b is None:
            continue
        for i, e in enumerate(b.temp["subEntities"]):
            if leaf(names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")) != TRESPASS_RULE or \
                    scene.gone(h, i):
                continue
            deep = pvalue(scene, h, i, "m_bDeepTrespassing")[0] is True
            allowed = rule_professions(scene, h, i)
            zones, ctx = pvalue(scene, h, i, "m_Zones")
            for zr in zones or []:
                z = scene.resolve(ctx, zr) if be.is_ref(zr) else None
                if z is None or scene.gone(*z):
                    continue
                off = pvalue(scene, h, i, "m_bEnabled")[0] is False or \
                    pvalue(scene, z[0], z[1], "m_bEnabled")[0] is False
                out.append(Zone(("%s %016x \"%s\"" % (bb.gp_name(h), b.tblu["subEntities"][i]["entityId"],
                                                      b.entity_name(i)),
                                 deep, "off at load" if off else "", scene.B[z[0]].entity_name(z[1]),
                                 zone_volumes(scene, z)), allowed))
    return out


def in_polygon(x, y, pts):
    """Whether (x, y) is inside the polygon pts (even-odd rule)."""
    inside = False
    n = len(pts)
    for k in range(n):
        x1, y1 = pts[k]
        x2, y2 = pts[(k + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            inside = not inside
    return inside


def in_zone_volume(q, w, shape):
    """Whether a zone volume (zone_volumes) holds the place q: a box by in_volume; a polygon when q is inside it in
    plan, in the shape's frame, and from VOLUME_DZ_LOW under its base to its height above it."""
    if not isinstance(shape, ZonePolygon):
        return in_volume(q, w, shape)[0]
    v = [q[k] - w[k][3] for k in range(3)]
    loc = [sum(w[r][c] * v[r] for r in range(3)) for c in range(3)]
    return -VOLUME_DZ_LOW <= loc[2] <= shape.height and in_polygon(loc[0], loc[1], shape.points)


def zones_at(q, zones):
    """[Zone (rule description, deep, note, zone name, [volume names])] of the zones whose volumes hold the place q
    (in_zone_volume: a place on the floor under a box's bottom face or a polygon's base counts); a polygon's name has
    " (polygon)" after it."""
    out = []
    for z in zones:
        rule, deep, note, zone, vols = z
        inside = ["%s%s" % (n, " (polygon)" if isinstance(s, ZonePolygon) else "") for n, w, s in vols
                  if in_zone_volume(q, w, s)]
        if inside:
            out.append(Zone((rule, deep, note, zone, inside), getattr(z, "allowed", ())))
    return out


def hero_starts(scene, bricks=None):
    """[(description, (brick, index), position, hidden)] of every hero spawn of the scene (of these bricks when given)
    that is not gone and has a place, hidden ones (m_bHide) included: the game may still pick those."""
    out = []
    for h, b in scene.B.items():
        if bricks is not None and h not in bricks:
            continue
        for i, e in enumerate(b.temp["subEntities"]):
            if b.temp_refs[e["entityTypeResourceIndex"]][1] != HERO_SPAWN_TYPE or scene.gone(h, i):
                continue
            p = scene.pos(h, i)
            if p is not None:
                hidden = scene.prop(h, i, "m_bHide")[0] is True
                out.append(("start %s %s%s" % (bb.gp_name(h), b.describe(i), " (hidden)" if hidden else ""), (h, i),
                            p, hidden))
    return out


def start_npcs(scene, names, pooled=(), bricks=None):
    """{(brick, index): (name, [(what, position)])} of every NPC of the scene (of these bricks when given) that is not
    gone and is up at load (m_bStartEnabled not false) or in pooled ({(brick, index)}: the target pool's actors, which
    it may bring up): its start and every act it plays (actors_of; acts of every read brick count, a layer's on a base
    NPC too)."""
    out = {}
    for h, b in scene.B.items():
        if bricks is not None and h not in bricks:
            continue
        for i, e in enumerate(b.temp["subEntities"]):
            if not is_npc(names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")) or scene.gone(h, i):
                continue
            if pvalue(scene, h, i, "m_bStartEnabled")[0] is False and (h, i) not in pooled:
                continue
            p = scene.pos(h, i)
            places = [("start", p)] if p is not None and (abs(p[0]) > 0.01 or abs(p[1]) > 0.01) else []
            out[(h, i)] = (scene.P[h][i].get("m_sActorName") or b.entity_name(i), places)
    for h, i, p in scene_acts(scene, names):
        for k in actors_of(scene, h, i):
            if k in out:
                out[k][1].append(("act %s" % scene.B[h].describe(i), p))
    return out


def start_company(scene, names, starts, npcs, zones):
    """[(start (brick, index), NPC (brick, index), line)] of each start (hero_starts) with an NPC (start_npcs) whose
    start or act is within START_NPC_M in plan and START_NPC_DZ in height of it, or within START_TRESPASS_NPC_M when
    the start is inside an area of a trespassing rule that is on at load (zones: trespass_zones of the scene; a rule
    off at load does not count). One line per start and NPC, with the NPC's nearest place."""
    out = []
    for desc, sk, q, _ in starts:
        hits = [z for z in zones_at(q, zones) if not z[2]]
        radius = START_TRESPASS_NPC_M if hits else START_NPC_M
        for nk, (name, places) in sorted(npcs.items()):
            best = None
            for what, p in places:
                d = math.hypot(p[0] - q[0], p[1] - q[1])
                if abs(p[2] - q[2]) < START_NPC_DZ and (best is None or d < best[0]):
                    best = (d, what, p)
            if best is None or best[0] >= radius:
                continue
            d, what, p = best
            nb = scene.B[nk[0]]
            out.append((sk, nk, "%s at (%.2f, %.2f, %.2f)%s: NPC %s %s \"%s\" %s at (%.2f, %.2f, %.2f), %.2f m%s "
                                "(within %.1f m%s)" % (
                desc, q[0], q[1], q[2], "" if not hits else " in %s area %s" % (
                    "a HOSTILE" if any(z[1] for z in hits) else "a trespassing",
                    ", ".join("\"%s\"" % z for z in dict.fromkeys(z[3] for z in hits))),
                bb.gp_name(nk[0]), nb.describe(nk[1]), name, what, p[0], p[1], p[2], d,
                " %+.2f m up" % (p[2] - q[2]) if abs(p[2] - q[2]) >= 0.05 else "", radius,
                ", trespassing" if hits else "")))
    return out


def start_company_keys(scene, names, pooled=()):
    """[((start entity id, NPC entity id), line)] of start_company on the whole scene, and the counts for the summary
    line: (starts, hidden starts, NPCs, their places, trespassing areas)."""
    starts = hero_starts(scene)
    npcs = start_npcs(scene, names, pooled)
    zones = trespass_zones(scene, names, set(scene.B))

    def eid(k):
        return scene.B[k[0]].tblu["subEntities"][k[1]]["entityId"]
    found = [((eid(sk), eid(nk)), line) for sk, nk, line in start_company(scene, names, starts, npcs, zones)]
    return found, (len(starts), sum(1 for x in starts if x[3]), len(npcs), sum(len(p) for _, p in npcs.values()),
                   len(zones))


def start_company_check(scene, names, pooled=(), allowances=None, label="", unused=True, base=None):
    """(audit lines, problems, allowances used) of start_company on the whole scene: every start, every NPC up at load
    or pooled, the scene's trespassing rules. allowances: {(start entity id, NPC entity id): why}; an allowed finding
    is a line, an allowance that names no finding is a problem (unless unused is false: the caller checks several
    scenes). base: Freelancer's own scene, for an appended option: a finding it has too (the same start by the same
    NPC) is what vanilla Freelancer plays with, a line, not a problem."""
    allow = dict(allowances or {})
    found, counts = start_company_keys(scene, names, pooled)
    vanilla = {k for k, _ in start_company_keys(base, names)[0]} if base is not None else set()
    lines, problems, used = [], [], set()
    for key, line in found:
        if key in vanilla:
            lines.append("starts: as under Freelancer %s" % line)
        elif key in allow:
            used.add(key)
            lines.append("starts: ALLOWED %s (START_COMPANY_ALLOWANCES: %s)" % (line, allow[key]))
        else:
            problems.append(line)
    for key in sorted(set(allow) - used) if unused else ():
        problems.append(unused_allowance(key, allow[key]))
    lines.append("starts: %s%d starts (%d hidden) against %d NPCs up at load or pooled (%d places) and %d trespassing "
                 "areas: %d with an NPC within %.1f m (%.1f m in a trespassing area), %d of them as under Freelancer" %
                 ((label,) + counts + (len(found), START_NPC_M, START_TRESPASS_NPC_M,
                                       sum(1 for k, _ in found if k in vanilla))))
    return lines, problems, used


def unused_allowance(key, why):
    return "START_COMPANY_ALLOWANCES (%016x, %016x) names no start with that NPC by it: %s" % (key + (why,))


def in_volume(p, w, size):
    """(inside, place in the volume's frame): an act at p (its feet) in a box of full size centered on w, with
    VOLUME_DZ_LOW of slack below."""
    v = [p[k] - w[k][3] for k in range(3)]
    loc = [sum(w[r][c] * v[r] for r in range(3)) for c in range(3)]
    inside = abs(loc[0]) <= size[0] / 2 and abs(loc[1]) <= size[1] / 2 and \
        -size[2] / 2 - VOLUME_DZ_LOW <= loc[2] <= size[2] / 2
    return inside, loc


def privacy(scene, places, acts, names):
    """{(spot entity id, act brick, act entity id): line} of the acts that keep a spot busy (the module's privacy
    check): within SUPPLIER_PRIVACY_M of a supplier or inside its private volume, within SPOT_PRIVACY_M of a safe or a
    stash; the spot's own NPCs' acts left out."""
    out = {}
    for kind, sid, desc, q, own, vols in places:
        gap, gdz = (SUPPLIER_PRIVACY_M, SUPPLIER_PRIVACY_DZ) if kind == "supplier" else (SPOT_PRIVACY_M, SPOT_PRIVACY_DZ)
        for h, i, p in acts:
            dp, dz = math.hypot(p[0] - q[0], p[1] - q[1]), p[2] - q[2]
            why = []
            if dp < gap and abs(dz) < gdz:
                why.append("%.2f m in plan, %+.2f m up" % (dp, dz))
            for w, size in vols:
                inside, loc = in_volume(p, w, size)
                if inside:
                    why.append("inside its private volume (%.1f x %.1f x %.1f m; at (%.2f, %.2f, %.2f) in its frame)"
                               % (size + tuple(loc)))
            if not why or actor_of(scene, h, i) in own:
                continue
            b = scene.B[h]
            eid = b.tblu["subEntities"][i]["entityId"]
            out[(sid, h, eid)] = "%s at (%.2f, %.2f, %.2f): %s %016x \"%s\" (%s) at (%.2f, %.2f, %.2f): %s" % (
                desc, q[0], q[1], q[2], bb.gp_name(h), eid, b.entity_name(i),
                leaf(names.get(b.temp_refs[b.temp["subEntities"][i]["entityTypeResourceIndex"]][1], "")),
                p[0], p[1], p[2], "; ".join(why))
    return out


def privacy_report(scene, ov, base, base_ov, names):
    """(busy lines, lines Freelancer's own scene has too): privacy() on the variant's scene, with each finding that
    Freelancer's scene (base, its override base_ov; None to skip) shares, the same act by the same spot with both at
    the same place, moved to the second list."""
    found = privacy(scene, privacy_places(ov, names, scene), scene_acts(scene, names), names)
    same = set()
    if base is not None and base_ov is not None:
        bplaces = privacy_places(base_ov, names, base)
        vpos = {sid: q for _, sid, _, q, _, _ in privacy_places(ov, names, scene)}
        for (sid, h, eid), _ in privacy(base, bplaces, scene_acts(base, names), names).items():
            bq = next(q for _, s, _, q, _, _ in bplaces if s == sid)
            if sid not in vpos or math.dist(vpos[sid], bq) > SAME_M or h not in scene.B or h not in base.B:
                continue
            try:
                i = scene.B[h].index_of(eid)
            except be.BrickError:
                continue
            p, bp = scene.pos(h, i), base.pos(h, base.B[h].index_of(eid))
            if p is not None and bp is not None and math.dist(p, bp) < SAME_M:
                same.add((sid, h, eid))
    busy = [line for k, line in sorted(found.items(), key=lambda kv: kv[1]) if k not in same]
    vanilla = [line for k, line in sorted(found.items(), key=lambda kv: kv[1]) if k in same]
    return busy, vanilla


def scene_navmesh(newest, closure, dirs):
    """(hash, NavMesh) of the one NAVP the bricks of closure reference, read from dirs; (hash, None) when it is not
    extracted; None when there is not exactly one."""
    hs = {r for h in closure for _, r in newest[h]["refs"] if newest.get(r, {}).get("type") == "NAVP"}
    if len(hs) != 1:
        return None
    h = hs.pop()
    path = find_bin(dirs, h, "NAVP")
    if path is None:
        return h, None
    with open(path, "rb") as f:
        return h, navp.NavMesh(f.read())


FLOAT_M = 0.1  # floating(): a place this far above the floor under it is listed
FLOAT_MAX_M = 0.5  # ... up to this: higher, it is on a table, a shelf or another floor


def floating(places, mesh, acts, litter=()):
    """[line] per place (not a table clue) that stands FLOAT_M to FLOAT_MAX_M above the walking floor under it: the
    navmesh floor there less the local navmesh offset (placement.Placement.floor_z, from the acts and the litter,
    which lie on the floor). A place snapped onto the navmesh and left there floats by that offset (as the full Icon's
    moved spots once did)."""
    judge = pl.Placement(mesh, None, acts, floor_refs=litter)
    out = []
    for desc, q in places:
        if q is None:
            continue
        hit = mesh.area_at(q, up=FLOAT_MAX_M + 0.5, down=0.3)
        if hit is None:
            continue
        floor = judge.floor_z((q[0], q[1], hit[1]))
        if FLOAT_M < q[2] - floor <= FLOAT_MAX_M:
            out.append("%s at (%.2f, %.2f, %.2f): %.2f m above the floor (navmesh %.2f, floor %.2f)" % (
                desc, q[0], q[1], q[2], q[2] - floor, hit[1], floor))
    return out


SUNK_M = 0.01  # sunk(): a floor place this far below the act or litter beside it is listed
SUNK_REF_M = 2.0  # ... the nearest act or litter within this in plan
SUNK_REF_DZ = 0.3  # ... and this in height (higher: a step, a shelf, another floor)
FLOOR_MAX_UP = 0.5  # sunk(): the navmesh floor under a reference, this far above or below it


def scene_floor_refs(scene, names, skip=()):
    """[(kind, description, world position)] of the acts and the litter (flat on the floor: its origin is the
    floor's height; not other small props, a garbage bag on a pile, a cup on a shelf) of the scene's bricks but skip
    (ours: our moved acts are placed as the spots are, so they are no witness) that are not gone: what stands on the
    floor, for sunk()."""
    out = []
    for h, b in scene.B.items():
        if h in skip:
            continue
        for i, e in enumerate(b.temp["subEntities"]):
            path = names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")
            k = kind_of(path)
            if not (k == "act" or (k == "small" and "litter" in leaf(path))) or scene.gone(h, i):
                continue
            k = "act" if k == "act" else "litter"
            p = scene.pos(h, i)
            if p is not None and (abs(p[0]) > 0.01 or abs(p[1]) > 0.01):
                out.append((k, "%s %s \"%s\"" % (k, bb.gp_name(h), b.entity_name(i)), p))
    return out


def sunk(places, mesh, refs):
    """(sunk, sloped): [line] per floor place (with a mesh: navmesh floor from FLOAT_MAX_M below it to SUNK_REF_DZ
    above, so not a table clue) that lies more than SUNK_M below the nearest act or litter beside it (refs:
    scene_floor_refs; within SUNK_REF_M in plan and SUNK_REF_DZ in height). The acts and the litter stand on the floor,
    so a place below them is in it (the full Bad Boy's town-hall safe's documents, 3.4 cm under the basement floor,
    when placement.Placement.floor_z took the median navmesh offset of acts up to 15 m away). On a slope the
    nearest act is higher by right: when the navmesh rises from the place to it by as much (within SUNK_M), the line
    goes to sloped instead (the backstage street's clues, 0.13-0.21 m below acts 1 m up the street)."""
    out, sloped = [], []
    for desc, q in places:
        if q is None:
            continue
        here = mesh.area_at(q, up=SUNK_REF_DZ, down=FLOAT_MAX_M) if mesh is not None else None
        if mesh is not None and here is None:
            continue
        near = [(math.hypot(p[0] - q[0], p[1] - q[1]), k, d, p) for k, d, p in refs
                if abs(p[2] - q[2]) < SUNK_REF_DZ and math.hypot(p[0] - q[0], p[1] - q[1]) < SUNK_REF_M]
        if not near:
            continue
        dp, k, d, p = min(near)
        if p[2] - q[2] <= SUNK_M:
            continue
        line = "%s at (%.2f, %.2f, %.2f): %.3f m below the %s at (%.2f, %.2f, %.2f), %.2f m away in plan" % (
            desc, q[0], q[1], q[2], p[2] - q[2], d, p[0], p[1], p[2], dp)
        there = mesh.area_at(p, up=FLOOR_MAX_UP, down=FLOOR_MAX_UP) if mesh is not None else None
        if here is not None and there is not None:
            rise = there[1] - here[1]
            line += " (the navmesh rises %+.3f m)" % rise
            if p[2] - q[2] - rise <= SUNK_M:
                sloped.append(line)
                continue
        out.append(line)
    return out, sloped


def navmesh_notes(places, freelancer, variant):
    """[(description, lost, line)] for the places whose navmesh floor the variant's navmesh lost (lost True), or where
    its clearance (distance to the mesh's edge) dropped by NAV_DROP_M to under NAV_LOW_M: IOI bake props into the
    navmesh, so a new solid prop on a place cuts the floor under it. A place with no floor under Freelancer's navmesh
    either (a clue on a table, an exit button by a door) says nothing."""
    out = []
    for desc, q in places:
        if q is None:
            continue
        r = []
        for m in (freelancer, variant):
            hit = m.area_at(q, up=0.5, down=0.5)
            r.append(None if not hit else (hit[1], m.clearance((q[0], q[1], hit[1]))))
        f, v = r
        if f and not v:
            out.append((desc, True, "%s: floor under Freelancer's navmesh (clearance %.2f m), none under the "
                                    "variant's" % (desc, f[1])))
        elif f and v and v[1] < f[1] - NAV_DROP_M and v[1] < NAV_LOW_M:
            out.append((desc, False, "%s: clearance %.2f m under Freelancer's navmesh, %.2f m under the variant's" %
                        (desc, f[1], v[1])))
    return out


def load_built(built_dir, s):
    """Our two built bricks of spec s: {TEMP hash: Brick}, the override's hash."""
    with open(os.path.join(built_dir, bb.MANIFEST)) as f:
        entry = [v for v in json.load(f)["variants"] if v["name"] == s.NAME][0]
    built = {}
    for r in entry["resources"]:
        with open(os.path.join(built_dir, r["json"])) as f:
            built[(r["path"], r["type"])] = (int(r["rid"], 16), json.load(f), [(x, int(y, 16)) for x, y in r["refs"]])
    out = {}
    for path in (s.MISSION_PATH, s.OVERRIDE_PATH):
        th, t, tr = built[(path, "TEMP")]
        _, u, ur = built[(path, "TBLU")]
        out[th] = be.Brick(path.rsplit("/", 1)[-1], t, u, tr, ur, editable=False)
        out[th].hash = th
    return out, built[(s.OVERRIDE_PATH, "TEMP")][0]


def built_spec(s):
    """The spec whose built bricks a variant loads: its own, or for a layer (LAYER_OF) its base's."""
    if getattr(s, "LAYER_OF", None):
        return next(x for x in bb.VARIANTS if x.NAME == s.LAYER_OF)
    return s


def layer_temps(s):
    """The TEMP hashes a layer spec appends to its base's bricks (none for a variant of its own)."""
    return [temp for _, temp, _ in getattr(s, "LAYER_BRICKS", [])]


# A moved crate stands level (placement.CRATE_TILT_DEG; build_bricks.check_crates asks the same).
CRATE_TILT_DEG = pl.CRATE_TILT_DEG

# Doors and gates (placement.crate_in_the_way): a placed entity whose template's name has one of DOOR_WORDS as a word
# and none of NOT_DOOR_WORDS (a door's frame or handle, furniture with doors, sound and music gates, trigger switches).
DOOR_WORDS = {"door", "doors", "doorway", "gate", "gates"}
NOT_DOOR_WORDS = {"frame", "handle", "doorhandle", "cabinet", "closet", "bookcase", "wardrobe", "locker", "fridge",
                  "oven", "microwave", "cupboard", "shower", "nodoor", "ambience", "sound", "music", "trigger",
                  "triggerswitch", "decal", "sign"}


def is_door(path):
    t = (path or "").lower()
    if kind_of(t) == "logic":
        return False
    words = set(re.split(r"[^a-z]+", leaf(t).split(".")[0]))
    return bool(words & DOOR_WORDS) and not words & NOT_DOOR_WORDS


def scene_doors(scene, names):
    """[(description, position, yaw, (brick, entity id))] of the scene's doors and gates (is_door) still there."""
    out = []
    for h, b in scene.B.items():
        for i, e in enumerate(b.temp["subEntities"]):
            path = names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")
            if not is_door(path) or scene.gone(h, i):
                continue
            w = scene.world(h, i)
            if w is None:
                continue
            eid = b.tblu["subEntities"][i]["entityId"]
            out.append(("door %016x \"%s\" (%s)" % (eid, b.entity_name(i), leaf(path)), (w[0][3], w[1][3], w[2][3]),
                        pl.yaw_of((w[0][0], w[1][0], w[2][0])), (h, eid)))
    return out


# --- A moved safe's wall, hiding spots, and the surfaces moved clues lie on ------------------------------------------
#
# A moved safe stands against the level's architecture: a building's wall, a fence, a terrace's wall. The navmesh ends
# at a closet, a hiding spot or any prop it goes round as it does at a wall, so placement.backed_problem cannot tell
# them apart: what stands in the zone behind the safe (placement.behind_zone) must be architecture (ARCHITECTURE_PATHS,
# ARCHITECTURE_WORDS), not a hiding spot, a container, a crate, furniture, a vehicle, a hedge or a plant
# (wall_problems). Garden Show's Safe02 stood against a wicker chest (SetPiece_Container_Body_Chest_Wicker_A).
# A hiding spot (a body container: closet, wardrobe, locker, chest, dumpster; a bush 47 hides in) keeps its front and
# use area: no moved safe or crate within HIDE_GAP_M of it (plan; HIDE_GAP_DZ in height).
HIDING_PREFIXES = ("setpiece_container_body_",)
HIDING_WORDS = ("_bush", "hiding", "_hide")
HIDE_GAP_M = {"safe": 2.0, "stash": 2.0}  # from the origin and, for a safe, from its body too
HIDE_GAP_DZ = 1.5
ARCHITECTURE_PATHS = ("/kits/", "/architecture/", "/levels/", "/terrain/", "/rocks/", "/cliffs/")
ARCHITECTURE_WORDS = ("wall", "fence", "facade", "pillar", "column", "basetrim", "beam", "brick", "rock", "cliff",
                      "building", "corridor", "ivy", "vine")
NOT_ARCHITECTURE_WORDS = ("door", "gate", "handrail", "container", "closet", "wardrobe", "cabinet", "locker", "crate",
                          "chest", "shelf", "shelv", "table", "chair", "bench", "sofa", "bed", "plant", "bush", "hedge",
                          "tree", "flower", "pot_", "barrel", "pallet", "box", "occluder", "collision", "proxy",
                          "volume", "lamp", "light", "sign")
# Surfaces a moved clue lies on (as IOI's do: on a table, a desk, a counter, a bed, a seat, a shelf, a case; and, the
# user's decision of 2026-12-04, on any stable, flat top 47 can reach: a car's roof, hood or trunk, a crate, a barrel,
# a planter, a cart, a low wall, a ledge). The clue lies SURFACE_HEIGHT above the walking floor (the highest beside it:
# placement.floor_under; the user's rule of 2026-12-05, at least 0.3 m: a bench seat counts, a mat on the floor does
# not), nothing lying over it by its model bounds (covered_by: a mat laid over a table), nothing within
# SURFACE_OVER_M in plan SURFACE_ABOVE above it (a shelf over it: out of sight), nothing solid within SURFACE_FREE_M of
# it at its height (it lies beside the things on the surface, not in them) nor inside another model's bounds
# (inside_model); and either of:
# - furniture: a piece of furniture (SURFACE_WORDS) whose origin stands on the floor within SURFACE_PLAN_M of the clue,
#   and something IOI placed on it at the clue's height (SURFACE_DZ_M; within SURFACE_ITEM_M of the clue, an item
#   spawner, a book, a cup: the surface's height; not a plant, a butterfly in a glass case, a set piece, other logic), and
#   with model bounds, q over the furniture's footprint and not above its top (under_model);
# - a flat top (surface_top; with model bounds, extent): a thing whose name says its top is flat (TOP_WORDS, or a
#   vehicle: its path under /vehicles/; not NOT_TOP_WORDS: a chair's or a bed's top is its back, a hedge's, a vase's,
#   an open box's or a crate of apples' is not flat), standing level (TOP_TILT), at most TOP_MAX_M across, the clue at
#   the top of its model bounds (SURFACE_DZ_M) and inside its footprint by TOP_INSET_M (a vehicle: in the middle
#   TOP_VEHICLE_SPAN of its length and width, its roof). Placed geometry only, nothing that moves: not a set piece
#   (a stash point, a distraction), a physics prop (a rigid body), nor one MOVING_WORDS names (a drivable car, a boat).
# The callers ask for the main island's navmesh floor within placement.TABLE_PLAN in plan and placement.TABLE_BELOW
# below (47 stands there to pick it up: not in a sealed room, not past a fence).
SURFACE_WORDS = ("table", "desk", "counter", "bench", "bed", "shelf", "shelv", "bookcase", "dresser", "drawer",
                 "sideboard", "nightstand", "cabinet", "workbench", "stool", "sofa", "couch", "chair", "trolley",
                 "showcase", "display", "flightcase", "suitcase", "bar_")
NOT_SURFACE_WORDS = ("lamp", "light", "staircase", "stair", "sign", "umbrella", "parasol", "decal", "wall_",
                     "vegetable")
NOT_RESTING_WORDS = ("lamp", "light", "sign", "frame", "painting", "poster", "clock", "curtain", "window", "switch",
                     "socket", "vent", "pipe", "cable", "decal", "ivy", "vine", "mirror", "hook", "rail", "door",
                     "wall", "beam", "ceiling", "speaker_wall", "fan_ceiling", "butterfly", "taxiderm", "taxederm",
                     "glass_monter", "bush", "plant", "grass", "flower", "tree", "rock", "roots", "leaves", "aspect",
                     "proxy", ".class", "setpiece_")
TOP_WORDS = ("table", "desk", "counter", "bench", "bar_", "shelf", "shelv", "bookcase", "dresser", "sideboard",
             "cabinet", "nightstand", "drawer", "showcase", "display", "case", "crate", "box", "barrel", "drum",
             "pallet", "cart", "trolley", "planter", "container_", "chest_of", "car_", "_car", "truck", "van_",
             "vehicle", "ledge", "low_wall", "wall_low", "trunk", "kiosk", "stand_", "_stand")
NOT_TOP_WORDS = ("lamp", "light", "stair", "sign", "umbrella", "parasol", "decal", "handrail", "railing", "balustr",
                 "rope", "bush", "hedge", "boxwood", "tree", "flower", "plant", "vase", "bucket", "basket", "chair",
                 "sofa", "couch", "bed", "stool", "seat", "carpet", "scarf", "door", "lid", "trap", "gasheater",
                 "mailbox", "music_stand", "mic_stand", "_lod", "occluder", "collision", "body", "open", "vegetable",
                 "fruit", "lemon", "apple", "potato", "corner")
MOVING_WORDS = ("rigidbody", "physics", "dynamic", "drivable", "driveable", "_anim", "moving", "boat", "ship")
SURFACE_PLAN_M = 1.2
SURFACE_ITEM_M = 1.0
SURFACE_DZ_M = 0.08
SURFACE_HEIGHT = (0.3, 1.5)  # over the highest walking floor beside it (placement.floor_under): a bench seat, not a mat
SURFACE_OVER_M = 0.45
SURFACE_ABOVE = (0.15, 0.9)
SURFACE_FREE_M = 0.25
SURFACE_CLEAR_M = 0.2  # the finder's (clue_surfaces): a small thing or an item spawner this close at its height
TOP_TILT = 0.03  # the model's up off the world's up (sine): a level top
TOP_MAX_M = 6.0
TOP_INSET_M = 0.15
TOP_VEHICLE_SPAN = 0.3
TOP_NEAR_M = 4.0  # things whose origin is this close in plan may hold the clue (a car's origin is mid-car)


def is_hiding_spot(path):
    lf = leaf(path)
    return lf.startswith("setpiece_") and (lf.startswith(HIDING_PREFIXES) or any(w in lf for w in HIDING_WORDS))


def is_architecture(path):
    t, lf = (path or "").lower(), leaf(path)
    if any(w in lf for w in NOT_ARCHITECTURE_WORDS) or "/vehicles/" in t or "/props/furniture/" in t:
        return False
    return any(s in t for s in ARCHITECTURE_PATHS) or any(w in lf for w in ARCHITECTURE_WORDS)


def scene_things(scene, names):
    """[(brick, index, kind, path, position)] of every placed entity of the scene still there that is not logic or an
    act (kind_of), cached on the scene."""
    if getattr(scene, "_things", None) is None:
        out = []
        for h in sorted(scene.B):
            b = scene.B[h]
            for i, e in enumerate(b.temp["subEntities"]):
                path = names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")
                kind = kind_of(path)
                if kind in ("logic", "act") or i == b.temp["rootEntityIndex"] or scene.gone(h, i):
                    continue
                p = scene.pos(h, i)
                if p is not None:
                    out.append((h, i, kind, path, p))
        scene._things = out
    return scene._things


def near_things(scene, names, q, r):
    """scene_things within r of q in plan (a grid of NEAR_CELL_M cells, cached on the scene)."""
    g = getattr(scene, "_things_grid", None)
    if g is None:
        g = {}
        for t in scene_things(scene, names):
            g.setdefault((int(t[4][0] // NEAR_CELL_M), int(t[4][1] // NEAR_CELL_M)), []).append(t)
        scene._things_grid = g
    n = int(r // NEAR_CELL_M) + 1
    cx, cy = int(q[0] // NEAR_CELL_M), int(q[1] // NEAR_CELL_M)
    return [t for dx in range(-n, n + 1) for dy in range(-n, n + 1) for t in g.get((cx + dx, cy + dy), ())
            if pl.plan_d(t[4], q) <= r]


NEAR_CELL_M = 4.0


def _thing(scene, h, i, path):
    return "%s %016x \"%s\" (%s)" % (bb.gp_name(h), scene.B[h].tblu["subEntities"][i]["entityId"],
                                     scene.B[h].entity_name(i), leaf(path))


def wall_problems(scene, names, kind, q, yaw, skip=()):
    """[why] a moved safe (kind "safe") at q turned yaw does not stand against the level's architecture: a thing in the
    zone behind it (placement.behind_zone) that is not (is_architecture: a hiding spot, a container, furniture, a
    vehicle, a plant, an invisible blocker); and, for a safe or a crate, a hiding spot within HIDE_GAP_M (its front and
    use area). skip: (brick, index) of the moved entities themselves."""
    out = []
    ax, ay = pl._axes(yaw)
    cx, cy = pl.OBJECTS[kind]["body"][:2]
    body = (q[0] + ax[0] * cx + ay[0] * cy, q[1] + ax[1] * cx + ay[1] * cy, q[2])
    for h, i, k, path, p in scene_things(scene, names):
        if (h, i) in skip or pl.plan_d(p, q) > 3.5:
            continue
        lf = leaf(path)
        gap = min(pl.plan_d(p, q), pl.plan_d(p, body))
        if is_hiding_spot(path) and gap < HIDE_GAP_M[kind] and abs(p[2] - q[2]) < HIDE_GAP_DZ:
            out.append("a hiding spot %.2f m away (at least %.1f m: its front and use area): %s" % (
                gap, HIDE_GAP_M[kind], _thing(scene, h, i, path)))
            continue
        if kind != "safe" or k in ("small", "item") or "/scatter/" in path.lower() or \
                lf.startswith("setpiece_evergreen_") or not pl.behind_zone(kind, q, yaw, p):
            continue
        if k in ("blocker", "setpiece") or not is_architecture(path):
            out.append("not a wall behind it: %s at %s" % (_thing(scene, h, i, path), pl.fmt(p)))
    return out


# A clue on the floor (placement's rule 6): against a wall the navmesh shows (placement.clue_walls) that the scene
# confirms is the level's architecture (wall_model). Past the navmesh's end (WALL_PROBE_PAST, WALL_PROBE_UP above the
# clue's floor, on its middle line):
# - with model bounds (extent), the first model whose bounds hold a probe: architecture (is_architecture and not a
#   stair: a building's wall, a basetrim, a pillar, a terrace's wall or balustrade, the rocks, the ivy on a wall)
#   confirms the wall, anything else (a hedge, a bush, a vehicle, furniture, a handrail) is no wall. Bounds wider than
#   WALL_BOX_MAX_M both ways (terrain, a whole block) do not count;
# - else (many of the level's models have no readable bounds: Garden Show's mansion walls) by origins, about the
#   wall's point (WALL_POINT_M past the navmesh's end): no solid thing that is not architecture within WALL_PROP_M (a
#   vehicle: WALL_VEHICLE_M, its origin mid-car) and a piece of architecture within WALL_ARCH_M (a wall piece's origin
#   is at one end of it). Garden Show's navmesh also ends at its flower beds' boxwood, its lawns' handrails, its hedges
#   (their explosion blocker aspects) and its parked trucks: no wall.
# Also: not under furniture (a prop or a set piece CLUE_UNDER_M in plan, CLUE_UNDER_DZ above it: not a lamp, a sign or
# a window on the wall); no hiding spot within HIDE_GAP_M; not in a doorway nor narrowing a passage
# (placement.clue_in_the_way: below PASSAGE_HARD_M a problem, below PASSAGE_M a note).
CLUE_UNDER_M = 0.45
CLUE_UNDER_DZ = (0.15, 1.2)
WALL_PROBE_PAST = (0.05, 0.15, 0.25, 0.35, 0.45, 0.55, 0.65)
WALL_PROBE_UP = (0.3, 0.9)
WALL_BOX_MAX_M = 12.0
WALL_NEAR_M = 15.0  # models whose origin is this close may hold a probe (a wall piece's origin is at one end)
WALL_POINT_M = 0.3
WALL_PROP_M = 1.5
WALL_VEHICLE_M = 4.0
WALL_ARCH_M = 3.5
WALL_ARCH_DZ = (-1.0, 4.0)
NOT_WALL_WORDS = ("stair", "step", "hose", "curb", "kerb", "floor", "ground", "road", "pavement", "sidewalk", "water")


def is_wall(path):
    """Whether a model is architecture a floor clue may lie against (is_architecture, not a stair)."""
    return is_architecture(path) and not any(w in leaf(path) for w in NOT_WALL_WORDS)


def _solid(k, path):
    t = path.lower()
    return k in ("prop", "setpiece") and "/scatter/" not in t and ".class]" not in t and \
        not leaf(path).startswith("setpiece_evergreen_")


def _boxes(scene, names, q, skip, extent):
    """[(brick, index, path, inverse, origin, box, center, reach)] of the solid models near q whose bounds are
    readable (cached on the scene)."""
    cache = scene.__dict__.setdefault("_wall_boxes", {})
    out = []
    for h, i, k, path, p in near_things(scene, names, q, WALL_NEAR_M):
        if (h, i) in skip or not _solid(k, path) or abs(p[2] - q[2]) > 8.0:
            continue
        if (h, i) not in cache:
            box, w = extent(h, i), scene.world(h, i)
            inv = inverse3(w) if box is not None and w is not None else None
            if inv is None:
                cache[(h, i)] = None
            else:
                cols = [math.sqrt(sum(w[r][c] ** 2 for r in range(3))) for c in range(3)]
                size = [(box[1][c] - box[0][c]) * cols[c] for c in range(3)]
                ctr = [(box[1][c] + box[0][c]) / 2 for c in range(3)]
                wc = [sum(w[r][c] * ctr[c] for c in range(3)) + w[r][3] for r in range(3)]
                cache[(h, i)] = None if min(size[0], size[1]) > WALL_BOX_MAX_M else \
                    (inv, (w[0][3], w[1][3], w[2][3]), box, wc, math.sqrt(sum(x * x for x in size)) / 2 + 0.1)
        c = cache[(h, i)]
        if c is not None:
            out.append((h, i, path) + c)
    return out


def _holds(c, x):
    inv, o, box, wc, reach = c[3:]
    if math.dist(x, wc) > reach:
        return False
    v = [x[k] - o[k] for k in range(3)]
    loc = [sum(inv[r][k] * v[k] for k in range(3)) for r in range(3)]
    return all(box[0][k] <= loc[k] <= box[1][k] for k in range(3))


def wall_model(scene, names, q, ang, end, skip=(), extent=None, boxes=None):
    """(the architecture (brick, index, path) confirming the wall, None) or (None, what is there instead: (brick,
    index, path) or None) for a floor clue at q against the navmesh's end, end m toward ang (see above)."""
    d = pl._dir(ang)
    if extent is not None:
        boxes = _boxes(scene, names, q, skip, extent) if boxes is None else boxes
        for s in WALL_PROBE_PAST:
            held = [c for c in boxes for up in WALL_PROBE_UP
                    if _holds(c, (q[0] + d[0] * (end + s), q[1] + d[1] * (end + s), q[2] + up))]
            arch = [c for c in held if is_wall(c[2])]
            if arch:
                return arch[0][:3], None
            if held:
                return None, held[0][:3]
    w = (q[0] + d[0] * (end + WALL_POINT_M), q[1] + d[1] * (end + WALL_POINT_M), q[2])
    near = sorted((pl.plan_d(p, w), h, i, k, path, p) for h, i, k, path, p in near_things(scene, names, w, WALL_VEHICLE_M)
                  if (h, i) not in skip and (_solid(k, path) or (k == "prop" and "hedge" in path.lower())))
    for r, h, i, k, path, p in near:
        if is_wall(path) or not pl.WALL_ZONE_DZ[0] <= p[2] - q[2] <= pl.WALL_ZONE_DZ[1]:
            continue
        if r < WALL_PROP_M or ("/vehicles/" in path.lower() and r < WALL_VEHICLE_M):
            return None, (h, i, path)
    for r, h, i, k, path, p in near:
        if r < WALL_ARCH_M and is_wall(path) and WALL_ARCH_DZ[0] <= p[2] - q[2] <= WALL_ARCH_DZ[1]:
            return (h, i, path), None
    return None, None


def clue_floor_problems(scene, names, mesh, q, skip=(), doors=(), extent=None):
    """(problems, notes, walls, corner, by) of a clue on the floor at q (placement's rule 6; see above): walls: the
    directions of the walls it lies against (placement.clue_walls' that the scene confirms), corner: whether two of
    them meet (placement.clue_corner), by: [(brick, index, path)] of the architecture models confirming them
    (wall_model). skip: (brick, index) of the moved entities; extent: (brick, index) -> model bounds or None (with it,
    nothing may lie over it: covered_by)."""
    problems, notes = [], []
    walls, why = pl.clue_walls(mesh, q)
    if not walls:
        problems.append("not against a wall (at most %.1f m from its edge): %s" % (pl.CLUE_WALL_M, why))
    near = [t for t in near_things(scene, names, q, 3.0) if (t[0], t[1]) not in skip]
    real, props, by = [], [], []
    boxes = _boxes(scene, names, q, skip, extent) if walls and extent is not None else None
    for ang, end in walls:
        arch, prop = wall_model(scene, names, q, ang, end, skip, extent, boxes)
        if arch:
            real.append((ang, end))
            by.append(arch)
        elif prop:
            props.append(prop)
    if walls and not real:
        if props:
            h, i, path = props[0]
            problems.append("not against a wall: the navmesh ends at %s (the level's architecture only)" %
                            _thing(scene, h, i, path))
        else:
            problems.append("not against a wall: no model of the level's architecture where the navmesh ends %.2f m "
                            "from it (a lawn's or a bed's edge)" % walls[0][1])
    over = covered_by(scene, names, q, skip, extent) if extent is not None else None
    if over:
        # The Icon's availableSafe06 Clue04 lay in a coiled extension cord on the floor (2026-12-05).
        problems.append("under %s: out of sight" % over)
    for h, i, k, path, p in near:
        if is_hiding_spot(path) and pl.plan_d(p, q) < HIDE_GAP_M["safe"] and abs(p[2] - q[2]) < HIDE_GAP_DZ:
            problems.append("a hiding spot %.2f m away (at least %.1f m: its front and use area): %s" % (
                pl.plan_d(p, q), HIDE_GAP_M["safe"], _thing(scene, h, i, path)))
        elif k in ("prop", "setpiece") and pl.plan_d(p, q) < CLUE_UNDER_M and \
                CLUE_UNDER_DZ[0] <= p[2] - q[2] <= CLUE_UNDER_DZ[1] and \
                not any(w in leaf(path) for w in NOT_RESTING_WORDS):
            problems.append("under %s (%.2f m above it)" % (_thing(scene, h, i, path), p[2] - q[2]))
    if real:
        for d, why, hard in pl.clue_in_the_way(mesh, q, real[0][0], doors):
            (problems if hard else notes).append(why)
    return problems, notes, real, pl.clue_corner(real), by


def is_flat_top(path, kind):
    """Whether a thing of this path and kind (kind_of) may hold a clue on its top by its model bounds (surface_top):
    TOP_WORDS or a vehicle, not NOT_TOP_WORDS; placed geometry (kind "prop"), not a set piece (one has a use: a stash
    point, a distraction) nor one that moves (MOVING_WORDS)."""
    t, lf = (path or "").lower(), leaf(path)
    if kind != "prop" or is_hiding_spot(path) or any(w in t for w in MOVING_WORDS):
        return False
    return "/vehicles/" in t or (any(w in lf for w in TOP_WORDS) and not any(w in lf for w in NOT_TOP_WORDS))


def top_frame(w, box):
    """(top height in the world, the model's half sizes along its local axes in meters, its center in its frame) of a
    model's bounds box at world matrix w, or None when it does not stand level (TOP_TILT)."""
    lo, hi = box
    cols = [math.sqrt(sum(w[r][c] ** 2 for r in range(3))) for c in range(3)]
    if min(cols) < 1e-6 or abs(w[2][0]) / cols[0] > TOP_TILT or abs(w[2][1]) / cols[1] > TOP_TILT or w[2][2] <= 0:
        return None
    top = w[2][3] + w[2][2] * hi[2]
    half = tuple((hi[k] - lo[k]) / 2 * cols[k] for k in range(2))
    center = tuple((hi[k] + lo[k]) / 2 for k in range(2))
    return top, half, center, cols


def surface_top(scene, names, q, extent, skip=()):
    """(description, None) when q lies on the flat top of a thing (is_flat_top) by its model bounds (extent: (brick,
    index) -> bounds or None): at the top's height (SURFACE_DZ_M), inside its footprint (TOP_INSET_M; a vehicle's
    middle TOP_VEHICLE_SPAN, its roof); else (None, why)."""
    best, why = None, "no flat top (a table, a counter, a crate, a barrel, a cart, a vehicle) under it"
    for h, i, k, path, p in near_things(scene, names, q, TOP_NEAR_M):
        if (h, i) in skip or not -0.5 <= q[2] - p[2] <= SURFACE_HEIGHT[1] + 0.3 or \
                not is_flat_top(path, k):
            continue
        box = extent(h, i)
        if box is None:
            why = "the model bounds of %s are not readable (extract its PRIMs into a --bin folder)" % \
                _thing(scene, h, i, path)
            continue
        w = scene.world(h, i)
        fr = top_frame(w, box)
        if fr is None:
            continue
        top, half, center, cols = fr
        if max(half) * 2 > TOP_MAX_M or abs(q[2] - top) > SURFACE_DZ_M:
            continue
        inv = inverse3(w)
        if inv is None:
            continue
        v = [q[c] - w[c][3] for c in range(3)]
        loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
        vehicle = "/vehicles/" in path.lower()
        ok = True
        for a in range(2):
            off = abs(loc[a] - center[a]) * cols[a]
            room = half[a] * TOP_VEHICLE_SPAN if vehicle else half[a] - TOP_INSET_M
            if room <= 0 or off > room:
                ok = False
        if ok:
            d = pl.plan_d(p, q)
            if best is None or d < best[0]:
                best = (d, "the top of %s" % _thing(scene, h, i, path))
    return (best[1], None) if best else (None, why)


def inside_model(q, w, box):
    """Whether q is inside a model's bounds box at world matrix w: in its footprint, from EXTENT_DZ_BELOW under its
    bottom to INSIDE_TOP_M under its top (a clue on the top is not in it)."""
    inv = inverse3(w)
    if inv is None:
        return False
    v = [q[c] - w[c][3] for c in range(3)]
    loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
    lo, hi = box
    return lo[0] <= loc[0] <= hi[0] and lo[1] <= loc[1] <= hi[1] and \
        lo[2] - EXTENT_DZ_BELOW <= loc[2] <= hi[2] - INSIDE_TOP_M / max(w[2][2], 1e-6)


INSIDE_TOP_M = 0.03


def world_z_range(w, box):
    """(bottom, top) world heights of a model's bounds box at world matrix w (its eight corners)."""
    lo, hi = box
    zs = [w[2][3] + w[2][0] * x + w[2][1] * y + w[2][2] * z for x in (lo[0], hi[0]) for y in (lo[1], hi[1])
          for z in (lo[2], hi[2])]
    return min(zs), max(zs)


def covered_by(scene, names, q, skip, extent):
    """The description of a model lying over a clue at q (COVER_DZ_BELOW, COVER_TOP_M: its bounds hold q in plan and
    reach from about q's height to SURFACE_ABOVE's top above it), or None. Bounds only: unreadable ones say nothing."""
    for h, i, k, path, p in near_things(scene, names, q, TOP_NEAR_M):
        if (h, i) in skip or k not in ("prop", "setpiece", "small") or \
                any(w in leaf(path) for w in NOT_RESTING_WORDS):
            continue
        box = extent(h, i)
        if box is None:
            continue
        w = scene.world(h, i)
        inv = inverse3(w)
        if inv is None:
            continue
        bottom, top = world_z_range(w, box)
        if not (q[2] - COVER_DZ_BELOW <= bottom <= q[2] + SURFACE_ABOVE[1] and top > q[2] + COVER_TOP_M):
            continue
        v = [q[c] - w[c][3] for c in range(3)]
        loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
        lo, hi = box
        if lo[0] <= loc[0] <= hi[0] and lo[1] <= loc[1] <= hi[1]:
            return "%s (its bounds %.2f-%.2f m, over the clue's %.2f in plan)" % (_thing(scene, h, i, path), bottom,
                                                                                   top, q[2])
    return None


# A model over a clue on a surface (covered_by): its bounds hold the clue in plan, their bottom from COVER_DZ_BELOW
# under the clue's place up to SURFACE_ABOVE's top above it, their top over COVER_TOP_M above it (the top the clue lies
# on is about level with it): a mat, a cloth or a board laid over it, a plate on it, a shelf low over it. Garden Show's
# availableSafe02 Clue01 lay at 3.98, on table_metal_plain_1m_b's top (3.99), under rubber_floor_cover_a, a 4 x 2 m
# rubber mat laid at 4.00 over the lemonade stand's tables: its origin 1.69 m off, the origin checks (SURFACE_OVER_M)
# missed it, and it is too wide for inside_model (EXTENT_MAX_M). In game the documents lay under the mat, barely
# scannable (the user's playtest, 2026-12-05).
COVER_DZ_BELOW = INSIDE_TOP_M
COVER_TOP_M = 0.005


def under_model(q, scene, h, i, extent, path=""):
    """Whether a piece of furniture may hold q by its model bounds (extent; unknown bounds: it may, IOI's item beside
    q confirming the height): q over its footprint (SURFACE_FOOT_M of slack) and not above its top (SURFACE_DZ_M): an
    ashtray on the windowsill behind an armchair is not on the armchair. A piece whose top is its one surface
    (TOP_ONLY_WORDS: a table, a desk, a counter) holds q only at that top (SURFACE_DZ_M): not on a low shelf under it,
    not by its legs."""
    box = extent(h, i)
    if box is None:
        return True
    w = scene.world(h, i)
    inv = inverse3(w)
    if inv is None:
        return True
    v = [q[c] - w[c][3] for c in range(3)]
    loc = [sum(inv[r][c] * v[c] for c in range(3)) for r in range(3)]
    lo, hi = box
    slack = SURFACE_FOOT_M / max(math.sqrt(w[0][0] ** 2 + w[1][0] ** 2 + w[2][0] ** 2), 1e-6)
    if not (lo[0] - slack <= loc[0] <= hi[0] + slack and lo[1] - slack <= loc[1] <= hi[1] + slack and
            loc[2] <= hi[2] + SURFACE_DZ_M / max(w[2][2], 1e-6)):
        return False
    lf = leaf(path)
    if any(t in lf for t in TOP_ONLY_WORDS) and not any(t in lf for t in NOT_TOP_ONLY_WORDS):
        return abs(q[2] - world_z_range(w, box)[1]) <= SURFACE_DZ_M
    return True


SURFACE_FOOT_M = 0.1
# Furniture whose top is its one surface (under_model): a clue on it lies at its bounds' top. Seats, beds, shelves,
# cabinets and dressers have their surface below their bounds' top (a chair's back, a shelf's upper boards): IOI's item
# beside the clue confirms its height there.
TOP_ONLY_WORDS = ("table", "desk", "counter", "nightstand", "workbench")
NOT_TOP_ONLY_WORDS = ("shelf", "shelv", "cabinet", "chair")
# A seat's surface is at most this far over its origin (seat_max_up: a stool's up to SEAT_MAX_UP["stool"]): a cup on
# the table beside a chair is at the table's height, not the seat's. Garden Show's availableSafe08 Clue01 hung 0.75 m
# over Chair_Cast_Iron_A's origin, Clue03 1.15 m over Plastic_Chair_B_00_01's, at the height of the things on the table
# and the stall beside them (2026-12-05).
SEAT_MAX_UP = {"stool": 0.85, "": 0.6}
# The seat's own item lies within SEAT_ITEM_M of the clue (a seat's width) and SEAT_REACH_M of a chair's origin
# (seat_reach: a bench's or a sofa's reaches LONG_SEAT_M).
SEAT_ITEM_M = 0.6
SEAT_REACH_M = 0.4
LONG_SEAT_WORDS = ("bench", "sofa", "couch", "double")
LONG_SEAT_M = 1.1


def seat_reach(path):
    """How far from a seat's origin in plan its seat reaches: LONG_SEAT_M for a bench or a sofa (a newspaper at a
    double bench's end), else SEAT_REACH_M."""
    return LONG_SEAT_M if any(w in leaf(path) for w in LONG_SEAT_WORDS) else SEAT_REACH_M


def seat_max_up(path):
    """How far over its origin a piece of furniture's surface may be: SEAT_MAX_UP for a seat, else no limit."""
    lf = leaf(path)
    if not any(w in lf for w in SEAT_WORDS) or any(w in lf for w in NOT_SEAT_WORDS):
        return float("inf")
    return SEAT_MAX_UP["stool"] if "stool" in lf else SEAT_MAX_UP[""]


# Seats, whose surface is inside their bounds (surface_of's inside check passes them over).
SEAT_WORDS = ("chair", "sofa", "couch", "bench", "stool", "puff", "pouf", "ottoman")
NOT_SEAT_WORDS = ("workbench",)


def surface_of(scene, names, q, floor, skip=(), extent=None, measured=False, low_floor=None):
    """(surface description, None) when q lies on a surface, its walking floor at floor (placement.floor_under's):
    furniture (SURFACE_WORDS) whose height something IOI placed beside it confirms, or, with model bounds (extent:
    (brick, index) -> bounds or None), a flat top (surface_top); nothing lying over it by its bounds (covered_by); else
    (None, why). With bounds, a table, a desk or a counter holds it only at its top (under_model). measured (a moved
    clue on a surface: the build's and the finder's checks): extent is required, so the measured checks run. low_floor:
    the nearest walking floor in plan when floor is a higher one beside it (furniture may stand on either)."""
    up = q[2] - floor
    if not SURFACE_HEIGHT[0] <= up <= SURFACE_HEIGHT[1]:
        return None, "%.2f m above the walking floor (a surface is %.2f-%.2f m up)" % (up, *SURFACE_HEIGHT)
    if measured and extent is None:
        return None, "no model bounds to measure the surface's top by (pass the build's --bin folders)"
    if measured:
        over = covered_by(scene, names, q, skip, extent)
        if over:
            return None, "under %s: out of sight" % over
    things = [t for t in near_things(scene, names, q, TOP_NEAR_M) if (t[0], t[1]) not in skip]
    for h, i, k, path, p in things:
        d = pl.plan_d(p, q)
        if d < SURFACE_OVER_M and SURFACE_ABOVE[0] < p[2] - q[2] <= SURFACE_ABOVE[1] and k != "logic":
            return None, "under %s (%.2f m above it): out of sight" % (_thing(scene, h, i, path), p[2] - q[2])
        if d < SURFACE_FREE_M and abs(p[2] - q[2]) < 0.2 and k in ("prop", "setpiece", "blocker"):
            return None, "in %s (%.2f m)" % (_thing(scene, h, i, path), d)
        if extent is not None and k in ("prop", "setpiece") and not any(w in leaf(path) for w in NOT_RESTING_WORDS):
            box = extent(h, i)
            # Inside another model (a crate stacked on the one it lies on, under a table's top): the top it lies on
            # is its own model's, so a point just above it is clear of that one. A seat's surface is inside its
            # bounds (its back or arms rise over it: SEAT_WORDS), IOI's item beside the clue confirming its height.
            if box is not None and max(box[1][k2] - box[0][k2] for k2 in range(2)) <= EXTENT_MAX_M and \
                    (not any(w in leaf(path) for w in SEAT_WORDS) or any(w in leaf(path) for w in NOT_SEAT_WORDS)) and \
                    inside_model(q, scene.world(h, i), box):
                return None, "in %s (inside its model bounds)" % _thing(scene, h, i, path)
    near = [t for t in things if pl.plan_d(t[4], q) < 2.0]
    furniture = [(pl.plan_d(p, q), h, i, path, p) for h, i, k, path, p in near
                 if k in ("prop", "setpiece") and any(w in leaf(path) for w in SURFACE_WORDS) and
                 not any(w in leaf(path) for w in NOT_SURFACE_WORDS) and pl.plan_d(p, q) < SURFACE_PLAN_M and
                 min(floor, floor if low_floor is None else low_floor) - 0.3 <= p[2] <= q[2] - 0.2 and
                 q[2] - p[2] <= seat_max_up(path) and
                 (extent is None or under_model(q, scene, h, i, extent, path))]
    resting = [(h, i, path, p) for h, i, k, path, p in near
               if k != "blocker" and pl.plan_d(p, q) < SURFACE_ITEM_M and abs(p[2] - q[2]) <= SURFACE_DZ_M and
               (k == "item" or not any(w in leaf(path) for w in NOT_RESTING_WORDS)) and
               not any(w in leaf(path) for w in SURFACE_WORDS)]
    for _, h, i, path, p in sorted(furniture) if resting else ():
        own = resting
        if extent is None or extent(h, i) is None:
            # Its bounds unknown: the item that confirms the height is its own, nearer its origin than any other
            # piece of furniture's (a candelabra on the cabinet beside a cello stand is not on the stand).
            pieces = [p3 for _, _, k3, path3, p3 in near if k3 in ("prop", "setpiece") and
                      any(w in leaf(path3) for w in SURFACE_WORDS) and p3[2] <= q[2] - 0.2]
            own = [r for r in resting if all(pl.plan_d(r[3], p) <= pl.plan_d(r[3], p3) + 1e-6 for p3 in pieces)]
        # A seat's height is IOI's item on the seat itself (SEAT_ITEM_M from the clue, seat_reach from the seat's
        # origin): its bounds' top is its back, and a cup a step off is on the table beside it.
        if own and (seat_max_up(path) == float("inf") or
                    any(pl.plan_d(p2, q) < SEAT_ITEM_M and pl.plan_d(p2, p) < seat_reach(path) for _, _, _, p2 in own)):
            return _thing(scene, h, i, path), None
    if extent is not None:
        on, why = surface_top(scene, names, q, extent, skip)
        if on:
            return on, None
        return None, why
    if not furniture:
        return None, "no table, desk, counter, bed, seat or shelf within %.1f m under it" % SURFACE_PLAN_M
    return None, "nothing IOI placed at its height within %.1f m (the surface's height unconfirmed)" % SURFACE_ITEM_M


# --- security recorders (placement's rule 7) --------------------------------------------------------------------------

RECORDER_TYPE = "setpiece_surveillance_recorder"  # the template's file name start (setpiece_surveilliance.template)


def recorders(scene, names):
    """[(description, (brick, index), root position, yaw)] of the security recorders the scene keeps."""
    out = []
    for h, b in scene.B.items():
        for i, e in enumerate(b.temp["subEntities"]):
            if not leaf(names.get(b.temp_refs[e["entityTypeResourceIndex"]][1], "")).startswith(RECORDER_TYPE) or \
                    scene.gone(h, i):
                continue
            w = scene.world(h, i)
            if w is None:
                continue
            out.append(("recorder %s %s" % (bb.gp_name(h), b.describe(i)), (h, i), (w[0][3], w[1][3], w[2][3]),
                        pl.yaw_of((w[0][0], w[1][0], w[2][0]))))
    return sorted(out, key=lambda r: r[0])


def recorder_reach(mesh, island, pos, yaw, freelancer_mesh=None):
    """(hit, None) when 47 can reach a recorder at pos turned yaw: navmesh floor on island within
    placement.RECORDER_STAND_M of its stand point (placement.recorder_stand_floor), and, with freelancer_mesh (a
    navmesh the option's replaces), that floor joins Freelancer's floor by the stand point within placement.LINK_M (a
    closed room: the floor outside its wall is near, a wall between); else (None, why)."""
    hit, why = pl.recorder_stand_floor(mesh, island, pos, yaw)
    if why:
        return None, why
    if freelancer_mesh is not None and freelancer_mesh is not mesh:
        s = pl.recorder_stand(pos, yaw)
        f = freelancer_mesh.snap(s, min_clear=0.0, radius=pl.RECORDER_STAND_M, up=pl.RECORDER_SINK_M + 0.3, down=0.5)
        g = freelancer_mesh.area_at(hit[0], up=0.3, down=0.3)
        if f is not None and g is not None and not pl.local_link(f[1], g[0], s, pl.LINK_M):
            return None, "sealed off: Freelancer's floor at its stand point does not join the option's floor %.2f m " \
                "away within %.0f m (a wall between)" % (hit[3], pl.LINK_M)
    return hit, None


def recorder_findings(scene, names, mesh, freelancer_mesh=None, base=None, base_mesh=None):
    """(lines, problems) of placement's rule 7 on a scene that walks on mesh: a line per recorder (where it is, its
    stand point, and whether 47 can reach it: recorder_reach), and a problem when none is reachable, unless Freelancer's
    own scene (base, on base_mesh; checked when given) has none reachable either (not the variant's doing: a note)."""
    def main(m):
        isl = m.islands() if m is not None else {}
        return max(isl, key=isl.get) if isl else None
    if mesh is None:
        return ["recorders: not checked (no navmesh)"], []
    island = main(mesh)
    lines, reach = [], 0
    for desc, _, q, yaw in recorders(scene, names):
        hit, why = recorder_reach(mesh, island, q, yaw, freelancer_mesh)
        reach += hit is not None
        lines.append("%s at %s: %s" % (desc, pl.fmt(q), "reachable, floor %.2f m from its stand point %s" % (
            hit[3], pl.fmt(pl.recorder_stand(q, yaw))) if hit else "NOT reachable: " + why))
    if reach:
        return lines, []
    what = "no security recorder 47 can reach (%d on the map): once the map is alerted and its cameras are on, he " \
           "cannot erase the footage, and the \"Destroy Surveillance Recorder\" requirement is impossible" % len(lines)
    if base is not None:
        bmesh = base_mesh if base_mesh is not None else mesh
        bisland = main(bmesh)
        if not any(recorder_reach(bmesh, bisland, q, yaw)[0] for _, _, q, yaw in recorders(base, names)):
            return lines + ["%s (as under Freelancer)" % what], []
    return lines, [what]


def crate_way(mesh, q, yaw, doors, base_mesh=None, base_doors=None):
    """(problems, notes) of placement.crate_in_the_way for a crate at q: a tight passage is a note; with base_mesh (a
    vanilla crate, against Freelancer's navmesh and base_doors), so is a finding that Freelancer's own scene has too
    (the same door, or a passage already narrow there)."""
    problems, notes = [], []
    found = pl.crate_in_the_way(mesh, q, yaw, doors)
    if not found:
        return problems, notes
    before = None
    if base_mesh is not None:
        before = {(d[3] if d else None) for d, _, _ in pl.crate_in_the_way(base_mesh, q, yaw, base_doors or [])}
    for d, why, hard in found:
        if before is not None and (d[3] if d else None) in before:
            notes.append(why + " (as under Freelancer)")
        elif not hard:
            notes.append(why)
        else:
            problems.append(why)
    return problems, notes


def crate_faces(scene, ov, names, mesh, base=None, base_ov=None, base_mesh=None):
    """(problems, notes): each supply crate a territory slot of ov names (ov.hash in scene), against mesh (the navmesh
    the scene loads). A crate our bricks moved or turned (against base_ov in base, Freelancer's own scene: more than
    5 cm or a degree off; no base: every crate) is a problem when placement.crate_problem finds its open side cramped
    (under 0.8 m of navmesh in front, or facing the tighter side), when it is tilted more than CRATE_TILT_DEG, or when
    it stands in the way (placement.crate_in_the_way: in a door's doorway, or narrowing a passage below 0.8 m; below
    1 m a note). A
    vanilla crate with under placement.CRATE_FRONT_M in front is a problem when base_mesh (Freelancer's navmesh) gives
    it that much (the option's navmesh takes the room away), else a note (as under Freelancer: the navmesh is cut
    round some crates); one in the way is a problem unless it is so in Freelancer's scene too (crate_way)."""
    problems, notes = [], []
    if mesh is None:
        return problems, notes
    doors = scene_doors(scene, names)
    base_doors = scene_doors(base, names) if base is not None else None
    way_mesh = (base_mesh if base_mesh is not None else mesh) if base is not None else None
    h = ov.hash
    for i, ks in sorted(slot_spots(ov, scene).items()):
        t = leaf(names.get(ov.temp_refs[ov.temp["subEntities"][i]["entityTypeResourceIndex"]][1], ""))
        if not t.startswith("setpiece_evergreen_stash_unique"):
            continue
        w = scene.world(h, i)
        if w is None:
            continue
        q = (w[0][3], w[1][3], w[2][3])
        yaw = pl.yaw_of((w[0][0], w[1][0], w[2][0]))
        tilt = math.degrees(math.acos(max(-1.0, min(1.0, w[2][2]))))
        desc = "stash %s (%s) at (%.2f, %.2f, %.2f)" % (ov.describe(i), ", ".join(ks), q[0], q[1], q[2])
        eid = ov.tblu["subEntities"][i]["entityId"]
        moved = True
        if base is not None and base_ov is not None:
            try:
                bw = base.world(base_ov.hash, base_ov.index_of(eid))
            except (KeyError, ValueError, be.BrickError):
                bw = None
            if bw is not None:
                byaw = pl.yaw_of((bw[0][0], bw[1][0], bw[2][0]))
                moved = math.dist(q, (bw[0][3], bw[1][3], bw[2][3])) > 0.05 or \
                    abs((yaw - byaw + 180.0) % 360.0 - 180.0) > 1.0
        if moved:
            bad = pl.crate_problem(mesh, q, yaw)
            if bad:
                best = pl.crate_yaw(mesh, q, yaw)
                problems.append("%s (moved): %s; yaw=%.1f gives %.2f m (placement.crate_yaw)" % (
                    desc, bad, best[0], best[1]))
            if tilt > CRATE_TILT_DEG:
                problems.append("%s (moved): tilted %.1f degrees (its vanilla slope kept; a yaw levels it)" % (
                    desc, tilt))
            way, way_notes = crate_way(mesh, q, yaw, doors)
            problems += ["%s (moved): %s" % (desc, why) for why in way]
            notes += ["%s (moved): %s" % (desc, why) for why in way_notes]
            continue
        way, way_notes = crate_way(mesh, q, yaw, doors, way_mesh, base_doors)
        problems += ["%s: %s" % (desc, why) for why in way]
        notes += ["%s: %s" % (desc, why) for why in way_notes]
        room = pl.crate_room(mesh, q, yaw)
        if room >= pl.CRATE_FRONT_M:
            continue
        before = pl.crate_room(base_mesh, q, yaw) if base_mesh is not None and base_mesh is not mesh else None
        if before is not None and before >= pl.CRATE_FRONT_M:
            problems.append("%s: its open side (yaw %.0f) has %.2f m of navmesh in front, %.2f m under Freelancer's "
                            "navmesh" % (desc, yaw, room, before))
        else:
            notes.append("%s: its open side (yaw %.0f) has %.2f m of navmesh in front (as under Freelancer: the "
                         "navmesh is cut round it)" % (desc, yaw, room))
    return problems, notes


def closure_scenes(s, newest, read, json_dirs, bin_dirs):
    """A scenes_of for bb.scene_closure when the spec asks for one (CLOSURE_BY_SCENES: The Mutiny's look brick has no
    name), reading each brick into read (read_brick) on first use; else None."""
    if not getattr(built_spec(s), "CLOSURE_BY_SCENES", False):
        return None

    def of(h):
        if h not in read:
            read[h] = read_brick(h, newest, json_dirs, bin_dirs) if h in newest else None
        return read[h].scenes if read[h] is not None else None
    return of


def run_variant(s, args, newest, names, read, base, base_index=None):
    bs = built_spec(s)
    ours, ov_hash = load_built(args.built, bs)
    ov = ours[ov_hash]
    # What loads: the variant's scene, our two bricks and everything their external scenes load (and a layer's
    # bricks, appended after ours).
    loaded = bb.scene_closure(newest, names, [s.SCENE] + [h for b in ours.values() for h in b.scenes
                                                          if h not in ours] + layer_temps(s),
                              closure_scenes(s, newest, read, args.json, args.bin or []))
    unread = []
    bricks = {}
    for h in sorted(loaded, key=lambda x: (x != s.SCENE, x)):
        if h not in read:
            read[h] = read_brick(h, newest, args.json, args.bin or [])
        if read[h] is None:
            unread.append(h)
        else:
            bricks[h] = read[h]
    bricks.update(ours)
    own = loaded - set(base.B) - set(ours)
    print("=== %s (%s): the scene and our bricks load %d bricks, %d of them not loaded by Freelancer's scene" % (
        s.DISPLAY, bb.gp_name(s.SCENE), len(loaded), len(own)))
    print("Not read (no JSON or binary; their entities are not checked): %s" % (", ".join(
        "%s (%016X, %s%s)" % (bb.gp_name(h), h, newest[h]["package"], "" if h in own else "; Freelancer's too")
        for h in unread) or "none"))
    navs = None
    vn, fn = scene_navmesh(newest, loaded, args.bin or []), scene_navmesh(newest, set(base.B), args.bin or [])
    if vn and fn and vn[1] and fn[1]:
        navs = (fn[1], vn[1])
        print("Navmeshes compared: Freelancer's %016X, %s's %016X" % (fn[0], s.DISPLAY, vn[0]))
    else:
        print("Navmeshes NOT compared (extract the scenes' NAVP into a --bin folder): Freelancer's %s, %s's %s" % (
            "%016X" % fn[0] if fn else "?", s.DISPLAY, "%016X" % vn[0] if vn else "?"))
    fix = {(h, eid) for h, items in getattr(bs, "DELETE_SCENE_PROPS", {}).items() for eid, _, _ in items}
    summary = {"unread": len(unread), "navmesh": navs is not None}
    for title, extra in (("our override brick as built", set()), ("with %s.DELETE_SCENE_PROPS" % s.__name__, fix)):
        scene = Scene(bricks, extra)
        places = spots(ov, names, scene) + starts_and_exits(scene, set(ours))
        if not extra:
            print("Places checked (%d):" % len(places))
            for desc, q in places:
                print("  %s at %s" % (desc, "(%.2f, %.2f, %.2f)" % q if q else "NO PLACE"))
        content = new_content(scene, base, names, set(ours), base_index)
        nav = navmesh_notes(places, navs[0], navs[1]) if navs is not None else []
        clashes, notes = audit(scene, content, places, getattr(bs, "CLASH_ACCEPTED", {}),
                               [d for d, lost, _ in nav if lost])
        notes.sort(key=lambda x: not x.startswith("ACCEPTED"))
        print("== %s, %s: %d new placed entities, %d clashes" % (s.DISPLAY, title, len(content), len(clashes)))
        summary["clashes" if not extra else "clashes with fix"] = len(clashes)
        if not extra:
            busy, vanilla = privacy_report(scene, ov, base, base.B.get(bb.src_override(bs)[0]), names)
            print("== %s: privacy (acts within %.1f m of a supplier or in its private volume, within %.1f m of a safe "
                  "or stash): %d busy, %d as under Freelancer" % (s.DISPLAY, SUPPLIER_PRIVACY_M, SPOT_PRIVACY_M,
                                                                  len(busy), len(vanilla)))
            summary["busy"] = len(busy)
            for line in busy:
                print("  BUSY  " + line)
            for line in vanilla:
                print("  as under Freelancer  " + line)
        if not extra:
            # The start-company check the package build runs (build_bricks.check_start_company), hidden starts too.
            mh = next(h for h in ours if h != ov_hash)
            lines, problems, _ = start_company_check(scene, names, bb.pool_keys(scene, mh, bs.SPAWN_TARGETS),
                                                     {**getattr(bs, "START_COMPANY_ALLOWANCES", {}),
                                                      **getattr(s, "START_COMPANY_ALLOWANCES", {})})
            summary["company"] = len(problems)
            for line in problems:
                print("  COMPANY " + line)
            for line in lines:
                print("  company " + line)
        for line in clashes:
            print("  CLASH " + line)
        for line in notes:
            print("  near  " + line)
        for _, _, line in nav:
            print("  navmesh " + line)
        if vn and vn[1]:
            float_mesh = vn[1]
        else:  # the scene loads several navmeshes: the spec's own (NAVMESH), when extracted
            nh = getattr(bs, "NAVMESH", (None,))[0]
            path = find_bin(args.bin or [], nh, "NAVP") if nh else None
            float_mesh = None
            if path:
                with open(path, "rb") as f:
                    float_mesh = navp.NavMesh(f.read())
        refs = scene_floor_refs(scene, names, set(ours))
        if float_mesh is not None:
            fl = floating(places, float_mesh, [p for _, _, p in scene_acts(scene, names)],
                          [p for k, _, p in refs if k == "litter"])
            summary["floating" if not extra else "floating with fix"] = len(fl)
            for line in fl:
                print("  FLOATING " + line)
        sk, sloped = sunk(places, float_mesh, refs)
        summary["sunk" if not extra else "sunk with fix"] = len(sk)
        for line in sk:
            print("  SUNK " + line)
        for line in sloped:
            print("  sloped " + line)
        cramped, crate_notes = crate_faces(scene, ov, names, float_mesh, base, base.B.get(bb.src_override(bs)[0]),
                                           navs[0] if navs is not None else None)
        summary["crates" if not extra else "crates with fix"] = len(cramped)
        for line in cramped:
            print("  CRATE " + line)
        for line in crate_notes:
            print("  crate " + line)
        # Placement's rule 7: a security recorder 47 can reach.
        rec_notes, rec = recorder_findings(scene, names, float_mesh, navs[0] if navs is not None else None, base,
                                           navs[0] if navs is not None else float_mesh)
        summary["recorders" if not extra else "recorders with fix"] = len(rec)
        for line in rec:
            print("  RECORDER " + line)
        for line in rec_notes:
            print("  recorder " + line)
        for (h, i), prop, x, y in scene.conflicts:
            print("  WARNING: %s %s: %s is overridden by both %s and %s (the later one is used)" % (
                bb.gp_name(h), scene.B[h].describe(i), prop, bb.gp_name(x), bb.gp_name(y)))
        for (h, sc), n in sorted(scene.unplaced.items()):
            if h in own:
                print("  not placed: %d entities of %s hang off %s (not read)" % (n, bb.gp_name(h), bb.gp_name(sc)))
        if not fix:
            break
    return summary


def print_missing(args, newest, names):
    loaded = bb.scene_closure(newest, names, [FREELANCER_SCENE])
    for name in args.variant or list(SPECS):
        s = SPECS[name]
        ours, _ = load_built(args.built, built_spec(s))
        loaded |= bb.scene_closure(newest, names, [s.SCENE] + [h for b in ours.values() for h in b.scenes
                                                               if h not in ours] + layer_temps(s))
    want = {}
    for h in sorted(loaded):
        tb = [r for _, r in newest[h]["refs"] if newest.get(r, {}).get("type") == "TBLU"]
        for x, typ in [(h, "TEMP")] + [(r, "TBLU") for r in tb[:1]]:
            if bb.find_json(args.json, x, typ) is None and find_bin(args.bin or [], x, typ) is None:
                want.setdefault(newest[x]["package"].split("patch")[0].split(".")[0], []).append(x)
        for _, r in newest[h]["refs"]:
            if newest.get(r, {}).get("type") == "NAVP" and find_bin(args.bin or [], r, "NAVP") is None:
                want.setdefault(newest[r]["package"].split("patch")[0].split(".")[0], []).append(r)
    for chunk, hs in sorted(want.items()):
        print("%s: %s" % (chunk, " ".join("%016X" % h for h in sorted(set(hs)))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--json", action="append", required=True, help="folder of ResourceTool JSON (repeatable)")
    ap.add_argument("--bin", action="append", help="folder of extracted binaries (tools/rpkg/rpkg.py extract; "
                                                   "read when a brick has no JSON; repeatable)")
    ap.add_argument("--built", required=True, help="build_bricks.py's --out (package_bricks.json and the bricks)")
    ap.add_argument("--cache", required=True, help="rpkg metadata folder")
    ap.add_argument("--names", required=True, help="hash list (hash.TYPE,path lines)")
    ap.add_argument("--variant", action="append", choices=sorted(SPECS), help="default: all four")
    ap.add_argument("--patch-level", type=int, default=4)
    ap.add_argument("--missing", action="store_true",
                    help="only print the hashes to extract (TEMP and TBLU of every brick either scene loads that has "
                         "no JSON or binary, and the scenes' navmeshes), by chunk, for tools/rpkg/rpkg.py extract")
    args = ap.parse_args()
    newest, _ = bb.gp.load_newest(args.cache, args.patch_level, (0, 26))
    names = bb.load_names(args.names)
    bb.NAMES.update(names)
    if args.missing:
        return print_missing(args, newest, names)

    read = {}
    fl = bb.scene_closure(newest, names, [FREELANCER_SCENE])
    fb = {}
    for h in sorted(fl, key=lambda x: (x != FREELANCER_SCENE, x)):
        read[h] = read_brick(h, newest, args.json, args.bin or [])
        if read[h] is not None:
            fb[h] = read[h]
    print("Freelancer's scene (%s): %d bricks, not read: %s" % (bb.gp_name(FREELANCER_SCENE), len(fl), ", ".join(
        "%s (%016X)" % (bb.gp_name(h), h) for h in sorted(fl) if h not in fb) or "none"))
    base = Scene(fb)
    base_index = placed_index(base, names)
    for name in args.variant or list(SPECS):
        run_variant(SPECS[name], args, newest, names, read, base, base_index)


if __name__ == "__main__":
    main()
