# Freelancer Essentials

![Freelancer Essentials](banner/FreelancerEssentials-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Small fixes and conveniences for Freelancer. Easily spot the weapons and tools you don't own yet. Get a free coin, fish, poison, explosive, or rusty nails when you bring no lockpick. Stop Arrange Meeting from getting stuck. Fishing outcomes are scripted and you can always find the coin in the safehouse's bird's nest. One-click updater included, so you're always current.

Freelancer Essentials provides a subset of the features of [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer), which has all of these features and much more. If you run both, Freelancer Essentials pauses while Freelancer Randomizer is on, but still updates itself. Freelancer Randomizer copies the settings you changed in Essentials, except the log switches. It copies the update settings only the first time.

## Features

Every feature is on from the start, except that **Gear slots** starts at 15, which leaves the game's own number alone. Turn any of them off or tune them in the in-game **Settings** tab.

### Free items

- Start each mission with these if you have none. They last one mission and take no gear slot:
  - Coin
  - Fish
  - Lethal poison
  - Makeshift explosive
- Start with rusty nails when you bring no lockpick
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
- Sniper rifles are legal in any disguise that can openly carry a gun

### Missions & Objectives

- Fix sick NPCs not using the toilet by New York's second-floor waiting lounge
- Fix Arrange Meeting failing because the meeting never starts
- In showdowns, the camera marks each suspect's looks, plus the tells and agendas you've seen from them
- Select the showdown for you on the safehouse map when it's the only mission left
- NPCs sick from emetic poison prefer to throw up where you can kill them
  - Adjust how strongly
- Lose no merces for deaths you didn't cause
- Walk through an NPC a moment after you bump into them, so they can't trap you in doorways
- Passers-by interrupt suppliers less often
- Keys and keycards are legal to use in any disguise
  - Choose whether picking them up is legal too, or keep the normal game's rules

### Safehouse

- Mission details stay on the safehouse screen after you pick a prestige objective
- The safehouse's bird's nest coin always appears
- Fix the Outstanding Service coin never appearing in the safehouse supply crate during the 1st, 3rd, and 4th syndicates
- Your first three catches each safehouse visit are a fish, the fishing line, and the pirate saber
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
2. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `FreelancerEssentials`, in upper or lower case.

## Troubleshooting

- **Logs**: `Retail/mods/FreelancerEssentials.log`, and `FreelancerEssentials.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `FreelancerEssentials.new.log`.
- **Reporting a bug**: press `~`, click **Freelancer Essentials**, and open **Report a bug**. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again. After two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml), choose **Freelancer Essentials**, and attach both logs. They hold your items and file paths, so check them before you share them.
- **Advanced settings**: **Logs** only changes what goes in the log. Leave **Testing tools** off when you play.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Settings tab says so.
- **The window says Freelancer Essentials is paused**: Freelancer Randomizer is installed. It has every Essentials feature, so Freelancer Essentials pauses while it's on.
  - Freelancer Randomizer's **Mod enabled** is on? To use Freelancer Essentials instead, turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game.
  - Freelancer Randomizer's **Mod enabled** is off, and Freelancer Essentials is still paused after a restart? Your Freelancer Randomizer is older than Freelancer Essentials, so it keeps Freelancer Essentials paused and copies nothing. Update it. Then Freelancer Essentials runs while Freelancer Randomizer's **Mod enabled** is off. To use Freelancer Essentials without updating, turn FreelancerRandomizer off in the SDK's mod list and restart the game.
- **`FreelancerEssentials.dll.old`**: the version an update replaced. Freelancer Essentials deletes it at the next game start.
- **Settings file**: `Retail/mods/freelanceressentials.ini`.

## License

Freelancer Essentials is free software under the GNU General Public License, version 3 (see [LICENSE](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/LICENSE)).

Freelancer Essentials is fan-made and not affiliated with or endorsed by IO Interactive A/S. HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.

Thanks to yuyuyuyuyu4 for suggesting gear slots, and to ult1matumm for suggesting that gear be put away after missions, that the showdown be selected automatically, and that mission details stay visible after you pick a prestige objective.
