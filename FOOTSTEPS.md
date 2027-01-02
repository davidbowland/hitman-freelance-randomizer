# Loud Footsteps

![Loud Footsteps](banner/LoudFootsteps-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's campaign, escalations, and Freelancer mode.

Guards hear 47's footsteps and come to check. Guards only react to footsteps where you aren't allowed to be: when you're trespassing or in a hostile area. One-click updater included, so you're always current.

Loud Footsteps does one thing [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer) also does. If you run both, Freelancer Randomizer handles Freelancer and this mod handles the rest.

## Features

- Guards hear running, walking, and slow walking
  - Optionally hear crouch running, crouch walking, and slow crouch walking
  - Set how far away guards hear each one
- Guards who hear footsteps may come over to check
  - Set how often they do (70% by default)

### Where it works

Choose in the **Settings** tab, under **Where it works**:

- **Campaign** (on by default): the main story missions and special assignments
- **Escalations** (off by default)
- **Freelancer** (on by default): Freelancer missions

It never runs in elusive targets, sniper missions, player-made contracts, or any other kind of mission.

## Installation

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Download the newest `LoudFootsteps-<version>.zip` from the [releases page](https://github.com/davidbowland/hitman-freelance-randomizer/releases).
3. Close the game. Open the game's folder. In Steam, right-click the game, then choose **Manage** > **Browse local files**. On a Steam Deck, do this in Desktop Mode. Copy the zip's `Retail` folder into the game's folder. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **LoudFootsteps** in the mod list, then restart the game.
5. Press `~` and click **Loud Footsteps** for the settings. Changes apply the next time a mission starts or restarts, except the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### With Freelancer Randomizer

You can run both. While Freelancer Randomizer is on, it handles Freelancer with its own settings, whatever **Freelancer** says under **Where it works**. Loud Footsteps keeps running in the other places you chose.

Your settings live in one mod at a time. Turn Loud Footsteps off (its **Mod enabled**, or the SDK's mod list), and at the next game start Freelancer Randomizer copies the Loud Footsteps settings you changed.

### Updating

Loud Footsteps checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates.

Three settings in the Settings tab (**General**) control this:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at once if your version is newer, and it runs from the next game start. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

After an update that adds settings, the mod's window opens on a **New** tab that lists them, and the Settings tab marks them. Once you've seen the tab, it's gone the next time you start the game, or right away if you click **Got it**.

To update by hand, repeat installation steps 2 and 3.

### Uninstalling

1. Turn LoudFootsteps off in the SDK's mod list, or delete `Retail/mods/LoudFootsteps.dll`.
2. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `LoudFootsteps`, in upper or lower case.

## Troubleshooting

- **Logs**: `Retail/mods/LoudFootsteps.log`, and `LoudFootsteps.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `LoudFootsteps.new.log`.
- **Reporting a bug**: press `~`, click **Loud Footsteps**, and open **Report a bug**. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again. After two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml), choose **Loud Footsteps**, and attach both logs. They hold file paths, so check them before you share them.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. If it still does nothing, check **Where it works** for the kind of mission you're playing. Guards also ignore footsteps where you're allowed to be.
- **The Settings tab says "Paused"**: Freelancer Randomizer is on, and **Freelancer** is the only place you chose. Turn on **Campaign** or **Escalations** to use Loud Footsteps there.
- **A guard heard you but didn't come over**: it's a matter of chance, unless you set **Investigate chance** to 100%.
- **`LoudFootsteps.dll.old`**: the version an update replaced. Loud Footsteps deletes it at the next game start.
- **Settings file**: `Retail/mods/loudfootsteps.ini`.

## License

Loud Footsteps is free software under the GNU General Public License, version 3 (see [LICENSE](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/LICENSE)).

Loud Footsteps is fan-made and not affiliated with or endorsed by IO Interactive A/S. HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.
