# Freelancer Randomizer

![Freelancer Randomizer](banner/FreelancerRandomizer-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Every mission plays a little differently. Weapon rarity, guard AI, and payouts all vary, and maps can turn up in layouts Freelancer never uses, like Sapienza: Landslide. Settings has dozens more options, including shuffled locked doors, swapped enforcers, and notifications helping you find and identify guns you don't own. One-click updater included, so you're always current.

**Just want the fixes?** [Freelancer Essentials](ESSENTIALS.md) has only the quality-of-life features, with no randomness and no difficulty changes.

**Playing outside Freelancer too?** Two smaller mods each bring one of these features to campaign missions and Freelancer. They can run in escalations too, once you turn that on. They never affect elusive targets or sniper missions.

- [Backup Investigations](BACKUP.md): when a guard radios in a noise and never reports back, another guard may come to check.
- [Loud Footsteps](FOOTSTEPS.md): guards hear 47's footsteps and come to check.

Each mod is its own download, and you can [run them together](#running-several-of-these-mods).

## Features

Turn on and tune each feature in the in-game **Settings** tab.

### Loadout

- Empty gear slots filled from gear you own
  - Gear wall items go back after the mission
  - Gear suits the objectives
- Your briefcase may come as another model, a flower bouquet, or a leather bag, at the chance you set
  - Like the Golden Briefcase or a Club Boom flightcase, picked from the ones you don't rule out
  - Bouquets and bags only hold items that fit

### Suppliers

- Even odds on every supplier weapon
- Crates stock new items, map finds, and unowned guns and tools

### Weapons

- Weapon rarities shuffled each campaign
  - Slot cost follows rarity
- Guards carry random weapons their outfit allows

### Maps

- Missions may look like:
  - Bonus missions
  - Elusive targets
  - Escalations
  - Special assignments
- Start blended in at a bench, railing, or table
- Even odds across all starting spots
- Shuffled door locks
- Targets swap with other NPCs
- Enforcers swap with other NPCs

### AI

- Random AI difficulty, leaning harder
  - Random guard senses
- Guards hear and investigate footsteps
  - Only where you aren't allowed to be: when you're trespassing or in a hostile area
- Take down an investigating guard, and backup may come

### Objectives & payouts

- Common and prestige objectives shuffled each campaign
  - Objectives can be taken out of rotation
  - See them in the Status tab
- Random objective payouts
  - Jackpots: common objectives sometimes pay 5,000 extra
- Random cash in safes, crates, couriers, and New York's vault

### Quality-of-life features

Freelancer Essentials has these too.

- Free coin (bird's nest)
- Free fish (fishing)
- Free lethal poison (shack distilled mushroom)
- Free makeshift explosive (garage explosive bench)
- Holsterable mace
- Label NPCs carrying items you don't own
  - Label range
  - Also label keys you don't have
- Long melee weapons fit in a briefcase
- Rusty nails when you bring no lockpick
  - Rusty nails given
- Show notification when picking up an unowned weapon or tool
- Sniper rifles legal where guns are
- Fix Arrange Meeting
- Mark suspects' looks in the camera
- Sick NPCs prefer going where you can kill them
  - How strongly they prefer those places
- Skip the penalty for deaths you didn't cause
- Small supplier busy zones
- Bird's nest coin always spawns
- Scripted fishing catches

### Good to know

**Scope.** The mod changes Freelancer missions and the safehouse only. For backup guards or footsteps in campaign missions, add [Backup Investigations](BACKUP.md) or [Loud Footsteps](FOOTSTEPS.md). Both can also run in escalations, which are off until you turn them on.

**Campaigns.** Most picks last the whole campaign, so a restart gives the same picks.

**Status tab.** It shows this mission's picks and payouts. When you pick a syndicate, it shows each campaign's common objectives.

**Showdowns.** Targets aren't shuffled, and there are no blend starts. Map variants marked `*` ("Not in showdowns") are skipped.

**Full map variants.** Some variants, like Sapienza: Landslide, need map files built from your own game files. The mod builds them when **Full map variants** is on, and again after a game or mod update. It takes a few seconds. If a game update breaks a variant, it shows as (unavailable) until a mod update fixes it. To get that update sooner, keep **Check for updates** on, or turn on **Install updates automatically**.

## Installation

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Open the [releases page](../../releases) and find the newest release that lists `FreelancerRandomizer-<version>.zip` under **Assets**. Not every release has it. Download that zip. A release marked **Pre-release** is a Beta version.
3. Close the game. Open the game's folder (in Steam: right-click the game, then **Manage** > **Browse local files**; on a Steam Deck, in Desktop Mode). Copy the zip's `Retail` folder into it. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **FreelancerRandomizer** in the mod list, then restart the game.
5. Press `~` and click **Freelancer Randomizer** for the settings. Changes apply from the next mission start, restart, or safehouse visit, except the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### Updating

Freelancer Randomizer checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates. Under **Update channel**, choose **Stable** for stable releases only, or **Beta** for every change as soon as it's released. Switching back to Stable keeps your version until a newer stable release is out.

Three settings in the Settings tab (**General**) control this:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Switching back to Stable keeps your version until a newer stable release is out. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

The version number can jump. All four mods share version numbers, and each skips the releases where it didn't change.

To update by hand, repeat installation steps 2 and 3.

### Uninstalling

1. Turn off **Full map variants** (Settings tab, Maps > Map variants).
2. Restart the game once. This removes the mod's map files from the game's `Runtime` folder.
3. Turn FreelancerRandomizer off in the SDK's mod list, or delete `Retail/mods/FreelancerRandomizer.dll`.
4. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `FreelancerRandomizer`, in upper or lower case.

Already removed the mod before step 1? Its map files are still there. Put the DLL back (or turn it back on), do steps 1 and 2, then remove it again.

### Running several of these mods

**Freelancer Essentials.** You don't need both. Freelancer Randomizer has every Freelancer Essentials feature.

While Freelancer Randomizer is on, Freelancer Essentials pauses and changes nothing. At each game start, Freelancer Randomizer copies the Essentials settings you changed since its last copy. The first time, that's every setting you changed from its default. Its window tells you when it copied something.

You don't need Freelancer Essentials anymore, so uninstalling it is optional but recommended. Close the game and delete `FreelancerEssentials.dll` and `freelanceressentials.ini` from `Retail/mods`.

Want to keep using Freelancer Essentials instead? Turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game. Freelancer Essentials then runs again by itself. Changes you made in Freelancer Randomizer aren't copied back to Freelancer Essentials.

**Backup Investigations and Loud Footsteps.** Run either or both beside Freelancer Randomizer. While Freelancer Randomizer is on, it handles Freelancer with its own settings, and they work only in the other places you chose: campaign missions, escalations, or both. The first time you start the game with one of them and Freelancer Randomizer on, Freelancer Randomizer copies the settings you changed in it. It does this once. Its window shows one notice per game start, so when it copies settings from several mods at once, only the log may mention some of them.

If you play only Freelancer, you don't need them beside Freelancer Randomizer. They also run beside Freelancer Essentials.

## Troubleshooting

- **Logs**: `Retail/mods/FreelancerRandomizer.log`, and `FreelancerRandomizer.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `FreelancerRandomizer.new.log`.
- **Reporting a bug**: press `~`, click **Freelancer Randomizer**, and open the **Report a bug** tab. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again: after two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](../../issues/new?template=bug_report.yml) and attach both logs. They hold your items, campaign seeds, and file paths, so check them before you share them.
- **Advanced settings**: **Logs** only changes what goes in the log. Leave **Testing tools** off when you play; two of them change where 47 starts.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Status tab says so.
- **A map variant shows as (unavailable)**: a game update changed it. The mod edits some variants to fit Freelancer, so it turns off any variant whose files changed. A mod update turns it back on once it's tested. To get that update sooner, keep **Check for updates** on, or turn on **Install updates automatically**.
- **`FreelancerRandomizer.dll.old`**: the version an update replaced. The mod deletes it at the next game start.

## Building from source

This part is for developers. Everything builds in Docker, so you don't need Windows. It works on x86_64 and arm64 hosts.

```sh
scripts/test.sh       # build and run the unit tests
scripts/build.sh      # build every mod's DLL and PDB in build/
scripts/format.sh     # format src/ and tests/ (--check: fail on a diff instead)
scripts/package.sh    # make every mod's player zip and update manifest in build/
```

The repository builds four mods, or editions, from the same sources:

- **Freelancer Randomizer**: `build/FreelancerRandomizer.dll`, with every feature.
- **Freelancer Essentials**: `build/FreelancerEssentials.dll`, with only the quality-of-life features.
- **Backup Investigations**: `build/BackupInvestigations.dll`, with only the backup guards.
- **Loud Footsteps**: `build/LoudFootsteps.dll`, with only the footsteps.

`src/core/Edition.cpp` lists which feature groups each edition has. `src/guards` holds the code all but Freelancer Essentials share. `scripts/lib/mods.sh` lists the mods for the scripts, and which source folders each one doesn't compile. Keep it in step with `CMakeLists.txt`: `package.sh` uses it to spot an outdated DLL, and `release.sh` to tell which mods changed.

Good to know about the scripts:

- The first run builds the Docker image. It downloads the Windows SDK, which takes a while, and accepts Microsoft's license for it (`xwin --accept-license`).
- `test.sh` and `build.sh` fetch the ZHMModSDK DevPkg into `third_party/devpkg` when it's missing or out of date.
- `package.sh` runs outside Docker and needs `zip`. It refuses a DLL older than its own sources, so run `build.sh` first. At the end, it prints the quality-of-life features from this README and the features from `ESSENTIALS.md`, one list after the other. Check by eye that they match.
- Adding or changing a quality-of-life feature? Update its line in both `README.md` and `ESSENTIALS.md`.
- `test.sh` doesn't run the Python tool tests. CI runs `python3 -I -m unittest discover -s <dir> -p 'test_*.py'` in each folder that has them.

### Options

- `scripts/test.sh -tc="stock steer*"`: extra arguments go to doctest.
- `FR_SANITIZE=address,undefined scripts/test.sh`: run the tests under ASan and UBSan.
- `FR_SANITIZE=thread scripts/test.sh`: run the tests under TSan.
- `FR_EDITIONS=essentials scripts/build.sh`: build one edition, for quick local work. The names are `randomizer`, `essentials`, `backup`, and `footsteps`; separate several with commas. `both` means `randomizer` and `essentials`. Without it, all four build.
- `FR_DWARF=OFF scripts/build.sh`: leave out DWARF debug info. It's on by default, for GDB under Proton. Release builds leave it out.
- `DOCKER_CPUS=<n>`: CPUs for the container. The default is two-thirds of Docker's.
- `FR_IMAGE_PREBUILT=1`: skip building the `fl-randomizer-build` image and use the one already loaded (the scripts stop if there is none). CI sets it after building the image with Buildx.

### The Docker lock

`test.sh`, `build.sh`, `format.sh`, and `build-variant-pkg.sh` share one machine-wide lock with other HITMAN mod checkouts, so only one runs at a time. To hold the lock across several commands, wrap them in `scripts/locked.sh`:

```sh
scripts/locked.sh bash -c 'scripts/format.sh && scripts/build.sh'
```

### The map package

Some map variants need game files the mod can't ship. So the DLL carries recipes instead, in `src/randomizer/mod/VariantRecipes.inc`. A recipe copies pieces of the player's own game files. Its literal bytes never hold a run of 32 or more bytes from any of its sources.

At game start, the mod:

1. finds each recipe's sources in `Runtime` (the newest copy);
2. checks them;
3. writes `Runtime/chunk<N>patch290.rpkg`;
4. records the result in `freelancerrandomizer-packages.txt` next to the DLL.

Later starts skip all this until a source or the mod changes.

- A variant whose sources changed shows as (unavailable) in the settings.
- Turning off **Full map variants** removes the packages.
- If loading a variant never finishes (a crash or quit), the mod turns it off at the next start. The Settings tab then offers to try it again.

**Making recipes.** `scripts/build-variant-pkg.sh` makes them from your own extracted game files; `--help` lists what it needs. It runs outside Docker and needs host `python3`, ZHMTools ResourceTool, and a hash list. On arm64 it runs an amd64 container under emulation. Its intermediates hold game data, so they stay in a gitignored work folder (`build-variants/` by default). `package.sh` refuses a source that includes anything from the gitignored `src/randomizer/mod/generated/`.

**Testing recipes.** `FR_RECIPE_E2E=<folder> scripts/test.sh` rebuilds every package from real game files. Each must match a known-good copy. `<folder>` is a gitignored `build-*/` folder, given relative to the repository. It holds:

- `runtime/`: the game's `Runtime` packages, or hard links to them
- `reference/`: known-good `chunk<N>patch290.rpkg` files

The rebuilt packages land in `installed/` inside it. CI doesn't run this test.

### Deploying to a test machine

These scripts copy files over ssh to a Linux machine running the game through Proton, such as a Steam Deck with ssh on. Copy `scripts/local.env.example` to `scripts/local.env` (it's gitignored) and set:

- `DECK_HOST`: the ssh target, for example `deck@steamdeck.local`
- `GAME_DIR` (optional): the game folder, if it isn't in the default Steam library

Environment variables override `local.env`.

- `scripts/deploy.sh`: copy `build/FreelancerRandomizer.dll` to `Retail/mods/` and enable it in `mods.ini`. Start the game once with the SDK first, so `mods.ini` exists. It also deletes the updater's `.dll.old` and `.dll.new` files, and any other spelling of the DLL. Under Proton, a second spelling could be the one that loads.
- `scripts/fetch-log.sh`: copy both logs into `logs/`, with a timestamp in their names.
- `scripts/ini-set.sh <ini name> <section> key=value ...`: change settings in an ini file in the mods folder. For example, `scripts/ini-set.sh freelancerrandomizer.ini settings footsteps=false`.

Add `--essentials`, `--backup`, or `--footsteps` to `deploy.sh` or `fetch-log.sh` to work on that mod's DLL and logs instead.

`deploy.sh` and `ini-set.sh` refuse to run while the game is running.

### Testing the updater

The updater only offers a release newer than the build, so fake an older version. After one game start (which writes the `[updates]` section), run `scripts/ini-set.sh freelancerrandomizer.ini updates test_current_version=0.9.0`. The next check treats the build as 0.9.0 and offers the channel's release: click **Update** in the mod's window, or with `auto_update` on, it installs at start-up.

- **Stable** checks the release marked Latest. **Beta** checks `beta-channel`, the newest release of either kind. Switch in the Settings tab, or with `scripts/ini-set.sh freelancerrandomizer.ini settings update_channel=beta`.
- The log's `updates:` lines (`scripts/fetch-log.sh`) name the channel and the result.
- Clear the override afterward, or the next start offers or installs that release again: `scripts/ini-set.sh freelancerrandomizer.ini updates test_current_version=`. Reset `update_channel` and `auto_update` too if you changed them.

### Continuous integration

GitHub Actions (`.github/workflows/pipeline.yaml`) runs on every push. Its build (`.github/workflows/build.yaml`, which **Release minor** also runs) runs these jobs in parallel:

- **Unit tests**, one job each for the plain run and the two sanitizer runs (address and undefined behavior; thread).
- **Build and package**, which:
  1. runs the Python tool tests;
  2. builds and packages all four mods, changed or not;
  3. checks the formatting;
  4. uploads each mod's DLL, PDB, zip, and manifest as build artifacts.

Each job builds the Docker image with Buildx from layers kept in the GitHub Actions cache, so the Windows SDK is downloaded only when the cache is cold or `docker/` changes. Only the build job writes the cache. The jobs set `FR_IMAGE_PREBUILT=1`, so the scripts use that image instead of building their own.

A newer push cancels an older run, except on `main`, where runs wait their turn.

Each manifest holds the version, the oldest ZHMModSDK the build runs on (`min_sdk`), and the DLL's SHA-256 and size. Each mod has its own: `manifest.json` for Freelancer Randomizer, and `essentials-manifest.json`, `backup-manifest.json`, and `footsteps-manifest.json` for the others. Each mod's updater reads its manifest from the latest stable release, or from the `beta-channel` release on the Beta channel. It downloads the DLL from the release of the version the manifest names, and installs it only if it matches.

A push to `main` also publishes the version `CMakeLists.txt` sets as a pre-release tagged `v<version>` (a patch version, `X.Y.Z` with Z at least 1), and points the `beta-channel` release at the newest release's four manifests. Then it commits the next patch version to `main`. **Release minor** in Actions (Run workflow) publishes the next minor version, `X.Y.0`, as the stable release marked Latest, then commits `X.Y.1`. Both run `scripts/release.sh`.

All four mods share one version number, but a release carries only the mods that changed since the previous release (for a stable release, the last `X.Y.0`). A mod changed when something its DLL is built from did: a source folder it compiles, `CMakeLists.txt` (apart from the version), `cmake/`, `docker/`, or the pinned DevPkg. Docs, tests, and scripts don't count. A stable release also carries any mod released since the last `X.Y.0`, even if its change was taken back. An unchanged mod gets only its manifest, copied from the previous release, so its updater still finds the version that has its DLL. If no mod changed, a push publishes nothing and keeps the version, and **Release minor** publishes all four.

To choose the email its version commits use, set a `GIT_EMAIL` repository secret. The default is the GitHub Actions bot's.

## License

Freelancer Randomizer is free software under the GNU General Public License, version 3 (see [LICENSE](LICENSE)).

Freelancer Randomizer is fan-made and not affiliated with or endorsed by IO Interactive A/S; HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.

Freelancer Randomizer includes code from other projects: `cmake/clang-cl.cmake` comes from [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) (GPL-3.0), and `tests/doctest.h` is [doctest](https://github.com/doctest/doctest) (MIT; see [tests/doctest.LICENSE.txt](tests/doctest.LICENSE.txt)).
