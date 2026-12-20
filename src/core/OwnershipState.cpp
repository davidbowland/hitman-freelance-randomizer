#include "OwnershipState.h"

#include <utility>

namespace fr {

bool OwnershipState::FreezeForMission() {
    if (!safehouseCpdSinceFreeze && departure)
        return false;

    departure = live;
    safehouseCpdSinceFreeze = false;
    return true;
}

OwnershipApply OwnershipState::ApplyCpdSet(std::string_view p_Json, bool p_Safehouse, int64_t p_Now) {
    OwnershipApply s_Out;
    s_Out.merge = MergeCpdSet(live, p_Json);

    if (s_Out.merge.lists.empty() && s_Out.merge.ints.empty())
        return s_Out;

    live.updatedUnix = p_Now;

    if (p_Safehouse)
        safehouseCpdSinceFreeze = true;

    s_Out.dirty = true;
    return s_Out;
}

OwnershipApply OwnershipState::ApplyGearSlots(bool p_Total, std::string_view p_Json, bool p_Safehouse, int64_t p_Now) {
    OwnershipApply s_Out;

    if (!p_Safehouse)
        return s_Out;

    const std::optional<int32_t> s_Value = GearSlotsValue(p_Json);
    std::optional<int32_t>& s_Slot = p_Total ? live.slotsTotal : live.slotsUsed;

    if (!s_Value || s_Slot == s_Value)
        return s_Out;

    s_Out.slotsWas = s_Slot;
    s_Slot = s_Value;
    live.updatedUnix = p_Now;
    safehouseCpdSinceFreeze = true;
    s_Out.dirty = true;
    return s_Out;
}

std::string OwnershipState::FileText() const {
    std::string s_Text = std::string(LoadoutStateHeader()) + "\n";
    s_Text += FormatLoadoutState(live, "live");

    if (departure)
        s_Text += FormatLoadoutState(*departure, "departure");

    s_Text += safehouseCpdSinceFreeze ? "meta.safehouse_cpd_since_freeze=1\n" : "meta.safehouse_cpd_since_freeze=0\n";
    return s_Text;
}

void OwnershipState::LoadFileText(std::string_view p_Text) {
    if (std::optional<LoadoutState> s_Live = ParseLoadoutState(p_Text, "live"))
        live = std::move(*s_Live);

    departure = ParseLoadoutState(p_Text, "departure");
    safehouseCpdSinceFreeze = p_Text.find("meta.safehouse_cpd_since_freeze=1") != std::string_view::npos;
}

void ApplyOnceAround(const std::function<void(const std::function<void()>& p_ApplyOnce)>& p_Hook,
                     const std::function<void()>& p_Apply) {
    bool s_Applied = false;
    const std::function<void()> s_Once = [&] {
        if (s_Applied)
            return;

        s_Applied = true;
        p_Apply();
    };

    try {
        p_Hook(s_Once);
    }
    catch (...) {
        s_Once();
        throw;
    }

    s_Once();
}

} // namespace fr
