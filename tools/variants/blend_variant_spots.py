#!/usr/bin/env python3
"""Build src/randomizer/core/BlendVariantSpots.inc: per map variant option, which blend start spots
(src/randomizer/core/BlendSpots.inc, the "hide in plain sight" setpieces) a mission with that option may start 47 on.

For every appended option of a map that has blend spots (src/randomizer/core/Variants.cpp; a full variant that appends,
the full Gluttony and the spot fixes, with its fix brick, as the mod loads it), every spot of the map is audited on the
map's mild scene and, where the option is offered there, its showdown (hot) scene, by variant_audit.blend_option (the
variant audit's blend check: deleted, moved or scripted by the option, sealed off by its navmesh, in a hostile area
of its own, a prop on it, a new NPC near it). The two scenes hold the same setpieces under the same ids, and the table
has one verdict per (option, spot): when mild and hot disagree the run fails and writes nothing.

Every audited (option, spot) gets a row, kept or not, with why. An option with no rows gets no blend start. No rows
are written for:
  - full scene swaps (randomizer/core/FullVariant.*, a FullVariant that does not append: Landslide, The Author,
    The Icon, Marrakesh at night, The Bad Boy, Patient Zero, The Entertainer, The Mutiny): their scene is not
    Freelancer's;
  - EXCLUDED (The Reflection: the user's decision, 2026-12-02);
  - options not audited (their map's partition not confirmed, or a scene not read) and with no rows from the previous
    table: the header names each, with why.

    python3 -I tools/variants/blend_variant_spots.py --cache build-variants/cache \\
        --names third_party/zhmtools/hash_list.txt --json build-variants/json --audit build-variants/audit \\
        [--deck build-variants/deckcopy/chunk<N> ... --extract <folder>] [--map Bangkok] [--option the_source] \\
        [--rule strict|share] [--out src/randomizer/core/BlendVariantSpots.inc]

--audit: the folder of variant_audit.py's per-map --bin folders (<audit>/<map, lower case, spaces as _>), read first;
--bin: more folders of binaries; --deck: package folders a brick or navmesh found in none of those is extracted from
(into --extract, else the map's audit folder). A map or option that cannot be read is reported, and its rows are kept
from the --out file as it was (a partial run never drops them); an option counts as checked only when every scene it
is offered on was.
"""
import argparse
import os
import re
import sys
import unicodedata

sys.dont_write_bytecode = True

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "rpkg"))

import build_bricks as bb  # noqa: E402
import variant_audit as va  # noqa: E402

# The options with no blend start whatever the audit says: {option: why}.
EXCLUDED = {"reflection": "excluded by decision (2026-12-02): no blend starts under The Reflection"}
# Spots dropped by hand after in-game testing, whatever the audit says: [(option, setpiece id, why)]. The row says
# "in game drop: <why>" (and the audit's own reasons after it when it dropped the spot too), so a why starts with its
# date, not "in game".
IN_GAME_DROPS = [
    ("serial_killer", 0xf8ad76c722e1f0dc, "2026-12-02: guards spot 47 once he leaves the blend"),
]
KINDS = ("mild", "hot")
ROW = re.compile(r'^\{"(\w+)", 0x([0-9a-fA-F]+)ULL, (true|false), "((?:[^"\\]|\\.)*)"\},')
WHY_MAX = 200


def swap_options(fullv):
    """{option: FullVariant key} of the full variants that swap the scene (not appends)."""
    return {v["option"]: k for k, v in fullv.items() if v["option"] and not v["appends"]}


def plan(maps, fullv, spots, only_maps=None, only_options=None):
    """(audit, excluded): audit [(map, option, [kinds offered])] of each option of a map with blend spots, in
    Variants.cpp's order; excluded {option: why} of the options that get no rows."""
    swaps = swap_options(fullv)
    with_spots = {s["map"] for s in spots}
    audit, excluded, seen = [], {}, {}
    for map_name, scenes in maps.items():
        if map_name not in with_spots or (only_maps and map_name not in only_maps):
            continue
        for kind in KINDS:
            if kind not in scenes:
                continue
            for opt in scenes[kind][1]:
                if only_options and opt not in only_options:
                    continue
                if opt in swaps:
                    excluded[opt] = "a full scene swap (%s): not Freelancer's scene" % swaps[opt]
                    continue
                if opt in EXCLUDED:
                    excluded[opt] = EXCLUDED[opt]
                    continue
                if (map_name, opt) not in seen:
                    seen[(map_name, opt)] = []
                    audit.append((map_name, opt, seen[(map_name, opt)]))
                seen[(map_name, opt)].append(kind)
    return audit, excluded


def cxx_text(s):
    """s as the body of a C++ string literal: ASCII (accents folded, as the other generated .inc files are ASCII;
    anything else that is not printable ASCII becomes ?), quotes and backslashes escaped."""
    s = "".join(c for c in unicodedata.normalize("NFKD", s) if not unicodedata.combining(c))
    s = "".join(c if 32 <= ord(c) < 127 else "?" for c in s)
    return s.replace("\\", "\\\\").replace('"', '\\"')


def row(opt, spot_id, keep, why):
    if len(why) > WHY_MAX:
        why = why[:WHY_MAX - 3] + "..."
    return '{"%s", 0x%016xULL, %s, "%s"},' % (opt, spot_id, "true" if keep else "false", cxx_text(why))


def merge(opt, found, drops=None):
    """(rows, disagreements) of one option: found {kind: [(spot, reasons, notes)]} (every kind it was audited on).
    A spot is kept only when every kind keeps it and drops (IN_GAME_DROPS by default) does not name it with the
    option; a kind that keeps what another drops is a disagreement line."""
    by_hand = {(o, i): why for o, i, why in (IN_GAME_DROPS if drops is None else drops)}
    kinds = [k for k in KINDS if k in found]
    by_kind = {k: {s["id"]: (s, r) for s, r, _ in found[k]} for k in kinds}
    order = [s for s, _, _ in found[kinds[0]]]
    for k in kinds[1:]:
        order += [s for s, _, _ in found[k] if s["id"] not in {x["id"] for x in order}]
    rows, bad = [], []
    for s in order:
        verdicts = {k: by_kind[k][s["id"]][1] for k in kinds if s["id"] in by_kind[k]}
        keeps = {k: not r for k, r in verdicts.items()}
        if len(set(keeps.values())) > 1:
            bad.append("%s %016x %s: %s" % (opt, s["id"], s["name"], "; ".join(
                "%s %s%s" % (k, "keeps" if keeps[k] else "drops", "" if keeps[k] else " (%s)" % " | ".join(verdicts[k]))
                for k in verdicts)))
        if all(keeps.values()):
            why = "kept on %s" % " and ".join(verdicts)
        else:
            reasons = []
            for k in verdicts:
                reasons += [r for r in verdicts[k] if r not in reasons]
            why = "; ".join(reasons)
        keep = all(keeps.values())
        if (opt, s["id"]) in by_hand:
            why = "in game drop: %s%s" % (by_hand[(opt, s["id"])], "" if keep else "; " + why)
            keep = False
        rows.append(row(opt, s["id"], keep, why))
    return rows, bad


def kept(line):
    """Whether a row line keeps its spot."""
    m = ROW.match(line)
    return bool(m) and m.group(3) == "true"


def read_rows(path):
    """{option: [row line]} of an existing table."""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = ROW.match(line)
            if m:
                out.setdefault(m.group(1), []).append(line.rstrip("\n"))
    return out


NOTE = re.compile(r"^// (\w+): (.+)$")


def read_notes(path):
    """{option: note} of an existing table: the comment line above each option's rows ("Sapienza mild+hot, 4 of 4
    kept"), so a partial run keeps what an earlier run checked for the options it does not check."""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8") as f:
        lines = [line.rstrip("\n") for line in f]
    for note, nxt in zip(lines, lines[1:]):
        m, r = NOTE.match(note), ROW.match(nxt)
        if m and r and r.group(1) == m.group(1):
            out[m.group(1)] = m.group(2)
    return out


def write_table(path, table, checked, excluded, rule, unaudited=None):
    """table {option: [row line]}; checked {option: what was checked}; excluded {option: why}; unaudited {option: why}
    of the options not audited that have no rows."""
    unaudited = unaudited or {}
    lines = [
        "// Generated by tools/variants/blend_variant_spots.py (from variant_audit.py's blend check on the game's",
        "// bricks and navmeshes); do not edit. Rerun it after BlendSpots.inc, Variants.cpp or a variant's bricks",
        "// change:",
        "//   python3 -I tools/variants/blend_variant_spots.py --cache build-variants/cache",
        "//       --names third_party/zhmtools/hash_list.txt --json build-variants/json --audit build-variants/audit",
        "//       --deck build-variants/deckcopy/chunk<N> (each map's partition, chunk10 Haven, chunk0 Dubai, ...)",
        "// Rows: {map variant option (VariantOption::name), blend spot setpiece id (BlendSpots.inc), kept, why}. A",
        "// spot is kept when the option's mild scene and its showdown (where offered) both keep it (%s NPC rule)." %
        rule,
        "// An option with no rows has no blend start: full scene swaps (FullVariant without appends) and",
        "// %s." % ", ".join("%s (%s)" % kv for kv in sorted(EXCLUDED.items())),
    ]
    if unaudited:
        lines.append("// Nor do these options, not audited and with no rows kept from the previous table:")
        lines += ["// %s: no rows, not audited (%s)" % (o, why) for o, why in sorted(unaudited.items())]
    lines.append("// clang-format off")
    for opt in sorted(table):
        lines.append("")
        lines.append("// %s: %s" % (opt, checked.get(opt, "kept from the previous table (not checked this run)")))
        lines += table[opt]
    if excluded:
        lines.append("")
        lines += ["// %s: no rows, %s" % (o, why) for o, why in sorted(excluded.items())]
    lines.append("// clang-format on")
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path + ".tmp", "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    os.replace(path + ".tmp", path)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--cache", required=True, help="rpkg metadata folder")
    ap.add_argument("--names", required=True, help="hash list (hash.TYPE,path lines)")
    ap.add_argument("--json", action="append", help="folder of ResourceTool JSON (repeatable)")
    ap.add_argument("--audit", required=True, help="variant_audit.py's --bin folders' parent (one folder per map)")
    ap.add_argument("--bin", action="append", help="more folders of extracted binaries (repeatable)")
    ap.add_argument("--deck", action="append", help="package folders to extract what no folder has (repeatable)")
    ap.add_argument("--extract", help="where --deck extracts to (default: the map's audit folder)")
    ap.add_argument("--map", action="append", help="only these maps (Variants.cpp names)")
    ap.add_argument("--option", action="append", help="only these options")
    ap.add_argument("--rule", choices=va.BLEND_RULES, default="strict",
                    help="the NPC rule: strict (the default) or share (variant_audit.py BLEND_RULES)")
    ap.add_argument("--contracts", default=os.path.expanduser("~/peacock/contractdata"))
    ap.add_argument("--src", default=os.path.join(REPO, "src", "randomizer", "core"))
    ap.add_argument("--out", default=os.path.join(REPO, "src", "randomizer", "core", "BlendVariantSpots.inc"))
    ap.add_argument("--patch-level", type=int, default=4)
    ap.add_argument("--dry-run", action="store_true", help="print only, write nothing")
    args = ap.parse_args()

    maps, options, _ = va.parse_variants(args.src)
    spots = va.blend_places(args.src)
    audit, _ = plan(maps, va.full_variants(args.src), spots, args.map, args.option)
    # The options with no rows, over every map whatever --map and --option say, so a partial run keeps their lines.
    _, excluded = plan(maps, va.full_variants(args.src), spots)
    names = bb.load_names(args.names)
    bb.NAMES.update(names)
    old = read_rows(args.out)
    old_notes = read_notes(args.out)
    table, checked, disagree, unchecked = {}, {}, [], {}
    ctx = cur_map = skip_why = None
    for map_name, opt_name, kinds in audit:
        if map_name != cur_map:
            cur_map, ctx, skip_why = map_name, None, None
            chunk = va.CHUNKS.get(map_name)
            folder = os.path.join(args.audit, map_name.lower().replace(" ", "_"))
            bins = ([args.extract] if args.extract else []) + ([folder] if os.path.isdir(folder) else []) + \
                (args.bin or [])
            if chunk is None or not (bins or args.deck):
                print("=== %s: no partition or nothing to read (%s): not checked" % (map_name, folder))
                skip_why = "%s: %s" % (map_name, "partition not confirmed" if chunk is None
                                       else "no audit folder, --bin or --deck to read")
            else:
                rargs = argparse.Namespace(json=args.json or [], bin=bins or [folder], deck=args.deck,
                                           cache=args.cache, patch_level=args.patch_level, contracts=args.contracts,
                                           src=args.src, blend_rule=args.rule)
                ctx = va.Context(rargs, names)
                ctx.newest, _ = bb.gp.load_newest(args.cache, args.patch_level, (0, chunk))
                ctx.reader = va.Reader(rargs, chunk, ctx.newest)
                print("=== %s (partition %d, %d blend spots)" % (map_name, chunk, len(ctx.blend_spots(map_name))))
        if ctx is None:
            unchecked[opt_name] = skip_why
            continue
        found = {}
        for kind in kinds:
            path = maps[map_name][kind][0]
            res, lines = va.blend_option(ctx, map_name, kind, path, opt_name, options[opt_name],
                                         ctx.blend_spots(map_name), args.rule)
            for line in lines:
                print(line)
            if res is not None:
                found[kind] = res
        sys.stdout.flush()
        if set(found) != set(kinds):
            unchecked[opt_name] = "%s %s not read" % (map_name, "+".join(k for k in kinds if k not in found))
            continue
        rows, bad = merge(opt_name, found)
        disagree += bad
        table[opt_name] = rows
        checked[opt_name] = "%s %s, %d of %d kept" % (map_name, "+".join(kinds),
                                                      sum(1 for r in rows if kept(r)), len(rows))
        old.pop(opt_name, None)
    keep_old(table, old, options, swap_options(va.full_variants(args.src)))
    for opt in table:
        if opt not in checked and opt in old_notes:
            checked[opt] = old_notes[opt]
    if unchecked:
        print("NOT CHECKED (rows kept from %s when it had them): %s" % (args.out, ", ".join(unchecked)))
    unaudited = {o: why for o, why in unchecked.items() if o not in table}
    finish(args.out, table, checked, excluded, disagree, args.rule, args.dry_run, unaudited)


def keep_old(table, old, options, swaps):
    """Add to table the previous table's rows (old) of the options not checked this run, unless the option is gone
    from Variants.cpp (options), is now a full scene swap (swaps) or EXCLUDED."""
    for opt, rows in old.items():
        if opt in options and opt not in swaps and opt not in EXCLUDED:
            table.setdefault(opt, rows)


def finish(out, table, checked, excluded, disagree, rule, dry_run=False, unaudited=None):
    """Write the table, or fail (writing nothing) when mild and hot disagreed on a spot (disagree: merge's lines);
    unaudited {option: why} of the options not audited that have no rows."""
    if disagree:
        print("The mild and hot scenes disagree:")
        for line in disagree:
            print("  " + line)
        sys.exit("blend_variant_spots: %d spots kept on one scene and dropped on the other: nothing written"
                 % len(disagree))
    n = sum(len(r) for r in table.values())
    k = sum(1 for rs in table.values() for r in rs if kept(r))
    print("%d rows for %d options: %d kept, %d dropped (%s rule)" % (n, len(table), k, n - k, rule))
    if not dry_run:
        write_table(out, table, checked, excluded, rule, unaudited)
        print("wrote %s" % out)


if __name__ == "__main__":
    main()
