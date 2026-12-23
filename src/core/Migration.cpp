#include "Migration.h"

#include "GearSlots.h"
#include "SettingsTable.h"

#include <algorithm>
#include <array>
#include <span>

namespace fr {

namespace {

constexpr std::string_view kSettingsSection = "settings";
constexpr std::string_view kEnabledKey = "enabled";
constexpr std::string_view kSnapshotPrefix = "essentials_";
// Essentials' gear slot number: its checkbox and its count.
constexpr std::string_view kGearSlotsKey = "gear_slots";
constexpr std::string_view kGearSlotsCountKey = "gear_slots_count";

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
constexpr std::array kSmallEditions {Edition::Backup, Edition::Footsteps};

// A mod's own [settings] enabled; absent or unparseable is the default, on.
bool ModEnabled(const std::map<std::string, std::string, std::less<>>& p_Settings) {
    const auto s_It = p_Settings.find(kEnabledKey);
    return s_It == p_Settings.end() || ParseSettingBool(s_It->second).value_or(true);
}

// "Backup Investigations and Loud Footsteps"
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
    const SettingInfo* s_Switch = FindSetting(RandomizerSwitchOf(p_Small));

    if (!s_Switch)
        return {};

    return " \"" + std::string(s_Switch->label) + "\" is off in Freelancer Randomizer, so " +
           (p_Small == Edition::Backup ? "no backup comes" : "footsteps don't change") +
           " in Freelancer until you turn it on.";
}

// Whether any edition's table has the key: AllSettings holds every row of them all.
bool KnownSetting(std::string_view p_Key) {
    const std::span<const SettingInfo> s_All = AllSettings();
    return std::any_of(s_All.begin(), s_All.end(), [&](const SettingInfo& p_Info) { return p_Info.key == p_Key; });
}

bool IsSmallNotice(MigrationNotice p_Notice) {
    return p_Notice == MigrationNotice::CopiedSmall || p_Notice == MigrationNotice::CouldNotReadSmall;
}

using Pairs = std::vector<std::pair<std::string, std::string>>;

// The row's snapshot line, or empty when it has none or one that doesn't load.
std::optional<std::string_view> SnapshotLine(const SettingInfo& p_Info, const SettingsSnapshot& p_Snapshot) {
    const auto s_Line = p_Snapshot.find(p_Info.key);

    if (s_Line == p_Snapshot.end() || !SettingValueLoads(p_Info, s_Line->second))
        return std::nullopt;

    return s_Line->second;
}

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

        // The value at the last copy: the snapshot's line when it loads, else the default.
        const std::optional<std::string_view> s_Line = SnapshotLine(*s_Info, p_Snapshot);
        const std::string_view s_Last = s_Line.value_or(s_Info->def);
        const bool s_HasLine = s_Line.has_value();

        if (!p_On)
            continue;

        if (!p_Copy) {
            if (p_Seed && !s_HasLine)
                p_SnapshotWrite.emplace_back(p_LineKey(s_It->first), s_It->second);

            continue;
        }

        const bool s_Same = (p_Seed && !s_HasLine) || SameSettingValue(*s_Info, s_It->second, s_Last);

        if (!s_Same)
            p_Write.emplace_back(s_It->first, s_It->second);

        // Every present row gets a line, copied or not: a row with none would compare with the default, and a later
        // release's new default would make the old one the mod's ini still holds look like the player's change.
        if (!s_Same || !s_HasLine)
            p_SnapshotWrite.emplace_back(p_LineKey(s_It->first), s_It->second);
    }
}

// Essentials' flat gear slot number as the Randomizer's range (PlanSettingsCopy's comment). Reads
// p_Plan.essentialsOn: when that is off, only `invalid` is filled.
void PlanGearSlots(const std::map<std::string, std::string, std::less<>>& p_Settings,
                   const SettingsSnapshot& p_Snapshot, SettingsCopyPlan& p_Plan) {
    struct Row {
        std::string_view key;
        bool present = false;
        std::string value = {}; // the value at the last copy when not present
        bool hasLine = false;
        bool changed = false;
    };
    Row s_Switch {kGearSlotsKey};
    Row s_Count {kGearSlotsCountKey};
    bool s_Loads = true;

    for (Row* s_Row : {&s_Switch, &s_Count}) {
        const SettingInfo* s_Info = FindSettingIn(Edition::Essentials, s_Row->key);

        if (!s_Info)
            return;

        const auto s_It = p_Settings.find(s_Row->key);
        s_Row->present = s_It != p_Settings.end();
        // The value at the last copy: the snapshot's line when it loads, else the default.
        const std::optional<std::string_view> s_Line = SnapshotLine(*s_Info, p_Snapshot);
        const std::string_view s_Last = s_Line.value_or(s_Info->def);
        s_Row->hasLine = s_Line.has_value();
        s_Row->value = s_Row->present ? s_It->second : std::string(s_Last);

        if (!SettingValueLoads(*s_Info, s_Row->value)) {
            p_Plan.invalid.emplace_back(s_Row->key);
            s_Loads = false;
            continue;
        }

        s_Row->changed = s_Row->present && !SameSettingValue(*s_Info, s_Row->value, s_Last);
    }

    if (!s_Loads || !p_Plan.essentialsOn)
        return;

    const bool s_Changed = s_Switch.changed || s_Count.changed;

    // Both lines on any change; otherwise a line for a present row that has none, as in PlanRows.
    for (const Row* s_Row : {&s_Switch, &s_Count}) {
        if (s_Changed || (s_Row->present && !s_Row->hasLine))
            p_Plan.snapshotWrite.emplace_back(SnapshotKey(s_Row->key), s_Row->value);
    }

    if (s_Changed && *ParseSettingBool(s_Switch.value)) {
        const std::string s_Slots = std::to_string(ClampGearSlots(*ParseSettingInt(s_Count.value)));
        // The checkbox last: the keys are written one at a time, and a config reload in between must not turn on a
        // random number.
        p_Plan.write.emplace_back("random_gear_slots_min", s_Slots);
        p_Plan.write.emplace_back("random_gear_slots_max", s_Slots);
        p_Plan.write.emplace_back("random_gear_slots", "true");
    }
    else if (s_Switch.changed) {
        p_Plan.write.emplace_back("random_gear_slots", "false");
    }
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
        case SettingType::Int: return ParseSettingInt(p_Value).has_value();
        case SettingType::Number: return ParseSettingNumber(p_Value).has_value();
        case SettingType::Choice: return SettingChoiceIndex(p_Info, p_Value) >= 0;
        case SettingType::List: return false;
    }

    return false;
}

std::vector<const SettingInfo*> CopyableSettings() {
    std::vector<const SettingInfo*> s_Rows;

    for (const SettingInfo* s_Info : SettingsTableFor(Edition::Essentials)) {
        const FeatureGroup s_Group = FeatureOfSetting(*s_Info);
        const bool s_Log =
            s_Group == FeatureGroup::QolLogs || s_Group == FeatureGroup::MissionLogs || s_Group == FeatureGroup::AiLogs;

        const bool s_Copied = EditionHas(Edition::Randomizer, s_Group) || s_Group == FeatureGroup::GearSlots;

        if (s_Info->key != kEnabledKey && !s_Log && s_Copied)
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

    std::erase_if(s_Rows,
                  [](const SettingInfo* p_Info) { return FeatureOfSetting(*p_Info) == FeatureGroup::GearSlots; });
    PlanRows(s_Rows, s_Settings, p_Snapshot, s_Plan.essentialsOn, false, true, SnapshotKey, s_Plan.write,
             s_Plan.snapshotWrite, s_Plan.invalid);
    PlanGearSlots(s_Settings, p_Snapshot, s_Plan);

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
        case Edition::Essentials: break;
    }

    return {};
}

std::string_view RandomizerSwitchOf(Edition p_Small) {
    switch (p_Small) {
        case Edition::Backup: return "backup_guard";
        case Edition::Footsteps: return "footsteps";
        case Edition::Randomizer:
        case Edition::Essentials: break;
    }

    return {};
}

std::vector<const SettingInfo*> SmallCopyableSettings(Edition p_Small) {
    std::vector<const SettingInfo*> s_Rows;

    if (!IsSmallEdition(p_Small))
        return s_Rows;

    for (const SettingInfo* s_Info : SettingsTableFor(p_Small)) {
        if (FeatureGroupOf(FeatureOfSetting(*s_Info)).kind == FeatureKind::Guards)
            s_Rows.push_back(s_Info);
    }

    return s_Rows;
}

std::string SmallSnapshotKey(Edition p_Small, std::string_view p_SettingKey) {
    std::string_view s_Prefix;

    switch (p_Small) {
        case Edition::Backup: s_Prefix = "backup_"; break;
        case Edition::Footsteps: s_Prefix = "footsteps_"; break;
        case Edition::Randomizer:
        case Edition::Essentials: return {};
    }

    std::string s_Key(s_Prefix);
    s_Key += p_SettingKey;
    return s_Key;
}

SmallCopyPlan PlanSmallCopy(Edition p_Small, std::string_view p_Ini, const SettingsSnapshot& p_Snapshot,
                            bool p_CopiedBefore, bool p_Loaded) {
    const auto s_Settings = IniSection(p_Ini, kSettingsSection);
    SmallCopyPlan s_Plan;

    // Settings live in one place at a time: the small mod's own while it runs, the Randomizer's once it is off.
    s_Plan.modOn = ModEnabled(s_Settings);
    s_Plan.copies = !p_Loaded || !s_Plan.modOn;
    const std::vector<const SettingInfo*> s_Rows = SmallCopyableSettings(p_Small);
    const auto s_LineKey = [p_Small](std::string_view p_Key) { return SmallSnapshotKey(p_Small, p_Key); };
    PlanRows(s_Rows, s_Settings, p_Snapshot, true, p_CopiedBefore, s_Plan.copies, s_LineKey, s_Plan.write,
             s_Plan.snapshotWrite, s_Plan.invalid);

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
            std::string s_Body = s_Names + (s_One ? " is" : " are") +
                                 " off, so Freelancer Randomizer copied the settings you changed in " +
                                 (s_One ? "it" : "them") + ". Freelancer Randomizer's Settings tab has them now.";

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
