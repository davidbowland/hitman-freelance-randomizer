# Freelancer Essentials

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Small fixes and conveniences for Freelancer, with no randomness and no difficulty changes. Spot the weapons and tools you don't own yet, get a free coin, fish, poison, explosive or lockpick nails when you bring none, stop Arrange Meeting from getting stuck, and always find the bird's nest coin. One-click updater included, so you're always current.

Freelancer Essentials comes from [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer), which has all of these features and much more. Both ship in the same release.

## Features

Every feature is on from the start. Turn any of them off or tune them in the in-game **Settings** tab.

### Weapons

- Free coin (bird's nest)
- Free fish (fishing)
- Free lethal poison (shack distilled mushroom)
- Free makeshift explosive (garage explosive bench)
- Holsterable mace
- Label NPCs' new items
  - Label range
  - Also label keys
- Long melee weapons fit in a briefcase
- Rusty nails when you bring no lockpick
  - Rusty nails given
- Show notification when picking up an unowned weapon or tool
- Sniper rifles legal where guns are

### Missions & Objectives

- Emetic poison: sick NPCs go where you can kill them
  - Emetic poison: how strongly they prefer those places
- Fix Arrange Meeting
- Mark suspects' looks in the camera
- Skip the penalty for deaths you didn't cause
- Small supplier zone

### Safehouse

- Bird's nest coin always spawns
- Scripted fishing catches

## Installation

Already using Freelancer Randomizer? You don't need this mod. Freelancer Randomizer has every Freelancer Essentials feature. While Freelancer Randomizer is on, Freelancer Essentials pauses.

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Download `FreelancerEssentials-<version>.zip` from the [latest release](https://github.com/davidbowland/hitman-freelance-randomizer/releases/latest).
3. Close the game. Open the game's folder. In Steam, right-click the game, then choose **Manage** > **Browse local files**. On a Steam Deck, do this in Desktop Mode. Copy the zip's `Retail` folder into the game's folder. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **FreelancerEssentials** in the mod list, then restart the game.
5. Press `~` and click **Freelancer Essentials** for the settings. Changes apply from the next mission start, restart, or safehouse visit, except the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### Updating

Freelancer Essentials checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates.

Three settings in the Settings tab (**General**) control this:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Switching back to Stable keeps your version until a newer stable release is out. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

To update by hand, download the latest release and repeat installation steps 2 and 3.

### Uninstalling

1. Turn FreelancerEssentials off in the SDK's mod list, or delete `Retail/mods/FreelancerEssentials.dll`.
2. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `FreelancerEssentials`, in upper or lower case.

## Switching to Freelancer Randomizer

Install [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer) and leave it on. Freelancer Randomizer has every Freelancer Essentials feature, so Freelancer Essentials pauses while it's on. A paused Freelancer Essentials changes nothing. Its window explains why.

At each game start, Freelancer Randomizer copies the Essentials settings you changed since its last copy. The first time, that's every setting you changed from its default. Its window tells you when it copied something. It copies nothing while Freelancer Essentials' own **Mod enabled** is off.

You don't need Freelancer Essentials anymore, so uninstalling it is optional but recommended. Close the game and delete `FreelancerEssentials.dll` and `freelanceressentials.ini` from `Retail/mods`.

## Going back to Freelancer Essentials

Turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game. Freelancer Essentials runs again by itself, with the settings it had. Changes you made in Freelancer Randomizer aren't copied back to Freelancer Essentials.

Uninstalled Freelancer Essentials? Install it again first, as in Installation above. If you deleted its settings file too, it starts from its defaults.

## Troubleshooting

- **Logs**: `Retail/mods/FreelancerEssentials.log`, and `FreelancerEssentials.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `FreelancerEssentials.new.log`.
- **Reporting a bug**: press `~`, click **Freelancer Essentials**, and open **Report a bug**. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again. After two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml), choose **Freelancer Essentials**, and attach both logs. They hold your items and file paths, so check them before you share them.
- **Advanced settings**: **Logs** only changes what goes in the log. Leave **Testing tools** off when you play.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Settings tab says so.
- **The window says Freelancer Essentials is paused**: Freelancer Randomizer is installed. It has every Essentials feature, so Freelancer Essentials pauses while it's on.
  - Freelancer Randomizer's **Mod enabled** is on? To use Freelancer Essentials instead, see Going back to Freelancer Essentials above.
  - Freelancer Randomizer's **Mod enabled** is off, and Freelancer Essentials is still paused after a restart? Your Freelancer Randomizer is older than Freelancer Essentials, so it keeps Freelancer Essentials paused and copies nothing. Update it. Then Freelancer Essentials runs while Freelancer Randomizer's **Mod enabled** is off. To use Freelancer Essentials without updating, turn FreelancerRandomizer off in the SDK's mod list and restart the game.
- **`FreelancerEssentials.dll.old`**: the version an update replaced. Freelancer Essentials deletes it at the next game start.
- **Settings file**: `Retail/mods/freelanceressentials.ini`.

## License

Freelancer Essentials is free software under the GNU General Public License, version 3 (see [LICENSE](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/LICENSE)).

Freelancer Essentials is fan-made and not affiliated with or endorsed by IO Interactive A/S. HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.
