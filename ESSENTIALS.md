# Freelancer Essentials

![Freelancer Essentials](banner/FreelancerEssentials-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Small fixes and conveniences for Freelancer. Easily spot the weapons and tools you don't own yet. Get a free coin, fish, poison, explosive, or rusty nails when you bring no lockpick. Stop Arrange Meeting from getting stuck. Set the time limits of timed objectives. Fishing outcomes are scripted and you can always find the coin in the safehouse's bird's nest. One-click updater included, so you're always current.

Freelancer Essentials provides a subset of the features of [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer), which has all of these features and much more. If you run both, Freelancer Essentials pauses while Freelancer Randomizer is on, but still updates itself. Freelancer Randomizer copies the settings you changed in Essentials, except the log switches. It copies the update settings only the first time.

## Features

Every feature is on from the start, except that **Gear slots** starts at 15, which leaves the game's own number alone. Turn features off or tune them in the in-game **Settings** tab. Timed objectives have no off switch: they use the mod's time limits instead of the game's, so set the times you want. The game's own limits are a base time of 0:00, a time per target of 2:00, your pace off, and 2:30 for all four reset times.

### Free items

- Free coin (bird's nest)
- Free fish (fishing)
- Free lethal poison (shack distilled mushroom)
- Free makeshift explosive (garage explosive bench)
- Rusty nails when you bring no lockpick
  - Choose how many

### Items you don't own

- Label above the head of NPCs with items you don't own
  - Label range
  - Also label keys you don't have
- Show notification when picking up an unowned weapon or tool

### Weapons

- Holster long melee weapons
- Holsterable mace
- Long melee weapons fit in a briefcase
- Sniper rifles legal where guns are

### Missions & Objectives

- Fix applicant not occupying toilet in New York
- Fix Arrange Meeting so it works in all scenarios
- Mark suspects' looks in the camera
- Sick NPCs prefer going where you can kill them
  - Adjust how strongly they prefer those places
- Set the time limits of timed objectives
  - Time Trial: a base time per mission plus a time per target (2:00 each by default)
  - Time Trial can use your pace from past wins on the same map instead (on by default, at 90% of your usual time), but never in showdowns
  - Reset times for Get Disguises and Silent Takedown (4:00 by default), Hide and Seek (3:00), and Pacify Suspects - Silent (4:30)
- Skip the penalty for deaths you didn't cause
- Small supplier busy zones

### Safehouse

- Bird's nest coin always spawns
- Fix supply crate's Outstanding Service coin
- Scripted fishing catches
- Put gear away after missions
  - Weapons go back on the wall, and tools go in the tool case
  - Choose what goes back: everything you didn't bring, only gear you already own (the default, but new tools go back too), or off
- Choose how many gear slots you have, from 5 to 30 (at 15, the default, the game's own number stays)

## Installation

Already using Freelancer Randomizer? You don't need this mod. Freelancer Randomizer has every Freelancer Essentials feature. While Freelancer Randomizer is on, Freelancer Essentials pauses but still updates itself.

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Download the newest `FreelancerEssentials-<version>.zip` from the [releases page](https://github.com/davidbowland/hitman-freelance-randomizer/releases).
3. Close the game. Open the game's folder. In Steam, right-click the game, then choose **Manage** > **Browse local files**. On a Steam Deck, do this in Desktop Mode. Copy the zip's `Retail` folder into the game's folder. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **FreelancerEssentials** in the mod list, then restart the game.
5. Press `~` and click **Freelancer Essentials** for the settings. Changes apply from the next mission start, restart, or safehouse visit, except the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### Updating

Freelancer Essentials checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates.

Three settings in the Settings tab (**General**) control this. While Freelancer Essentials is paused, they're under **Updates** in its window:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at once if your version is newer, and it runs from the next game start. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

To update by hand, repeat installation steps 2 and 3.

### Uninstalling

1. Turn FreelancerEssentials off in the SDK's mod list, or delete `Retail/mods/FreelancerEssentials.dll`.
2. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `FreelancerEssentials`, in upper or lower case. To remove your win times, also delete every file there whose name starts with `FreelancerTimes`. Keep them if you're switching to Freelancer Randomizer, which uses them too.

## Troubleshooting

- **Logs**: `Retail/mods/FreelancerEssentials.log`, and `FreelancerEssentials.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `FreelancerEssentials.new.log`.
- **Reporting a bug**: press `~`, click **Freelancer Essentials**, and open **Report a bug**. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again. After two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml), choose **Freelancer Essentials**, and attach both logs. They hold your items, win times, and file paths, so check them before you share them.
- **Advanced settings**: **Logs** only changes what goes in the log. Leave **Testing tools** off when you play.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Settings tab says so.
- **The window says Freelancer Essentials is paused**: Freelancer Randomizer is installed. It has every Essentials feature, so Freelancer Essentials pauses while it's on.
  - Freelancer Randomizer's **Mod enabled** is on? To use Freelancer Essentials instead, turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game.
  - Freelancer Randomizer's **Mod enabled** is off, and Freelancer Essentials is still paused after a restart? Your Freelancer Randomizer is older than Freelancer Essentials, so it keeps Freelancer Essentials paused and copies nothing. Update it. Then Freelancer Essentials runs while Freelancer Randomizer's **Mod enabled** is off. To use Freelancer Essentials without updating, turn FreelancerRandomizer off in the SDK's mod list and restart the game.
- **`FreelancerEssentials.dll.old`**: the version an update replaced. Freelancer Essentials deletes it at the next game start.
- **Your win times**: `Retail/mods/FreelancerTimes.txt` holds the times Time Trial's pace comes from: the map, the number of targets, and the times of the target deaths, for up to 20 wins per map. Nothing personal is in it. It stays on your PC, and the mod never sends it. Freelancer Randomizer and Freelancer Essentials share it. Delete it to reset your pace. The mod's log also contains these times, so a bug report you make can include them.
- **Settings file**: `Retail/mods/freelanceressentials.ini`.

## License

Freelancer Essentials is free software under the GNU General Public License, version 3 (see [LICENSE](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/LICENSE)).

Freelancer Essentials is fan-made and not affiliated with or endorsed by IO Interactive A/S. HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.
