#!/usr/bin/env python3
"""Self-test of check_mod_sources.py on made-up ninja output: python3 -I scripts/test_check_mod_sources.py

Checks that a source or header under a listed path is reported however ninja writes its path and whichever library it
comes through, that other files aren't, and that a build that can't be checked is an error instead of a pass.
"""
import contextlib
import importlib.util
import io
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts

_SPEC = importlib.util.spec_from_file_location(
    "check_mod_sources", os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_mod_sources.py"))
check = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(check)

DLL = "Small.dll"
SHARED_OBJ = "CMakeFiles/fr_shared.dir/src/core/Scene.cpp.obj"
GUARDS_OBJ = "CMakeFiles/fr_guards.dir/src/guards/core/Places.cpp.obj"  # Small.dll doesn't link it
OWN_OBJ = "CMakeFiles/Small.dir/src/editions/Small.cpp.obj"
ZIP_OBJ = "CMakeFiles/zip.dir/_deps/zip-src/zip.c.obj"


def query_text(path, rule=None, inputs=()):
    text = f"{path}:\n"
    if rule:
        text += f"  input: {rule}\n" + "".join(f"    {name}\n" for name in inputs)
    return text + "  outputs:\n    all\n"


def deps_text(path, headers, state="VALID"):
    lines = "".join(f"    {header}\n" for header in headers)
    return f"{path}: #deps {len(headers)}, deps mtime 1798012967349815968 ({state})\n{lines}\n"


class CheckModSourcesTest(unittest.TestCase):
    def setUp(self):
        # Small.dll: a shared object, its own, and a library built here from one more.
        self.graph = {
            DLL: ("CXX_SHARED_LIBRARY_LINKER__Small", [SHARED_OBJ, OWN_OBJ, "| /src/third_party/sdk/sdk.lib",
                                                       "| zip.lib", "|| fr_shared", "|| zip.lib"]),
            SHARED_OBJ: ("CXX_COMPILER__fr_shared", ["/src/src/core/Scene.cpp", "|| order_fr_shared"]),
            OWN_OBJ: ("CXX_COMPILER__Small", ["/src/src/editions/Small.cpp"]),
            "zip.lib": ("C_STATIC_LIBRARY_LINKER__zip", [ZIP_OBJ]),
            ZIP_OBJ: ("C_COMPILER__zip", ["/src/build/_deps/zip-src/zip.c"]),
        }
        self.headers = {
            SHARED_OBJ: ["/opt/xwin/include/stdint.h", "/src/src/core/Scene.h"],
            OWN_OBJ: ["/src/src/mod/Mod.h", "/src/third_party/sdk/include/Hooks.h"],
            ZIP_OBJ: ["/opt/xwin/include/stdint.h"],
        }
        self.stale = set()  # objects whose recorded headers are out of date

    def query(self, paths):
        return check.parse_query("".join(query_text(path, *self.graph.get(path, ())) for path in paths))

    def offending(self, *not_compiled, dll=DLL, root="/src"):
        deps = check.parse_deps("".join(deps_text(path, headers, "STALE" if path in self.stale else "VALID")
                                        for path, headers in self.headers.items()))
        return check.offending(dll, self.query, deps, f"{root}/build", root, not_compiled)

    def test_a_dll_outside_the_listed_paths_passes(self):
        self.assertEqual(self.offending("src/randomizer", "src/not_there_yet", "src/editions/Big.*"), [])

    def test_a_header_under_a_listed_folder_is_reported(self):
        self.headers[SHARED_OBJ].append("/src/src/guards/core/Places.h")
        self.assertEqual(self.offending("src/randomizer", "src/guards"), ["src/guards/core/Places.h"])

    def test_a_source_under_a_listed_folder_is_reported(self):
        self.assertEqual(self.offending("src/core"), ["src/core/Scene.cpp", "src/core/Scene.h"])

    def test_a_source_in_a_linked_library_is_reported(self):
        self.graph[ZIP_OBJ] = ("C_COMPILER__zip", ["/src/src/small/zip.c"])
        self.assertEqual(self.offending("src/small"), ["src/small/zip.c"])

    def test_relative_paths_and_parent_steps_are_resolved(self):
        self.headers[SHARED_OBJ] += ["../src/guards/A.h", "/src/src/core/../guards/B.h",
                                     "/src/src/core\\..\\guards\\C.h"]
        self.assertEqual(self.offending("src/guards"), ["src/guards/A.h", "src/guards/B.h", "src/guards/C.h"])

    def test_a_folder_does_not_match_one_whose_name_starts_with_it(self):
        self.headers[SHARED_OBJ].append("/src/src/smaller/X.h")
        self.assertEqual(self.offending("src/small"), [])

    def test_a_pattern_matches_any_extension_of_that_file_only(self):
        self.headers[OWN_OBJ] += ["/src/src/editions/Backup.h", "/src/src/editions/BackupNotes.h",
                                  "/src/src/editions/old/Backup.h"]
        self.assertEqual(self.offending("src/editions/Backup.*"), ["src/editions/Backup.h"])

    def test_the_sdk_the_toolchain_and_build_output_are_not_sources(self):
        self.headers[OWN_OBJ] += ["/src/third_party/sdk/src/guards/X.h", "/opt/src/guards/X.h", "src/guards/X.h",
                                  "/src/build/_deps/src/guards/X.h"]
        self.assertEqual(self.offending("src/guards"), [])

    def test_an_order_only_input_does_not_count(self):
        self.graph[OWN_OBJ][1].append("|| /src/src/guards/Generated.h")
        self.assertEqual(self.offending("src/guards"), [])

    def test_an_object_without_recorded_headers_is_an_error(self):
        for path in (SHARED_OBJ, OWN_OBJ, ZIP_OBJ):
            for headers in (None, []):
                with self.subTest(path=path, headers=headers), mock.patch.dict(self.headers):
                    del self.headers[path]
                    if headers is not None:
                        self.headers[path] = headers
                    with self.assertRaisesRegex(check.CheckError, "no headers are recorded"):
                        self.offending("src/guards")

    def test_stale_headers_of_a_linked_object_are_an_error(self):
        for path in (SHARED_OBJ, OWN_OBJ, ZIP_OBJ):
            with self.subTest(path=path):
                self.stale = {path}
                with self.assertRaisesRegex(check.CheckError, "stale"):
                    self.offending("src/guards")

    def test_stale_headers_of_an_object_the_dll_does_not_link_are_ignored(self):
        self.headers[GUARDS_OBJ] = ["/src/src/guards/core/Places.h"]
        self.stale = {GUARDS_OBJ}
        self.assertEqual(self.offending("src/guards"), [])

    def test_an_object_ninja_finds_no_headers_for_is_an_error(self):
        deps = check.parse_deps(f"{OWN_OBJ}: deps not found\n")
        with self.assertRaisesRegex(check.CheckError, "no headers are recorded"):
            check.offending(DLL, self.query, deps, "/src/build", "/src", ["src/guards"])

    def test_a_dll_nothing_builds_is_an_error(self):
        with self.assertRaisesRegex(check.CheckError, "nothing in the build graph builds"):
            self.offending("src/guards", dll="Other.dll")

    def test_a_dll_without_objects_is_an_error(self):
        self.graph[DLL] = ("CXX_SHARED_LIBRARY_LINKER__Small", ["| /src/third_party/sdk/sdk.lib"])
        with self.assertRaisesRegex(check.CheckError, "no objects"):
            self.offending("src/guards")

    def test_a_build_of_another_checkout_is_an_error(self):
        with self.assertRaisesRegex(check.CheckError, "no file under"):
            self.offending("src/guards", root="/elsewhere")

    def test_unreadable_ninja_output_is_an_error(self):
        with self.assertRaises(check.CheckError):
            check.parse_deps("something new\n")
        with self.assertRaises(check.CheckError):
            check.parse_query("something new\n")

    def test_a_path_the_check_cannot_match_is_an_error(self):
        for path in ("/src/src/guards", "src/../src/guards", "src/guards/", "guards", "src/**/core", "src/[gq]*"):
            with self.subTest(path=path), self.assertRaisesRegex(check.CheckError, "not a path"):
                self.offending(path)


class RunTest(unittest.TestCase):
    """main(), with ninja's answers made up."""

    def run_main(self, build_dir, *not_compiled, ninja=None):
        errors = io.StringIO()
        patched = mock.patch.object(check, "run_ninja", ninja) if ninja else contextlib.nullcontext()
        with patched, contextlib.redirect_stderr(errors):
            status = check.main(["--build-dir", build_dir, "--mod", "Small", "--not-compiled", *not_compiled])
        return status, errors.getvalue()

    def test_each_offending_file_is_named_and_the_run_fails(self):
        root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

        def ninja(_, *args):
            if args[1] == "deps":
                return deps_text(OWN_OBJ, [f"{root}/src/guards/A.h", f"{root}/src/core/B.h"])
            graph = {DLL: ("LINK", [OWN_OBJ]), OWN_OBJ: ("CXX_COMPILER__Small", [f"{root}/src/editions/Small.cpp"])}
            return "".join(query_text(path, *graph.get(path, ())) for path in args[2:])

        build_dir = os.path.join(root, "build")
        status, errors = self.run_main(build_dir, "src/guards", ninja=ninja)
        self.assertEqual(status, 1)
        self.assertIn("Small.dll: src/guards/A.h\n", errors)
        self.assertNotIn("B.h", errors)
        self.assertEqual(self.run_main(build_dir, "src/randomizer", ninja=ninja), (0, ""))

    def test_a_missing_build_graph_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            for build_dir in (folder, os.path.join(folder, "missing")):
                with self.subTest(build_dir=build_dir):
                    status, errors = self.run_main(build_dir, "src/guards")
                    self.assertEqual(status, 2)
                    self.assertIn("Small.dll", errors)


if __name__ == "__main__":
    unittest.main()
