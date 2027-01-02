#!/usr/bin/env python3
"""Checks that a built mod DLL doesn't depend on files scripts/lib/mods.sh says it isn't built from (set_not_compiled).

    python3 -I scripts/check_mod_sources.py --build-dir <dir> --mod <dll stem> --not-compiled <path>...

A push releases a mod only when what it's made from changed (release.sh), so a path listed there by mistake would keep
an update from players on the Beta channel. build.sh runs this for each mod it builds, in the build container after the build.

It asks ninja for what <dll stem>.dll is linked from, through libraries built here too, and for the headers the compiler
reported for each object. Paths are from the repository root, as in set_not_compiled: a folder, or a pattern whose * and
? stay inside one folder's name. A listed path that doesn't exist matches nothing. Only files under src/ are the mods'
sources: the SDK, the toolchain and build output don't count.

Exit status: 0 when the DLL depends on none of the paths; 1 with one "<dll>: <source or header>" line on stderr per
file it does; 2 when the build can't be checked (no build graph, a DLL it doesn't build, an object it links without
up-to-date recorded headers).
"""
import argparse
import os
import posixpath
import re
import subprocess
import sys

DEPS_HEADER = re.compile(r"^(?P<path>\S.*): #deps (?P<count>\d+), deps mtime \S+ \((?P<state>\w+)\)$")
OBJECT_SUFFIXES = (".obj", ".o")


class CheckError(Exception):
    """The build can't be checked."""


def parse_deps(text):
    """(state, files) from `ninja -t deps` for each object, by the object's path as ninja writes it.

    A record that isn't VALID (its object changed since) matters only for an object the DLL links, so files_of checks
    it: the build directory can hold old objects of mods this build left out.
    """
    deps = {}
    current = None
    for line in text.splitlines():
        if not line.strip():
            current = None
        elif line.startswith("    ") and current is not None:
            deps[current][1].append(line[4:])
        elif match := DEPS_HEADER.match(line):
            current = match["path"]
            deps[current] = (match["state"], [])
        elif line.endswith(": deps not found"):
            current = None
        else:
            raise CheckError(f"can't read this line of ninja -t deps: {line!r}")
    return deps


def parse_query(text):
    """(rule, inputs) for each path in `ninja -t query`'s output; the rule is None for a file nothing builds.

    Order-only inputs are left out: they are built first, but nothing is made from them.
    """
    nodes = {}
    current = None
    section = None
    for line in text.splitlines():
        if line and not line.startswith(" ") and line.endswith(":"):
            current = line[:-1]
            nodes[current] = (None, [])
            section = None
        elif current is not None and line.startswith("  input: "):
            nodes[current] = (line[len("  input: "):], [])
            section = "input"
        elif current is not None and re.fullmatch(r"  [a-z]+:", line):
            section = line.strip(" :")
        elif section == "input" and line.startswith("    "):
            path = line[4:]
            if not path.startswith("|| "):
                nodes[current][1].append(path.removeprefix("| "))
        elif section is None or not line.startswith("    "):
            raise CheckError(f"can't read this line of ninja -t query: {line!r}")
    return nodes


def is_object(path, rule):
    return path.lower().endswith(OBJECT_SUFFIXES) or "_COMPILER__" in (rule or "")


def files_of(dll, query, deps):
    """Every file <dll> is made from, as ninja writes the paths.

    <query> maps a list of paths to parse_query's result; <deps> is parse_deps's.
    """
    files = set()
    objects = 0
    seen = {dll}
    level = [dll]
    while level:
        nodes = query(level)
        following = []
        for path in level:
            if path not in nodes:
                raise CheckError(f"ninja says nothing about {path}")
            rule, inputs = nodes[path]
            if path == dll and rule is None:
                raise CheckError(f"nothing in the build graph builds {dll}")
            files.add(path)
            if is_object(path, rule):
                objects += 1
                state, headers = deps.get(path, ("VALID", []))
                if state != "VALID":
                    raise CheckError(f"the headers recorded for {path} are {state.lower()}; build again")
                if not headers:
                    raise CheckError(f"no headers are recorded for {path}, which {dll} is linked from")
                files.update(headers)
            for name in inputs:
                if name not in seen:
                    seen.add(name)
                    following.append(name)
        level = following
    if objects == 0:
        raise CheckError(f"{dll} is linked from no objects")
    return files


def mod_sources(files, build_dir, root):
    """The files under <root>/src, relative to <root>. Relative paths are ninja's, from <build_dir>."""
    sources = set()
    for path in files:
        full = posixpath.normpath(posixpath.join(build_dir, path.replace("\\", "/")))
        relative = posixpath.relpath(full, root)
        if relative.startswith("src/"):
            sources.add(relative)
    return sources


def path_pattern(path):
    """A regex for <path> and everything under it, matching what release.sh's :(exclude,glob)<path> leaves out."""
    if posixpath.normpath(path) != path or not path.startswith("src/") or "**" in path or re.search(r"[\[\]\\]", path):
        raise CheckError(f"not a path or simple pattern under src/: {path!r}")
    parts = {"*": "[^/]*", "?": "[^/]"}
    return re.compile("".join(parts.get(c, re.escape(c)) for c in path) + "(/.*)?", re.DOTALL)


def offending(dll, query, deps, build_dir, root, not_compiled):
    """The sources and headers under <not_compiled> that <dll> is made from, sorted, relative to <root>."""
    patterns = [path_pattern(path) for path in not_compiled]
    sources = mod_sources(files_of(dll, query, deps), build_dir, root)
    if not sources:
        raise CheckError(f"{dll} is made from no file under {root}/src")
    return sorted(source for source in sources if any(p.fullmatch(source) for p in patterns))


def run_ninja(build_dir, *args):
    try:
        done = subprocess.run(["ninja", *args], cwd=build_dir, capture_output=True, text=True, check=False)
    except OSError as error:
        raise CheckError(f"can't run ninja in {build_dir}: {error}") from error
    if done.returncode != 0:
        raise CheckError(f"ninja {' '.join(args[:2])} failed: {(done.stderr or done.stdout).strip()}")
    return done.stdout


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", required=True, help="the CMake/Ninja build directory")
    parser.add_argument("--mod", required=True, help="the DLL's file name without .dll")
    parser.add_argument("--not-compiled", required=True, nargs="+", metavar="PATH",
                        help="paths under src/ the DLL must not depend on, from the repository root")
    args = parser.parse_args(argv)
    dll = f"{args.mod}.dll"
    build_dir = os.path.abspath(args.build_dir)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    try:
        deps = parse_deps(run_ninja(build_dir, "-t", "deps"))
        found = offending(dll, lambda paths: parse_query(run_ninja(build_dir, "-t", "query", *paths)), deps,
                          build_dir, root, args.not_compiled)
    except CheckError as error:
        print(f"check_mod_sources.py: {dll}: {error}", file=sys.stderr)
        return 2
    for source in found:
        print(f"{dll}: {source}", file=sys.stderr)
    if found:
        print(f"{dll} is built from files that set_not_compiled (scripts/lib/mods.sh) says it isn't built from.",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
