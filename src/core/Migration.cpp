#include "Migration.h"

#include "Edition.h"
#include "SettingsTable.h"

#include <algorithm>
#include <span>

namespace fr {

namespace {

constexpr std::string_view kSettingsSection = "settings";
constexpr std::string_view kEssentialsSection = "essentials";
constexpr std::string_view kLastActiveKey = "last_active";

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

// Whether any edition's table has the key: AllSettings holds every row of both.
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

SettingsCopyPlan PlanSettingsCopy(std::string_view p_EssentialsIni) {
    const auto s_Settings = IniSection(p_EssentialsIni, kSettingsSection);
    SettingsCopyPlan s_Plan;

    for (const SettingInfo* s_Info : SettingsTableFor(Edition::Essentials)) {
        if (s_Info->key == "enabled")
            continue;

        const auto s_It = s_Settings.find(s_Info->key);

        if (s_It == s_Settings.end())
            continue;

        if (!SettingValueLoads(*s_Info, s_It->second))
            s_Plan.invalid.push_back(s_It->first);
        else if (!IsDefaultSetting(*s_Info, s_It->second))
            s_Plan.write.emplace_back(s_It->first, s_It->second);
    }

    for (const auto& [s_Key, s_Value] : s_Settings) {
        if (!KnownSetting(s_Key))
            s_Plan.unknown.push_back(s_Key);
    }

    const auto s_Essentials = IniSection(p_EssentialsIni, kEssentialsSection);

    if (const auto s_It = s_Essentials.find(kLastActiveKey); s_It != s_Essentials.end() && !s_It->second.empty())
        s_Plan.lastActive = s_It->second;

    return s_Plan;
}

bool ShouldCopySettings(const std::optional<std::string>& p_LastActive, const std::optional<std::string>& p_Copied) {
    return p_LastActive.has_value() && p_LastActive != p_Copied;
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
        case MigrationNotice::TurnedOff: return "turned_off";
        case MigrationNotice::RenameFailed: return "rename_failed";
        case MigrationNotice::CouldNotRead: return "could_not_read";
    }

    return "";
}

MigrationNotice ParseMigrationNotice(std::string_view p_Text) {
    for (const MigrationNotice s_Notice :
         {MigrationNotice::TurnedOff, MigrationNotice::RenameFailed, MigrationNotice::CouldNotRead}) {
        if (p_Text == MigrationNoticeKey(s_Notice))
            return s_Notice;
    }

    return MigrationNotice::None;
}

MigrationNotice NoticeAtStart(MigrationNotice p_Current, bool p_MigrationFollows) {
    if (p_MigrationFollows)
        return p_Current;

    switch (p_Current) {
        case MigrationNotice::RenameFailed:
        case MigrationNotice::CouldNotRead: return MigrationNotice::None;
        case MigrationNotice::None:
        case MigrationNotice::TurnedOff: return p_Current;
    }

    return p_Current;
}

MigrationNoticeCopy MigrationNoticeText(MigrationNotice p_Notice, bool p_UnknownKeys, bool p_Copied) {
    MigrationNoticeCopy s_Text {MigrationTone::Paused, "Freelancer Essentials is paused", {}};

    switch (p_Notice) {
        case MigrationNotice::TurnedOff:
            s_Text.tone = MigrationTone::Done;
            s_Text.title = "Freelancer Essentials turned off";
            s_Text.body = p_Copied ? "Freelancer Randomizer has every Freelancer Essentials feature, so it copied "
                                     "your Essentials settings and turned Freelancer Essentials off. "
                                   : "Freelancer Randomizer has every Freelancer Essentials feature, so it turned "
                                     "Freelancer Essentials off. ";
            s_Text.body += "You can uninstall Freelancer Essentials: delete any file in the game's Retail\\mods "
                           "folder whose name starts with FreelancerEssentials.";
            break;
        case MigrationNotice::RenameFailed:
            s_Text.body = p_Copied ? "Freelancer Randomizer copied your Essentials settings, but it couldn't turn "
                                     "Freelancer Essentials off. "
                                   : "Freelancer Randomizer couldn't turn Freelancer Essentials off. ";
            s_Text.body += "Freelancer Essentials changes nothing while Freelancer Randomizer is on. To remove it, "
                           "close the game and delete FreelancerEssentials.dll from the game's Retail\\mods folder.";
            break;
        case MigrationNotice::CouldNotRead:
            s_Text.body = "Freelancer Randomizer couldn't read its settings, so it will try again at the next game "
                          "start.";
            break;
        case MigrationNotice::None: break;
    }

    if (p_UnknownKeys && p_Notice != MigrationNotice::CouldNotRead)
        s_Text.body += " Some settings from a newer Freelancer Essentials weren't copied. Update Freelancer "
                       "Randomizer to get them.";

    return s_Text;
}

} // namespace fr
