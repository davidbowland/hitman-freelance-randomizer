# Backup Investigations

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's campaign, escalations, and Freelancer mode.

Knocking out the guard who came to look isn't the end of it. When a guard radios in a noise and never reports back, another guard may come to check on him. One-click updater included, so you're always current.

Backup Investigations does one thing [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer) also does, but Freelancer Randomizer does it only in Freelancer. If you run both, Freelancer Randomizer handles Freelancer and this mod handles the rest.

## Features

- A guard hears a noise, like a thrown coin or a radio, radios it in, and goes to check. Take him down before he's done, and backup may come.
  - Set how often it comes (85% by default)
  - Set how soon it sets off after the radio call (20 to 45 seconds by default)
- Optional on-screen messages when backup is called and when someone is on the way (off by default)

No backup comes when the guard finishes checking first, or when you take him down before he radios it in.

### Where it works

Choose in the **Settings** tab, under **Where it works**:

- **Campaign** (on by default): the main story missions
- **Escalations** (off by default)
- **Freelancer** (on by default): Freelancer missions

It never runs in elusive targets, sniper missions, player-made contracts, or any other kind of mission.

## Installation

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Open the [releases page](https://github.com/davidbowland/hitman-freelance-randomizer/releases) and find the newest release that lists `BackupInvestigations-<version>.zip` under **Assets**. Not every release has it. Download that zip. A release marked **Pre-release** is a Beta version.
3. Close the game. Open the game's folder. In Steam, right-click the game, then choose **Manage** > **Browse local files**. On a Steam Deck, do this in Desktop Mode. Copy the zip's `Retail` folder into the game's folder. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **BackupInvestigations** in the mod list, then restart the game.
5. Press `~` and click **Backup Investigations** for the settings. Changes apply the next time a mission starts or restarts, except the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### With Freelancer Randomizer

You can run both. While Freelancer Randomizer is on, it handles Freelancer with its own settings, whatever **Freelancer** says under **Where it works**. Backup Investigations keeps running in the other places you chose.

The first time you start the game with both on, Freelancer Randomizer copies the Backup Investigations settings you changed. It does this once. After that, change each mod's settings in its own window.

Update Freelancer Randomizer too. An older version doesn't know Backup Investigations, so it won't copy its settings.

Play only Freelancer? Then you don't need Backup Investigations beside Freelancer Randomizer.

### With the other mods

Backup Investigations runs beside [Freelancer Essentials](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/ESSENTIALS.md) and [Loud Footsteps](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/FOOTSTEPS.md). None of them pauses another.

### Updating

Backup Investigations checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates.

Its version number can jump, for example from 1.5.0 to 1.5.3. It shares version numbers with the other mods and skips the releases where it didn't change.

Three settings in the Settings tab (**General**) control updates:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Installed a Beta version? Choose **Beta** to get updates until a stable release is out. Switching back to Stable keeps your version until a newer stable release is out. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

To update by hand, repeat installation steps 2 and 3.

### Uninstalling

1. Turn BackupInvestigations off in the SDK's mod list, or delete `Retail/mods/BackupInvestigations.dll`.
2. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `BackupInvestigations`, in upper or lower case.

## Troubleshooting

- **Logs**: `Retail/mods/BackupInvestigations.log`, and `BackupInvestigations.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `BackupInvestigations.new.log`.
- **Reporting a bug**: press `~`, click **Backup Investigations**, and open **Report a bug**. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again. After two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml), choose **Backup Investigations**, and attach both logs. They hold file paths, so check them before you share them.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. If it still does nothing, check **Where it works** for the kind of mission you're playing.
- **The Settings tab says "Paused"**: Freelancer Randomizer is on, and **Freelancer** is the only place you chose. Turn on **Campaign** or **Escalations** to use Backup Investigations there.
- **Backup didn't come**: it's a matter of chance, unless you set **Backup chance** to 100%. The guard must have finished his radio call, or nearly, and still be checking when you take him down. Someone also has to be close enough to answer.
- **`BackupInvestigations.dll.old`**: the version an update replaced. Backup Investigations deletes it at the next game start.
- **Settings file**: `Retail/mods/backupinvestigations.ini`.

## License

Backup Investigations is free software under the GNU General Public License, version 3 (see [LICENSE](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/LICENSE)).

Backup Investigations is fan-made and not affiliated with or endorsed by IO Interactive A/S. HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.
