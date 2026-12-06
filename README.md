# Freelancer Randomizer

![Freelancer Randomizer](banner/FreelancerRandomizer-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Every mission plays a little differently. Weapon rarity, guard AI, and payouts all vary, and maps can turn up in layouts Freelancer never uses, like Sapienza: Landslide. Settings has dozens more options, including shuffled locked doors, swapped enforcers, and notifications helping you find and identify guns you don't own. One-click updater included, so you're always current.

## Features

Turn on and tune each feature in the in-game **Settings** tab.

### Loadout

- Empty gear slots filled from gear you own
  - Gear wall items go back after the mission
  - Gear suits the objectives
- Free lockpick, explosive, poison, coin, and fish
  - Only when you bring none
  - Don't own a lockpick? You get nails or a slow one
- Notification when you pick up unowned weapons or tools
- Labels on NPCs carrying unowned weapons, tools, or keys

### Suppliers

- Even odds on every supplier weapon
- Smaller supplier busy zone
- Crates stock new items, map finds, and unowned guns and tools

### Weapons

- Weapon rarities shuffled each campaign
  - Slot cost follows rarity
- Sniper rifles legal wherever guns are
- Holsterable mace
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
- Take down an investigating guard, and backup may come
- Sick NPCs vomit where 47 can kill them

### Objectives & payouts

- Common and prestige objectives shuffled each campaign
  - Objectives can be taken out of rotation
  - See them in the Status tab
- Random objective payouts
  - Jackpots: common objectives sometimes pay 5,000 extra
- Random cash in safes, crates, couriers, and New York's vault

### Miscellaneous

- Arrange Meeting objectives no longer get stuck
- Bird's nest coin always appears
- Scripted first fishing catches

### Good to know

**Scope.** The mod changes Freelancer missions and the safehouse only.

**Campaigns.** Most picks last the whole campaign, so a restart gives the same picks.

**Status tab.** It shows this mission's picks and payouts. When you pick a syndicate, it shows each campaign's common objectives.

**Showdowns.** Targets aren't shuffled, and there are no blend starts. Map variants marked `*` ("Not in showdowns") are skipped.

**Full map variants.** Some variants, like Sapienza: Landslide, need map files built from your own game files. The mod builds them when **Full map variants** is on, and again after a game or mod update. It takes a few seconds. If a game update breaks a variant, it shows as (unavailable) until a mod update fixes it. To get that update sooner, keep **Check for updates** on, or turn on **Install updates automatically**.

## Installation

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Download `FreelancerRandomizer-<version>.zip` from the [latest release](../../releases/latest).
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

To update by hand, download the latest release and repeat installation steps 2 and 3.

### Uninstalling

1. Turn off **Full map variants** (Settings tab, Maps > Map variants).
2. Restart the game once. This removes the mod's map files from the game's `Runtime` folder.
3. Turn FreelancerRandomizer off in the SDK's mod list, or delete `Retail/mods/FreelancerRandomizer.dll`.
4. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `FreelancerRandomizer`, in upper or lower case.

Already removed the mod before step 1? Its map files are still there. Put the DLL back (or turn it back on), do steps 1 and 2, then remove it again.

## Troubleshooting

- **Logs**: `Retail/mods/FreelancerRandomizer.log`, and `FreelancerRandomizer.prev.log` for the session before.
- **Reporting a bug**: [open an issue](../../issues), attach both logs, and say what you did and roughly when. Logs hold your items, campaign seeds, and file paths, so check them before you share them.
- **Advanced settings**: **Logs** only changes what goes in the log. Leave **Testing tools** off when you play; one of them changes where 47 starts.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Status tab says so.
- **A map variant shows as (unavailable)**: a game update changed it. The mod edits some variants to fit Freelancer, so it turns off any variant whose files changed. A mod update turns it back on once it's tested. To get that update sooner, keep **Check for updates** on, or turn on **Install updates automatically**.
- **`FreelancerRandomizer.dll.old`**: the version an update replaced. The mod deletes it at the next game start.

## Building from source

This part is for developers. Everything builds in Docker, so you don't need Windows. It works on x86_64 and arm64 hosts.

```sh
scripts/test.sh       # build and run the unit tests
scripts/build.sh      # build build/FreelancerRandomizer.dll and build/FreelancerRandomizer.pdb
scripts/format.sh     # format src/ and tests/ (--check: fail on a diff instead)
scripts/package.sh    # make the player zip and manifest.json in build/
```

- The first run builds the Docker image. It downloads the Windows SDK, which takes a while, and accepts Microsoft's license for it (`xwin --accept-license`).
- `test.sh` and `build.sh` fetch the ZHMModSDK DevPkg into `third_party/devpkg` when it's missing or out of date.
- `package.sh` runs outside Docker and needs `zip`. It refuses a DLL older than the source, so run `build.sh` first.
- `test.sh` doesn't run the Python tool tests. CI runs `python3 -I -m unittest discover -s <dir> -p 'test_*.py'` in each folder that has them.

### Options

- `scripts/test.sh -tc="stock steer*"`: extra arguments go to doctest.
- `FR_SANITIZE=address,undefined scripts/test.sh`: run the tests under ASan and UBSan.
- `FR_SANITIZE=thread scripts/test.sh`: run the tests under TSan.
- `FR_DWARF=OFF scripts/build.sh`: leave out DWARF debug info. It's on by default, for GDB under Proton. Release builds leave it out.
- `DOCKER_CPUS=<n>`: CPUs for the container. The default is two-thirds of Docker's.

### The Docker lock

`test.sh`, `build.sh`, `format.sh`, and `build-variant-pkg.sh` share one machine-wide lock with other HITMAN mod checkouts, so only one runs at a time. To hold the lock across several commands, wrap them in `scripts/locked.sh`:

```sh
scripts/locked.sh bash -c 'scripts/format.sh && scripts/build.sh'
```

### The map package

Some map variants need game files the mod can't ship. So the DLL carries recipes instead, in `src/mod/VariantRecipes.inc`. A recipe copies pieces of the player's own game files. Its literal bytes never hold a run of 32 or more bytes from any of its sources.

At game start, the mod:

1. finds each recipe's sources in `Runtime` (the newest copy);
2. checks them;
3. writes `Runtime/chunk<N>patch290.rpkg`;
4. records the result in `freelancerrandomizer-packages.txt` next to the DLL.

Later starts skip all this until a source or the mod changes.

- A variant whose sources changed shows as (unavailable) in the settings.
- Turning off **Full map variants** removes the packages.
- If loading a variant never finishes (a crash or quit), the mod turns it off at the next start. The Settings tab then offers to try it again.

**Making recipes.** `scripts/build-variant-pkg.sh` makes them from your own extracted game files; `--help` lists what it needs. It runs outside Docker and needs host `python3`, ZHMTools ResourceTool, and a hash list. On arm64 it runs an amd64 container under emulation. Its intermediates hold game data, so they stay in a gitignored work folder (`build-variants/` by default). `package.sh` refuses a source that includes anything from the gitignored `src/mod/generated/`.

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

`deploy.sh` and `ini-set.sh` refuse to run while the game is running.

### Testing the updater

The updater needs a release newer than the build under test, so the build fakes an older version. The target is the channel's release: the latest stable release on **Stable**, or `beta-channel` (the newest release of any kind) on **Beta**. Both have a `manifest.json` once **Release minor** has published the first stable release.

1. **Deploy the build under test.** Start the game and visit the safehouse once. Expect the green "Freelancer Randomizer updated to &lt;build version&gt;" notice. Posting it writes the `[updates]` section. Quit, then fake an older version: `scripts/ini-set.sh freelancerrandomizer.ini updates test_current_version=0.9.0`. To test Beta, also run `scripts/ini-set.sh freelancerrandomizer.ini settings update_channel=beta`.
2. **Manual path.** Start the game. At the first safehouse visit, expect the amber "available" notice, and the update box in the mod's window. Click **Update to &lt;target version&gt;**. Expect a progress bar, then "Update installed". Check `FreelancerRandomizer.log`: its updates lines name the channel.
3. **Check the files.** `Retail/mods` now holds the target release's DLL (same SHA-256, same spelling as before) and `FreelancerRandomizer.dll.old` (the build under test). After a restart, the log's first line names the target version.
4. **Auto path.** Redeploy, run `scripts/ini-set.sh freelancerrandomizer.ini settings auto_update=true`, and start the game. The log shows the install during startup. The first safehouse visit shows the green "has been installed" notice.
   - Turning on **Install updates automatically** while the box shows "Update available" installs at once instead. Then the log shows no startup install.
5. **Channel change.** Redeploy, run `scripts/ini-set.sh freelancerrandomizer.ini settings auto_update=false` (step 4 turned it on), and start the game. Once the box shows "Update available" (or the log says up to date), switch **Update channel**. The log says `update_channel changed; checking again`, then the other channel's result.
6. **Clean up.** Redeploy, then run:

   ```sh
   scripts/ini-set.sh freelancerrandomizer.ini settings auto_update=false update_channel=stable
   scripts/ini-set.sh freelancerrandomizer.ini updates test_current_version=
   ```

   Skip these, and the next start installs the target release again.

After the restart in step 3, the target release shows no "updated to" notice, since it is older than the build under test. While `test_current_version` is set, it offers itself again.

### Continuous integration

GitHub Actions (`.github/workflows/pipeline.yaml`) runs on every push. Its build (`.github/workflows/build.yaml`, which **Release minor** also runs):

1. runs the Python tool tests;
2. runs the unit tests, plain and under the sanitizers;
3. builds and packages the DLL;
4. checks the formatting;
5. uploads the DLL, PDB, zip, and `manifest.json` as build artifacts.

A newer push cancels an older run, except on `main`, where runs wait their turn.

`manifest.json` holds the version, the oldest ZHMModSDK the build runs on (`min_sdk`), and the DLL's SHA-256 and size. The in-game updater reads it from the latest stable release, or from the `beta-channel` release on the Beta channel. It installs that release's DLL only if it matches.

A push to `main` also publishes the version `CMakeLists.txt` sets as a pre-release tagged `v<version>` (a patch version, `X.Y.Z` with Z at least 1), with all four files, and points the `beta-channel` release at the newest release's `manifest.json`. Then it commits the next patch version to `main`. **Release minor** in Actions (Run workflow) publishes the next minor version, `X.Y.0`, as the stable release marked Latest, then commits `X.Y.1`. Both run `scripts/release.sh`.

To choose the email its version commits use, set a `GIT_EMAIL` repository secret. The default is the GitHub Actions bot's.

## License

Freelancer Randomizer is free software under the GNU General Public License, version 3 (see [LICENSE](LICENSE)).

Freelancer Randomizer is fan-made and not affiliated with or endorsed by IO Interactive A/S; HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.

Freelancer Randomizer includes code from other projects: `cmake/clang-cl.cmake` comes from [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) (GPL-3.0), and `tests/doctest.h` is [doctest](https://github.com/doctest/doctest) (MIT; see [tests/doctest.LICENSE.txt](tests/doctest.LICENSE.txt)).
