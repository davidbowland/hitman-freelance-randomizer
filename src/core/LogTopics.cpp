#include "LogTopics.h"

#include "SettingsTable.h"

namespace fr {

std::span<LogTopic* const> SharedLogTopics() {
    static constexpr LogTopic* kTopics[] = {
        &topics::Missions, &topics::Loadout, &topics::SupplierCrates, &topics::PrestigeCards,
        &topics::Weapons,  &topics::Money,   &topics::AiDifficulty,   &topics::Safehouse,
    };
    return kTopics;
}

void LoadLogTopics(std::span<LogTopic* const> p_Topics, Edition p_Edition,
                   const std::function<bool(std::string_view p_Key, bool p_Default)>& p_LoadBool) {
    for (LogTopic* const s_Topic : p_Topics) {
        if (FindSettingIn(p_Edition, s_Topic->Key()))
            s_Topic->Set(p_LoadBool(s_Topic->Key(), LogTopic::kOnByDefault));
    }
}

std::string LogTopicsOff(std::span<LogTopic* const> p_Topics) {
    std::string s_Keys;

    for (const LogTopic* const s_Topic : p_Topics) {
        if (s_Topic->On())
            continue;

        if (!s_Keys.empty())
            s_Keys += ", ";

        s_Keys += s_Topic->Key();
    }

    return s_Keys;
}

} // namespace fr
