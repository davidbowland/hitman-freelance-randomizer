#!/usr/bin/env python3
"""Self-test of release.sh and chosen-mods.sh: python3 -I scripts/test_release.py

Runs the real scripts in a temporary git repository with a local bare origin. A fake gh keeps each release as a
folder, so the tests check what a release run leaves behind: the files of each release, its notes, beta-channel's
manifests, main's version and the run's exit status. Nothing here reaches GitHub.
"""
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

sys.dont_write_bytecode = True  # no __pycache__ next to the scripts

SCRIPTS = os.path.dirname(os.path.abspath(__file__))
BASH = "/bin/bash"  # Bash 3.2 on macOS

# Keeps releases/<tag>/assets/<file> and releases/<tag>/release.json next to origin.git. A call it doesn't know fails,
# and is also written to unknown-calls, in case the script hides the failure. A call that starts with a list in
# failures.json fails the way a network error would.
FAKE_GH = r'''
import json, os, shutil, subprocess, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
args = sys.argv[1:]


def fail(message):
    print("gh: " + message, file=sys.stderr)
    sys.exit(1)


def unknown():
    with open(os.path.join(root, "unknown-calls"), "a") as log:
        log.write(json.dumps(args) + "\n")
    fail("unknown call")


def parse(rest, flags, values):
    names, options = [], {}
    rest = list(rest)
    while rest:
        arg = rest.pop(0)
        if arg in flags:
            options[arg] = True
        elif arg in values and rest:
            options[arg] = rest.pop(0)
        elif arg.startswith("-") or not arg:
            unknown()
        else:
            names.append(arg)
    return names, options


with open(os.path.join(root, "failures.json")) as file:
    if any(args[:len(start)] == start for start in json.load(file)):
        fail("HTTP 502")

if args == ["repo", "view", "--json", "url", "-q", ".url"]:
    print("https://example.invalid/mods")
    sys.exit()
if len(args) < 3 or args[0] != "release" or not args[2] or args[2].startswith("-"):
    unknown()
verb, tag, rest = args[1], args[2], args[3:]
folder = os.path.join(root, "releases", tag)
assets, record = os.path.join(folder, "assets"), os.path.join(folder, "release.json")


def read():
    if not os.path.exists(record):
        fail("release not found")
    with open(record) as file:
        return json.load(file)


def write(release):
    with open(record, "w") as file:
        json.dump(release, file)


def add(files, clobber):
    for path in files:
        if not os.path.isfile(path):
            fail("no such file: " + path)
        if os.path.exists(os.path.join(assets, os.path.basename(path))) and not clobber:
            fail("asset already exists: " + path)
    for path in files:
        shutil.copyfile(path, os.path.join(assets, os.path.basename(path)))


if verb == "view":
    release = read()
    if rest == ["--json", "assets", "-q", ".assets[].name"]:
        print("".join(name + "\n" for name in sorted(os.listdir(assets))), end="")
    elif rest == ["--json", "url", "-q", ".url"]:
        print("https://example.invalid/mods/releases/tag/" + tag)
    elif rest == ["--json", "body", "-q", ".body"]:
        print(release["body"])
    elif rest == ["--json", "name,body", "-q", '.name + "\\n" + .body']:
        print(release["name"] + "\n" + release["body"])
    elif rest:
        unknown()
elif verb == "download":
    names, options = parse(rest, ["--clobber"], ["--pattern", "--dir"])
    if names or "--pattern" not in options or "--dir" not in options:
        unknown()
    read()
    source = os.path.join(assets, options["--pattern"])
    target = os.path.join(options["--dir"], options["--pattern"])
    if not os.path.exists(source):
        fail("no assets match the file pattern")
    if os.path.exists(target) and "--clobber" not in options:
        fail(target + " already exists")
    os.makedirs(options["--dir"], exist_ok=True)
    shutil.copyfile(source, target)
elif verb == "upload":
    names, options = parse(rest, ["--clobber"], [])
    if not names:
        unknown()
    read()
    add(names, "--clobber" in options)
elif verb == "edit":
    names, options = parse(rest, [], ["--title", "--notes"])
    if names or not options:
        unknown()
    release = read()
    release.update({key: options[flag] for key, flag in (("name", "--title"), ("body", "--notes")) if flag in options})
    write(release)
elif verb == "create":
    names, options = parse(rest, ["--prerelease", "--latest", "--latest=false", "--generate-notes"],
                           ["--target", "--title", "--notes", "--notes-start-tag"])
    if not {"--target", "--title", "--notes"} <= set(options):
        unknown()
    if os.path.exists(record):
        fail("a release with the same tag name already exists: " + tag)
    for path in names:
        if not os.path.isfile(path):
            fail("no such file: " + path)
    subprocess.run(["git", "--git-dir", os.path.join(root, "origin.git"), "tag", tag, options["--target"]], check=True)
    os.makedirs(assets)
    add(names, False)
    body = options["--notes"] + ("\n\n**Full Changelog**: made up\n" if "--generate-notes" in options else "")
    write({"name": options["--title"], "body": body, "prerelease": "--prerelease" in options,
           "latest": "--latest" in options})
else:
    unknown()
'''


def read_mods():
    """The mods of scripts/lib/mods.sh, as the scripts see them."""
    arrays = ("stems", "names", "editions", "edition_files", "manifests")
    script = ". scripts/lib/mods.sh\n" + "".join(
        f'printf "%s|" "${{mod_{name}[@]}}"; echo\n' for name in arrays)
    lines = subprocess.run([BASH, "-c", script], cwd=os.path.dirname(SCRIPTS), check=True, capture_output=True,
                           text=True).stdout.splitlines()
    return [dict(zip(arrays, mod)) for mod in zip(*(line.rstrip("|").split("|") for line in lines))]


MODS = {mod["editions"]: mod for mod in read_mods()}
EDITIONS = list(MODS)
OTHERS = [edition for edition in EDITIONS if edition != "randomizer"]  # the mods left out in most tests


def manifest_name(edition):
    return MODS[edition]["manifests"]


def player_name(edition):
    return MODS[edition]["names"]


def built_files(edition, version, build):
    """What build number <build> of <version> makes for a mod: {file name: contents}."""
    stem = MODS[edition]["stems"]
    dll = f"{stem} {version} build {build}".encode()
    packed = io.BytesIO()
    with zipfile.ZipFile(packed, "w") as package:
        package.writestr(zipfile.ZipInfo(f"Retail/mods/{stem}.dll"), dll)
    manifest = {"version": version, "min_sdk": "3.11.0", "sha256": hashlib.sha256(dll).hexdigest(), "size": len(dll)}
    return {
        f"{stem}-{version}.zip": packed.getvalue(),
        f"{stem}.dll": dll,
        f"{stem}.pdb": f"{stem} {version} symbols {build}".encode(),
        manifest_name(edition): (json.dumps(manifest, separators=(",", ":")) + "\n").encode(),
    }


def write_file(path, content):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as file:
        file.write(content if isinstance(content, bytes) else content.encode())


def read_file(path):
    with open(path, "rb") as file:
        return file.read()


class ReleaseTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = os.path.realpath(folder.name)
        self.runs = 0
        for name in ("bin", "home", "tmp", "releases"):
            os.mkdir(os.path.join(self.root, name))
        self.env = {
            "PATH": os.path.join(self.root, "bin") + os.pathsep + os.environ["PATH"],
            "HOME": os.path.join(self.root, "home"),
            "TMPDIR": os.path.join(self.root, "tmp"),
            "GIT_CONFIG_GLOBAL": "/dev/null",
            "GIT_CONFIG_NOSYSTEM": "1",
            "GIT_TERMINAL_PROMPT": "0",
        }
        for role in ("AUTHOR", "COMMITTER"):
            self.env[f"GIT_{role}_NAME"] = "Release Test"
            self.env[f"GIT_{role}_EMAIL"] = "release-test@example.invalid"
        self.add_command("gh", f"#!{sys.executable} -I\n{FAKE_GH}")
        self.add_command("sleep", "#!/bin/sh\n")  # the scripts wait between tries
        self.break_gh()

        self.origin = os.path.join(self.root, "origin.git")
        self.source = os.path.join(self.root, "source")
        self.git("init", "--quiet", "--bare", "--initial-branch=main", self.origin, cwd=self.root)
        self.git("init", "--quiet", "--initial-branch=main", self.source, cwd=self.root)
        self.git("remote", "add", "origin", self.origin)
        os.makedirs(os.path.join(self.source, "scripts", "lib"))
        for name in ("release.sh", "version.sh", "lib/mods.sh", "lib/pack.sh"):
            shutil.copy(os.path.join(SCRIPTS, name), os.path.join(self.source, "scripts", name))
        self.commit({"scripts/fetch-devpkg.sh": "VERSION=v3.11.0\nSHA256=abc\n", "src/core/Shared.cpp": "first\n",
                     **{f"src/editions/{mod['edition_files']}.cpp": "first\n" for mod in MODS.values()}},
                    version="1.0.0")

    def tearDown(self):
        path = os.path.join(self.root, "unknown-calls")
        if os.path.exists(path):
            self.fail("gh calls the fake doesn't know:\n" + read_file(path).decode())

    def add_command(self, name, text):
        path = os.path.join(self.root, "bin", name)
        write_file(path, text)
        os.chmod(path, 0o755)

    def break_gh(self, *calls):
        """From now on, every gh call that starts with one of these fails."""
        write_file(os.path.join(self.root, "failures.json"), json.dumps([list(call) for call in calls]))

    def git(self, *args, cwd=None):
        return subprocess.run(["git", *args], cwd=cwd or self.source, env=self.env, check=True, capture_output=True,
                              text=True).stdout.strip()

    def main_version(self):
        text = self.git("--git-dir", self.origin, "show", "main:CMakeLists.txt", cwd=self.root)
        return text.split("VERSION ")[1].split()[0]

    def commit(self, files=(), version=None):
        """Commits files and a version on top of main, and returns the commit."""
        if self.git("--git-dir", self.origin, "branch", "--list", "main", cwd=self.root):
            self.git("fetch", "--quiet", "origin", "main")
            self.git("reset", "--quiet", "--hard", "origin/main")
        for name, content in dict(files).items():
            write_file(os.path.join(self.source, name), content)
        if version:
            write_file(os.path.join(self.source, "CMakeLists.txt"),
                       f"project(FreelancerRandomizer VERSION {version} LANGUAGES CXX)\n")
        self.git("add", "--all")
        self.git("commit", "--quiet", "--allow-empty", "-m", version or "Change")
        self.git("push", "--quiet", "origin", "HEAD:main")
        return self.git("rev-parse", "HEAD")

    def change(self, *editions):
        """Commits a change to these mods' own files, or to shared code if none is named."""
        names = [f"src/editions/{MODS[edition]['edition_files']}.cpp" for edition in editions]
        return self.commit({name: f"changed after {self.git('rev-parse', 'HEAD')}\n"
                            for name in names or ["src/core/Shared.cpp"]})

    def seed_release(self, version, carried=EDITIONS, copied_from=None, without=()):
        """Publishes a release from an earlier run: the carried mods' files, and the others' manifests from the
        release copied_from. beta-channel gets the carried mods' manifests."""
        sha = self.commit(version=version)
        self.git("--git-dir", self.origin, "tag", f"v{version}", sha, cwd=self.root)
        files, beta = {}, self.release("beta-channel") or {}
        for edition in EDITIONS:
            name = manifest_name(edition)
            if edition in without:
                continue
            if edition in carried:
                files.update(built_files(edition, version, 1))
                beta[name] = files[name]
            else:
                files[name] = self.release(f"v{copied_from}")[name]
        self.write_release(f"v{version}", files, f"Mods {version}")
        self.write_release("beta-channel", beta, "Beta channel")

    def write_release(self, tag, files, title):
        folder = os.path.join(self.root, "releases", tag)
        shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(os.path.join(folder, "assets"))
        for name, content in files.items():
            write_file(os.path.join(folder, "assets", name), content)
        write_file(os.path.join(folder, "release.json"), json.dumps(
            {"name": title, "body": "", "prerelease": not tag.endswith(".0"), "latest": False}))

    def release(self, tag):
        """A release's files as {name: contents}, or None if it isn't published."""
        folder = os.path.join(self.root, "releases", tag, "assets")
        if not os.path.isdir(folder):
            return None
        return {name: read_file(os.path.join(folder, name)) for name in os.listdir(folder)}

    def release_info(self, tag):
        return json.loads(read_file(os.path.join(self.root, "releases", tag, "release.json")))

    def set_release_info(self, tag, **changes):
        write_file(os.path.join(self.root, "releases", tag, "release.json"),
                   json.dumps({**self.release_info(tag), **changes}))

    def delete_release(self, tag):
        self.git("--git-dir", self.origin, "tag", "--delete", tag, cwd=self.root)
        shutil.rmtree(os.path.join(self.root, "releases", tag))

    def beta_versions(self):
        """The version beta-channel offers of each mod."""
        beta = self.release("beta-channel")
        return {edition: json.loads(beta[manifest_name(edition)])["version"]
                for edition in EDITIONS if manifest_name(edition) in beta}

    def run_release(self, kind, sha, *editions, build=2):
        """Runs release.sh in a new checkout of sha, as the workflows do. Sets self.summary, and returns the run with
        everything it printed in stdout."""
        self.runs += 1
        checkout = os.path.join(self.root, f"checkout-{self.runs}")
        self.git("clone", "--quiet", self.origin, checkout, cwd=self.root)
        self.git("checkout", "--quiet", "--detach", sha, cwd=checkout)
        version = self.git("show", f"{sha}:CMakeLists.txt").split("VERSION ")[1].split()[0]
        for edition in EDITIONS:
            for name, content in built_files(edition, version, build).items():
                write_file(os.path.join(checkout, "release", name), content)
        summary = os.path.join(self.root, f"summary-{self.runs}")
        write_file(summary, "")
        run = subprocess.run([BASH, "scripts/release.sh", kind, sha, *editions], cwd=checkout, text=True,
                             env={**self.env, "GITHUB_STEP_SUMMARY": summary}, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT)
        self.summary = read_file(summary).decode()
        return run

    def assert_succeeds(self, run):
        self.assertEqual(run.returncode, 0, run.stdout)

    def assert_fails(self, run):
        self.assertNotEqual(run.returncode, 0, run.stdout)
        self.assertIn("::error::", run.stdout)


class StableTest(ReleaseTest):
    """A minor release: the mods named, and nothing new for the others."""

    def seed_shared_change(self):
        """1.7.0 is stable and 1.7.1 is on Beta, both with every mod; 1.8.0 is ready to release."""
        self.seed_release("1.7.0")
        self.change()
        self.seed_release("1.7.1")
        return self.commit(version="1.8.0")

    def test_only_the_chosen_mod_gets_new_files(self):
        sha = self.seed_shared_change()
        run = self.run_release("--stable", sha, "randomizer")
        self.assert_succeeds(run)

        expected = built_files("randomizer", "1.8.0", 2)
        for edition in OTHERS:
            expected[manifest_name(edition)] = self.release("v1.7.0")[manifest_name(edition)]
        self.assertEqual(self.release("v1.8.0"), expected)
        info = self.release_info("v1.8.0")
        self.assertEqual(info["name"], "Freelancer Randomizer 1.8.0")
        self.assertEqual((info["latest"], info["prerelease"]), (True, False))
        self.assertEqual(self.git("--git-dir", self.origin, "rev-parse", "v1.8.0", cwd=self.root), sha)
        self.assertEqual(self.main_version(), "1.8.1")

    def test_the_notes_send_players_to_the_other_mods_own_releases(self):
        sha = self.seed_shared_change()
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        chosen, others = self.release_info("v1.8.0")["body"].split(
            "These mods aren't in this release. Download them from their own releases:")
        self.assertIn("/releases/download/v1.8.0/FreelancerRandomizer-1.8.0.zip", chosen)
        for edition in OTHERS:
            self.assertNotIn(player_name(edition), chosen)
            self.assertIn(f"[{player_name(edition)} 1.7.0](https://example.invalid/mods/releases/tag/v1.7.0)", others)

    def test_beta_keeps_the_newer_build_of_a_mod_left_out(self):
        sha = self.seed_shared_change()
        before = self.release("beta-channel")
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        self.assertEqual(self.release("beta-channel"),
                         {**before, "manifest.json": self.release("v1.8.0")["manifest.json"]})
        self.assertEqual(self.beta_versions(), {"randomizer": "1.8.0", **dict.fromkeys(OTHERS, "1.7.1")})

        # The pre-release copies the manifests of the mods it leaves out from 1.8.0, which name 1.7.0.
        sha = self.change("randomizer")
        self.assert_succeeds(self.run_release("--prerelease", sha))
        self.assertEqual(self.release("v1.8.1")[manifest_name(OTHERS[0])],
                         self.release("v1.7.0")[manifest_name(OTHERS[0])])
        self.assertEqual(self.beta_versions(), {"randomizer": "1.8.1", **dict.fromkeys(OTHERS, "1.7.1")})

    def test_a_chosen_mod_without_changes_is_released(self):
        self.seed_release("1.7.0")
        sha = self.commit(version="1.8.0")
        self.assert_succeeds(self.run_release("--stable", sha, *reversed(EDITIONS[:2])))
        files = self.release("v1.8.0")
        for edition in EDITIONS[:2]:
            for name, content in built_files(edition, "1.8.0", 2).items():
                self.assertEqual(files[name], content)
        self.assertEqual(self.release_info("v1.8.0")["name"], "Freelancer Randomizer & Freelancer Essentials 1.8.0")

    def test_choosing_every_mod_lists_none_as_missing(self):
        sha = self.seed_shared_change()
        self.assert_succeeds(self.run_release("--stable", sha, *EDITIONS))
        self.assertNotIn("aren't in this release", self.release_info("v1.8.0")["body"])
        self.assertEqual(self.beta_versions(), dict.fromkeys(EDITIONS, "1.8.0"))
        self.assertEqual(self.summary, "")

    def test_the_summary_names_the_mods_left_out_with_changes(self):
        changed, unchanged, unreleased = OTHERS[:3]
        self.seed_release("1.7.0", without=[unreleased])
        self.change(changed, unreleased)
        sha = self.commit(version="1.8.0")
        run = self.run_release("--stable", sha, *(set(EDITIONS) - {changed, unchanged, unreleased}))
        self.assert_succeeds(run)
        lines = self.summary.splitlines()
        self.assertEqual(len(lines), 2, self.summary)
        for line in lines:
            self.assertIn(line.lstrip("- "), run.stdout)
        self.assertIn(player_name(changed), lines[0])
        self.assertIn("changed since v1.7.0", lines[0])
        self.assertIn(player_name(unreleased), lines[1])
        self.assertIn("no stable release yet", lines[1])

    def test_a_mod_without_a_stable_release_can_be_left_out(self):
        unreleased = OTHERS[-1]
        self.seed_release("1.7.0", without=[unreleased])
        self.seed_release("1.7.1")
        beta = self.release("beta-channel")[manifest_name(unreleased)]
        sha = self.commit(version="1.8.0")
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        published = self.release("v1.8.0")
        self.assertEqual(set(published), {*built_files("randomizer", "1.8.0", 2),
                                          *(manifest_name(edition) for edition in OTHERS[:-1])})
        notes = self.release_info("v1.8.0")["body"]
        self.assertNotIn(player_name(unreleased), notes)
        self.assertIn("may include changes to mods that aren't in this release", notes)
        self.assertEqual(self.release("beta-channel")[manifest_name(unreleased)], beta)

        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        self.assertEqual(self.release("v1.8.0"), published)
        self.assertEqual(self.release("beta-channel")[manifest_name(unreleased)], beta)

    def test_the_first_stable_release_can_leave_mods_out(self):
        sha = self.commit(version="1.0.0")
        for _ in range(2):  # the second is a re-run
            self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
            self.assertEqual(self.release("v1.0.0"), built_files("randomizer", "1.0.0", 2))
            self.assertEqual(self.beta_versions(), {"randomizer": "1.0.0"})
        self.assertNotIn("Download them from their own releases", self.release_info("v1.0.0")["body"])
        self.assertEqual(self.main_version(), "1.0.1")

    def test_a_manifest_that_cannot_be_copied_stops_the_release(self):
        sha = self.seed_shared_change()
        before = self.release("beta-channel")
        self.break_gh(["release", "download", "v1.7.0", "--pattern", manifest_name(OTHERS[0])])
        self.assert_fails(self.run_release("--stable", sha, "randomizer"))
        self.assertIsNone(self.release("v1.8.0"))
        self.assertEqual(self.release("beta-channel"), before)
        self.assertEqual(self.main_version(), "1.8.0")

        # Nothing was published, so a new run's choice counts.
        self.break_gh()
        self.assert_succeeds(self.run_release("--stable", sha, OTHERS[0]))
        self.assertEqual(self.release_info("v1.8.0")["name"], f"{player_name(OTHERS[0])} 1.8.0")

    def test_a_mod_whose_named_release_is_gone_can_be_released_instead(self):
        mod = OTHERS[0]
        self.seed_release("1.6.0")
        self.seed_release("1.7.0", carried=[edition for edition in EDITIONS if edition != mod], copied_from="1.6.0")
        self.delete_release("v1.6.0")
        sha = self.commit(version="1.8.0")
        run = self.run_release("--stable", sha, "randomizer")
        self.assert_fails(run)
        self.assertIn(f"check {player_name(mod)} too in a new run", run.stdout)
        self.assertIsNone(self.release("v1.8.0"))

        self.assert_succeeds(self.run_release("--stable", sha, "randomizer", mod))
        self.assertEqual(self.beta_versions()[mod], "1.8.0")

    def test_a_push_finishes_a_release_whose_missing_manifest_cannot_be_copied(self):
        sha = self.seed_shared_change()
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        os.remove(os.path.join(self.root, "releases", "v1.8.0", "assets", manifest_name(OTHERS[0])))
        sha = self.commit(version="1.8.0")  # the first run stopped before its bump
        self.git("--git-dir", self.origin, "tag", "--force", "v1.8.0", sha, cwd=self.root)
        self.break_gh(["release", "download", "v1.7.0", "--pattern", manifest_name(OTHERS[0])])
        run = self.run_release("--stable", sha, "randomizer")
        self.assert_fails(run)
        self.assertIn("the next push to main finishes the rest", run.stdout)
        self.assertNotIn("too in a new run", run.stdout)
        self.assertEqual(self.main_version(), "1.8.0")

        self.assert_succeeds(self.run_release("--prerelease", self.change()))
        self.assertEqual(self.main_version(), "1.8.1")

    def test_the_notes_say_when_the_list_of_changes_covers_mods_left_out(self):
        sentence = "may include changes to mods that aren't in this release"
        self.seed_release("1.7.0")
        sha = self.commit(version="1.8.0")
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        self.assertNotIn(sentence, self.release_info("v1.8.0")["body"])

        self.change(OTHERS[0])
        sha = self.commit(version="1.9.0")
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        ours, generated = self.release_info("v1.9.0")["body"].split("**Full Changelog**")
        self.assertIn(sentence, ours.split("their own releases:")[1])
        self.assertNotIn(sentence, generated)

    def test_a_missing_or_unknown_choice_publishes_nothing(self):
        sha = self.seed_shared_change()
        before = self.release("beta-channel")
        for choice in ([], ["nosuchmod"], ["randomizer", "nosuchmod"], [""]):
            with self.subTest(choice=choice):
                run = self.run_release("--stable", sha, *choice)
                self.assertNotEqual(run.returncode, 0, run.stdout)
                self.assertIsNone(self.release("v1.8.0"))
                self.assertEqual(self.release("beta-channel"), before)
                self.assertEqual(self.main_version(), "1.8.0")

    def test_a_rerun_with_another_choice_keeps_the_published_mods(self):
        sha = self.seed_shared_change()
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        published, info = self.release("v1.8.0"), self.release_info("v1.8.0")

        same = self.run_release("--stable", sha, "randomizer", build=3)
        self.assert_succeeds(same)
        self.assertNotIn("::warning::", same.stdout)
        for choice in ([OTHERS[0]], EDITIONS):
            with self.subTest(choice=choice):
                other = self.run_release("--stable", sha, *choice, build=3)
                self.assert_succeeds(other)
                warning, = (line for line in other.stdout.splitlines() if line.startswith("::warning::"))
                kept, offered = warning.split("To release ")
                self.assertIn("Freelancer Randomizer", kept)
                self.assertNotIn("Freelancer Randomizer", offered)
                for edition in set(choice) - {"randomizer"}:
                    self.assertIn(player_name(edition), offered)
                self.assertIn("once main says 1.8.1", offered)
                self.assertIn(warning[len("::warning::"):], self.summary)
                self.assertEqual((self.release("v1.8.0"), self.release_info("v1.8.0")), (published, info))

    def test_a_rerun_with_fewer_mods_offers_no_other_release(self):
        sha = self.seed_shared_change()
        self.assert_succeeds(self.run_release("--stable", sha, *EDITIONS))
        run = self.run_release("--stable", sha, "randomizer")
        self.assert_succeeds(run)
        self.assertIn("::warning::", run.stdout)
        self.assertNotIn("To release ", run.stdout)

    def test_a_rerun_adds_the_manifest_of_a_mod_left_out(self):
        sha = self.seed_shared_change()
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        published = self.release("v1.8.0")
        os.remove(os.path.join(self.root, "releases", "v1.8.0", "assets", manifest_name(OTHERS[0])))
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer", build=3))
        self.assertEqual(self.release("v1.8.0"), published)


class PrereleaseTest(ReleaseTest):
    """A push to main: the mods that changed."""

    def test_only_the_changed_mods_are_published(self):
        self.seed_release("1.7.0")
        self.commit(version="1.7.1")
        sha = self.change(OTHERS[0])
        self.assert_succeeds(self.run_release("--prerelease", sha))
        expected = {manifest_name(edition): self.release("v1.7.0")[manifest_name(edition)] for edition in EDITIONS}
        expected.update(built_files(OTHERS[0], "1.7.1", 2))
        self.assertEqual(self.release("v1.7.1"), expected)
        info = self.release_info("v1.7.1")
        self.assertEqual((info["latest"], info["prerelease"]), (False, True))
        self.assertEqual(self.beta_versions(), {**dict.fromkeys(EDITIONS, "1.7.0"), OTHERS[0]: "1.7.1"})
        self.assertEqual(self.main_version(), "1.7.2")

    def test_nothing_is_published_when_no_mod_changed(self):
        self.seed_release("1.7.0")
        self.commit(version="1.7.1")
        sha = self.commit({"README.md": "Words\n"})
        self.assert_succeeds(self.run_release("--prerelease", sha))
        self.assertIsNone(self.release("v1.7.1"))
        self.assertEqual(self.main_version(), "1.7.1")

    def test_a_mod_the_last_release_has_no_manifest_for_is_published(self):
        self.seed_release("1.7.0", without=[OTHERS[-1]])
        sha = self.commit(version="1.7.1")
        self.assert_succeeds(self.run_release("--prerelease", sha))
        self.assertEqual(self.release_info("v1.7.1")["name"], f"{player_name(OTHERS[-1])} 1.7.1")
        self.assertEqual(self.beta_versions()[OTHERS[-1]], "1.7.1")

    def test_a_mod_whose_manifest_cannot_be_copied_is_published(self):
        self.seed_release("1.7.0")
        self.commit(version="1.7.1")
        sha = self.change("randomizer")
        self.break_gh(["release", "download", "v1.7.0", "--pattern", manifest_name(OTHERS[0])])
        self.assert_succeeds(self.run_release("--prerelease", sha))
        self.assertEqual(self.release_info("v1.7.1")["name"],
                         f"Freelancer Randomizer & {player_name(OTHERS[0])} 1.7.1")

    def test_a_choice_of_mods_is_refused(self):
        self.seed_release("1.7.0")
        self.commit(version="1.7.1")
        sha = self.change()
        self.assertNotEqual(self.run_release("--prerelease", sha, "randomizer").returncode, 0)
        self.assertIsNone(self.release("v1.7.1"))


class BetaChannelTest(ReleaseTest):
    """What beta-channel holds after a release: the manifest of a mod left out, and its own title and notes."""

    def setUp(self):
        super().setUp()
        self.mod = OTHERS[0]
        self.manifest = manifest_name(self.mod)
        self.seed_release("1.7.0")
        self.seed_release("1.7.1")
        self.sha = self.commit(version="1.8.0")

    def set_beta_manifest(self, content):
        path = os.path.join(self.root, "releases", "beta-channel", "assets", self.manifest)
        if content is None:
            os.remove(path)
        else:
            write_file(path, content)

    def test_a_manifest_that_cannot_be_read_back_is_left_as_is(self):
        for call in (["download", "beta-channel", "--pattern", self.manifest],
                     ["view", "beta-channel", "--json", "assets"]):
            with self.subTest(call=call):
                self.break_gh(["release", *call])
                run = self.run_release("--stable", self.sha, "randomizer")
                self.assert_succeeds(run)
                self.assertIn("::warning::", run.stdout)
                self.assertEqual(self.beta_versions()[self.mod], "1.7.1")

    def test_a_missing_or_unreadable_manifest_is_replaced(self):
        for content in (None, "not a manifest\n", '{"version":"newest"}\n'):
            with self.subTest(content=content):
                self.set_beta_manifest(content)
                self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
                self.assertEqual(self.release("beta-channel")[self.manifest], self.release("v1.7.0")[self.manifest])

    def test_a_withdrawn_build_is_replaced(self):
        self.delete_release("v1.7.1")
        self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
        self.assertEqual(self.beta_versions()[self.mod], "1.7.0")

    def test_another_file_for_the_same_version_is_replaced(self):
        self.set_beta_manifest(built_files(self.mod, "1.7.0", 9)[self.manifest])
        self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
        self.assertEqual(self.release("beta-channel")[self.manifest], self.release("v1.7.0")[self.manifest])

    def test_an_outdated_title_or_description_is_replaced(self):
        self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
        current = self.release_info("beta-channel")
        for outdated in ({"body": "Older words"}, {"name": "Older title"}):
            with self.subTest(outdated=outdated):
                self.set_release_info("beta-channel", **outdated)
                self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
                self.assertEqual(self.release_info("beta-channel"), current)

    def test_a_description_with_other_line_endings_is_not_edited(self):
        self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
        self.set_release_info("beta-channel", body=self.release_info("beta-channel")["body"] + "\r\n")
        before = self.release_info("beta-channel")
        self.assert_succeeds(self.run_release("--stable", self.sha, "randomizer"))
        self.assertEqual(self.release_info("beta-channel"), before)

    def test_versions_are_compared_as_numbers(self):
        self.seed_release("1.9.0")
        self.seed_release("1.10.0", carried=["randomizer"], copied_from="1.9.0")
        self.seed_release("1.10.1")
        sha = self.commit(version="1.11.0")
        self.assert_succeeds(self.run_release("--stable", sha, "randomizer"))
        self.assertEqual(self.beta_versions(), {"randomizer": "1.11.0", **dict.fromkeys(OTHERS, "1.10.1")})


class ChosenModsTest(unittest.TestCase):
    def choose(self, boxes):
        text = boxes if isinstance(boxes, str) else json.dumps(boxes, indent=2)
        return subprocess.run([BASH, os.path.join(SCRIPTS, "chosen-mods.sh"), text], capture_output=True, text=True)

    def boxes(self, *checked):
        return {edition: edition in checked for edition in reversed(EDITIONS)}

    def assert_refused(self, boxes, *words):
        run = self.choose(boxes)
        self.assertEqual((run.returncode, run.stdout), (1, ""), run.stderr)
        errors = [line for line in run.stderr.splitlines() if line.startswith("::error::")]
        self.assertEqual(len(errors), 1, run.stderr)
        for word in words:
            self.assertIn(word, errors[0])

    def test_the_checked_mods_are_printed_in_order(self):
        for checked in (EDITIONS[:1], EDITIONS[-1:], EDITIONS[1:3], EDITIONS):
            with self.subTest(checked=checked):
                run = self.choose(self.boxes(*checked))
                self.assertEqual((run.returncode, run.stdout), (0, " ".join(checked) + "\n"), run.stderr)

    def test_a_mod_without_a_checkbox_is_refused(self):
        boxes = self.boxes("randomizer")
        del boxes[EDITIONS[-1]]
        self.assert_refused(boxes, EDITIONS[-1], ".github/workflows/release-minor.yaml")

    def test_a_checkbox_without_a_mod_is_refused(self):
        for checked in (True, False):
            with self.subTest(checked=checked):
                self.assert_refused({**self.boxes("randomizer"), "nosuchmod": checked}, "nosuchmod")

    def test_checking_no_mod_is_refused(self):
        self.assert_refused(self.boxes())

    def test_unreadable_checkboxes_are_refused(self):
        for text in ("", "{", "null", "[]", '"randomizer"', json.dumps(dict.fromkeys(EDITIONS, "yes"))):
            with self.subTest(text=text):
                self.assert_refused(text)


if __name__ == "__main__":
    unittest.main()
