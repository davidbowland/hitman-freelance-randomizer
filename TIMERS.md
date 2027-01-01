# Personalized Timers

![Personalized Timers](banner/PersonalizedTimers-banner.jpg)

A [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK) mod for HITMAN World of Assassination's Freelancer mode.

Adjust Freelancer's timed objectives to your playstyle and past performance. The mod remembers how long you take on each map and sets your time limits to match. One-click updater included, so you're always current.

The newest [Freelancer Randomizer](https://github.com/davidbowland/hitman-freelance-randomizer) has the same time limits and win times. If you run both, Personalized Timers pauses while Freelancer Randomizer is on, but still updates itself.

## Features

- Time limits from your past wins with the same objective on the same map
  - Time Trial: based on how long you usually take to kill that many targets
  - Objectives whose countdown resets: based on the longest you usually go between resets
  - Choose how tight the limits are, from 50% to 150% of your usual time (90% by default, so a usual 5:00 becomes 4:30)
  - Or turn off **Limits from your past wins** to always use the times you set
- Your own starting limits, used until you win with that objective on that map
  - Time Trial: a base time per mission plus a time per target (2:00 each by default)
  - Get Disguises: 4:00 by default, and the countdown resets each time you put on a new disguise
  - Hide and Seek: 3:00 by default, and the countdown resets each time you enter or leave a closet or crate
  - Silent Takedown: 4:00 by default, and the countdown resets after each unnoticed knockout
  - Timed - Pacify Suspects - Silent, in showdowns: 4:30 by default, and the countdown resets each time you pacify a suspect
- Once a mission starts, the top of the **Settings** tab shows its time limit and where it comes from

In showdowns, only Timed - Pacify Suspects - Silent uses your past wins. The other timed objectives use the times you set.

## Installation

1. Install [ZHMModSDK](https://github.com/OrfeasZ/ZHMModSDK).
2. Download the newest `PersonalizedTimers-<version>.zip` from the [releases page](https://github.com/davidbowland/hitman-freelance-randomizer/releases).
3. Close the game. Open the game's folder. In Steam, right-click the game, then choose **Manage** > **Browse local files**. On a Steam Deck, do this in Desktop Mode. Copy the zip's `Retail` folder into the game's folder. If asked, choose **Replace**.
4. Start the game and press `~` (the key under Esc). Turn on **PersonalizedTimers** in the mod list, then restart the game.
5. Press `~` and click **Personalized Timers** for the settings. Changes apply the next time a mission starts or restarts, except the update switches, which apply at once.

Works on Windows, and on Linux and the Steam Deck through Proton.

### With Freelancer Randomizer

The newest Freelancer Randomizer has the same time limits and win times, and can also change the limits at random. Once its Settings tab has **Timed objectives**, you don't need Personalized Timers. While Freelancer Randomizer is on, Personalized Timers pauses but still updates itself.

At each game start, the newest Freelancer Randomizer copies the time limit settings you changed in Personalized Timers. The log switches and update settings aren't copied. Changes you made in Freelancer Randomizer aren't copied back.

Want to use Personalized Timers instead? Turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game.

### With Freelancer Essentials

You can run both. [Freelancer Essentials](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/ESSENTIALS.md) doesn't change time limits, so they work side by side.

### Updating

Personalized Timers checks for updates when the game starts. Install them with one click in its menu, or turn on automatic updates.

Three settings in the Settings tab (**General**) control this. While Personalized Timers is paused, they're under **Updates** in its window:

- **Check for updates** (on by default): asks GitHub at each game start. Nothing downloads unless you update. Turn it off, and the mod stops contacting GitHub.
- **Update channel** (Stable by default): **Stable** offers only stable releases. **Beta** offers every change as soon as it's released, with a little more risk. Switching from Beta to Stable downloads and installs the newest stable release at once if your version is newer, and it runs from the next game start. Changing it checks again at once. Needs **Check for updates**.
- **Install updates automatically** (off by default): installs new versions as the game starts. Needs **Check for updates**.

To update by hand, repeat installation steps 2 and 3.

### Uninstalling

1. Turn PersonalizedTimers off in the SDK's mod list, or delete `Retail/mods/PersonalizedTimers.dll`.
2. To also remove its settings and logs, delete every file in `Retail/mods` whose name starts with `PersonalizedTimers`, in upper or lower case. To remove your win times, also delete every file there whose name starts with `FreelancerTimes`. Keep them if you're switching to the newest Freelancer Randomizer, which uses them too.

## Troubleshooting

- **Logs**: `Retail/mods/PersonalizedTimers.log`, and `PersonalizedTimers.prev.log` for the session before. If the old log couldn't be moved aside, this session's log is `PersonalizedTimers.new.log`.
- **Reporting a bug**: press `~`, click **Personalized Timers**, and open **Report a bug**. Pick when it happened (the zip holds the mod's log from that time), click **Create bug report file**, then **Open folder** and **Open GitHub bug form**, and drag the zip from the folder into **Logs**. Do it before you start the game again. After two more launches, the session with the bug is gone. Bug reports on GitHub are public. The zip tries to leave out personal details such as your username and account IDs, but check the files before you upload them.
  - Can't use the tab? [Fill in the bug report form](https://github.com/davidbowland/hitman-freelance-randomizer/issues/new?template=bug_report.yml), choose **Personalized Timers**, and attach both logs. They hold your win times and file paths, so check them before you share them.
- **The mod does nothing**: restart the game after turning it on in the SDK's mod list. The same goes for **Mod enabled** in the Settings tab. When it's off, the Settings tab says so. The mod only changes timed prestige objectives: Time Trial, Get Disguises, Hide and Seek, Silent Takedown, and, in showdowns, Timed - Pacify Suspects - Silent.
- **The window says Personalized Timers is paused**: Freelancer Randomizer is installed, and Personalized Timers pauses while it's on. The newest Freelancer Randomizer has the same time limits.
  - Freelancer Randomizer's Settings tab has no **Timed objectives**? It's an older version without the time limits. Update it.
  - Freelancer Randomizer's **Mod enabled** is on? To use Personalized Timers instead, turn off **Mod enabled** in Freelancer Randomizer's Settings tab and restart the game.
  - Freelancer Randomizer's **Mod enabled** is off, and Personalized Timers is still paused after a restart? Your Freelancer Randomizer is an older version that Personalized Timers can't run beside. Update it, or turn FreelancerRandomizer off in the SDK's mod list and restart the game.
- **You won, but the limit is still the time you set**: only wins with Personalized Timers or the newest Freelancer Randomizer running count, and only for the same objective on the same map. For Time Trial, every mission you win with it counts, even when its time ran out. For Get Disguises, Hide and Seek, Silent Takedown, and Timed - Pacify Suspects - Silent, a win doesn't count if the countdown ran out and you didn't do the objective again after that. Time Trial keeps using your time per target until you win it on that map with two or more targets.
- **`PersonalizedTimers.dll.old`**: the version an update replaced. Personalized Timers deletes it at the next game start.
- **Your win times**: `Retail/mods/FreelancerTimes.txt` holds the times your limits are based on: the map, the timed objective, and the times between target deaths or between countdown resets, for up to 20 wins per map and objective. Nothing personal is in it. It stays on your PC, and the mod never sends it. Freelancer Randomizer and Personalized Timers share it. Delete it to start over. The mod's log also contains these times, so a bug report you make can include them.
- **Settings file**: `Retail/mods/personalizedtimers.ini`.

## License

Personalized Timers is free software under the GNU General Public License, version 3 (see [LICENSE](https://github.com/davidbowland/hitman-freelance-randomizer/blob/main/LICENSE)).

Personalized Timers is fan-made and not affiliated with or endorsed by IO Interactive A/S. HITMAN is IO Interactive's trademark. You install and use it of your own free will and at your own risk, with no warranty of any kind.
