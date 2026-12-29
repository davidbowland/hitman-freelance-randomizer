#include "LogTopics.h"

#include "ModSettings.h"

namespace fr {

void LoadLogTopics(const ModSettings& p_Mod,
                   const std::function<bool(std::string_view p_Key, bool p_Default)>& p_LoadBool) {
    for (LogTopic* const s_Topic : p_Mod.topicsToLoad) {
        if (FindSetting(p_Mod, s_Topic->Key()))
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
