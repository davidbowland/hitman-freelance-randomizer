#include "PlaceSettings.h"

#include "FreelancerMod.h"
#include "ModLog.h"
#include "ModSettings.h"

#include <map>
#include <string>
#include <string_view>

fr::PlaceChoices LoadPlaces(FreelancerMod& p_Mod) {
    const fr::PlaceChoices s_Defaults;
    fr::PlaceChoices s_Places;
    s_Places.campaign = p_Mod.LoadBool("where_campaign", s_Defaults.campaign);
    s_Places.escalations = p_Mod.LoadBool("where_escalations", s_Defaults.escalations);
    s_Places.freelancer = p_Mod.LoadBool("where_freelancer", s_Defaults.freelancer);
    Log("config: where_campaign {}, where_escalations {}, where_freelancer {}", s_Places.campaign, s_Places.escalations,
        s_Places.freelancer);
    return s_Places;
}

fr::PlaceChoices MenuPlaces(FreelancerMod& p_Mod) {
    const std::map<std::string, std::string> s_Values = p_Mod.MenuValues();
    const auto s_Read = [&](std::string_view p_Key, bool p_Default) {
        const fr::SettingInfo* const s_Info = fr::FindSetting(p_Key);
        const auto s_Value = s_Values.find(std::string(p_Key));
        return s_Info && s_Value != s_Values.end() ? fr::SettingBoolOr(*s_Info, s_Value->second) : p_Default;
    };
    const fr::PlaceChoices s_Defaults;
    return {s_Read("where_campaign", s_Defaults.campaign), s_Read("where_escalations", s_Defaults.escalations),
            s_Read("where_freelancer", s_Defaults.freelancer)};
}
