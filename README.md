# Freelancer Randomizer

![Freelancer Randomizer](banner/FreelancerRandomizer-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Every mission plays a little differently. Weapon rarity, guard AI, and payouts all vary, and maps can turn up in layouts Freelancer never uses, like Sapienza: Landslide. Settings has dozens more options, including shuffled locked doors, swapped enforcers, and notifications helping you find and identify guns you don't own. One-click updater included, so you're always current.

**Just want the fixes?** [Freelancer Essentials](ESSENTIALS.md) has only the quality-of-life features, with no randomness.

**Just want timed objectives adjusted to your playstyle and past performance?** [Personalized Timers](TIMERS.md) has only the time limits, with no random changes.

**Playing outside Freelancer too?** Two smaller mods each bring one of these features to campaign missions and Freelancer. They can run in escalations too.

- [Backup Investigations](BACKUP.md): when a guard radios in a noise and never reports back, another guard may come to check.
- [Loud Footsteps](FOOTSTEPS.md): guards hear 47's footsteps and come to check.

## Features

Turn on and tune each feature in the in-game **Settings** tab.

### Loadout

- Empty gear slots filled from gear you own
  - Gear wall items go back after the mission
  - Gear your objectives need comes first
- Your briefcase may come as another model, a flower bouquet, or a leather bag, at the chance you set
  - Like the Golden Briefcase or a Club Boom flightcase, picked from the ones you don't rule out
  - Bouquets and bags only hold items that fit
- Gear slots: a random number each syndicate, within your range (12 to 18 by default)

### Suppliers

- Suppliers offer guns and gear you don't own, at even odds
  - Empty gun slots get filled when the supplier has a gun you don't own
- Supply crates offer guns, tools, and items from around the map that you don't own

### Weapons

- Weapon rarities shuffled each syndicate
  - Slot cost follows rarity
- Guards carry random weapons their outfit allows

### Maps

- Missions may look like:
  - Bonus missions
  - Elusive targets
  - Escalations
  - Special assignments
- Start blended in at a bench, railing, or table
- Every starting spot is equally likely
- Shuffled door locks
- Targets swap with other NPCs
- Enforcers swap with other NPCs

### AI

- Random AI difficulty, leaning harder
  - Random guard senses
- Guards hear and investigate footsteps
  - Only where you aren't allowed to be: when you're trespassing or in a hostile area
- Take down a guard after he radios in a noise, and backup may come

### Objectives & payouts

- Common objectives shuffled each syndicate
- Random prestige objectives on the safehouse laptop, showdowns included
- Common and prestige objectives can be taken out of rotation
- Set the time limits of timed objectives
  - Time Trial: a base time per mission plus a time per target (2:00 each by default)
  - Reset times for Get Disguises and Silent Takedown (4:00 by default), Hide and Seek (3:00), and Timed - Pacify Suspects - Silent (4:30)
  - Your pace from past wins with the same objective on the same map can set the limits instead (on by default, at 90% of your usual time). In showdowns, only Timed - Pacify Suspects - Silent uses it
  - Random changes: each limit up to 0:30 longer or shorter by default
- Random objective payouts
  - Jackpots: common objectives sometimes pay 5,000 extra
- Random cash in safes, supply crates, couriers, and New York's vault

### Quality-of-life features

Freelancer Essentials has these too.

- Start each mission with these if you have none. They last one mission and take no gear slot:
  - Coin
  - Fish
  - Lethal poison
  - Makeshift explosive
- Holster long melee weapons
- Holsterable mace
- Label NPCs carrying items you don't own
  - Label range
  - Also label keys you don't have
- Long melee weapons fit in a briefcase
- Start with rusty nails when you bring no lockpick
  - Choose how many
- Show notification when picking up an unowned weapon or tool
- Sniper rifles are legal in any disguise that can openly carry a gun
- Fix sick NPCs not using the toilet by New York's second-floor waiting lounge
- Fix Arrange Meeting failing because the meeting never starts
- In showdowns, the camera marks each suspect's looks, plus the tells and agendas you've seen from them
- Select the showdown for you in the safehouse when it's the only mission left
- NPCs sick from emetic poison prefer to throw up where you can kill them
  - Adjust how strongly
- Lose no merces for deaths you didn't cause
- Passers-by interrupt suppliers less often
- The safehouse's bird's nest coin always appears
- Fix the Outstanding Service coin never appearing in the safehouse supply crate during the 1st, 3rd, and 4th syndicates
- Your first three catches each safehouse visit are a fish, the fishing line, and the pirate saber
- Put gear away after missions
  - Weapons go back on the wall, and tools go in the tool case
  - Choose what goes back: everything you didn't bring, only gear you already own (the default, but new tools go back too), or off

### Good to know

**Scope.** The mod changes Freelancer missions and the safehouse only.

**Syndicates.** Most picks last the whole syndicate, so a restart gives the same picks.

**Status tab.** It shows this mission's picks and payouts. If your prestige objective is timed and the mod sets its limit, it also shows the limit and where it comes from.

**Timed objectives.** They use the mod's time limits instead of the game's. To keep the game's own, turn off **Change timed objectives' time limits**. Until you win on a map with an objective, it uses the times you set.

**Showdowns.** Targets aren't shuffled, and there are no blend starts. Map variants marked `*` ("Not in showdowns") are skipped.

**Full map variants.** Some variants, like Sapienza: Landslide, need map files built from your own game files. The mod builds them when **Full map variants** is on, and again after a game or mod update. It takes a few seconds. If a game update breaks a variant, it shows as (unavailable) until a mod update fixes it. To get that update sooner, keep **Check for updates** on, or turn on **Install updates automatically**.

## Installation

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Download the newest `FreelancerRandomizer-<version>.zip` from the [releases page](../../releases).
3. Close the game. Open the game's folder (in Steam: right-click the game, then **Manage** > **Browse local files**; on a Steam Deck, in Desktop Mode). Copy the zip's `Retail` folder into it. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **FreelancerRandomizer** in the mod list, then restart the game.
5. Press `~` and click **Freelancer Randomizer** for the settings. Changes apply from the next mission start, restart, or safehouse visit, except the common objectives, which change with the next syndicate you choose, and the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### Updating

Freelancer Randomizer checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates. Under **Update channel**, choose **Stable** for stable releases only, or **Beta** for every change as soon as it's released. Switching from Beta to Stable downloads and installs the newest stable release at once if your version is newer, and it runs from the next game start.

Three settings in the Settings tab (**General**) control this:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at once if your version is newer, and it runs from the next game start. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

To update by hand, repeat installation steps 2 and 3.

### Uninstalling

1. Turn off **Full map variants** (Settings tab, Maps > Map variants).
2. Restart the game once. This removes the mod's map files from the game's `Runtime` folder.
3. Turn FreelancerRandomizer off in the SDK's mod list, or delete `Retail/mods/FreelancerRandomizer.dll`.
4. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `FreelancerRandomizer`, in upper or lower case. To remove your win times, also delete every file there whose name starts with `FreelancerTimes`. Keep them if you're switching to Personalized Timers, which uses them too.

Already removed the mod before step 1? Its map files are still there. Put the DLL back (or turn it back on), do steps 1 and 2, then remove it again.

### With the other mods

**Freelancer Essentials.** You don't need both. Freelancer Randomizer has every Freelancer Essentials feature.

While Freelancer Randomizer is on, Freelancer Essentials pauses and changes nothing but still updates itself. At each game start, Freelancer Randomizer copies the Essentials settings you changed since its last copy. The first time, that's every setting you changed from its default, update settings included; after that, each mod keeps its own update settings. Freelancer Randomizer's window tells you when it copied something. If you set **Gear slots** in Essentials to a number other than 15, **Random gear slots** is turned on with **Fewest gear slots** and **Most gear slots** both set to that number, so you get the same number every syndicate. If you set it back to 15, **Random gear slots** is turned off. The log switches aren't copied.

You don't need Freelancer Essentials anymore, so uninstalling it is optional but recommended. Close the game and delete `FreelancerEssentials.dll` and `freelanceressentials.ini` from `Retail/mods`.

Want to keep using Freelancer Essentials instead? Turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game. Freelancer Essentials then runs again by itself. Changes you made in Freelancer Randomizer aren't copied back to Freelancer Essentials.

**Personalized Timers.** The newest Freelancer Randomizer has the same time limits and win times, so Personalized Timers pauses while Freelancer Randomizer is on but still updates itself. At each game start, Freelancer Randomizer copies the time limit settings you changed in Personalized Timers since its last copy. The log switches and update settings aren't copied.

Once Freelancer Randomizer's Settings tab has **Timed objectives**, you don't need Personalized Timers. To uninstall it, close the game and delete `PersonalizedTimers.dll` and `personalizedtimers.ini` from `Retail/mods`. Keep `FreelancerTimes.txt`: it holds your win times, and both mods use it. To use Personalized Timers instead, turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game.

**Backup Investigations and Loud Footsteps.** While Freelancer Randomizer is on, it handles Freelancer and they handle the rest. Turn one of them off, and at the next game start Freelancer Randomizer copies the settings you changed in it.

## Troubleshooting

- **Logs**: `Retail/mods/FreelancerRandomizer.log`, and `FreelancerRandomizer.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `FreelancerRandomizer.new.log`.
- **Reporting a bug**: press `~`, click **Freelancer Randomizer**, and open the **Report a bug** tab. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again: after two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](../../issues/new?template=bug_report.yml) and attach both logs. They hold your items, win times, syndicate seeds, and file paths, so check them before you share them.
- **Advanced settings**: **Logs** only changes what goes in the log. Leave **Testing tools** off when you play; two of them change where 47 starts.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Status tab says so.
- **A map variant shows as (unavailable)**: a game update changed it. The mod edits some variants to fit Freelancer, so it turns off any variant whose files changed. A mod update turns it back on once it's tested. To get that update sooner, keep **Check for updates** on, or turn on **Install updates automatically**.
- **Your win times**: `Retail/mods/FreelancerTimes.txt` holds the times your pace comes from: the map, the timed objective, and the times between target deaths or between countdown resets, for up to 20 wins per map and objective. Nothing personal is in it. It stays on your PC, and the mod never sends it. Freelancer Randomizer and Personalized Timers share it. Delete it to reset your pace. The mod's log also contains these times, so a bug report you make can include them.
- **`FreelancerRandomizer.dll.old`**: the version an update replaced. The mod deletes it at the next game start.

## Building from source

This part is for developers. Everything builds in Docker, so you don't need Windows. It works on x86_64 and arm64 hosts.

```sh
scripts/test.sh       # build and run the unit tests
scripts/build.sh      # build every mod's DLL and PDB in build/
scripts/format.sh     # format src/ and tests/ (--check: fail on a diff instead)
scripts/package.sh    # make every mod's player zip and update manifest in build/
```

The repository builds five mods, or editions, from the same sources:

- **Freelancer Randomizer**: `build/FreelancerRandomizer.dll`, with every feature.
- **Freelancer Essentials**: `build/FreelancerEssentials.dll`, with only the quality-of-life features.
- **Backup Investigations**: `build/BackupInvestigations.dll`, with only the backup guards.
- **Loud Footsteps**: `build/LoudFootsteps.dll`, with only the footsteps.
- **Personalized Timers**: `build/PersonalizedTimers.dll`, with only the timed objectives' limits.

Each source folder belongs to the mods that compile it, and `release.sh` releases a mod when one of its folders changes:

| Folder | Holds | Releases |
|---|---|---|
| `src/core`, `src/mod`, `src/common` | what every mod has: the plugin core, the updater, the bug report, the settings menu, and the log | all five |
| `src/qol` | the quality-of-life features | Freelancer Randomizer, Freelancer Essentials |
| `src/guards` | the investigations that the backup guards and the footsteps both use | Freelancer Randomizer, Backup Investigations, Loud Footsteps |
| `src/backup` | the rest of the backup guards | Freelancer Randomizer, Backup Investigations |
| `src/footsteps` | the rest of the footsteps | Freelancer Randomizer, Loud Footsteps |
| `src/timers` | the timed objectives' limits, the pace, and the win times | Freelancer Randomizer, Personalized Timers |
| `src/small` | what runs Backup Investigations and Loud Footsteps, in the mission types the player picked | Backup Investigations, Loud Footsteps |
| `src/randomizer` | what only Freelancer Randomizer has | Freelancer Randomizer |
| `src/editions/<Mod>.cpp` | what makes the DLL that mod | that mod |

In each folder, `core` is plain logic that the unit tests run, and `mod` is the code that touches the game. Keep anything only some mods have out of the shared folders, or it releases every mod.

Each setting is one row, in its owner's file: `QolSettings.cpp`, `GuardSettings.cpp`, `BackupSettings.cpp`, `FootstepsSettings.cpp`, `TimersSettings.cpp`, or `RandomizerRows.cpp`. `CoreSettings.cpp` has the few that every mod has, and `log_ai_difficulty`, which all but Backup Investigations and Personalized Timers have. To add a setting:

1. Add its row to its owner's file, with its default. Then add its config field, and the `kStarts` entry that reads it. A Randomizer setting has its field in `RandomizerConfig.h` and its entry in `RandomizerSettings.cpp`. The other owners keep the entry next to the rows; a quality-of-life setting's field is in `src/qol/core/QolConfig.h`, and a timed objective one's is in `src/timers/core/TimedLimits.h`.
2. If Freelancer Randomizer shows it in a group it shares with another owner, add its key to that group's list in `RandomizerSettings.cpp`. The words Freelancer Randomizer shows instead of the row's own are there too.
3. Load it where the owner's other settings are loaded (for a quality-of-life one, `src/qol/mod/QolFeatures.cpp`; for a timed objective one, `ReadTimedSettings` in `TimersSettings.cpp` and `src/timers/mod/TimedConfigLoad.cpp`). Loading a key the mod has no row for logs an error.

`scripts/test.sh` fails when a row's default isn't the config's, or when Freelancer Randomizer doesn't list a row.

To add a feature:

1. Write its class in its owner's `mod` folder. Inherit `Feature` (`src/mod/Feature.h`) and override the events it acts on. Put its decisions in the owner's `core` folder, where tests can run them.
2. Make it a member of what owns the features: `QolFeatures` for a quality-of-life one, `RandomizerMod` for one only Freelancer Randomizer has. A backup, footsteps, or timed objective feature goes in both `RandomizerMod` and its own mod's class (`src/editions/Backup.cpp`, `src/editions/Footsteps.cpp`, or `src/editions/Timers.cpp`).
3. Add it to the list of each event it overrides, in every mod that has it. A feature that isn't in an event's list doesn't get that event. The lists are in `src/randomizer/mod/RandomizerMod.cpp`, `src/editions/Essentials.cpp`, `src/editions/Timers.cpp`, and, for Backup Investigations and Loud Footsteps, `src/small/mod/SmallMod.cpp` and their own files in `src/editions`. They run in the order written, and the comments beside them say which orders matter.

To add a log topic:

1. Define it in its owner's topics file, `QolLogTopics.h` or `RandomizerLogTopics.h`, and write to it with `LogTo`. `src/core/LogTopics.h` has only the two that several owners write to.
2. Add its `log_...` row, on by default, in the Logs group, as in steps 1 and 2 for a setting. It needs no config field: the topic holds the value.
3. Add it to `topicsToLoad` and `topicsToShow` in the settings of each mod that has it. `topicsToLoad` replaces a setting's load step, and `topicsToShow` gives the row its start value. The tests fail when a mod's topics and its Logs rows don't match.

To add an event, when no method of `Feature` fits:

1. Add a method that does nothing to `Feature`, and a list for it to `FeatureLists` and `CleanLists` (`src/mod/Mod.h`). Name it for what happens in the game, not for the feature that needs it.
2. Run the list from `FreelancerMod`'s detour with `fr::RunAll`, or `fr::RunUntilBlocked` if a feature may stop the event.
3. Add the features to the list in each mod. For a moment that belongs to the whole mod rather than a feature, add a method to `Mod` instead.

A new event is a change to shared code, so it releases every mod.

`scripts/lib/mods.sh` lists the mods for the scripts, and which source folders each one doesn't compile. Keep it in step with `CMakeLists.txt`: `package.sh` uses it to spot an outdated DLL, `release.sh` uses it to pick the mods to release, and `build.sh` fails when a DLL depends on a source its mod isn't supposed to compile.

Good to know about the scripts:

- The first run builds the Docker image. It downloads the Windows SDK, which takes a while, and accepts Microsoft's license for it (`xwin --accept-license`).
- `test.sh` and `build.sh` fetch the ZHMModSDK DevPkg into `third_party/devpkg` when it's missing or out of date.
- `package.sh` runs outside Docker and needs `zip`. It refuses a DLL older than its own sources, so run `build.sh` first. At the end, it prints the quality-of-life features from this README and the features from `ESSENTIALS.md`, one list after the other. Check by eye that they match, except for the gear slots: this README lists its own version under Loadout.
- Adding or changing a quality-of-life feature? Update its line in both `README.md` and `ESSENTIALS.md`. For the timed objectives' limits, that's `README.md` and `TIMERS.md`.
- `test.sh` doesn't run the Python tool tests. CI runs `python3 -I -m unittest discover -s <dir> -p 'test_*.py'` in each folder that has them.

### Options

- `scripts/test.sh -tc="stock steer*"`: extra arguments go to doctest.
- `FR_SANITIZE=address,undefined scripts/test.sh`: run the tests under ASan and UBSan.
- `FR_SANITIZE=thread scripts/test.sh`: run the tests under TSan.
- `FR_EDITIONS=essentials scripts/build.sh`: build one edition, for quick local work. The names are `randomizer`, `essentials`, `backup`, `footsteps`, and `timers`; separate several with commas. `both` means `randomizer` and `essentials`. Without it, all five build.
- `FR_DWARF=ON scripts/build.sh`: put DWARF debug info in the DLLs, for GDB under Proton. It makes them several times larger, so it's off by default and in release builds.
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

### Target decisions

The target pool swap prefers people who walk, and it learns who walks from recordings (`src/randomizer/core/MoverTable.inc`, generated). Some people stand until 47 comes near, then walk a long way. The recordings mostly catch them standing, so `src/randomizer/core/TargetDecisions.inc` lists them by hand, along with a few who hardly walk but make good targets. Regenerating the recorded table never touches that file.

**The user, meaning whoever maintains the mod, makes every decision.** A tool or an agent may propose someone, but never decides.

Each row holds a scene, a repository id, who the person is, and the decision:

- `TargetDecision::Prefer`: the person counts as one of the best walkers in that scene, on the normal map and on every map variant that keeps the scene, including later ones, unless the row has a limit. It's a preference, not a guarantee. Anyone who may never be a target still can't be one, and a person who isn't in the level has no effect.
- `TargetDecision::Decline`: nothing changes in the game. The row records that the person was turned down, so the finder doesn't propose them again.

A `Prefer` row can end with a limit, for someone who only walks on some versions of the map:

- `OnlyIn("the_splitter")`: only there. A variant added later isn't covered.
- `NotIn("the_banker", "normal_map")`: everywhere else, including variants added later.

Where a limit leaves a version out, the recordings alone decide how the person counts. Name a variant as `MoverTable.inc` tags it, and the normal map `"normal_map"`. A version without recorded rows of its own can't be named, because it uses another version's rows: the tests fail on one, and on a mistyped name. Leave a version out only when the game's scripts show why the person doesn't walk there, not only because the finder saw no walk.

To add or decline someone:

1. Record the scene first (**Record NPC movement**), and add it to the recorded table with `scripts/gen-mover-table.py`. A decision does nothing in a scene with no recorded rows, and the tests fail on one.
2. Watch the person in the game, and decide.
3. Add one row per person and scene, not one per variant. A full variant that loads its own scene needs its own rows. Paste the finder's row if it has one, rather than typing the id, and replace its `?` with `Prefer` or `Decline`. The row comes with a limit if there are versions where the person is present but neither the finder nor the recordings have them walk. Check the reason before keeping it, and remove it for a `Decline`.
4. Run `scripts/test.sh`. It can't tell a mistyped id from a real person, so also run the finder (below) with `--decided` for that map. A mistyped id shows as `not in the loads read`. For anyone else, check that the name the game gives them (`the game calls them`) fits the row.

To change a decision, edit its row. To find people to decide about, for example on a new map or variant, run the finder. It reads the game's map data and the recordings, and prints proposals with the decision left open:

```sh
python3 -I tools/variants/find_approach_targets.py --packages build-variants/deckcopy --cache build-variants/cache \
    --names third_party/zhmtools/hash_list.txt --logs logs [--map "<Map>"]... [--option <name>]... [--decided]
```

- The folders are gitignored: extracted game packages, their metadata cache, the hash list, and the logs from `scripts/fetch-log.sh`.
- `--map` and `--option` limit the run; `--option` still reads the normal map too. `--decided` lists the people already decided instead, to check the finder itself. There, `CHECK` marks a preferred person whose row and the finder disagree: they're preferred on a version where they're present but no walk was found, or their limit leaves out a version where they walk. A version where the recordings already make them a good walker counts as one where they walk.
- For each person, the output accounts for every version it read: found on, found but left out (with the reason), there but not found, or not there. A variant it couldn't read is listed as `NOT SEARCHED` under the map. With `--option`, the limit of a proposed row covers only the versions read.
- `DOUBTFUL` people come with a warning, such as a disguise 47 also needs, or a variant the person is missing from. Watch those most closely.
- `PROPOSED` means that the scripts show no other condition, not that the person is a good target. Known limits:
  - Several people sent to exactly the same spot usually means a placeholder in the map data, not a real walk.
  - The walk may come at the end of a long chain of scenes, so it can take a while after 47 has passed. A note counts the earlier scenes.
  - Some people also leave on their own after several minutes, without 47. The output doesn't say so.
  - Only one version is described: the first where the person was found and not left out. The conditions could differ on the others.
  - A condition the tool can't read counts as a warning, so some `DOUBTFUL` people are fine in the game.
  - It doesn't read the mod's own bricks, apart from leaving out the people a variant's fix brick deletes.
- The finder can't see who plays a Freelancer role (a supplier, a lookout, and so on), so it may propose one. Those are ruled out when a mission loads, even if they're preferred.

### Deploying to a test machine

These scripts copy files over ssh to a Linux machine running the game through Proton, such as a Steam Deck with ssh on. Copy `scripts/local.env.example` to `scripts/local.env` (it's gitignored) and set:

- `DECK_HOST`: the ssh target, for example `deck@steamdeck.local`
- `GAME_DIR` (optional): the game folder, if it isn't in the default Steam library

Environment variables override `local.env`.

- `scripts/deploy.sh`: copy `build/FreelancerRandomizer.dll` to `Retail/mods/` and enable it in `mods.ini`. Start the game once with the SDK first, so `mods.ini` exists. It also deletes the updater's `.dll.old` and `.dll.new` files, and any other spelling of the DLL. Under Proton, a second spelling could be the one that loads.
- `scripts/fetch-log.sh`: copy both logs into `logs/`, with a timestamp in their names.
- `scripts/ini-set.sh <ini name> <section> key=value ...`: change settings in an ini file in the mods folder. For example, `scripts/ini-set.sh freelancerrandomizer.ini settings footsteps=false`.

Add `--essentials`, `--backup`, `--footsteps`, or `--timers` to `deploy.sh` or `fetch-log.sh` to work on that mod's DLL and logs instead.

`deploy.sh` and `ini-set.sh` refuse to run while the game is running.

### Testing the updater

The updater offers a release newer than the build, so fake an older version. After one game start (which writes the `[updates]` section), run `scripts/ini-set.sh freelancerrandomizer.ini updates test_current_version=0.9.0`. The next check treats the build as 0.9.0 and offers the channel's release: click **Update** in the mod's window, or with `auto_update` on, it installs at start-up.

- **Stable** checks the release marked Latest. **Beta** checks `beta-channel`, the newest release of either kind. Switch in the Settings tab, or with `scripts/ini-set.sh freelancerrandomizer.ini settings update_channel=beta`.
- To test going back to Stable, set `test_current_version=99.0.0`, start the game on **Beta**, then pick **Stable** in the Settings tab. The newest stable release installs at once, whatever `auto_update` says. The `[updates]` key `go_back_to_stable` is `true` from the pick until the install succeeds, then `false`.
- The log's `updates:` lines (`scripts/fetch-log.sh`) name the channel and the result.
- Clear the override afterward (with `0.9.0`, the next start offers or installs that release again; with `99.0.0`, the mod never offers an update): `scripts/ini-set.sh freelancerrandomizer.ini updates test_current_version=`. Reset `update_channel` and `auto_update` too if you changed them.

### Continuous integration

GitHub Actions (`.github/workflows/pipeline.yaml`) runs on every push. Its build (`.github/workflows/build.yaml`, which **Release minor** also runs) runs these jobs in parallel:

- **Unit tests**, one job each for the plain run and the two sanitizer runs (address and undefined behavior; thread).
- **Build and package**, which:
  1. runs the Python tool tests;
  2. builds and packages all five mods;
  3. checks the formatting;
  4. uploads each mod's DLL, PDB, zip, and manifest as build artifacts.

Each job builds the Docker image with Buildx from layers kept in the GitHub Actions cache, so the Windows SDK is downloaded only when the cache is cold or `docker/` changes. Only the build job writes the cache. The jobs set `FR_IMAGE_PREBUILT=1`, so the scripts use that image instead of building their own.

A newer push cancels an older run, except on `main`, where runs wait their turn.

Each manifest holds the version, the oldest ZHMModSDK the build runs on (`min_sdk`), and the DLL's SHA-256 and size. Each mod has its own: `manifest.json` for Freelancer Randomizer, and `essentials-manifest.json`, `backup-manifest.json`, `footsteps-manifest.json`, and `timers-manifest.json` for the others. Each mod's updater reads its manifest from the latest stable release, or from the `beta-channel` release on the Beta channel. It downloads the DLL from the release of the version the manifest names, and installs it only if it matches.

A push to `main` also publishes the version `CMakeLists.txt` sets as a pre-release tagged `v<version>` (a patch version, `X.Y.Z` with Z at least 1), and points the `beta-channel` release at the newest release's five manifests. Then it commits the next patch version to `main`. **Release minor** in Actions (Run workflow) publishes the next minor version, `X.Y.0`, as the stable release marked Latest, then commits `X.Y.1`. Both run `scripts/release.sh`.

To choose the email its version commits use, set a `GIT_EMAIL` repository secret. The default is the GitHub Actions bot's.

## License

Freelancer Randomizer is free software under the GNU General Public License, version 3 (see [LICENSE](LICENSE)).

Freelancer Randomizer is fan-made and not affiliated with or endorsed by IO Interactive A/S; HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.

Freelancer Randomizer includes code from other projects: `cmake/clang-cl.cmake` comes from [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) (GPL-3.0), and `tests/doctest.h` is [doctest](https://github.com/doctest/doctest) (MIT; see [tests/doctest.LICENSE.txt](tests/doctest.LICENSE.txt)).

Thanks to yuyuyuyuyu4 for suggesting gear slots, and to ult1matumm for suggesting that gear be put away after missions and that the showdown be selected automatically.
