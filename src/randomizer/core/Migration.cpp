#include "Migration.h"

#include "BackupSettings.h"
#include "FootstepsSettings.h"
#include "GearSlots.h"
#include "QolSettings.h"
#include "RandomizerSettings.h"
#include "TimersSettings.h"

#include <algorithm>
#include <array>
#include <span>

namespace fr {

namespace {

constexpr std::string_view kSettingsSection = "settings";
constexpr std::string_view kEnabledKey = "enabled";
constexpr std::string_view kSnapshotPrefix = "essentials_";
constexpr std::string_view kGearSlotsKey = "gear_slots"; // Essentials' gear slot number

// mINI's whitespace.
bool IsIniSpace(char p_Char) {
    return p_Char == ' ' || p_Char == '\t' || p_Char == '\r' || p_Char == '\n' || p_Char == '\f' || p_Char == '\v';
}

std::string_view Trim(std::string_view p_Text) {
    while (!p_Text.empty() && IsIniSpace(p_Text.front()))
        p_Text.remove_prefix(1);

    while (!p_Text.empty() && IsIniSpace(p_Text.back()))
        p_Text.remove_suffix(1);

    return p_Text;
}

std::string AsciiLower(std::string_view p_Text) {
    std::string s_Lower(p_Text);

    for (char& s_Char : s_Lower) {
        if (s_Char >= 'A' && s_Char <= 'Z')
            s_Char = static_cast<char>(s_Char - 'A' + 'a');
    }

    return s_Lower;
}

// The small editions, in enum order.
constexpr std::array kSmallEditions {Edition::Backup, Edition::Footsteps, Edition::Timers};

// A mod's own [settings] enabled; absent or unparseable is the default, on.
bool ModEnabled(const std::map<std::string, std::string, std::less<>>& p_Settings) {
    const auto s_It = p_Settings.find(kEnabledKey);
    return s_It == p_Settings.end() || ParseSettingBool(s_It->second).value_or(true);
}

// "Backup Investigations, Loud Footsteps and Personalized Timers"
std::string ModNames(std::span<const Edition> p_Mods) {
    std::string s_Names;

    for (size_t i = 0; i < p_Mods.size(); ++i) {
        s_Names += i == 0 ? "" : (i + 1 == p_Mods.size() ? " and " : ", ");
        s_Names += EditionOf(p_Mods[i]).displayName;
    }

    return s_Names;
}

// The small editions whose modNames p_Text lists, separated by commas; each once, in enum order.
std::vector<Edition> SmallModsIn(std::string_view p_Text) {
    std::vector<Edition> s_Mods;

    while (!p_Text.empty()) {
        const size_t s_Comma = p_Text.find(',');
        const std::string_view s_Name = Trim(p_Text.substr(0, s_Comma));
        p_Text.remove_prefix(s_Comma == std::string_view::npos ? p_Text.size() : s_Comma + 1);

        for (const Edition s_Mod : kSmallEditions) {
            if (s_Name == EditionOf(s_Mod).modName)
                s_Mods.push_back(s_Mod);
        }
    }

    std::sort(s_Mods.begin(), s_Mods.end());
    s_Mods.erase(std::unique(s_Mods.begin(), s_Mods.end()), s_Mods.end());
    return s_Mods;
}

// " "Guards hear footsteps" is off in Freelancer Randomizer, so ...": CopiedSmall's sentence for a switched-off mod.
std::string SwitchedOffText(Edition p_Small) {
    const SettingInfo* s_Switch = FindSetting(RandomizerSettings(), RandomizerSwitchOf(p_Small));

    if (!s_Switch)
        return {};

    std::string_view s_So;

    switch (p_Small) {
        case Edition::Backup: s_So = "no backup comes in Freelancer"; break;
        case Edition::Footsteps: s_So = "footsteps don't change in Freelancer"; break;
        case Edition::Timers: s_So = "timed objectives keep the game's time limits"; break;
        case Edition::Randomizer:
        case Edition::Essentials: return {};
    }

    return " \"" + std::string(s_Switch->label) + "\" is off in Freelancer Randomizer, so " + std::string(s_So) +
           " until you turn it on.";
}

// Whether any mod has the setting.
bool KnownSetting(std::string_view p_Key) {
    return FindSetting(RandomizerSettings(), p_Key) || FindSetting(EssentialsSettings(), p_Key) ||
           FindSetting(BackupSettings(), p_Key) || FindSetting(FootstepsSettings(), p_Key) ||
           FindSetting(TimersSettings(), p_Key);
}

bool IsSmallNotice(MigrationNotice p_Notice) {
    return p_Notice == MigrationNotice::CopiedSmall || p_Notice == MigrationNotice::CouldNotReadSmall;
}

// A value that loads (SettingValueLoads), as the mod would hold it: a number outside its row's range is the nearest end
// (LoadSettingNumber), anything else the text itself.
std::string LoadedText(const SettingInfo& p_Info, const std::string& p_Text) {
    if (p_Info.type != SettingType::Int && p_Info.type != SettingType::Number)
        return p_Text;

    const LoadedSettingNumber s_Number = LoadSettingNumber(p_Info, p_Text);
    return s_Number.fix == SettingNumberFix::None ? p_Text : FormatSettingNumber(s_Number.value);
}

using Pairs = std::vector<std::pair<std::string, std::string>>;

// The copy's rule for each of p_Rows that p_Settings has (PlanSettingsCopy's comment): p_LineKey(key) names its
// snapshot line. p_On: plan anything (false: only `invalid`). p_Seed: a row with no line takes the mod's value as the
// last copy's (a line, no write). p_Copy false: nothing is copied, and only p_Seed's lines are written.
template <class LineKey>
void PlanRows(const std::vector<const SettingInfo*>& p_Rows,
              const std::map<std::string, std::string, std::less<>>& p_Settings, const SettingsSnapshot& p_Snapshot,
              bool p_On, bool p_Seed, bool p_Copy, const LineKey& p_LineKey, Pairs& p_Write, Pairs& p_SnapshotWrite,
              std::vector<std::string>& p_Invalid) {
    for (const SettingInfo* s_Info : p_Rows) {
        const auto s_It = p_Settings.find(s_Info->key);

        if (s_It == p_Settings.end())
            continue;

        if (!SettingValueLoads(*s_Info, s_It->second)) {
            p_Invalid.push_back(s_It->first);
            continue;
        }

        const std::string s_Value = LoadedText(*s_Info, s_It->second);
        // The value at the last copy: the snapshot's line when it loads, else the default. The line is read as the mod
        // would load it too: a mod bringing its own number into range is no change the player made.
        std::string s_Last(s_Info->def);
        bool s_HasLine = false;

        if (const auto s_Line = p_Snapshot.find(s_Info->key);
            s_Line != p_Snapshot.end() && SettingValueLoads(*s_Info, s_Line->second)) {
            s_Last = LoadedText(*s_Info, s_Line->second);
            s_HasLine = true;
        }

        if (!p_On)
            continue;

        if (!p_Copy) {
            if (p_Seed && !s_HasLine)
                p_SnapshotWrite.emplace_back(p_LineKey(s_It->first), s_Value);

            continue;
        }

        const bool s_Same = (p_Seed && !s_HasLine) || SameSettingValue(*s_Info, s_Value, s_Last);

        if (!s_Same)
            p_Write.emplace_back(s_It->first, s_Value);

        // Every present row gets a line, copied or not: a row with none would compare with the default, and a later
        // release's new default would make the old one the mod's ini still holds look like the player's change.
        if (!s_Same || !s_HasLine)
            p_SnapshotWrite.emplace_back(p_LineKey(s_It->first), s_Value);
    }
}

// The value p_Settings gives the row, as the mod would load it: the row's default when the key is absent or its text
// doesn't load.
std::string LoadedOrDefault(const SettingInfo& p_Info,
                            const std::map<std::string, std::string, std::less<>>& p_Settings) {
    const auto s_It = p_Settings.find(p_Info.key);
    return s_It != p_Settings.end() && SettingValueLoads(p_Info, s_It->second) ? LoadedText(p_Info, s_It->second)
                                                                               : std::string(p_Info.def);
}

// Adds to p_Write the partner (SettingInfo::notBothZero) of each row whose copy would leave both at 0 in the Randomizer
// (PlanSmallCopy's comment). p_Settings: the small mod's. p_Randomizer: the Randomizer's present values.
void KeepPairsAboveZero(const std::vector<const SettingInfo*>& p_Rows,
                        const std::map<std::string, std::string, std::less<>>& p_Settings,
                        const SettingLookup& p_Randomizer, Pairs& p_Write) {
    const auto s_Written = [&p_Write](std::string_view p_Key) {
        return std::find_if(p_Write.begin(), p_Write.end(),
                            [p_Key](const auto& p_Entry) { return p_Entry.first == p_Key; });
    };

    for (const SettingInfo* s_Partner : p_Rows) {
        if (s_Partner->notBothZero.empty() || s_Written(s_Partner->key) != p_Write.end())
            continue;

        const auto s_Row = std::find_if(p_Rows.begin(), p_Rows.end(), [s_Partner](const SettingInfo* p_Info) {
            return p_Info->key == s_Partner->notBothZero;
        });
        const auto s_Copied = s_Written(s_Partner->notBothZero);

        if (s_Row == p_Rows.end() || s_Copied == p_Write.end() ||
            !NotBothZeroPartnerText(**s_Row, s_Copied->second, *s_Partner, p_Randomizer(s_Partner->key)))
            continue;

        // First: the keys are written one at a time, so a config reload in between never finds both at 0.
        p_Write.emplace(p_Write.begin(), s_Partner->key, LoadedOrDefault(*s_Partner, p_Settings));
    }
}

// Essentials' flat gear slot number, when p_Write copies it, as the Randomizer's settings (PlanSettingsCopy's comment).
void ConvertGearSlots(Pairs& p_Write) {
    const auto s_It = std::find_if(p_Write.begin(), p_Write.end(),
                                   [](const auto& p_Entry) { return p_Entry.first == kGearSlotsKey; });

    if (s_It == p_Write.end())
        return;

    // PlanRows plans only numbers within the row's range, so it fits an int.
    const int32_t s_Slots = ClampGearSlots(*ParseSettingInt(s_It->second));
    p_Write.erase(s_It);

    if (s_Slots == kGearSlotsGameOwn) {
        p_Write.emplace_back("random_gear_slots", "false");
        return;
    }

    // The checkbox last: the keys are written one at a time, so while the feature is off, a config reload in between
    // can't turn it on with the wrong range.
    p_Write.emplace_back("random_gear_slots_min", std::to_string(s_Slots));
    p_Write.emplace_back("random_gear_slots_max", std::to_string(s_Slots));
    p_Write.emplace_back("random_gear_slots", "true");
}

} // namespace

std::map<std::string, std::string, std::less<>> IniSection(std::string_view p_Text, std::string_view p_Section) {
    constexpr std::string_view kBom = "\xEF\xBB\xBF";

    if (p_Text.starts_with(kBom))
        p_Text.remove_prefix(kBom.size());

    const std::string s_Wanted = AsciiLower(Trim(p_Section));
    std::map<std::string, std::string, std::less<>> s_Values;
    bool s_InSection = s_Wanted.empty(); // keys above the first heading are in the unnamed section

    while (!p_Text.empty()) {
        const size_t s_End = p_Text.find('\n');
        const std::string_view s_Line = Trim(p_Text.substr(0, s_End));
        p_Text.remove_prefix(s_End == std::string_view::npos ? p_Text.size() : s_End + 1);

        // mINI keeps '#' lines as keys, but no row key starts with '#'.
        if (s_Line.empty() || s_Line.front() == ';' || s_Line.front() == '#')
            continue;

        if (s_Line.front() == '[') {
            // As mINI: a ';' ends the heading, and the name runs to the last ']'. A line with no ']' is read as a
            // key = value line below.
            const std::string_view s_Heading = s_Line.substr(0, s_Line.find(';'));
            const size_t s_Close = s_Heading.rfind(']');

            if (s_Close != std::string_view::npos) {
                s_InSection = AsciiLower(Trim(s_Heading.substr(1, s_Close - 1))) == s_Wanted;
                continue;
            }
        }

        const size_t s_Equals = s_Line.find('=');

        if (s_Equals == std::string_view::npos || !s_InSection)
            continue;

        std::string s_Key = AsciiLower(Trim(s_Line.substr(0, s_Equals)));

        if (s_Key.empty())
            continue;

        s_Values.insert_or_assign(std::move(s_Key), std::string(Trim(s_Line.substr(s_Equals + 1))));
    }

    return s_Values;
}

bool SettingValueLoads(const SettingInfo& p_Info, std::string_view p_Value) {
    switch (p_Info.type) {
        case SettingType::Bool: return ParseSettingBool(p_Value).has_value();
        case SettingType::Int:
        case SettingType::Number: return ParseSettingNumber(p_Value).has_value();
        case SettingType::Choice: return SettingChoiceIndex(p_Info, p_Value) >= 0;
        case SettingType::List: return false;
    }

    return false;
}

std::vector<const SettingInfo*> CopyableSettings() {
    std::vector<const SettingInfo*> s_Rows;

    const ModSettings& s_Essentials = EssentialsSettings();

    for (const SettingInfo* s_Info : s_Essentials.rows) {
        if (s_Info->key != kEnabledKey && &DisplayGroup(s_Essentials, *s_Info) != &groups::Logs)
            s_Rows.push_back(s_Info);
    }

    return s_Rows;
}

std::string SnapshotKey(std::string_view p_SettingKey) {
    std::string s_Key(kSnapshotPrefix);
    s_Key += p_SettingKey;
    return s_Key;
}

SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni, const SettingsSnapshot& p_Snapshot) {
    const auto s_Settings = IniSection(p_EssentialsIni, kSettingsSection);
    SettingsCopyPlan s_Plan;

    s_Plan.essentialsOn = ModEnabled(s_Settings);
    std::vector<const SettingInfo*> s_Rows = CopyableSettings();

    // The update switches only at the first copy (no snapshot yet: the player moving to the Randomizer); after it,
    // each mod keeps its own.
    if (!p_Snapshot.empty())
        std::erase_if(s_Rows, [](const SettingInfo* p_Info) { return p_Info->applies == SettingApplies::Now; });

    PlanRows(s_Rows, s_Settings, p_Snapshot, s_Plan.essentialsOn, false, true, SnapshotKey, s_Plan.write,
             s_Plan.snapshotWrite, s_Plan.invalid);
    ConvertGearSlots(s_Plan.write);

    for (const auto& [s_Key, s_Value] : s_Settings) {
        if (!KnownSetting(s_Key))
            s_Plan.unknown.push_back(s_Key);
    }

    return s_Plan;
}

std::string_view CopiedFlagKey(Edition p_Small) {
    switch (p_Small) {
        case Edition::Backup: return "backup_copied";
        case Edition::Footsteps: return "footsteps_copied";
        case Edition::Randomizer:
        case Edition::Essentials:
        case Edition::Timers: break;
    }

    return {};
}

std::string_view RandomizerSwitchOf(Edition p_Small) {
    switch (p_Small) {
        case Edition::Backup: return "backup_guard";
        case Edition::Footsteps: return "footsteps";
        case Edition::Timers: return "timed_objectives";
        case Edition::Randomizer:
        case Edition::Essentials: break;
    }

    return {};
}

std::vector<const SettingInfo*> SmallCopyableSettings(Edition p_Small) {
    std::vector<const SettingInfo*> s_Rows;

    const ModSettings* s_Mod = nullptr;
    std::span<const SettingInfo> s_Feature;

    switch (p_Small) {
        case Edition::Backup:
            s_Mod = &BackupSettings();
            s_Feature = BackupRows();
            break;
        case Edition::Footsteps:
            s_Mod = &FootstepsSettings();
            s_Feature = FootstepsRows();
            break;
        case Edition::Timers:
            s_Mod = &TimersSettings();
            s_Feature = TimedRows();
            break;
        case Edition::Randomizer:
        case Edition::Essentials: return s_Rows;
    }

    for (const SettingInfo* s_Info : s_Mod->rows) {
        if (std::any_of(s_Feature.begin(), s_Feature.end(),
                        [s_Info](const SettingInfo& p_Row) { return &p_Row == s_Info; }))
            s_Rows.push_back(s_Info);
    }

    return s_Rows;
}

std::string SmallSnapshotKey(Edition p_Small, std::string_view p_SettingKey) {
    std::string_view s_Prefix;

    switch (p_Small) {
        case Edition::Backup: s_Prefix = "backup_"; break;
        case Edition::Footsteps: s_Prefix = "footsteps_"; break;
        case Edition::Timers: s_Prefix = "timers_"; break;
        case Edition::Randomizer:
        case Edition::Essentials: return {};
    }

    std::string s_Key(s_Prefix);
    s_Key += p_SettingKey;
    return s_Key;
}

SmallCopyPlan PlanSmallCopy(Edition p_Small, std::string_view p_Ini, const SettingsSnapshot& p_Snapshot,
                            bool p_CopiedBefore, bool p_Loaded, const SettingLookup& p_Randomizer) {
    const auto s_Settings = IniSection(p_Ini, kSettingsSection);
    SmallCopyPlan s_Plan;

    // Settings live in one place at a time: the small mod's own while it runs, the Randomizer's once it is off. One
    // that runs in Freelancer alone never runs beside this Randomizer.
    s_Plan.modOn = ModEnabled(s_Settings);
    s_Plan.copies = !WorksOutsideFreelancer(p_Small) || !p_Loaded || !s_Plan.modOn;
    const std::vector<const SettingInfo*> s_Rows = SmallCopyableSettings(p_Small);
    const auto s_LineKey = [p_Small](std::string_view p_Key) { return SmallSnapshotKey(p_Small, p_Key); };
    PlanRows(s_Rows, s_Settings, p_Snapshot, true, p_CopiedBefore, s_Plan.copies, s_LineKey, s_Plan.write,
             s_Plan.snapshotWrite, s_Plan.invalid);
    KeepPairsAboveZero(s_Rows, s_Settings, p_Randomizer, s_Plan.write);

    if (!p_CopiedBefore)
        return s_Plan;

    // The flag goes once every present row has a line (one that loads, or one this plan writes): a row whose value
    // doesn't load yet keeps it, so that row is seeded, not copied, once it loads.
    s_Plan.dropFlag = std::all_of(s_Rows.begin(), s_Rows.end(), [&](const SettingInfo* p_Info) {
        if (!s_Settings.contains(p_Info->key))
            return true;

        const auto s_Line = p_Snapshot.find(p_Info->key);

        if (s_Line != p_Snapshot.end() && SettingValueLoads(*p_Info, s_Line->second))
            return true;

        const std::string s_Key = s_LineKey(p_Info->key);
        return std::any_of(s_Plan.snapshotWrite.begin(), s_Plan.snapshotWrite.end(),
                           [&](const auto& p_Write) { return p_Write.first == s_Key; });
    });
    return s_Plan;
}

std::vector<std::string> SmallCopyLines(Edition p_Small) {
    std::vector<std::string> s_Lines;

    for (const SettingInfo* s_Info : SmallCopyableSettings(p_Small))
        s_Lines.push_back(SmallSnapshotKey(p_Small, s_Info->key));

    if (const std::string_view s_Flag = CopiedFlagKey(p_Small); !s_Flag.empty())
        s_Lines.emplace_back(s_Flag);

    return s_Lines;
}

std::string_view CopiedSettingsTiming(const std::vector<std::pair<std::string, std::string>>& p_Write) {
    size_t s_Now = 0;

    for (const auto& [s_Key, s_Value] : p_Write) {
        const SettingInfo* s_Info = FindSetting(s_Key);

        if (s_Info && s_Info->applies == SettingApplies::Now)
            ++s_Now;
    }

    if (s_Now == 0)
        return "used from the next scene load";

    if (s_Now == p_Write.size())
        return "used at once";

    return "the update settings used at once, the rest from the next scene load";
}

std::string_view MigrationNoticeKey(MigrationNotice p_Notice) {
    switch (p_Notice) {
        case MigrationNotice::None: return "";
        case MigrationNotice::Copied: return "copied";
        case MigrationNotice::CouldNotRead: return "could_not_read";
        case MigrationNotice::CopiedSmall: return "copied_small";
        case MigrationNotice::CouldNotReadSmall: return "could_not_read_small";
    }

    return "";
}

MigrationNotice ParseMigrationNotice(std::string_view p_Text) {
    for (const MigrationNotice s_Notice : {MigrationNotice::Copied, MigrationNotice::CouldNotRead,
                                           MigrationNotice::CopiedSmall, MigrationNotice::CouldNotReadSmall}) {
        if (p_Text == MigrationNoticeKey(s_Notice))
            return s_Notice;
    }

    return MigrationNotice::None;
}

bool IsEssentialsNotice(MigrationNotice p_Notice) {
    return p_Notice == MigrationNotice::Copied || p_Notice == MigrationNotice::CouldNotRead;
}

std::string NoticeModsText(std::span<const Edition> p_Mods) {
    std::string s_Text;

    for (const Edition s_Mod : p_Mods) {
        s_Text += s_Text.empty() ? "" : ", ";
        s_Text += EditionOf(s_Mod).modName;
    }

    return s_Text;
}

MigrationNoticeState LoadedMigrationNotice(std::string_view p_Notice, bool p_Seen, std::string_view p_Mods,
                                           std::string_view p_Off) {
    MigrationNoticeState s_State {ParseMigrationNotice(p_Notice), p_Seen};

    if (!IsSmallNotice(s_State.notice))
        return s_State;

    s_State.mods = SmallModsIn(p_Mods);

    if (s_State.mods.empty())
        return {};

    if (s_State.notice == MigrationNotice::CopiedSmall) {
        s_State.switchedOff = SmallModsIn(p_Off);
        std::erase_if(s_State.switchedOff, [&](Edition p_Mod) {
            return std::find(s_State.mods.begin(), s_State.mods.end(), p_Mod) == s_State.mods.end();
        });
    }

    return s_State;
}

MigrationNoticeState StartNotice(const StartResults& p_Results) {
    if (p_Results.essentials == CopyOutcome::CouldNotRead)
        return {MigrationNotice::CouldNotRead, false};

    if (p_Results.essentials == CopyOutcome::Copied)
        return {MigrationNotice::Copied, false};

    if (!p_Results.smallUnread.empty())
        return {MigrationNotice::CouldNotReadSmall, false, p_Results.smallUnread};

    if (!p_Results.smallCopied.empty())
        return {MigrationNotice::CopiedSmall, false, p_Results.smallCopied, p_Results.smallOff};

    return {};
}

MigrationNoticeState NextMigrationNotice(const MigrationNoticeState& p_Current, const StartResults& p_Results) {
    if (MigrationNoticeState s_New = StartNotice(p_Results); s_New.notice != MigrationNotice::None)
        return s_New;

    const bool s_Over =
        (p_Results.essentials == CopyOutcome::EssentialsGone && IsEssentialsNotice(p_Current.notice)) ||
        // A file read at last has nothing left to say "couldn't read" about.
        (p_Results.essentials == CopyOutcome::NothingToCopy && p_Current.notice == MigrationNotice::CouldNotRead) ||
        (p_Results.smallDone && p_Current.notice == MigrationNotice::CouldNotReadSmall);
    return s_Over ? MigrationNoticeState {} : p_Current;
}

MigrationNoticeCopy MigrationNoticeText(const MigrationNoticeState& p_State) {
    const std::string s_Names = ModNames(p_State.mods);
    const bool s_One = p_State.mods.size() == 1;

    switch (p_State.notice) {
        case MigrationNotice::Copied:
            return {MigrationTone::Done, "Freelancer Essentials settings copied",
                    "Freelancer Randomizer copied the settings you changed in Freelancer Essentials. Freelancer "
                    "Randomizer has every Freelancer Essentials feature, so Freelancer Essentials pauses while it's "
                    "on. You don't need Freelancer Essentials while you use Freelancer Randomizer. To uninstall it, "
                    "close the game and delete FreelancerEssentials.dll and freelanceressentials.ini from the game's "
                    "Retail\\mods folder."};
        case MigrationNotice::CouldNotRead:
            return {MigrationTone::Attention, "Freelancer Essentials settings not copied",
                    "Freelancer Randomizer couldn't read the Freelancer Essentials settings file. It will try again "
                    "at the next game start. Freelancer Essentials pauses while Freelancer Randomizer is on."};
        case MigrationNotice::CopiedSmall: {
            // Personalized Timers' settings are copied while it is on too.
            const bool s_MayBeOn =
                std::find(p_State.mods.begin(), p_State.mods.end(), Edition::Timers) != p_State.mods.end();
            std::string s_Body = s_MayBeOn ? "Freelancer Randomizer copied the settings you changed in " + s_Names
                                           : s_Names + (s_One ? " is" : " are") +
                                                 " off, so Freelancer Randomizer copied the settings you changed in " +
                                                 (s_One ? "it" : "them");
            s_Body += ". Freelancer Randomizer's Settings tab has them now.";

            for (const Edition s_Mod : p_State.switchedOff)
                s_Body += SwitchedOffText(s_Mod);

            return {MigrationTone::Done, s_Names + " settings copied", std::move(s_Body)};
        }
        case MigrationNotice::CouldNotReadSmall:
            return {MigrationTone::Attention, s_Names + " settings not copied",
                    std::string("Freelancer Randomizer couldn't read the settings ") + (s_One ? "file" : "files") +
                        " of " + s_Names + ". It will try again at the next game start."};
        case MigrationNotice::None: break;
    }

    return {};
}

void GameStartWatch::OnLoadScene() {
    m_LoadSceneSeen = true;

    if (m_EngineInitialized || m_LoadSceneFirst)
        return;

    m_LoadSceneFirst = true;
    m_Starting = true;
}

void GameStartWatch::OnEngineInitialized(bool p_SceneLoaded) {
    if (m_EngineInitialized)
        return;

    m_EngineInitialized = true;
    m_Starting = m_LoadSceneFirst || !p_SceneLoaded;
}

} // namespace fr
