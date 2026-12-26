#!/usr/bin/env python3
"""Build src/randomizer/core/MoverTable.inc (the target pool's mover table) from NPC movement recordings.

Usage: gen-mover-table.py [--table src/randomizer/core/MoverTable.inc] [--src <repo root>]
       [<FreelancerRandomizer-*.log> ...]

With no logs given, reads every logs/FreelancerRandomizer-*.log of the repo
(.prev.log copies included; a recording seen twice counts once), so a rerun never
drops an earlier recording that is still in logs/.

The recordings are the roles censuses of the setting "Record NPC movement
(for mapping new variants)" (probe_roles, src/randomizer/mod/RolesProbe.h), which needs "Log: level loads and syndicate
seeds" (log_missions) and "Log: map variant picks and loading"
(log_map_variants) on as well (their default): the load and variant lines say
which map variant a census is of. The recorder samples for the whole mission
and logs a census at 3 minutes of play ("complete"), then over the whole
mission so far every 3 minutes after that and once more when the mission ends
("whole mission, N s"). Of each load (a "roles probe:" line starts one), only
its longest usable census counts: the whole mission's when the log has one (an
actor that started walking late, after a cutscene, counts as moving there),
else the 3-minute one; the same load read from two logs (a .prev.log copy, a
trimmed log) counts once, with the longer census. Lists, per scene, the
repository ids of the actors that moved in every census of that scene that
sampled them, each with a tier that says how it moves (not how far it
ranges):
- MoverTier::GoodWalker: passes the good-walker bar in every such census. The bar
  matches fr::IsGoodWalker (src/randomizer/core/RolesProbe.h): diagonal >= 15 m, traveled
  >= 60 m and >= 1.5 x diagonal, cells >= 8, and (when the census line has it)
  late traveled >= 10 m in the last third of the samples.
- MoverTier::Walker: not a GoodWalker, but keeps moving all mission, however small its
  area: in every census with at least MIN_SAMPLES samples (fewer are skipped),
  late traveled >= 10 m in a whole-mission census or >= 5 m in a 3-minute
  ("complete") one. This holds even when the census called it stationary for a
  diagonal under 10 m: a guard pacing a tight loop is a Walker. A census line
  without a late traveled figure (an older recorder's) cannot show that: the
  censuses with one decide (at least one must have it), and in the line
  without it the actor must pass the census's mover bar.
- MoverTier::Stopper: neither a GoodWalker nor a Walker, but passed the census's own
  mover bar (fr::ClassifyMotion: diagonal >= 10 m, cells >= 3) in every census
  with at least MIN_SAMPLES samples: it walks somewhere and parks. The mod
  treats it as standing still, like an unlisted actor; it is listed so that
  the logs can name it and a guard of it can stand in from another brick.
  "Every" rather than "any" census: an actor that moved in one recording only
  (an alarm, 47's chaos) is no more listed than before the tiers split.
Anyone else is not listed: actors the census called stationary in some
census and who do not keep moving are the real-crowd risk (party guests
standing in groups).

Taken down: anybody knocked out or killed during a recording is a valid target
whatever the census measured (the census stops counting an actor's positions
once it is down, so an early knockout looks stationary). Each "npc down:" line
(pacified or dead, with the actor's repository id) of the same scene load as a
census makes that actor MoverTier::GoodWalker on the census's table, with "taken down
at N s" in the row's comment. The exclusions below still win.

Full map variants (src/randomizer/core/FullVariant.cpp, read by this script): a full
variant that swaps in its own scene (The Mutiny's scene_grog, the full
Landslide's _scene_mamba, ...) counts as mild when the census logged it so and
its mission brick (the package's) was found; its rows are its own scene's
untagged rows. A full variant that is a layer on another's scene (layerOf: the
full Bad Boy on the full Icon's, the full Entertainer on the full Marrakesh
night's) builds rows on that scene tagged with its key ("badboy", as
fr::MoverTableVariants names it; from its "<key>: full version: scene now"
line or the roles probe line's "the full Bad Boy"), never the base's untagged
rows. A full variant that appends (the full Gluttony, the spot fixes) keeps
the mild scene: its census is of its option, tagged with the option's name like
any map variant. A swapping full variant's never-targets (and its layers') are
left out of its scene's rows. Builds from before the scene alias logged the
full Landslide as not mild: such a census still counts when the log shows the
full version's swap, with the package's mission brick standing in.

Skipped: showdowns and other non-mild scenes (but see below), partial censuses
(left before 3 minutes), suspicious censuses (no mover among more than 50
actors: broken positions), actors the walk did not find (brick <not walked>:
runtime spawns), actors in the mission brick (dedicated targets: never swap
candidates), the full variants' never-targets, and repository ids shared by
two actors of a census.

Map variants (src/randomizer/core/Variants.h): each census is tagged with the variant its
scene load applied ("variant: <name> appends ..." confirmed by "variant: bricks
after" or "every brick already present"; a restart keeps it while its bricks are
still listed). A variant's censuses build that variant's own rows (a fourth row
field, the option's name; block header "// scene: <scene> (variant <name>)"),
which the mod uses only while that variant is loaded; censuses of the normal map
build the normal rows. The two never merge. A census on a partly loaded variant
(the brick list may be damaged) is skipped. A lighting-only variant (every brick
it appended belongs to an option without a check in src/randomizer/core/Variants.cpp, or to
a retired lighting option) changes no NPC, so its census is the normal map's.

A variant recorded only on a showdown: a census of a hot scene
(scene_<x>_hot_<y>.entity) with a variant loaded builds that variant's rows for
the matching mild scene: the mild scene's normal rows (as the table has them, or
as rebuilt from the given logs), plus the hot census's movers on the variant's
own bricks (by the resource ids its load logged: "variant: <brick> resource
<id>:"), each tiered as above. A real mild census of that variant takes
precedence: in the given logs, or already in the table (a block not marked
"from a showdown").

Tables (scene and variant) the given logs have a complete census for are rebuilt
from those logs; every other table already in the file is kept as it is, so new
logs only add. A showdown-built block is rebuilt whenever its showdown logs are
given. A kept block of a removed variant, or of an option that now always
loads its full version (its rows are the full version's own scene's), is
dropped. A rebuilt block keeps the rows its old version marked "added by hand"
(in the row's comment) that the new censuses do not list at the same tier or a
higher one, at its end (replacing a lower generated row): an actor the census
cannot judge, such as one that only starts walking after a cutscene.
The block's counts line counts the generated rows only.
"""
import argparse
import glob
import os
import re
import sys
from collections import defaultdict

MIN_DIAGONAL = 15.0
MIN_TRAVELED = 60.0
MIN_CELLS = 8
MIN_WALK_RATIO = 1.5
MIN_LATE_TRAVELED = 10.0
MIN_SAMPLES = 3
# MoverTier::Walker: late traveled in the last third of the samples, by census (a whole-mission census's last third is
# longer than the 3-minute one's 60 s).
WALKER_MIN_LATE_WHOLE = 10.0
WALKER_MIN_LATE_COMPLETE = 5.0
SUSPICIOUS_ACTORS = 50

REPO_ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

STAMP = r"^\[(?P<stamp>[^\]]+)\] "
PROBE = re.compile(STAMP + r"roles probe: (?P<scene>\S+\.entity) \(")
BEGIN = re.compile(STAMP + r"roles census begin \([^)]*\): (?P<scene>\S+\.entity)(?: \((?P<kind>mild|not a mild) mission)?")
# Older recorders wrote "travelled" and "behaviour"; today's write "traveled".
ACTOR = re.compile(
    STAMP + r'roles census: "(?P<name>.*)" (?P<id>[0-9a-f]{16}|<no id>) \[(?P<kind>[^\]]*)\] outfit \S+ '
    r"brick (?P<brick><not walked>|[0-9A-F]{16}) (?P<motion>mover|stationary|too few samples): "
    r"(?P<samples>\d+) samples .*?travell?ed (?P<trav>[\d.]+) m, max displacement [\d.]+ m, "
    r"diagonal (?P<diag>[\d.]+) m, (?P<cells>\d+) cells(?:, late travell?ed (?P<late>[\d.]+) m)?.*?"
    r"(?:; repo (?P<repo>[0-9a-fA-F-]{36}))?$"
)
SUMMARY = re.compile(
    STAMP + r"roles census summary \((?P<when>[^)]*)\): (?P<actors>\d+) actors over \d+ samples: (?P<movers>\d+) movers"
)
# A census's label (fr::CensusWhen): "complete" at 3 minutes of play, "whole mission, N s so far" every 3 minutes after
# that and "whole mission, N s" when the mission ends; "partial at N s" (skipped) when it ended before 3 minutes.
COMPLETE_SECONDS = 180.0
WHOLE = re.compile(r"whole mission, (?P<seconds>\d+) s(?: so far)?$")

# An actor going down (src/randomizer/core/NpcDown.h, fr::FormatNpcDown): knocked out (pacified) or killed, during a
# scene load.
DOWN = re.compile(STAMP + r'npc down: ".*" \S+ \[[^\]]*\] repo (?P<repo>[0-9a-fA-F-]{36}) .*; (?P<kind>dead|pacified); '
                  r".*at (?P<seconds>[\d.]+) s of play$")

MISSION_BRICK = re.compile(STAMP + r"roles pool: mission brick \S+ (?P<rid>[0-9A-F]{16}): loaded")
MILD = re.compile(r"/scene_[^/]+_mild_[^/]+\.entity$")
# Builds before the scene alias logged the full Landslide as not mild and never looked its mission brick up; a
# census from such a log still counts when the log shows the full version's swap, with the package's mission brick
# (fr_mission_mild_landslide.brick) standing in.
LANDSLIDE = re.compile(r"/coastaltown/_scene_mamba\.entity$")
LANDSLIDE_SWAP = re.compile(STAMP + r"landslide: full version: scene now \S+/_scene_mamba\.entity; bricks \[\S+/fr_mission_mild_landslide\.brick\]")
LANDSLIDE_MISSION_BRICK = "00F48FAD6DC84140"

ROW = re.compile(r'^\s*\{"(?P<scene>[^"]+)", "(?P<repo>[^"]+)"(?:, MoverTier::(?P<tier>GoodWalker|Walker|Stopper))?'
                 r'(?:, "(?P<variant>[^"]*)")?\},')
TIERS = ("GoodWalker", "Walker", "Stopper")
# A showdown scene and the mild scene of the same map (src/randomizer/core/Variants.cpp pairs them: the same options).
HOT = re.compile(r"(?P<head>/scene_[^/]+)_hot_(?P<tail>[^/]+\.entity)$")
# Marks a variant block built from a showdown census (its comment line), so that a real mild census replaces it.
SHOWDOWN_MARK = "from a showdown"
# Marks a row added by hand (its comment): a rebuild of its block keeps it (with_hand_rows).
HAND_MARK = "added by hand"
HEADER = re.compile(r"^// scene: (?P<scene>\S+)(?: \(variant (?P<variant>\w+)\))?$")
# The map variant a scene load applied (src/randomizer/mod/Variants.cpp). A load starts on the normal map; the pick's
# "appends" line names the option, and "bricks after" (or "every brick already present") confirms it. A pick that is
# skipped never confirms. Older builds logged no "appends" line: an added brick then names the variant.
LOAD_SCENE = re.compile(STAMP + r"load scene \S+ \(")
VARIANT_APPENDS = re.compile(STAMP + r"variant: (?P<name>\w+) appends \d+ bricks?: (?P<bricks>.*)$")
VARIANT_ADDED = re.compile(STAMP + r"variant: added \S*/(?P<brick>[^/]+)\.brick$")
VARIANT_CONFIRMED = re.compile(STAMP + r"variant: (?:bricks after: |\w+: every brick already present)")
VARIANT_PARTLY = re.compile(STAMP + r"variant: appending \S+: .*the brick list may be damaged")
VARIANT_RESOURCE = re.compile(STAMP + r"variant: (?P<brick>\w+) resource (?P<rid>[0-9A-F]{16}):")
VARIANT_RESTART = re.compile(STAMP + r"variant: restart: bricks \[(?P<bricks>.*)\]$")
# A full variant (or the earlier scene test) swapped the scene: its census is of its own scene (_scene_mamba,
# scene_grog, ...), whose own rows are that variant's, so it counts as the normal map of that scene. A layer's key
# tags its rows.
SCENE_SWAPPED = re.compile(STAMP + r"(?:(?P<key>\w+): full version|variant: landslide scene test): scene now ")
# Lighting bricks of options retired from src/randomizer/core/Variants.cpp (older logs): the retired tod_zika_night and
# tod_flu options (gfx_flu too).
RETIRED_LIGHTING_BRICKS = {"tod_zika_night", "tod_flu", "gfx_flu"}
# Map variants removed from the mod (src/randomizer/core/Variants.cpp): an older log's census with one of them loaded
# builds no rows (the mod never loads it again), and the table's blocks of them are dropped. marrakesh_night is not
# here: its loads swapped in the full Marrakesh night's scene, whose rows are that scene's (the full Entertainer's
# base).
REMOVED_VARIANTS = {"colorado_day", "the_vector"}


# --- What the C++ sources say (src/randomizer/core/FullVariant.{h,cpp}, src/randomizer/core/Variants.cpp) ---

def strip_comments(text):
    """C++ text without // and /* */ comments (string literals kept)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def split_fields(body):
    """The top-level comma-separated fields of an aggregate initializer's body, adjacent string literals joined
    ('"a" "b"' -> '"ab"'), each stripped."""
    fields, depth, cur, i, n = [], 0, [], 0, len(body)
    while i < n:
        c = body[i]
        if c == '"':
            j = i + 1
            while j < n and body[j] != '"':
                j += 2 if body[j] == "\\" else 1
            cur.append(body[i:j + 1])
            i = j + 1
            continue
        if c in "{(":
            depth += 1
        elif c in "})":
            depth -= 1
        if c == "," and depth == 0:
            fields.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    if "".join(cur).strip():
        fields.append("".join(cur).strip())
    return [re.sub(r'"\s+"', "", f) for f in fields]


def unquote(field):
    return field[1:-1] if len(field) >= 2 and field[0] == '"' and field[-1] == '"' else None


def read_full_variants(root):
    """Every fr::FullVariant of src/randomizer/core/FullVariant.cpp as a dict: key, display, option, scene (lower case),
    full_name, never ({repo: name}), layer_of, appends."""
    header = strip_comments(open(os.path.join(root, "src/randomizer/core/FullVariant.h"), encoding="utf-8").read())
    source = strip_comments(open(os.path.join(root, "src/randomizer/core/FullVariant.cpp"), encoding="utf-8").read())
    consts = {m["name"]: m["value"] for m in re.finditer(
        r'constexpr std::string_view (?P<name>k\w+)\s*=\s*"(?P<value>[^"]*)"\s*;', header + source)}
    never = {}
    for m in re.finditer(r"std::array<NeverTarget, \d+> (?P<name>k\w+) \{\{(?P<body>.*?)\}\};", source, re.S):
        never[m["name"]] = {t["repo"]: t["who"] for t in re.finditer(
            r'\{"(?P<who>[^"]*)", "(?P<repo>[0-9a-f-]{36})"', m["body"])}
    variants = []
    for m in re.finditer(r"constexpr FullVariant (?P<name>k\w+) \{(?P<body>.*?)\n\};", source, re.S):
        f = split_fields(m["body"])
        if len(f) < 9:
            raise SystemExit(f"gen-mover-table: cannot read {m['name']} in src/randomizer/core/FullVariant.cpp")
        scene = unquote(f[4])
        if scene is None:
            scene = consts.get(f[4])
        if scene is None or unquote(f[0]) is None:
            raise SystemExit(f"gen-mover-table: cannot read the key or scene of {m['name']} in "
                             f"src/randomizer/core/FullVariant.cpp")
        targets = {} if f[8] in ("{}", "") else never.get(f[8])
        if targets is None:
            raise SystemExit(f"gen-mover-table: {m['name']}'s never-targets {f[8]} not found in "
                             f"src/randomizer/core/FullVariant.cpp")
        # Fields after the never-targets (randomizer/core/FullVariant.h): sharesCrowd, partition, partitionId, location,
        # contractBrick, droppable, layerOf, droppedWhy, appends, alsoMap; trailing ones may be left out.
        layer_of = unquote(f[15]) if len(f) > 15 else None
        variants.append({
            "key": unquote(f[0]), "display": unquote(f[1]) or "", "option": unquote(f[2]) or "",
            "scene": scene.lower(), "full_name": unquote(f[6]) or "", "never": targets,
            "layer_of": layer_of or "", "appends": len(f) > 17 and f[17] == "true",
        })
    if not variants:
        raise SystemExit("gen-mover-table: no FullVariant found in src/randomizer/core/FullVariant.cpp")
    return variants


def read_lighting_bricks(root):
    """The brick names of the lighting-only options of src/randomizer/core/Variants.cpp (no check:
    fr::IsLightingOnly)."""
    source = strip_comments(open(os.path.join(root, "src/randomizer/core/Variants.cpp"), encoding="utf-8").read())
    bricks = {m["name"]: m["brick"] for m in re.finditer(r'const VariantBrick (?P<name>k\w+)\s*\{\s*"(?P<brick>\w+)"',
                                                         source)}
    lighting = set()
    found = 0
    for m in re.finditer(r"const VariantOption (?P<name>k\w+)\s*\{(?P<body>.*?)\};", source, re.S):
        f = split_fields(m["body"])
        if len(f) < 3:
            continue
        found += 1
        if len(f) > 3 and f[3] == "true":
            continue
        for ref in re.findall(r"&(k\w+)", f[1]):
            if ref not in bricks:
                raise SystemExit(f"gen-mover-table: brick {ref} of {m['name']} not found in "
                                 f"src/randomizer/core/Variants.cpp")
            lighting.add(bricks[ref].lower())
    if not found:
        raise SystemExit("gen-mover-table: no VariantOption found in src/randomizer/core/Variants.cpp")
    return lighting | RETIRED_LIGHTING_BRICKS


class Sources:
    """The full variants and lighting-only bricks, read once from the repo's C++ sources."""

    def __init__(self, root):
        self.full = read_full_variants(root)
        self.lighting_bricks = read_lighting_bricks(root)
        # The full variants' own scenes (swapping ones, not layers or appending ones) -> (names, never-targets of the
        # variant and its layers).
        self.full_scenes = {}
        for v in self.full:
            if v["appends"] or v["layer_of"]:
                continue
            names, never = self.full_scenes.setdefault(v["scene"], ([], {}))
            names.append(v["full_name"] or v["display"])
            never.update(v["never"])
        for v in self.full:
            if v["layer_of"] and v["scene"] in self.full_scenes:
                names, never = self.full_scenes[v["scene"]]
                names.append(v["full_name"] or v["display"])
                never.update(v["never"])
        # Layers: their key tags their rows (fr::MoverTableVariants); the alias's name ("the full Bad Boy") names
        # them on the roles probe line.
        self.layer_keys = {v["key"] for v in self.full if v["layer_of"]}
        self.layer_names = {v["full_name"]: v["key"] for v in self.full if v["layer_of"] and v["full_name"]}
        # Options whose pick always loads their full version's own scene (src/randomizer/core/Variants.cpp: "their
        # bricks are never appended"): an older log's census of one appended to the mild scene builds no rows.
        self.full_only_options = {v["option"] for v in self.full if v["option"] and not v["appends"]}

    def full_scene(self, scene):
        """(name, never-targets) of the full variant(s) whose own scene this is, or None."""
        found = self.full_scenes.get(scene.lower())
        return (" or ".join(found[0]), found[1]) if found else None

    def lighting_only(self, bricks):
        """The variant appended only time of day or lighting bricks (names): the normal map's crowd."""
        return bool(bricks) and all(b.lower() in self.lighting_bricks for b in bricks)


def mild_of(scene):
    """The mild scene of the same map for a showdown scene, or None."""
    m = HOT.search(scene)
    return scene[:m.start()] + f"{m['head']}_mild_{m['tail']}" if m else None


def census_length(when):
    """Seconds of play a usable census covers (its label), or None for a partial one."""
    if when == "complete":
        return COMPLETE_SECONDS
    m = WHOLE.match(when)
    return float(m["seconds"]) if m else None


def censuses(path, src):
    """(scene, load, [actor dicts], mission brick rid or None, logged as mild, variant, lighting, variant bricks,
    downs, seconds) for the longest usable census of each load in one log; load is the stamp of the load's first
    usable census (the same load in another log has the same), seconds the play it covers. Also prints why a census
    was skipped."""
    best = {}  # load -> its longest census so far
    for found in all_censuses(path, src):
        old = best.get(found[1])
        if old is None or found[-1] > old[-1]:
            best[found[1]] = found
    for found in best.values():
        if found[-1] > COMPLETE_SECONDS:
            print(f"  {os.path.basename(path)}: census of {found[0]}: the whole mission's ({found[-1]:.0f} s) counts, "
                  f"not the first {COMPLETE_SECONDS:.0f} s", file=sys.stderr)
        yield found


def all_censuses(path, src):
    """(scene, load, [actor dicts], mission brick rid or None, logged as mild, variant, lighting, variant bricks,
    downs, seconds) for each usable census (complete or whole mission) in one log; load as in censuses(); downs maps
    the repository id (lower case) of each actor taken down during the census's scene load (the whole load, also after
    the census: filled in as the log is read) to (seconds of play, "pacified" or "dead") of its first "npc down:" line;
    variant is the option's name, "" for the normal map (a lighting-only variant included: lighting then names it) or
    None for a partly loaded one; variant bricks are the resource ids the variant's bricks were logged with. Also
    prints why a census was skipped."""
    scene = None
    load = None      # the current load's first usable census's stamp
    mission = None
    mild = False
    swapped = False
    actors = []
    variant = ""     # of the current scene load
    pending = None   # (name, brick names) of a pick not confirmed yet
    applied = None   # (name, brick names) of the confirmed pick, for a restart
    legacy = False   # an older build's pick (no "appends" line): each added brick joins it
    layer = ""       # the current load's layer full variant (its key), or ""
    resources = {}   # brick name (lower case) -> resource id, of the current scene load
    downs = {}       # repo -> (seconds, kind): actors taken down during the current scene load
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.rstrip("\r\n")
            if LOAD_SCENE.match(line):
                variant, pending, applied, legacy, layer = "", None, None, False, ""
                resources, load, downs = {}, None, {}
                continue
            m = DOWN.match(line)
            if m:
                downs.setdefault(m["repo"].lower(), (float(m["seconds"]), m["kind"]))
                continue
            m = VARIANT_RESOURCE.match(line)
            if m:
                resources[m["brick"].lower()] = m["rid"]
                continue
            m = VARIANT_APPENDS.match(line)
            if m:
                pending = (m["name"], [b.strip() for b in m["bricks"].split(",")])
                continue
            m = VARIANT_ADDED.match(line)
            if m:
                if not pending and variant == "":
                    variant, applied, legacy = m["brick"], (m["brick"], [m["brick"]]), True
                elif not pending and legacy and applied:
                    applied[1].append(m["brick"])
                continue
            if VARIANT_CONFIRMED.match(line):
                if pending:
                    variant, applied, pending = pending[0], pending, None
                continue
            if VARIANT_PARTLY.match(line):
                variant, pending = None, None
                continue
            m = VARIANT_RESTART.match(line)
            if m:
                if variant and applied:
                    listed = m["bricks"].lower()
                    if not all(f"/{b.lower()}.brick" in listed for b in applied[1]):
                        variant = ""
                continue
            m = SCENE_SWAPPED.match(line)
            if m:
                variant, pending = "", None
                layer = m["key"] if m["key"] in src.layer_keys else ""
            m = PROBE.match(line)
            if m:
                scene, actors, mission, load, downs = m["scene"].lower(), [], None, None, {}
                layer = next((k for name, k in src.layer_names.items() if name in line), layer)
                continue
            if LANDSLIDE_SWAP.match(line):
                swapped = True
                variant, pending = "", None
                continue
            m = MISSION_BRICK.match(line)
            if m:
                mission = m["rid"]
                continue
            m = BEGIN.match(line)
            if m:
                if m["scene"].lower() != scene:
                    mission = None
                scene, actors = m["scene"].lower(), []
                mild = m["kind"] == "mild"
                continue
            m = ACTOR.match(line)
            if m:
                actors.append(m.groupdict())
                continue
            m = SUMMARY.match(line)
            if m:
                seconds = census_length(m["when"])
                suspicious = int(m["movers"]) == 0 and int(m["actors"]) > SUSPICIOUS_ACTORS
                if m["when"] == "complete":
                    load = None  # a load's first census: it starts the load (older logs may lack the probe line)
                if scene and seconds is not None and not suspicious and actors:
                    load = load or m["stamp"]
                    for a in actors:
                        a["whole"] = m["when"] != "complete"
                    tagged, lighting = variant, None
                    if variant and applied and src.lighting_only(applied[1]):
                        tagged, lighting = "", variant
                    if layer:
                        tagged, lighting = layer, None
                    bricks = set()
                    if tagged and applied and not layer:
                        bricks = {resources[b.lower()] for b in applied[1] if b.lower() in resources}
                    if LANDSLIDE.search(scene) and swapped and not mission:
                        yield (scene, load, actors, LANDSLIDE_MISSION_BRICK, True, tagged, lighting, bricks, downs,
                               seconds)
                    else:
                        yield scene, load, actors, mission, mild, tagged, lighting, bricks, downs, seconds
                elif scene and actors:
                    why = "suspicious (no mover)" if suspicious else m["when"]
                    print(f"  {os.path.basename(path)}: skipped {why} census of {scene}", file=sys.stderr)
                actors = []


def good(actor):
    diag, trav = float(actor["diag"]), float(actor["trav"])
    late_ok = actor["late"] is None or float(actor["late"]) >= MIN_LATE_TRAVELED
    return (int(actor["samples"]) >= MIN_SAMPLES and diag >= MIN_DIAGONAL and trav >= MIN_TRAVELED
            and trav >= MIN_WALK_RATIO * diag and int(actor["cells"]) >= MIN_CELLS and late_ok)


def keeps_moving(actor):
    """Still walking at the end of the census: late traveled at the Walker bar of its census's length."""
    bar = WALKER_MIN_LATE_WHOLE if actor.get("whole") else WALKER_MIN_LATE_COMPLETE
    return float(actor["late"]) >= bar


def tier_of(seen):
    """The row's tier over every census of the actor (GoodWalker, Walker or Stopper), or None when it is not listed.
    GoodWalker needs the good-walker bar in every census; Walker and Stopper skip the censuses with fewer than MIN_SAMPLES samples. A census
    line without late traveled (an older recorder's) cannot show that the actor kept moving: the other censuses
    decide, at least one must have it, and the actor must pass the census's mover bar in the line without it."""
    if all(good(a) for a in seen):
        return "GoodWalker"
    counted = [a for a in seen if int(a["samples"]) >= MIN_SAMPLES]
    if not counted:
        return None
    with_late = [a for a in counted if a["late"] is not None]
    if (with_late and all(keeps_moving(a) for a in with_late)
            and all(a["motion"] == "mover" for a in counted if a["late"] is None)):
        return "Walker"
    if all(a["motion"] == "mover" for a in counted):
        return "Stopper"
    return None


def c_string(text):
    return text.replace("\\", "\\\\").replace('"', '\\"')


def comment_text(text):
    return "".join(ch if 32 <= ord(ch) < 127 else "?" for ch in text)


def counts_text(counts):
    """A block's counts: "3 good walkers, 2 other walkers, 1 stoppers"."""
    return f"{counts['GoodWalker']} good walkers, {counts['Walker']} other walkers, {counts['Stopper']} stoppers"


def table_name(scene, variant):
    return f"{scene} (variant {variant})" if variant else scene


def build_scene(src, scene, variant, runs, only=None):
    """The .inc block for one scene and map variant ("" for the normal map) from its censuses
    [(log, stamp, actors, mission brick, downs)]; with only, just the rows of the actors on those bricks (resource ids),
    without the block's header (a repository id shared by two actors of a census is still left out). An actor taken
    down in a census's load (downs) is a good walker whatever was measured. Also returns the counts and the actors
    promoted for being taken down ("name (tier measured)")."""
    verdicts = defaultdict(list)  # repo -> [actor]
    shared = set()
    actor_counts = []
    downed = {}  # repo -> (seconds, kind): the earliest time it was taken down in one of the censuses' loads
    for _, _, actors, mission, downs in runs:
        for repo, down in downs.items():
            if repo not in downed or down[0] < downed[repo][0]:
                downed[repo] = down
        seen = defaultdict(int)
        for a in actors:
            if a["repo"]:
                seen[a["repo"].lower()] += 1
        shared |= {r for r, n in seen.items() if n > 1}
        actor_counts.append(len(actors))
        for a in actors:
            if a["repo"] and a["brick"] != "<not walked>" and a["brick"] != mission and (
                    only is None or a["brick"] in only):
                verdicts[a["repo"].lower()].append(a)

    full = src.full_scene(scene)
    rows = []
    promoted = []
    for repo, seen in verdicts.items():
        tier = tier_of(seen)
        if repo in shared or (tier is None and repo not in downed):
            continue
        if full and repo in full[1]:
            print(f"  {scene}: left out {full[1][repo]} ({repo}): never a target under {full[0]}",
                  file=sys.stderr)
            continue
        if repo in downed and tier != "GoodWalker":
            promoted.append(f"{seen[0]['name']} ({tier.lower() if tier else 'not a mover'})")
            tier = "GoodWalker"
        rows.append((seen[0]["name"], repo, tier, seen))
    # Good walkers first, then the other walkers, then the stoppers; by name within a tier.
    rows.sort(key=lambda r: (TIERS.index(r[2]), r[0].lower(), r[1]))
    counts = {t: sum(1 for r in rows if r[2] == t) for t in TIERS}

    out = [] if only is not None else [
        f"// scene: {table_name(scene, variant)}",
        f"// {counts_text(counts)}; {len(runs)} complete recording(s) of "
        f"{'/'.join(map(str, actor_counts))} actors"]
    for name, repo, tier, seen in rows:
        first = seen[0]
        diag = min(float(a["diag"]) for a in seen)
        trav = min(float(a["trav"]) for a in seen)
        lates = [float(a["late"]) for a in seen if a["late"] is not None]
        late = f", late {min(lates):.1f} m" if lates else ""
        cells = min(int(a["cells"]) for a in seen)
        tag = f', "{c_string(variant)}"' if variant else ""
        down = f"; taken down at {downed[repo][0]:.1f} s ({downed[repo][1]})" if repo in downed else ""
        out.append(f'{{"{c_string(scene)}", "{repo}", MoverTier::{tier}{tag}}}, // "{comment_text(name)}" '
                   f"[{first['kind']}] brick {first['brick']}: diagonal {diag:.1f} m, traveled {trav:.1f} m, "
                   f"{cells} cells{late}{down}")
    return out, counts, promoted


def row_name(line):
    m = re.search(r'// "(.*?)" \[', line)
    return m[1] if m else ""


def build_showdown_variant(src, scene, variant, normal, runs):
    """The .inc block for a variant recorded only on a showdown, for the mild scene: the normal map's row lines
    (normal: the mild scene's block) tagged with the variant, plus the showdown censuses' movers on the variant's own
    bricks (runs: [(log, stamp, actors, mission brick, downs, variant brick ids)]; one taken down is a good walker).
    Also returns the counts, the added movers ("name (tier)") and those promoted for being taken down."""
    bricks = set().union(*(r[5] for r in runs))
    added, _, promoted = build_scene(src, scene, variant, [r[:5] for r in runs], only=bricks)
    tag = f', "{c_string(variant)}"'
    rows = []  # (tier, name, repo, line)
    for line in normal:
        m = ROW.match(line)
        if m:
            tier = m["tier"] or "GoodWalker"
            rows.append((tier, row_name(line), m["repo"],
                         line.replace(f"MoverTier::{tier}}},", f"MoverTier::{tier}{tag}}},", 1)))
    normal_count = len(rows)
    have = {r[2] for r in rows}
    names = []
    for line in added:
        m = ROW.match(line)
        if m["repo"] in have:
            print(f"  {table_name(scene, variant)}: {row_name(line)} ({m['repo']}) on the variant's brick is already "
                  f"a normal row: kept once", file=sys.stderr)
            continue
        rows.append((m["tier"], row_name(line), m["repo"], line))
        names.append(f"{row_name(line)} ({m['tier']})")
    # Good walkers first, then the other walkers, then the stoppers; by name within a tier (as build_scene).
    rows.sort(key=lambda r: (TIERS.index(r[0]), r[1].lower(), r[2]))
    counts = {t: sum(1 for r in rows if r[0] == t) for t in TIERS}
    out = [f"// scene: {table_name(scene, variant)}",
           f"// {counts_text(counts)}; {SHOWDOWN_MARK}: the normal map's "
           f"{normal_count} rows plus {len(names)} movers on the variant's bricks "
           f"({', '.join(sorted(bricks)) or 'none logged'}) in {len(runs)} showdown recording(s) of "
           f"{'/'.join(str(len(r[2])) for r in runs)} actors"]
    out.extend(r[3] for r in rows)
    return out, counts, names, promoted


def kept_blocks(table_path):
    """(scene, variant) -> its lines in the existing table (kept verbatim); variant "" for the normal map."""
    blocks = {}
    if not os.path.exists(table_path):
        return blocks
    current = None
    with open(table_path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            m = HEADER.match(line)
            if m:
                current = (m["scene"], m["variant"] or "")
                blocks[current] = [line]
            elif current and line.startswith("//"):
                blocks[current].append(line)
            elif current and ROW.match(line):
                m = ROW.match(line)
                if not m["tier"]:
                    # A row from before the tiers listed good walkers only.
                    line = line.replace(f'"{m["repo"]}"}},', f'"{m["repo"]}", MoverTier::GoodWalker}},', 1)
                blocks[current].append(line)
            else:
                current = None
    return blocks


def with_hand_rows(new, old):
    """The rebuilt block new with the rows of the old block whose comment says "added by hand" (an actor the census
    cannot judge, say one that only starts walking after a cutscene) appended at the end as they were, unless new
    lists that actor at the same tier or a higher one (a hand row replaces a lower generated row; the counts line,
    of the generated rows, is redone). Returns (block, the hand rows' names)."""
    tiers = {m["repo"]: m["tier"] for m in map(ROW.match, new) if m}
    hand = [line for line in old or [] if HAND_MARK in line and (m := ROW.match(line)) and (
        m["repo"] not in tiers or TIERS.index(m["tier"] or "GoodWalker") < TIERS.index(tiers[m["repo"]] or "GoodWalker"))]
    replaced = {ROW.match(line)["repo"] for line in hand} & set(tiers)
    if replaced:
        new = [line for line in new if not ((m := ROW.match(line)) and m["repo"] in replaced)]
        counts = {t: 0 for t in TIERS}
        for m in filter(None, map(ROW.match, new)):
            counts[m["tier"] or "GoodWalker"] += 1
        new = [re.sub(r"^// \d+ good walkers, \d+ other walkers, \d+ stoppers", f"// {counts_text(counts)}", line)
               if i == 1 else line for i, line in enumerate(new)]
    return new + hand, [row_name(line) or ROW.match(line)["repo"] for line in hand]


def keep_longer(seconds_of, key, seconds):
    """Whether a census of a load (key) covering seconds of play replaces the one kept so far (from another log): the
    first one, or a longer one (a .prev.log copy or a trimmed log may end before the whole mission's census)."""
    if key in seconds_of and seconds_of[key] >= seconds:
        return False
    seconds_of[key] = seconds
    return True


HEADER_LINES = [
    "// Generated by scripts/gen-mover-table.py from NPC movement recordings (the setting",
    "// \"Record NPC movement (for mapping new variants)\", probe_roles); rerun it with new logs to add scenes and variants.",
    "// Rows: {lower-case scene path, repository id, tier[, map variant]}, by how the actor moved in every recording of",
    "// the scene: MoverTier::GoodWalker when it moved far enough to be worth hunting in every one of them (or was taken",
    "// down, knocked out or killed while the scene loaded: always a valid target); MoverTier::Walker when it kept",
    "// moving all mission, however small its area; MoverTier::Stopper when it walked somewhere and then stood.",
]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--src", default=REPO_ROOT, help="the repository whose src/randomizer/core files say which "
                        "full variants and lighting-only options exist (default: this script's)")
    parser.add_argument("--table", default=None,
                        help="the table to update (default: <src>/src/randomizer/core/MoverTable.inc)")
    parser.add_argument("logs", nargs="*")
    args = parser.parse_args(argv)
    table = args.table or os.path.join(args.src, "src", "randomizer", "core", "MoverTable.inc")
    src = Sources(args.src)

    logs = args.logs or sorted(glob.glob(os.path.join(args.src, "logs", "FreelancerRandomizer-*.log")))
    if not logs:
        print("no logs given and none in logs/", file=sys.stderr)
        return 1

    by_scene = defaultdict(dict)  # (scene, variant) -> {load: (log, load, actors, mission brick, downs)}
    # (mild scene, variant) -> {load: (log, load, actors, mission brick, downs, variant brick ids)}: showdown censuses
    showdowns = defaultdict(dict)
    seconds_of = {}  # (scene, variant, load) -> seconds of play its kept census covers
    for log in logs:
        found = []
        from_showdown = []  # variant tables a showdown census of this log goes to
        for scene, stamp, actors, mission, mild, variant, lighting, bricks, downs, seconds in censuses(log, src):
            if variant in REMOVED_VARIANTS:
                print(f"  {os.path.basename(log)}: skipped census of {scene} (map variant {variant} was removed from "
                      f"the mod)", file=sys.stderr)
                continue
            if variant in src.full_only_options:
                print(f"  {os.path.basename(log)}: skipped census of {scene} (map variant {variant} appended: it now "
                      f"always loads its full version, whose own scene has the rows)", file=sys.stderr)
                continue
            target = mild_of(scene)
            if target and variant and MILD.search(target):
                key = (target, variant)
                copy = stamp in showdowns[key]
                if keep_longer(seconds_of, (*key, stamp), seconds):
                    showdowns[key][stamp] = (log, stamp, actors, mission, downs, bricks)
                print(f"  {os.path.basename(log)}: census of {scene} (a showdown, {len(actors)} actors) with variant "
                      f"{variant}: its movers on the variant's bricks ({', '.join(sorted(bricks)) or 'none logged'}) "
                      f"go to {table_name(target, variant)} with the mild scene's normal rows, unless a mild census "
                      f"of the variant exists{'; already read from another log' if copy else ''}", file=sys.stderr)
                from_showdown.append(table_name(target, variant))
                continue
            full = src.full_scene(scene)
            if not MILD.search(scene) and not (full and mild and mission):
                print(f"  {os.path.basename(log)}: skipped census of {scene} (not a mild mission)", file=sys.stderr)
                continue
            if variant is None:
                print(f"  {os.path.basename(log)}: skipped census of {scene} (a map variant partly loaded: the brick "
                      f"list may be damaged)", file=sys.stderr)
                continue
            if full and variant not in src.layer_keys:
                variant = ""  # a full variant's own scene: its normal rows are that variant's (a layer's are tagged)
            key = (scene, variant)
            copy = stamp in by_scene[key]
            if keep_longer(seconds_of, (*key, stamp), seconds):
                by_scene[key][stamp] = (log, stamp, actors, mission, downs)
            normal = f"{lighting} (lighting only): normal map" if lighting else "none: normal map"
            found.append(f"{table_name(scene, variant or normal)} ({len(actors)} actors"
                         f"{', already read from another log' if copy else ''})")
        parts = (["complete mild census for " + "; ".join(found)] if found else []) + (
            ["complete showdown census of a variant for " + "; ".join(from_showdown)] if from_showdown else [])
        print(f"{os.path.basename(log)}: " + ("; ".join(parts) or "nothing usable"), file=sys.stderr)

    blocks = {}
    for key, block in kept_blocks(table).items():
        if key[1] in REMOVED_VARIANTS:
            continue
        # A block tagged with an option whose pick always loads its full version (Patient Zero from when it was
        # appended to mild Hokkaido): that load's scene is the full version's own, whose untagged rows are its rows,
        # so nothing looks this (scene, variant) up any more.
        if key[1] in src.full_only_options:
            print(f"dropped {table_name(*key)}: map variant {key[1]} now always loads its full version, whose own "
                  f"scene has the rows", file=sys.stderr)
            continue
        blocks[key] = block
    for key, runs in sorted((k, r) for k, r in by_scene.items() if r):
        block, counts, promoted = build_scene(src, *key, list(runs.values()))
        verb = "rebuilt" if key in blocks else "added"
        blocks[key], hand = with_hand_rows(block, blocks.get(key))
        print(f"{verb} {table_name(*key)}: {counts_text(counts)} from "
              f"{len(runs)} census(es); taken down, so good walkers: {', '.join(promoted) or 'none'}; kept rows "
              f"added by hand: {', '.join(hand) or 'none'}", file=sys.stderr)

    for key, runs in sorted(showdowns.items()):
        scene, variant = key
        if by_scene.get(key):
            print(f"showdown census(es) for {table_name(*key)} not used: a mild census of the variant was given",
                  file=sys.stderr)
            continue
        if key in blocks and not any(SHOWDOWN_MARK in line for line in blocks[key][1:2]):
            print(f"showdown census(es) for {table_name(*key)} not used: the table already has rows from a mild "
                  f"census of the variant", file=sys.stderr)
            continue
        normal = blocks.get((scene, ""), [])
        if not normal:
            print(f"  {table_name(*key)}: {scene} has no normal rows yet: only the movers on the variant's bricks",
                  file=sys.stderr)
        block, counts, names, promoted = build_showdown_variant(src, scene, variant, normal, list(runs.values()))
        verb = "rebuilt" if key in blocks else "added"
        blocks[key], hand = with_hand_rows(block, blocks.get(key))
        if hand:
            print(f"  {table_name(*key)}: kept rows added by hand: {', '.join(hand)}", file=sys.stderr)
        print(f"{verb} {table_name(*key)} from {len(runs)} showdown census(es): {counts_text(counts)} (the mild scene's normal rows plus the movers on the variant's bricks: "
              f"{', '.join(names) or 'none'}; taken down, so good walkers: {', '.join(promoted) or 'none'})",
              file=sys.stderr)

    lines = list(HEADER_LINES)
    total = 0
    good_total = 0
    for key in sorted(blocks):
        lines.append("")
        lines.extend(blocks[key])
        for line in blocks[key]:
            m = ROW.match(line)
            if m:
                total += 1
                good_total += m["tier"] == "GoodWalker"

    with open(table, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print(f"{table}: {len(blocks)} tables ({sum(1 for _, v in blocks if v)} of map variants), {total} movers "
          f"({good_total} good walkers)", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
