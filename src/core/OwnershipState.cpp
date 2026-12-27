#include "OwnershipState.h"

#include <algorithm>
#include <utility>

namespace fr {

namespace {

constexpr std::string_view kInventoryKey = "InventoryItems";
constexpr std::string_view kCaseKey = "TransientItems";

std::vector<Guid> ListOf(const LoadoutState& state, std::string_view key) {
    const std::vector<Guid>* list = state.List(key);
    return list ? *list : std::vector<Guid> {};
}

// Each copy in a not matched by one in b.
std::vector<Guid> Minus(std::vector<Guid> a, std::vector<Guid> b) {
    std::vector<Guid> out;

    for (const Guid& id : a) {
        const auto it = std::find(b.begin(), b.end(), id);

        if (it != b.end())
            b.erase(it);
        else
            out.push_back(id);
    }

    return out;
}

// True when the state's case list was not marked yet.
bool MarkStale(LoadoutState& state) {
    if (state.caseStale || !state.List(kCaseKey))
        return false;

    state.caseStale = true;
    return true;
}

bool SameCopies(const std::vector<Guid>& a, const std::vector<Guid>& b) {
    return a.size() == b.size() && Minus(a, b).empty();
}

} // namespace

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

InventoryHeal OwnershipState::HealInventoryItems(const std::vector<Guid>& handedOut,
                                                 const std::vector<Guid>& modRemoved, bool mission, int64_t p_Now) {
    InventoryHeal out;

    if (mission && !departure)
        return out;

    const std::string key(kInventoryKey);
    const std::vector<Guid> stored = ListOf(mission ? *departure : live, kInventoryKey);
    std::vector<Guid> healed = handedOut;

    for (const Guid& id : Minus(stored, handedOut)) {
        const bool keep = std::find(modRemoved.begin(), modRemoved.end(), id) != modRemoved.end();
        (keep ? out.kept : out.dropped).push_back(id);

        if (keep)
            healed.push_back(id);
    }

    out.added = Minus(handedOut, stored);

    if (out.dropped.empty() && out.added.empty())
        return out;

    out.live = !mission || SameCopies(ListOf(live, kInventoryKey), stored);

    if (mission) {
        departure->lists[key] = healed;
        departure->caseStale = true;
        out.departure = true;

        // The same list still: no CpdSet since the freeze is known to have replaced it.
        if (SameCopies(ListOf(live, kCaseKey), ListOf(*departure, kCaseKey)))
            live.caseStale = true;
    }
    else {
        live.caseStale = true;
        safehouseCpdSinceFreeze = true;
    }

    if (out.live) {
        live.lists[key] = healed;
        live.updatedUnix = p_Now;
    }

    return out;
}

bool OwnershipState::MarkCaseStale() {
    const bool s_Live = MarkStale(live);
    const bool s_Departure = departure && MarkStale(*departure);
    return s_Live || s_Departure;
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

std::optional<std::string> MarkFileCaseStale(std::string_view p_Text) {
    std::string s_Out(p_Text);
    bool s_Marked = false;

    for (const char* s_Section : {"live", "departure"}) {
        std::optional<LoadoutState> s_State = ParseLoadoutState(p_Text, s_Section);

        if (!s_State || !MarkStale(*s_State))
            continue;

        // The lines' order doesn't matter to the parsers.
        if (!s_Out.ends_with('\n'))
            s_Out += '\n';

        s_Out += std::string(s_Section) + ".case_stale=1\n";
        s_Marked = true;
    }

    return s_Marked ? std::optional(std::move(s_Out)) : std::nullopt;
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
