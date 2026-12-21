#!/usr/bin/env python3
"""Self-test of blend_variant_spots.py (the blend start spots each map variant option keeps,
src/randomizer/core/BlendVariantSpots.inc): which options it audits and which get no rows, merging the mild and hot
verdicts (a disagreement fails the run), the row format and the table's round trip (no game data):
python3 -I tools/variants/test_blend_variant_spots.py"""
import io
import os
import sys
import tempfile
from contextlib import redirect_stdout

sys.dont_write_bytecode = True
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import blend_variant_spots as bv  # noqa: E402


def spot(eid, name):
    return {"map": "Testmap", "id": eid, "name": name}


class Plan(unittest.TestCase):
    def test_synthetic(self):
        maps = {"Testmap": {"mild": ("s", ["a", "swap", "reflection", "b"]), "hot": ("h", ["a"])},
                "Nospots": {"mild": ("n", ["c"])}}
        fullv = {"swapkey": {"option": "swap", "appends": False}, "reflection": {"option": "reflection",
                                                                                 "appends": True}}
        audit, excluded = bv.plan(maps, fullv, [spot(1, "x")])
        self.assertEqual(audit, [("Testmap", "a", ["mild", "hot"]), ("Testmap", "b", ["mild"])])
        self.assertEqual(set(excluded), {"swap", "reflection"})


class Header(unittest.TestCase):
    def test_no_unaudited_line_when_all_audited(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "BlendVariantSpots.inc")
            bv.write_table(out, {}, {}, {}, "strict")
            with open(out) as f:
                self.assertNotIn("not audited", f.read())


class Rows(unittest.TestCase):
    A, B = spot(0xA1, "Bench"), spot(0xA2, "Lean")

    def test_row_format(self):
        self.assertEqual(bv.row("the_guru", 0x66a9bcdbade1dc01, True, "kept on mild and hot"),
                         '{"the_guru", 0x66a9bcdbade1dc01ULL, true, "kept on mild and hot"},')
        r = bv.row("x", 0xA1, False, 'NPC "Stefan God\u00ednez" C:\\x ' + "y" * 300)
        self.assertTrue(r.startswith('{"x", 0x00000000000000a1ULL, false, "NPC \\"Stefan Godinez\\" C:\\\\x yyy'))
        self.assertTrue(r.endswith('..."},'))
        self.assertEqual(bv.cxx_text("Caf\u00e9 \u2192 \u4e2d"), "Cafe ? ?")
        self.assertTrue(bv.ROW.match(r))
        self.assertTrue(bv.kept(bv.row("x", 1, True, "a, true, b")))
        self.assertFalse(bv.kept(bv.row("x", 1, False, "a, true, b")))

    def test_merge_agreeing(self):
        rows, bad = bv.merge("opt", {"mild": [(self.A, [], []), (self.B, ["deleted by the option"], [])],
                                     "hot": [(self.A, [], ["a note"]), (self.B, ["deleted by the option",
                                                                                 "moved 1.00 m"], [])]})
        self.assertEqual(bad, [])
        self.assertEqual(rows, ['{"opt", 0x00000000000000a1ULL, true, "kept on mild and hot"},',
                                '{"opt", 0x00000000000000a2ULL, false, "deleted by the option; moved 1.00 m"},'])
        rows, bad = bv.merge("opt", {"mild": [(self.A, [], [])]})
        self.assertEqual(rows, ['{"opt", 0x00000000000000a1ULL, true, "kept on mild"},'])

    def test_in_game_drops(self):
        found = {"mild": [(self.A, [], []), (self.B, ["deleted by the option"], [])],
                 "hot": [(self.A, [], []), (self.B, ["deleted by the option"], [])]}
        drops = [("opt", 0xA1, "seen"), ("opt", 0xA2, "also"), ("other", 0xA1, "not this one")]
        rows, bad = bv.merge("opt", found, drops)
        self.assertEqual(bad, [])
        self.assertEqual(rows, ['{"opt", 0x00000000000000a1ULL, false, "in game drop: seen"},',
                                '{"opt", 0x00000000000000a2ULL, false, "in game drop: also; deleted by the '
                                'option"},'])
        self.assertTrue(bv.kept(bv.merge("other2", found, drops)[0][0]))
        # the default list: Whittleton's kneeling gardener spot under The Serial Killer (guards, in game 2026-12-02)
        self.assertIn(("serial_killer", 0xf8ad76c722e1f0dc), {(o, i) for o, i, _ in bv.IN_GAME_DROPS})
        kneel = {"map": "Whittleton Creek", "id": 0xf8ad76c722e1f0dc, "name": "Setpiece_HIPS_Kneel_Leaves"}
        rows, _ = bv.merge("serial_killer", {"mild": [(kneel, [], [])]})
        self.assertEqual(rows, ['{"serial_killer", 0xf8ad76c722e1f0dcULL, false, "in game drop: 2026-12-02: guards '
                                'spot 47 once he leaves the blend"},'])

    def test_disagreement_fails_and_writes_nothing(self):
        rows, bad = bv.merge("opt", {"mild": [(self.A, [], []), (self.B, [], [])],
                                     "hot": [(self.A, ["new NPC 1.00 m away"], []), (self.B, [], [])]})
        self.assertEqual(len(bad), 1)
        self.assertEqual(bad[0], "opt 00000000000000a1 Bench: mild keeps; hot drops (new NPC 1.00 m away)")
        self.assertFalse(bv.kept(rows[0]))  # dropped where any scene drops it
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "BlendVariantSpots.inc")
            with redirect_stdout(io.StringIO()), self.assertRaises(SystemExit) as e:
                bv.finish(out, {"opt": rows}, {}, {}, bad, "strict")
            self.assertIn("1 spots kept on one scene and dropped on the other", str(e.exception))
            self.assertFalse(os.path.exists(out))

    def test_table_round_trip_and_partial_runs(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "BlendVariantSpots.inc")
            table = {"the_guru": [bv.row("the_guru", 0xA1, True, "kept on mild and hot"),
                                  bv.row("the_guru", 0xA2, False, "new NPC 1.58 m away")],
                     "the_source": [bv.row("the_source", 0xA3, True, "kept on mild")]}
            with redirect_stdout(io.StringIO()):
                bv.finish(out, table, {"the_guru": "Sapienza mild+hot, 1 of 2 kept"},
                          {"landslide": "a full scene swap (landslide): not Freelancer's scene"}, [], "strict",
                          unaudited={"herbalist_party": "Haven: partition not confirmed"})
            with open(out) as f:
                text = f.read()
            self.assertTrue(text.startswith("// Generated by tools/variants/blend_variant_spots.py"))
            self.assertIn("python3 -I tools/variants/blend_variant_spots.py", text)
            self.assertIn("(strict NPC rule)", text)
            self.assertIn("// the_guru: Sapienza mild+hot, 1 of 2 kept\n" + table["the_guru"][0] + "\n", text)
            self.assertIn("// the_source: kept from the previous table", text)
            self.assertIn("// landslide: no rows, a full scene swap", text)
            # an option not audited is named in the header, before the rows
            header = text.split("// clang-format off\n")[0]
            self.assertIn("// herbalist_party: no rows, not audited (Haven: partition not confirmed)\n", header)
            old = bv.read_rows(out)
            self.assertEqual(old, table)
            # the comment above each option's rows, for a partial run to keep
            self.assertEqual(bv.read_notes(out), {"the_guru": "Sapienza mild+hot, 1 of 2 kept",
                                                  "the_source": "kept from the previous table (not checked this run)"})
            # a partial run: the unchecked option's rows stay; a gone, swapped or excluded option's go
            old["gone_option"] = [bv.row("gone_option", 1, True, "x")]
            old["landslide"] = [bv.row("landslide", 1, True, "x")]
            old["reflection"] = [bv.row("reflection", 1, True, "x")]
            new = {"the_guru": [bv.row("the_guru", 0xA1, False, "deleted by the option")]}
            bv.keep_old(new, old, {"the_guru", "the_source", "landslide", "reflection"}, {"landslide": "landslide"})
            self.assertEqual(set(new), {"the_guru", "the_source"})
            self.assertFalse(bv.kept(new["the_guru"][0]))


if __name__ == "__main__":
    unittest.main()
