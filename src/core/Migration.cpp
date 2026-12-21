#include "Migration.h"

#include "Edition.h"
#include "SettingsTable.h"

#include <algorithm>
#include <span>

namespace fr {

namespace {

constexpr std::string_view kSettingsSection = "settings";
constexpr std::string_view kEnabledKey = "enabled";
constexpr std::string_view kSnapshotPrefix = "essentials_";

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

// Whether any edition's table has the key: AllSettings holds every row of them all.
bool KnownSetting(std::string_view p_Key) {
    const std::span<const SettingInfo> s_All = AllSettings();
    return std::any_of(s_All.begin(), s_All.end(), [&](const SettingInfo& p_Info) { return p_Info.key == p_Key; });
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

        if (s_Info->key != kEnabledKey && !s_Log)
            s_Rows.push_back(s_Info);
    }

    return s_Rows;
}

std::string SnapshotKey(std::string_view p_SettingKey) {
    std::string s_Key(kSnapshotPrefix);
    s_Key += p_SettingKey;
    return s_Key;
}

SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni, const EssentialsSnapshot& p_Snapshot) {
    const auto s_Settings = IniSection(p_EssentialsIni, kSettingsSection);
    SettingsCopyPlan s_Plan;

    if (const auto s_It = s_Settings.find(kEnabledKey); s_It != s_Settings.end())
        s_Plan.essentialsOn = ParseSettingBool(s_It->second).value_or(true);

    for (const SettingInfo* s_Info : CopyableSettings()) {
        const auto s_It = s_Settings.find(s_Info->key);

        if (s_It == s_Settings.end())
            continue;

        if (!SettingValueLoads(*s_Info, s_It->second)) {
            s_Plan.invalid.push_back(s_It->first);
            continue;
        }

        // The value at the last copy: the snapshot's line when it loads, else the default.
        std::string_view s_Last = s_Info->def;
        bool s_HasLine = false;

        if (const auto s_Line = p_Snapshot.find(s_Info->key);
            s_Line != p_Snapshot.end() && SettingValueLoads(*s_Info, s_Line->second)) {
            s_Last = s_Line->second;
            s_HasLine = true;
        }

        if (!s_Plan.essentialsOn)
            continue;

        const bool s_Same = SameSettingValue(*s_Info, s_It->second, s_Last);

        if (!s_Same)
            s_Plan.write.emplace_back(s_It->first, s_It->second);

        // Every present row gets a line, copied or not: a row with none would compare with the default, and a later
        // release's new default would make the old one Essentials' ini still holds look like the player's change.
        if (!s_Same || !s_HasLine)
            s_Plan.snapshotWrite.emplace_back(SnapshotKey(s_It->first), s_It->second);
    }

    for (const auto& [s_Key, s_Value] : s_Settings) {
        if (!KnownSetting(s_Key))
            s_Plan.unknown.push_back(s_Key);
    }

    return s_Plan;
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
    }

    return "";
}

MigrationNotice ParseMigrationNotice(std::string_view p_Text) {
    for (const MigrationNotice s_Notice : {MigrationNotice::Copied, MigrationNotice::CouldNotRead}) {
        if (p_Text == MigrationNoticeKey(s_Notice))
            return s_Notice;
    }

    return MigrationNotice::None;
}

MigrationNoticeState NextMigrationNotice(MigrationNoticeState p_Current, CopyOutcome p_Outcome) {
    switch (p_Outcome) {
        case CopyOutcome::EssentialsGone: return {};
        case CopyOutcome::CouldNotRead: return {MigrationNotice::CouldNotRead, false};
        case CopyOutcome::NothingToCopy:
            // A file read at last has nothing left to say "couldn't read" about; any other notice stays until seen.
            return p_Current.notice == MigrationNotice::CouldNotRead ? MigrationNoticeState {} : p_Current;
        case CopyOutcome::Copied: return {MigrationNotice::Copied, false};
    }

    return p_Current;
}

MigrationNoticeCopy MigrationNoticeText(MigrationNotice p_Notice) {
    switch (p_Notice) {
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
        case MigrationNotice::None: break;
    }

    return {};
}

void GameStartWatch::OnLoadScene() {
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
