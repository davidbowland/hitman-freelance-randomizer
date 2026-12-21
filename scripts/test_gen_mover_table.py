#!/usr/bin/env python3
"""Self-test of gen-mover-table.py on small synthetic logs (no game data): python3 -I scripts/test_gen_mover_table.py

Checks that each census is tagged with the map variant its scene load applied, that a variant's census builds only
that variant's rows and a normal-map census only the normal rows, that a full variant's census stays on its own
scene's rows (The Mutiny's scene_grog among them, read from src/randomizer/core/FullVariant.cpp), that an NPC taken down
during a recording (an "npc down:" line of the same scene load) is a good walker unless an exclusion leaves it out, and
that rows added by hand survive a rebuild.
"""
import importlib.util
import io
import os
import sys
import tempfile

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts
import contextlib  # noqa: E402
import unittest  # noqa: E402
from unittest import mock  # noqa: E402

_SPEC = importlib.util.spec_from_file_location(
    "gen_mover_table", os.path.join(os.path.dirname(os.path.abspath(__file__)), "gen-mover-table.py"))
gen = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(gen)
REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

BERLIN = "assembly:/_pro/scenes/missions/edgy/mission_fox/scene_edgy_mild_meyer.entity"
BERLIN_BRICK = "assembly:/_pro/scenes/missions/edgy/mission_fox/mission_mild_meyer.brick"
DROP_BRICK = "assembly:/_pro/scenes/missions/edgy/mission_fox/elusive_tomorrowland.brick"
MAMBA = "assembly:/_pro/scenes/missions/coastaltown/_scene_mamba.entity"
EBOLA = "assembly:/_pro/scenes/missions/coastaltown/scene_ebola.entity"
CRAIG_REPO = "ab48a89d-e8a7-4df4-ae72-f0fccaa65e7f"
COPPERHEAD = "assembly:/_pro/scenes/missions/coastaltown/_scene_copperhead.entity"
DINO_REPO = "9c81b545-a234-46c5-9296-54f9f2a0bb6d"
SOPHIA_REPO = "005e3ab8-508c-471b-8426-53aca5c6ef4b"
MARRAKESH_NIGHT = "assembly:/_pro/scenes/missions/marrakesh/_scene_python.entity"
MANCALA = "assembly:/_pro/scenes/missions/Marrakesh/scene_spider_mild_mancala.entity"
KONG_REPO = "23415c1d-6ee8-41a8-9975-523f3eede581"
MENDOLA_REPO = "4d0953f0-7f19-4130-abae-610a8f5dddca"
FLU = "assembly:/_pro/scenes/missions/hokkaido/_scene_flu.entity"
CAGE_REPO = "3798fcf3-4e33-40db-a8a2-c160a3ec55bf"
LIEBLEID_REPO = "01822ba2-7b3b-4bbd-a9f3-cf8006ba945a"
BINGO = "assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity"
BINGO_BRICK = "assembly:/_pro/scenes/missions/coastaltown/mission_mild_bingo.brick"
SHOGI = "assembly:/_pro/scenes/missions/hokkaido/scene_snowcrane_mild_shogi.entity"
SHOGI_BRICK = "assembly:/_pro/scenes/missions/hokkaido/mission_mild_shogi.brick"
GROG = "assembly:/_pro/scenes/missions/rocky/scene_grog.entity"
POKER = "assembly:/_pro/scenes/missions/rocky/scene_rocky_mild_poker.entity"
ZUI_REPO = "50751716-3fe4-4a60-8c05-5b70aefb1e69"
NORMAL_REPO = "11111111-1111-1111-1111-111111111111"
DROP_REPO = "22222222-2222-2222-2222-222222222222"
OLD_ROW = '{"' + BERLIN + '", "33333333-3333-3333-3333-333333333333", MoverTier::GoodWalker}, // "Kept" kept as it is'

_clock = [0]


def stamped(text):
    _clock[0] += 1
    return f"[2026-11-08 23:{_clock[0] // 60:02d}:{_clock[0] % 60:02d}.000] {text}"


def load(scene, mission=True):
    return [stamped(f'load scene {scene} (type "evergreen", 1 additional bricks): '
                    f'{"Freelancer mission" if mission else "not a Freelancer mission"}')]


def drop_applied():
    return [stamped("variant: Berlin mild: chances [the_drop 0%, liability 0%, none 100%]; seed 1 (persisted) rolls "
                    "6561 of 10000: none; variant_force picks the_drop"),
            stamped("variant: the_drop appends 1 brick: elusive_tomorrowland"),
            stamped(f"variant: bricks before: [{BERLIN_BRICK}]"),
            stamped("variant: elusive_tomorrowland: to add"),
            stamped(f"variant: added {DROP_BRICK}"),
            stamped(f"variant: bricks after: [{BERLIN_BRICK}, {DROP_BRICK}]")]


def applied(name, folder, bricks, before):
    """A pick of option name appending bricks (names, in folder), confirmed."""
    paths = [f"assembly:/_pro/scenes/missions/{folder}/{b}.brick" for b in bricks]
    return ([stamped(f"variant: {name} appends {len(bricks)} brick{'s' if len(bricks) > 1 else ''}: "
                     f"{', '.join(bricks)}"),
             stamped(f"variant: bricks before: [{before}]")]
            + [stamped(f"variant: added {p}") for p in paths]
            + [stamped(f"variant: bricks after: [{', '.join([before] + paths)}]")])


def legacy_applied(folder, bricks, before):
    """An older build's pick: no "appends" line, each added brick logged."""
    paths = [f"assembly:/_pro/scenes/missions/{folder}/{b}.brick" for b in bricks]
    return ([stamped("variant: Hokkaido mild: options [none, tod_flu]; seed 1 (generated) picks tod_flu (#2 of 2)"),
             stamped(f"variant: bricks before: [{before}]")]
            + [stamped(f"variant: added {p}") for p in paths]
            + [stamped(f"variant: bricks after: [{', '.join([before] + paths)}]")])


def census(scene, repo, name="Walker", after_probe=()):
    return [stamped(f"roles probe: {scene} (mild mission), from eLoading_AssetsLoaded"), *after_probe,
            stamped(f"roles census begin (complete): {scene} (mild mission)"),
            stamped(f'roles census: "{name}" 35503eb8cb258912 [eAT_Civilian] outfit '
                    "6e84215c-28b7-44b2-9d15-83e9be490965 brick 0077E0D59EFFE1AD mover: 37 samples from 0 s (0 skipped "
                    "as dirty), travelled 120.0 m, max displacement 30.0 m, diagonal 30.0 m, 20 cells, late travelled "
                    f"30.0 m, moving 0 of 36 behaviour samples (0%); repo {repo}"),
            stamped("roles census summary (complete): 1 actors over 37 samples: 1 movers, 0 stationary")]


def actor_line(repo, name="Walker", moving=True):
    """One per-actor census line: a good walker, or an actor standing still."""
    if moving:
        stats = ("mover: 37 samples from 0 s (0 skipped as dirty), travelled 120.0 m, max displacement 30.0 m, "
                 "diagonal 30.0 m, 20 cells, late travelled 30.0 m")
    else:
        stats = ("stationary: 37 samples from 0 s (0 skipped as dirty), travelled 1.0 m, max displacement 0.5 m, "
                 "diagonal 0.5 m, 1 cells, late travelled 0.0 m")
    return stamped(f'roles census: "{name}" 35503eb8cb258912 [eAT_Civilian] outfit '
                   f"6e84215c-28b7-44b2-9d15-83e9be490965 brick 0077E0D59EFFE1AD {stats}, moving 0 of 36 behaviour "
                   f"samples (0%); repo {repo}")


def stats_line(repo, motion, samples, traveled, diagonal, cells, late, name="Walker"):
    """One per-actor census line with the given figures; late None: an older recorder's line without it."""
    late_text = "" if late is None else f", late travelled {late:.1f} m"
    return stamped(f'roles census: "{name}" 35503eb8cb258912 [eAT_Civilian] outfit '
                   f"6e84215c-28b7-44b2-9d15-83e9be490965 brick 0077E0D59EFFE1AD {motion}: {samples} samples from 0 s "
                   f"(0 skipped as dirty), travelled {traveled:.1f} m, max displacement {diagonal:.1f} m, diagonal "
                   f"{diagonal:.1f} m, {cells} cells{late_text}, moving 0 of 36 behaviour samples (0%); repo {repo}")


def later_census(scene, when, *actors):
    """A census after the probe line: when is its label, actors its per-actor lines."""
    return [stamped(f"roles census begin ({when}): {scene} (mild mission)"), *actors,
            stamped(f"roles census summary ({when}): {len(actors)} actors over 37 samples: "
                    f"{sum(' mover: ' in a for a in actors)} movers, 0 stationary")]


class GenMoverTableTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.table = os.path.join(self.dir.name, "MoverTable.inc")
        with open(self.table, "w", encoding="utf-8") as f:
            f.write(f"// header\n\n// scene: {BERLIN}\n// 1 good walkers, 0 other walkers, 0 stoppers; old census\n{OLD_ROW}\n")

    def write_log(self, name, lines):
        path = os.path.join(self.dir.name, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        return path

    def run_gen(self, *logs):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(gen.main(["--src", REPO, "--table", self.table, *logs]), 0)
        with open(self.table, encoding="utf-8") as f:
            return f.read(), err.getvalue()

    def test_variant_census_builds_only_variant_rows(self):
        log = self.write_log("FreelancerRandomizer-1.log", load(BERLIN) + drop_applied() + census(BERLIN, DROP_REPO))
        table, err = self.run_gen(log)
        self.assertIn(f"// scene: {BERLIN} (variant the_drop)", table)
        self.assertIn(f'{{"{BERLIN}", "{DROP_REPO}", MoverTier::GoodWalker, "the_drop"}},', table)
        # The normal map's rows are untouched: no census of the normal map was given.
        self.assertIn(OLD_ROW, table)
        self.assertNotIn(f'"{DROP_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn("variant the_drop", err)

    def test_normal_and_variant_censuses_never_merge(self):
        log = self.write_log("FreelancerRandomizer-2.log",
                             load(BERLIN) + drop_applied() + census(BERLIN, DROP_REPO)
                             + load(BERLIN) + census(BERLIN, NORMAL_REPO))
        table, _ = self.run_gen(log)
        normal = f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},'
        drop = f'{{"{BERLIN}", "{DROP_REPO}", MoverTier::GoodWalker, "the_drop"}},'
        self.assertIn(normal, table)
        self.assertIn(drop, table)
        self.assertNotIn(OLD_ROW, table)  # the normal map was rebuilt from its own census
        self.assertNotIn(f'"{NORMAL_REPO}", MoverTier::GoodWalker, "the_drop"', table)
        self.assertNotIn(f'"{DROP_REPO}", MoverTier::GoodWalker}},', table)
        # Kept blocks read back: a rerun with no new census of the variant keeps its rows.
        log2 = self.write_log("FreelancerRandomizer-3.log", load(BERLIN) + census(BERLIN, NORMAL_REPO))
        again, _ = self.run_gen(log2)
        self.assertIn(drop, again)
        self.assertIn(normal, again)

    def test_restart_keeps_the_variant(self):
        log = self.write_log("FreelancerRandomizer-4.log",
                             load(BERLIN) + drop_applied()
                             + [stamped(f"load without LoadScene (a restart, so far): {BERLIN} (type \"evergreen\"): "
                                        "Freelancer mission"),
                                stamped(f"variant: restart: bricks [{BERLIN_BRICK}, {DROP_BRICK}]")]
                             + census(BERLIN, DROP_REPO))
        table, _ = self.run_gen(log)
        self.assertIn(f'"{DROP_REPO}", MoverTier::GoodWalker, "the_drop"}},', table)

    def test_skipped_variant_counts_as_normal_map(self):
        lines = load(BERLIN) + drop_applied()[:4] + [
            stamped("variant: the_drop: elusive_tomorrowland: not in any chunk; skipped (none of the_drop's bricks "
                    "added)")] + census(BERLIN, NORMAL_REPO)
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-5.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn("(variant", table)

    def test_removed_variant_builds_no_rows_and_its_block_is_dropped(self):
        # colorado_day and the_vector were removed from the mod: an older census with one loaded builds nothing, and
        # a table block of it goes. Shown with the_drop standing in for a removed variant.
        log = self.write_log("FreelancerRandomizer-60.log", load(BERLIN) + drop_applied() + census(BERLIN, DROP_REPO))
        table, _ = self.run_gen(log)
        self.assertIn("(variant the_drop)", table)
        with mock.patch.object(gen, "REMOVED_VARIANTS", {"the_drop"}):
            again, err = self.run_gen(log)
        self.assertNotIn("the_drop", again)
        self.assertIn(OLD_ROW, again)  # the normal map's rows stay
        self.assertIn("map variant the_drop was removed", err)

    def test_partly_loaded_variant_is_skipped(self):
        lines = load(BERLIN) + drop_applied()[:4] + [
            stamped(f"variant: appending {DROP_BRICK}: fault; the brick list may be damaged; 0 of 1 bricks added")
        ] + census(BERLIN, NORMAL_REPO)
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-6.log", lines))
        self.assertIn(OLD_ROW, table)
        self.assertNotIn(NORMAL_REPO, table)
        self.assertIn("partly loaded", err)

    def test_full_landslide_stays_on_its_own_normal_rows(self):
        lines = load("assembly:/_pro/scenes/missions/coastaltown/scene_costaltown_mild_bingo.entity") + [
            stamped("variant: landslide appends 7 bricks: lighting_mamba, tod_summer_morning_clear"),
            stamped(f"landslide: full version: scene now {MAMBA}; bricks "
                    "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_landslide.brick] (the contract's "
                    "were [])"),
        ] + census(MAMBA, NORMAL_REPO, after_probe=[stamped(
            "roles pool: mission brick assembly:/x/fr_mission_mild_landslide.brick 00F48FAD6DC84140: loaded")])
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-7.log", lines))
        self.assertIn(f'{{"{MAMBA}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn("(variant", table)

    def test_full_author_gets_its_own_scene_rows_without_craig_black(self):
        # The full Author's census is of scene_ebola as loaded: its own normal rows (the mod uses mild Sapienza's
        # until they exist), never mild Sapienza's; Craig Black, its never-target, is left out.
        swap = [stamped("variant: tod_ebola_night appends 1 brick: tod_ebola_night"),
                stamped(f"author: full version: scene now {EBOLA}; bricks "
                        "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_author.brick] (the contract's "
                        "were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_author.brick 009877248AF5209E: "
                         "loaded")]
        lines = (load(BINGO) + swap + census(EBOLA, NORMAL_REPO, after_probe=brick)
                 + load(BINGO) + swap + census(EBOLA, CRAIG_REPO, name="Craig Black", after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-10.log", lines))
        self.assertIn(f"// scene: {EBOLA}\n", table)
        self.assertIn(f'{{"{EBOLA}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(CRAIG_REPO, table)
        self.assertNotIn(f'{{"{BINGO}", "{NORMAL_REPO}"', table)
        self.assertNotIn("(variant", table)
        self.assertIn("never a target under the full Author", err)

    def test_full_icon_gets_its_own_scene_rows_without_dino_or_sophia(self):
        # The full Icon's census is of _scene_copperhead as loaded (the census key): its own normal rows, not mild
        # Sapienza's and not lighting_copperhead's (the pick that swapped it in); its never-targets are left out.
        swap = [stamped("variant: lighting_copperhead appends 2 bricks: tod_summer_night_clear, lighting_copperhead"),
                stamped(f"icon: full version: scene now {COPPERHEAD}; bricks "
                        "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_icon.brick] (the contract's "
                        "were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_icon.brick 0038F3EA6201210D: loaded")]
        lines = (load(BINGO) + swap + census(COPPERHEAD, NORMAL_REPO, after_probe=brick)
                 + load(BINGO) + swap + census(COPPERHEAD, DINO_REPO, name="Dino Bosco", after_probe=brick)
                 + load(BINGO) + swap + census(COPPERHEAD, SOPHIA_REPO, name="Sophia Wilde", after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-12.log", lines))
        self.assertIn(f"// scene: {COPPERHEAD}\n", table)
        self.assertIn(f'{{"{COPPERHEAD}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(DINO_REPO, table)
        self.assertNotIn(SOPHIA_REPO, table)
        self.assertNotIn(f'{{"{BINGO}", "{NORMAL_REPO}"', table)
        self.assertNotIn("(variant", table)
        self.assertIn("never a target under the full Icon", err)

    def test_full_bad_boy_gets_its_own_tagged_rows_without_argus(self):
        # The full Bad Boy loads the full Icon's scene with mission_caipirinha appended: its census builds
        # _scene_copperhead rows of its own, tagged with its key ("badboy", not the_bad_boy's lighting-only option),
        # never the Icon's untagged rows; Bartholomew Argus is left out.
        swap = [stamped("variant: the_bad_boy appends 2 bricks: tod_summer_night_clear, lighting_copperhead"),
                stamped(f"badboy: full version: scene now {COPPERHEAD}; bricks "
                        "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_icon.brick, "
                        "assembly:/_pro/scenes/missions/coastaltown/mission_caipirinha.brick] (the contract's "
                        "were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_icon.brick 0038F3EA6201210D: loaded")]
        argus = "ab3fe438-acd0-49a4-a0f4-690c86a10324"
        lines = (load(BINGO) + swap + census(COPPERHEAD, NORMAL_REPO, after_probe=brick)
                 + load(BINGO) + swap + census(COPPERHEAD, argus, name="Bartholomew Argus", after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-14.log", lines))
        self.assertIn(f"// scene: {COPPERHEAD} (variant badboy)\n", table)
        self.assertIn(f'{{"{COPPERHEAD}", "{NORMAL_REPO}", MoverTier::GoodWalker, "badboy"}},', table)
        self.assertNotIn(f'{{"{COPPERHEAD}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(f"// scene: {COPPERHEAD}\n", table)
        self.assertNotIn(argus, table)
        self.assertNotIn("the_bad_boy", table)
        self.assertIn("never a target under the full Icon or the full Bad Boy", err)

    def test_full_icon_and_bad_boy_keep_apart(self):
        # One log with a full Icon load and a full Bad Boy load: the Icon's census builds the untagged rows, the Bad
        # Boy's the "badboy" rows; an actor only the Bad Boy's census saw never reaches the Icon's rows. A Bad Boy
        # load whose swap line is missing is still named by its roles probe line (the scene alias's name).
        icon = [stamped("variant: lighting_copperhead appends 2 bricks: tod_summer_night_clear, lighting_copperhead"),
                stamped(f"icon: full version: scene now {COPPERHEAD}; bricks "
                        "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_icon.brick] (the contract's "
                        "were [])")]
        badboy = [stamped("variant: the_bad_boy appends 2 bricks: tod_summer_night_clear, lighting_copperhead"),
                  stamped(f"badboy: full version: scene now {COPPERHEAD}; bricks "
                          "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_icon.brick, "
                          "assembly:/_pro/scenes/missions/coastaltown/mission_caipirinha.brick] (the contract's "
                          "were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_icon.brick 0038F3EA6201210D: loaded")]
        lines = (load(BINGO) + icon + census(COPPERHEAD, NORMAL_REPO, after_probe=brick)
                 + load(BINGO) + badboy + census(COPPERHEAD, DROP_REPO, name="Glen Matlock", after_probe=brick))
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-17.log", lines))
        self.assertIn(f'{{"{COPPERHEAD}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn(f'{{"{COPPERHEAD}", "{DROP_REPO}", MoverTier::GoodWalker, "badboy"}},', table)
        self.assertNotIn(f'{{"{COPPERHEAD}", "{DROP_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(f'{{"{COPPERHEAD}", "{NORMAL_REPO}", MoverTier::GoodWalker, "badboy"}},', table)

        # No swap line (a trimmed log): the probe line's "the full Bad Boy" tags it.
        probe = stamped(f"roles probe: {COPPERHEAD} (mild mission; the full Bad Boy, counted as {BINGO}), from "
                        "eLoading_AssetsLoaded")
        lines = load(BINGO) + [probe] + census(COPPERHEAD, DROP_REPO, name="Glen Matlock", after_probe=brick)
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-18.log", lines))
        self.assertIn(f'{{"{COPPERHEAD}", "{DROP_REPO}", MoverTier::GoodWalker, "badboy"}},', table)

    def test_full_marrakesh_night_gets_its_own_scene_rows_without_kong_or_mendola(self):
        # The full Marrakesh night's census (an older log: its option, marrakesh_night, was removed) is of Marrakesh's
        # _scene_python as loaded (the census key): its own normal rows, not mild Marrakesh's and not
        # marrakesh_night's (the pick that swapped it in); A House Built on Sand's
        # two targets are left out.
        swap = [stamped("variant: marrakesh_night appends 1 brick: tod_summer_night_clear"),
                stamped(f"marrakesh: full version: scene now {MARRAKESH_NIGHT}; bricks "
                        "[assembly:/_pro/scenes/missions/marrakesh/fr_mission_mild_marrakesh_night.brick] (the "
                        "contract's were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_marrakesh_night.brick "
                         "00E30A5A924F6813: loaded")]
        lines = (load(MANCALA) + swap + census(MARRAKESH_NIGHT, NORMAL_REPO, after_probe=brick)
                 + load(MANCALA) + swap + census(MARRAKESH_NIGHT, KONG_REPO, name="Kong Tuo-Kwang", after_probe=brick)
                 + load(MANCALA) + swap + census(MARRAKESH_NIGHT, MENDOLA_REPO, name="Matthieu Mendola",
                                                 after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-13.log", lines))
        self.assertIn(f"// scene: {MARRAKESH_NIGHT}\n", table)
        self.assertIn(f'{{"{MARRAKESH_NIGHT}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(KONG_REPO, table)
        self.assertNotIn(MENDOLA_REPO, table)
        self.assertNotIn(f'{{"{MANCALA}", "{NORMAL_REPO}"', table)
        self.assertNotIn("(variant", table)
        self.assertIn("never a target under the full Marrakesh night", err)

    def test_full_entertainer_gets_its_own_tagged_rows_without_its_target(self):
        # The full Entertainer loads the full Marrakesh night's scene with mission_marrakesh_maitai appended: its
        # census builds _scene_python rows tagged "entertainer" (not the night's untagged rows, nor the_entertainer's),
        # without The Entertainer's target (nor the night's two).
        swap = [stamped("variant: the_entertainer appends 1 brick: tod_summer_night_clear"),
                stamped(f"entertainer: full version: scene now {MARRAKESH_NIGHT}; bricks "
                        "[assembly:/_pro/scenes/missions/marrakesh/fr_mission_mild_marrakesh_night.brick, "
                        "assembly:/_pro/scenes/missions/marrakesh/mission_marrakesh_maitai.brick] (the contract's "
                        "were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_marrakesh_night.brick "
                         "00E30A5A924F6813: loaded")]
        target = "e63259c4-1a82-4299-9633-6ac54991e1e9"
        lines = (load(MANCALA) + swap + census(MARRAKESH_NIGHT, NORMAL_REPO, after_probe=brick)
                 + load(MANCALA) + swap + census(MARRAKESH_NIGHT, target, name="Philip Giggles", after_probe=brick)
                 + load(MANCALA) + swap + census(MARRAKESH_NIGHT, KONG_REPO, name="Kong Tuo-Kwang", after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-16.log", lines))
        self.assertIn(f'{{"{MARRAKESH_NIGHT}", "{NORMAL_REPO}", MoverTier::GoodWalker, "entertainer"}},', table)
        self.assertNotIn(f'{{"{MARRAKESH_NIGHT}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(target, table)
        self.assertNotIn(KONG_REPO, table)
        self.assertNotIn("the_entertainer", table)
        self.assertIn("never a target under the full Marrakesh night or the full Entertainer", err)

    def test_full_patient_zero_gets_its_own_scene_rows_without_cage_or_liebleid(self):
        # The full Patient Zero's census is of Hokkaido's _scene_flu as loaded (the census key): its own normal rows,
        # not mild Hokkaido's and not patient_zero's (the pick that swapped it in); its two story targets are left out.
        swap = [stamped("variant: patient_zero appends 3 bricks: tod_flu, gfx_flu, ea_flu"),
                stamped(f"patientzero: full version: scene now {FLU}; bricks "
                        "[assembly:/_pro/scenes/missions/hokkaido/fr_mission_mild_patientzero.brick] (the "
                        "contract's were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_patientzero.brick "
                         "00D2065FDB6203F1: loaded")]
        lines = (load(SHOGI) + swap + census(FLU, NORMAL_REPO, after_probe=brick)
                 + load(SHOGI) + swap + census(FLU, CAGE_REPO, name="Owen Cage", after_probe=brick)
                 + load(SHOGI) + swap + census(FLU, LIEBLEID_REPO, name="Klaus Liebleid", after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-15.log", lines))
        self.assertIn(f"// scene: {FLU}\n", table)
        self.assertIn(f'{{"{FLU}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(CAGE_REPO, table)
        self.assertNotIn(LIEBLEID_REPO, table)
        self.assertNotIn(f'{{"{SHOGI}", "{NORMAL_REPO}"', table)
        self.assertNotIn("(variant", table)
        self.assertIn("never a target under the full Patient Zero", err)

    def test_full_author_census_without_its_mission_brick_is_skipped(self):
        lines = load(BINGO) + census(EBOLA, NORMAL_REPO)
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-11.log", lines))
        self.assertNotIn(EBOLA, table)
        self.assertIn("not a mild mission", err)

    def test_lighting_only_variant_builds_the_normal_rows(self):
        # The Icon's lighting and the Night change no NPC: their censuses are the normal map's.
        log = self.write_log("FreelancerRandomizer-8.log",
                             load(BINGO) + applied("lighting_copperhead", "coastaltown",
                                                   ["tod_summer_night_clear", "lighting_copperhead"], BINGO_BRICK)
                             + census(BINGO, NORMAL_REPO)
                             + load(BINGO) + applied("tod_ebola_night", "coastaltown", ["tod_ebola_night"],
                                                     BINGO_BRICK)
                             + census(BINGO, NORMAL_REPO))
        table, err = self.run_gen(log)
        self.assertIn(f"// scene: {BINGO}\n// 1 good walkers, 0 other walkers, 0 stoppers; 2 complete recording(s)", table)
        self.assertIn(f'{{"{BINGO}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn("(variant", table)
        self.assertIn("lighting only", err)

    def test_heavy_variant_never_builds_the_normal_rows(self):
        # A story option (The Guru) on the same scene: its own rows, never the normal map's.
        log = self.write_log("FreelancerRandomizer-9.log",
                             load(BINGO) + applied("the_guru", "coastaltown", ["elusive_guru"], BINGO_BRICK)
                             + census(BINGO, DROP_REPO)
                             + load(BINGO) + applied("lighting_copperhead", "coastaltown",
                                                     ["tod_summer_night_clear", "lighting_copperhead"], BINGO_BRICK)
                             + census(BINGO, NORMAL_REPO))
        table, _ = self.run_gen(log)
        self.assertIn(f'{{"{BINGO}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn(f'{{"{BINGO}", "{DROP_REPO}", MoverTier::GoodWalker, "the_guru"}},', table)
        self.assertNotIn(f'"{DROP_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn('"lighting_copperhead"}', table)

    def test_older_build_lighting_brick_is_the_normal_map(self):
        # The retired tod_flu option (an older build: no "appends" line) added tod_flu alone: the normal map.
        log = self.write_log("FreelancerRandomizer-10.log",
                             load(SHOGI) + legacy_applied("hokkaido", ["tod_flu"], SHOGI_BRICK)
                             + census(SHOGI, NORMAL_REPO))
        table, _ = self.run_gen(log)
        self.assertIn(f'{{"{SHOGI}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn("(variant", table)

    def test_older_build_heavy_brick_is_a_variant(self):
        # An older build that added a lighting brick and a dressing one: every added brick counts, not the first.
        log = self.write_log("FreelancerRandomizer-11.log",
                             load(SHOGI) + legacy_applied("hokkaido", ["tod_flu", "ea_flu"], SHOGI_BRICK)
                             + census(SHOGI, DROP_REPO))
        table, _ = self.run_gen(log)
        self.assertIn(f'{{"{SHOGI}", "{DROP_REPO}", MoverTier::GoodWalker, "tod_flu"}},', table)
        self.assertNotIn(f'"{DROP_REPO}", MoverTier::GoodWalker}},', table)

    def late_mover_load(self):
        """A load whose actor stood for the first 3 minutes, then walked (a cutscene at 2:50)."""
        return (load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1]
                + later_census(BERLIN, "complete", actor_line(NORMAL_REPO, moving=False))
                + later_census(BERLIN, "whole mission, 360 s so far", actor_line(NORMAL_REPO, moving=False))
                + later_census(BERLIN, "whole mission, 540 s so far", actor_line(NORMAL_REPO))
                + later_census(BERLIN, "whole mission, 611 s", actor_line(NORMAL_REPO)))

    def test_whole_mission_census_wins_over_the_first_3_minutes(self):
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-20.log", self.late_mover_load()))
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn("1 complete recording(s)", table)  # one load: its longest census only
        self.assertNotIn(OLD_ROW, table)
        self.assertIn("the whole mission's (611 s) counts", err)

    def test_longest_census_counts_even_when_the_actor_then_stands(self):
        # Walked in the first 3 minutes, then stood for the rest of a long mission: the whole mission's verdict.
        lines = (load(BERLIN) + census(BERLIN, NORMAL_REPO)
                 + later_census(BERLIN, "whole mission, 900 s", actor_line(NORMAL_REPO, moving=False)))
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-21.log", lines))
        self.assertNotIn(NORMAL_REPO, table)

    def test_forced_quit_keeps_the_last_whole_mission_census_so_far(self):
        lines = self.late_mover_load()[:-3]  # no final census: the game crashed at 9 minutes
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-22.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn("the whole mission's (540 s) counts", err)

    def test_same_load_in_two_logs_counts_once_with_the_longer_census(self):
        whole = self.late_mover_load()
        trimmed = whole[:-9]  # a copy that ends after the complete census
        first = self.write_log("FreelancerRandomizer-23.prev.log", trimmed)
        second = self.write_log("FreelancerRandomizer-23.log", whole)
        for logs in ((first, second), (second, first)):
            table, _ = self.run_gen(*logs)
            self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
            self.assertIn("1 complete recording(s)", table)

    def test_two_loads_each_count_with_their_own_longest_census(self):
        lines = (self.late_mover_load()
                 + load(BERLIN) + census(BERLIN, NORMAL_REPO)
                 + later_census(BERLIN, "whole mission, 400 s", actor_line(NORMAL_REPO)))
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-24.log", lines))
        self.assertIn("2 complete recording(s)", table)
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)

    def test_partial_census_is_still_skipped(self):
        lines = load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1] + later_census(
            BERLIN, "partial at 95 s", actor_line(NORMAL_REPO))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-25.log", lines))
        self.assertNotIn(NORMAL_REPO, table)
        self.assertIn("skipped partial at 95 s census", err)

    def test_suspicious_whole_mission_census_falls_back_to_the_complete_one(self):
        still = [actor_line(f"{i:08d}-1111-1111-1111-111111111111", moving=False) for i in range(51)]
        lines = load(BERLIN) + census(BERLIN, NORMAL_REPO) + later_census(BERLIN, "whole mission, 700 s", *still)
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-26.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn("skipped suspicious (no mover) census", err)

    def test_taken_down_actor_is_a_good_walker(self):
        # Knocked out at 54.6 s: the census stops counting his positions, so he looks stationary; still a target.
        lines = (load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1]
                 + [npc_down(DROP_REPO, "pacified", 54.6, name="L'jaaz Latif"),
                    npc_down(DROP_REPO, "dead", 54.6, name="L'jaaz Latif")]
                 + later_census(BERLIN, "complete", actor_line(NORMAL_REPO),
                                actor_line(DROP_REPO, name="L'jaaz Latif", moving=False)))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-27.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{DROP_REPO}", MoverTier::GoodWalker}}, // "L\'jaaz Latif"', table)
        self.assertIn("taken down at 54.6 s (pacified)", table)
        self.assertIn("// 2 good walkers, 0 other walkers, 0 stoppers", table)
        self.assertIn("taken down, so good walkers: L'jaaz Latif (not a mover)", err)
        # The walker was not taken down: no mark on his row.
        normal = next(line for line in table.splitlines() if NORMAL_REPO in line)
        self.assertNotIn("taken down", normal)

    def test_taken_down_after_the_census_still_counts(self):
        # Killed after the 3-minute census, in the same load (an older log with no whole-mission census).
        lines = (load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1]
                 + later_census(BERLIN, "complete", actor_line(DROP_REPO, moving=False))
                 + [npc_down(DROP_REPO, "dead", 250.0)])
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-28.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{DROP_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn("taken down at 250.0 s (dead)", table)

    def test_taken_down_in_another_load_does_not_count(self):
        # A knockout in the next load (no census there) says nothing about the first load's census.
        lines = (load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1]
                 + later_census(BERLIN, "complete", actor_line(NORMAL_REPO), actor_line(DROP_REPO, moving=False))
                 + load(BERLIN) + [stamped(f"roles probe: {BERLIN} (mild mission), from eLoading_AssetsLoaded"),
                                   npc_down(DROP_REPO, "pacified", 20.0)])
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-29.log", lines))
        self.assertNotIn(DROP_REPO, table)

    def test_taken_down_keeps_the_exclusions(self):
        # Under the full Icon, Dino Bosco is never a target, knocked out or not; nor is an actor in the mission brick
        # (a dedicated target).
        swap = [stamped("variant: lighting_copperhead appends 2 bricks: tod_summer_night_clear, lighting_copperhead"),
                stamped(f"icon: full version: scene now {COPPERHEAD}; bricks "
                        "[assembly:/_pro/scenes/missions/coastaltown/fr_mission_mild_icon.brick] (the contract's "
                        "were [])")]
        icon = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_icon.brick 0038F3EA6201210D: loaded")]
        lines = (load(BINGO) + swap + census(COPPERHEAD, DINO_REPO, name="Dino Bosco", after_probe=icon)
                 + [npc_down(DINO_REPO, "pacified", 30.0, name="Dino Bosco")])
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-30.log", lines))
        self.assertNotIn(DINO_REPO, table)
        self.assertIn("never a target under the full Icon", err)
        # The census actor's own brick as the mission brick: a dedicated target.
        own = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_icon.brick 0077E0D59EFFE1AD: loaded")]
        lines = (load(BINGO) + swap + census(COPPERHEAD, NORMAL_REPO, after_probe=own)
                 + [npc_down(NORMAL_REPO, "dead", 30.0)])
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-32.log", lines))
        self.assertNotIn(NORMAL_REPO, table)

    def test_taken_down_on_a_variant_promotes_the_variant_row(self):
        lines = (load(BERLIN) + drop_applied() + census(BERLIN, NORMAL_REPO)[:1]
                 + [npc_down(DROP_REPO, "pacified", 10.0)]
                 + later_census(BERLIN, "complete", actor_line(NORMAL_REPO), actor_line(DROP_REPO, moving=False)))
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-31.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{DROP_REPO}", MoverTier::GoodWalker, "the_drop"}},', table)
        self.assertIn(OLD_ROW, table)  # the normal map's rows untouched

    def test_option_with_a_full_version_appended_builds_no_rows(self):
        # An older build appended Landslide's bricks to mild Sapienza; today a pick always loads the full version's
        # own scene (_scene_mamba), so such a census builds nothing.
        log = self.write_log("FreelancerRandomizer-40.log",
                             load(BINGO) + applied("landslide", "coastaltown",
                                                   ["lighting_mamba", "tod_summer_morning_clear",
                                                    "dressing_beach_mamba"], BINGO_BRICK)
                             + census(BINGO, DROP_REPO))
        table, err = self.run_gen(log)
        self.assertNotIn(DROP_REPO, table)
        self.assertNotIn("(variant landslide)", table)
        self.assertIn("always loads its full version", err)

    def test_carried_over_block_of_an_option_with_a_full_version_is_dropped(self):
        # A table from when Patient Zero was appended to mild Hokkaido: its tagged block on the normal scene is never
        # looked up now (a pick loads _scene_flu), so a rerun drops it and keeps every other block as it was.
        stale = f'{{"{SHOGI}", "{DROP_REPO}", MoverTier::GoodWalker, "patient_zero"}}, // "Stale" old overlay census'
        shogi = f'{{"{SHOGI}", "{NORMAL_REPO}", MoverTier::GoodWalker}}, // "Hotel Walker" normal map'
        with open(self.table, "w", encoding="utf-8") as f:
            f.write(f"// header\n\n// scene: {BERLIN}\n// 1 good walkers, 0 other walkers, 0 stoppers; old census\n{OLD_ROW}\n"
                    f"\n// scene: {SHOGI}\n// 1 good walkers, 0 other walkers, 0 stoppers; old census\n{shogi}\n"
                    f"\n// scene: {SHOGI} (variant patient_zero)\n// 1 good walkers, 0 other walkers, 0 stoppers; old census\n"
                    f"{stale}\n")
        log = self.write_log("FreelancerRandomizer-70.log", load(BERLIN) + census(BERLIN, NORMAL_REPO))
        table, err = self.run_gen(log)
        self.assertNotIn("patient_zero", table)
        self.assertNotIn(DROP_REPO, table)
        self.assertIn(f"// scene: {SHOGI}\n", table)
        self.assertIn(shogi, table)  # the normal map's carried-over rows stay
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertIn("map variant patient_zero now always loads its full version", err)

    def test_full_mutiny_gets_its_own_scene_rows_without_its_never_targets(self):
        # The Mutiny swaps in scene_grog (counted as mild Ambrose Island): its census builds scene_grog's own
        # untagged rows, never mild Ambrose's; Zui (a never-target, src/randomizer/core/FullVariant.cpp) is left out.
        swap = [stamped(f"mutiny: full version: scene now {GROG}; bricks "
                        "[assembly:/_pro/scenes/missions/rocky/fr_mission_mild_mutiny.brick] (the contract's "
                        "were [])")]
        brick = [stamped("roles pool: mission brick assembly:/x/fr_mission_mild_mutiny.brick 00AAAAAAAAAAAAAA: "
                         "loaded")]
        lines = (load(POKER) + swap + census(GROG, NORMAL_REPO, after_probe=brick)
                 + load(POKER) + swap + census(GROG, ZUI_REPO, name="Zui", after_probe=brick))
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-41.log", lines))
        self.assertIn(f"// scene: {GROG}\n", table)
        self.assertIn(f'{{"{GROG}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertNotIn(ZUI_REPO, table)
        self.assertNotIn(POKER, table)
        self.assertNotIn("(variant", table)
        self.assertIn("never a target under the full Mutiny", err)

    def test_todays_census_line_reads(self):
        # The recorder today writes "traveled" and "behavior" (src/randomizer/mod/RolesProbe.cpp); older logs
        # "travelled".
        line = stamped('roles census: "Walker" 35503eb8cb258912 [eAT_Civilian] outfit '
                       "6e84215c-28b7-44b2-9d15-83e9be490965 brick 0077E0D59EFFE1AD mover: 37 samples from 0 s (0 "
                       "skipped as dirty), traveled 120.0 m, max displacement 30.0 m, diagonal 30.0 m, 20 cells, late "
                       "traveled 30.0 m, moving 0 of 36 behavior samples (0%), behaviors BT_Act x36; at end alive "
                       f"true enabled true; repo {NORMAL_REPO}")
        m = gen.ACTOR.match(line)
        self.assertIsNotNone(m)
        self.assertEqual((m["trav"], m["late"], m["repo"]), ("120.0", "30.0", NORMAL_REPO))
        lines = (load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1]
                 + [stamped(f"roles census begin (complete): {BERLIN} (mild mission)"), line,
                    stamped("roles census summary (complete): 1 actors over 37 samples: 1 movers, 0 stationary")])
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-42.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}}, // "Walker" [eAT_Civilian] brick '
                      "0077E0D59EFFE1AD: diagonal 30.0 m, traveled 120.0 m, 20 cells, late 30.0 m", table)

    def test_rows_added_by_hand_survive_a_rebuild(self):
        hand = (f'{{"{BERLIN}", "44444444-4444-4444-4444-444444444444", MoverTier::GoodWalker}}, // "Late Walker" '
                "[eAT_Civilian]: added by hand; starts walking after the cutscene")
        with open(self.table, "w", encoding="utf-8") as f:
            f.write(f"// header\n\n// scene: {BERLIN}\n// 1 good walkers, 0 other walkers, 0 stoppers; old census\n{OLD_ROW}\n{hand}\n")
        table, err = self.run_gen(self.write_log("FreelancerRandomizer-43.log", load(BERLIN) + census(BERLIN,
                                                                                                    NORMAL_REPO)))
        self.assertNotIn(OLD_ROW, table)  # rebuilt
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)
        self.assertTrue(table.rstrip("\n").endswith(hand))  # kept, at the block's end
        self.assertIn("// 1 good walkers, 0 other walkers, 0 stoppers; 1 complete recording(s)", table)
        self.assertIn("kept rows added by hand: Late Walker", err)

    def tier_of_loads(self, name, *loads):
        """The tier of NORMAL_REPO's row (None: not listed) after one load per (census label, actor line)."""
        lines = []
        for when, actor in loads:
            lines += load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1] + later_census(BERLIN, when, actor)
        table, _ = self.run_gen(self.write_log(name, lines))
        row = next((line for line in table.splitlines() if f'"{NORMAL_REPO}"' in line), None)
        return gen.ROW.match(row)["tier"] if row else None

    def test_tight_loop_patroller_is_a_walker(self):
        # A guard pacing a loop 8 m across (Colorado's Mario Jarosz): stationary by the census's 10 m diagonal, but
        # still walking at the end of every census.
        tier = self.tier_of_loads(
            "FreelancerRandomizer-50.log",
            ("complete", stats_line(NORMAL_REPO, "stationary", 37, 49.8, 8.2, 4, 16.6)),
            ("whole mission, 540 s", stats_line(NORMAL_REPO, "stationary", 109, 157.4, 8.2, 6, 57.5)))
        self.assertEqual(tier, "Walker")

    def test_walk_then_park_is_a_stopper(self):
        # Walks 50 m across the map early, then stands (Paris's Bruce Idle): moved, but not still moving.
        tier = self.tier_of_loads(
            "FreelancerRandomizer-51.log",
            ("complete", stats_line(NORMAL_REPO, "mover", 37, 54.1, 50.6, 10, 0.0)),
            ("whole mission, 600 s", stats_line(NORMAL_REPO, "mover", 120, 54.2, 50.5, 10, 0.0)))
        self.assertEqual(tier, "Stopper")

    def test_stationary_actor_who_stops_is_not_listed(self):
        tier = self.tier_of_loads("FreelancerRandomizer-52.log",
                                  ("complete", stats_line(NORMAL_REPO, "stationary", 37, 4.0, 3.0, 2, 1.0)))
        self.assertIsNone(tier)

    def test_takedown_with_no_late_movement_is_still_good(self):
        lines = (load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1] + [npc_down(NORMAL_REPO, "pacified", 70.0)]
                 + later_census(BERLIN, "complete", stats_line(NORMAL_REPO, "mover", 37, 54.1, 50.6, 10, 0.0)))
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-53.log", lines))
        self.assertIn(f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}},', table)

    def test_walker_late_bar_is_5_m_in_3_minutes_and_10_m_over_the_whole_mission(self):
        def tier(n, when, late):
            return self.tier_of_loads(f"FreelancerRandomizer-{n}.log",
                                      (when, stats_line(NORMAL_REPO, "mover", 37, 30.0, 12.0, 4, late)))
        self.assertEqual(tier(54, "complete", 6.0), "Walker")
        self.assertEqual(tier(55, "complete", 4.0), "Stopper")
        self.assertEqual(tier(56, "whole mission, 600 s", 6.0), "Stopper")
        self.assertEqual(tier(57, "whole mission, 600 s", 10.0), "Walker")

    def test_census_with_too_few_samples_is_skipped(self):
        # The actor appeared just before one census ended: 2 samples say nothing; the other census decides.
        tier = self.tier_of_loads(
            "FreelancerRandomizer-58.log",
            ("complete", stats_line(NORMAL_REPO, "too few samples", 2, 0.4, 0.3, 1, 0.0)),
            ("complete", stats_line(NORMAL_REPO, "stationary", 37, 49.8, 8.2, 4, 16.6)))
        self.assertEqual(tier, "Walker")
        # Too few samples in every census: not listed.
        tier = self.tier_of_loads("FreelancerRandomizer-59.log",
                                  ("complete", stats_line(NORMAL_REPO, "too few samples", 2, 0.4, 0.3, 1, 0.0)))
        self.assertIsNone(tier)

    def test_census_line_without_late_lets_the_others_decide(self):
        # An older recorder logged no late traveled: that census alone cannot make a Walker.
        old = stats_line(NORMAL_REPO, "mover", 37, 30.0, 12.0, 4, None)
        self.assertEqual(self.tier_of_loads("FreelancerRandomizer-61.log", ("complete", old)), "Stopper")
        tier = self.tier_of_loads("FreelancerRandomizer-62.log", ("complete", old),
                                  ("complete", stats_line(NORMAL_REPO, "mover", 37, 30.0, 12.0, 4, 8.0)))
        self.assertEqual(tier, "Walker")

    def test_hand_row_stands_over_a_lower_generated_row(self):
        hand = (f'{{"{BERLIN}", "{NORMAL_REPO}", MoverTier::GoodWalker}}, // "Late Walker" [eAT_Civilian]: added by hand; '
                "starts walking after the cutscene")
        with open(self.table, "w", encoding="utf-8") as f:
            f.write(f"// header\n\n// scene: {BERLIN}\n// 1 good walkers, 0 other walkers, 0 stoppers; old census\n{hand}\n")
        lines = (load(BERLIN) + census(BERLIN, DROP_REPO)
                 + load(BERLIN) + census(BERLIN, NORMAL_REPO)[:1]
                 + later_census(BERLIN, "complete", stats_line(NORMAL_REPO, "mover", 37, 54.1, 50.6, 10, 0.0)))
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-63.log", lines))
        rows = [line for line in table.splitlines() if f'"{NORMAL_REPO}"' in line]
        self.assertEqual(rows, [hand])
        self.assertIn("// 1 good walkers, 0 other walkers, 0 stoppers; 2 complete recording(s)", table)

    def test_header_names_the_generator_and_the_setting(self):
        table, _ = self.run_gen(self.write_log("FreelancerRandomizer-44.log", load(BERLIN) + census(BERLIN,
                                                                                                   NORMAL_REPO)))
        self.assertTrue(table.startswith("// Generated by scripts/gen-mover-table.py"))
        self.assertIn('"Record NPC movement (for mapping new variants)"', table.split("\n// scene:")[0])


def npc_down(repo, kind, seconds, name="Walker"):
    """One "npc down:" line (fr::FormatNpcDown)."""
    return stamped(f'npc down: "{name}" 834a639a0f0697eb [eAT_Guard] repo {repo} outfit '
                   "e5bb3c6b-2fcd-4e36-a30d-03955cb05088 at (8.06, -139.39, -3.28); 47 at (7.48, -135.12, -4.00), "
                   f"4.4 m away; {kind}; target pool no; contract target no; at {seconds} s of play")


if __name__ == "__main__":
    unittest.main()
