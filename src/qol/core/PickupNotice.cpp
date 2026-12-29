#include "PickupNotice.h"

#include "ItemKinds.h" // IsFirearmIcon, LevelItemCategory

#include <algorithm>
#include <array>

namespace fr {

namespace {

struct TwinPair {
    const char* level;
    const char* wall;
};

// src/randomizer/core/CrateItemBoxes.inc: <item> and <item>_persistent.
constexpr std::array<TwinPair, 4> kTwins = {{
    {"736132de-78f3-4366-b927-ed9a401dbe26", "4404fc8d-ffc0-472d-a63a-6480be973e74"}, // icatitaniumcrowbar
    {"808ebdcb-aafe-496a-9541-5903bf03c12e", "948811dd-5cf7-4f4b-9491-f1f94a000529"}, // kalmer2tranquilizer
    {"b9b0c5f2-41d1-4087-a57b-48a67731b699", "0363daab-49c7-4a64-9b00-c871e550f61f"}, // coin_outstandingservice
    {"d3387f28-866d-4262-88cb-6e5b1076bac0", "3c52b8c3-f4a5-4fcd-ae16-ff45b56d4351"}, // lockpicks3
}};

std::string_view Trim(std::string_view text) {
    constexpr std::string_view s_Space = " \t\r\n\f\v";
    const size_t s_First = text.find_first_not_of(s_Space);

    if (s_First == std::string_view::npos)
        return {};

    return text.substr(s_First, text.find_last_not_of(s_Space) - s_First + 1);
}

bool Contains(const std::vector<Guid>& ids, const Guid& id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

} // namespace

bool PickupItemKeepable(const PickupItemFacts& item) {
    return item.rarity > 0 && !item.merces;
}

bool PickupItemIsKey(std::string_view icon, std::string_view itemType, bool merces) {
    return !merces && LevelItemCategory(icon, itemType) == "key";
}

std::optional<Guid> PickupTwinOf(const Guid& item) {
    for (const TwinPair& s_Pair : kTwins) {
        const Guid s_Level = *ParseGuid(s_Pair.level);
        const Guid s_Wall = *ParseGuid(s_Pair.wall);

        if (item == s_Level)
            return s_Wall;

        if (item == s_Wall)
            return s_Level;
    }

    return std::nullopt;
}

bool PickupItemIsWeapon(std::string_view icon) {
    constexpr std::string_view s_Melee = "melee";
    const bool s_IsMelee =
        icon.size() == s_Melee.size() && std::equal(icon.begin(), icon.end(), s_Melee.begin(), [](char a, char b) {
            return (a >= 'A' && a <= 'Z' ? static_cast<char>(a - 'A' + 'a') : a) == b;
        });
    return s_IsMelee || IsFirearmIcon(icon);
}

PickupNoticeLines MakePickupNoticeLines(std::string_view name, bool weapon) {
    PickupNoticeLines s_Lines;
    s_Lines.heading = weapon ? "UNOWNED WEAPON" : "UNOWNED TOOL";
    s_Lines.name = std::string(Trim(name));
    return s_Lines;
}

HudBox PickupNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight) {
    return HudNoticeBox(p_PosX, p_PosY, p_W, p_H, p_BoxWidth, p_BoxHeight, HudSide::Right, kPickupNoticeRiseUnits);
}

std::string PickupNoticeLogText(const PickupNoticeLines& lines) {
    return lines.heading + ": " + lines.name;
}

const char* PickupVerdictName(PickupVerdict verdict) {
    switch (verdict) {
        case PickupVerdict::Notice: return "not yet owned";
        case PickupVerdict::Unknown: return "not a pro.repo item";
        case PickupVerdict::NoPlace: return "no place on the wall or in the tools";
        case PickupVerdict::OwnedId: return "owned";
        case PickupVerdict::OwnedName: return "owned (an item of the same name)";
        case PickupVerdict::OwnedTwin: return "owned (its level/wall twin)";
        case PickupVerdict::Excluded: return "the mod's own item";
        case PickupVerdict::Carried: return "on 47 now";
    }

    return "?";
}

void PickupNoticeJudge::Reset(std::vector<std::pair<Guid, PickupItemFacts>> items, const std::vector<Guid>& owned) {
    m_Items = std::move(items);
    std::sort(m_Items.begin(), m_Items.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<std::pair<Guid, std::string>> s_Named;
    s_Named.reserve(m_Items.size());

    for (const auto& [s_Id, s_Facts] : m_Items)
        s_Named.emplace_back(s_Id, s_Facts.name);

    m_Owned = MakeCrateOwnedItems(owned, s_Named);
    m_Excluded.clear();
}

void PickupNoticeJudge::Exclude(const Guid& id) {
    if (!Contains(m_Excluded, id))
        m_Excluded.push_back(id);
}

const PickupItemFacts* PickupNoticeJudge::Facts(const Guid& id) const {
    const auto s_It = std::lower_bound(m_Items.begin(), m_Items.end(), id,
                                       [](const auto& p_Entry, const Guid& p_Id) { return p_Entry.first < p_Id; });
    return s_It != m_Items.end() && s_It->first == id ? &s_It->second : nullptr;
}

bool PickupNoticeJudge::SetDisplay(const Guid& id, std::string display) {
    PickupItemFacts* s_Facts = const_cast<PickupItemFacts*>(Facts(id));

    if (!s_Facts)
        return false;

    s_Facts->display = std::move(display);
    return true;
}

CrateOwnedBy PickupNoticeJudge::Listed(const CrateOwnedItems& owned, const Guid& id, const PickupItemFacts& item,
                                       bool* twin) const {
    *twin = false;
    const CrateOwnedBy s_By = CrateItemListed(owned, id, item.name);

    if (s_By != CrateOwnedBy::None)
        return s_By;

    const std::optional<Guid> s_Twin = PickupTwinOf(id);

    if (!s_Twin)
        return CrateOwnedBy::None;

    const PickupItemFacts* s_TwinItem = Facts(*s_Twin);
    const CrateOwnedBy s_TwinBy =
        CrateItemListed(owned, *s_Twin, s_TwinItem ? std::string_view(s_TwinItem->name) : std::string_view());
    *twin = s_TwinBy != CrateOwnedBy::None;
    return s_TwinBy;
}

std::string PickupJudgeLostText(bool notices, bool labels) {
    if (notices && labels)
        return "no pickup notices or NPC labels this mission";

    return labels ? "no NPC labels this mission" : "no pickup notices this mission";
}

PickupCarried PickupNoticeJudge::CarriedSet(std::span<const Guid> carried) const {
    // The carried ids, normalized as the owned lists are (their pro.repo names, folded).
    std::vector<std::pair<Guid, std::string>> s_Named;
    s_Named.reserve(carried.size());

    for (const Guid& s_Id : carried) {
        if (const PickupItemFacts* s_Facts = Facts(s_Id))
            s_Named.emplace_back(s_Id, s_Facts->name);
    }

    return MakeCrateOwnedItems(carried, s_Named);
}

bool PickupNoticeJudge::Carrying(const Guid& id, const PickupCarried& carried) const {
    const PickupItemFacts* s_Item = Facts(id);

    if (!s_Item || carried.ids.empty())
        return false;

    // A key goes by id or its level/wall twin only: many keys share a name ("Keycard"), and 47's one opens other
    // doors than the NPC's. Weapons and tools go by name too (two ids of one name are the same thing to the player).
    if (s_Item->key) {
        const std::optional<Guid> s_KeyTwin = PickupTwinOf(id);
        return std::binary_search(carried.ids.begin(), carried.ids.end(), id) ||
               (s_KeyTwin && std::binary_search(carried.ids.begin(), carried.ids.end(), *s_KeyTwin));
    }

    bool s_Twin = false;
    return Listed(carried, id, *s_Item, &s_Twin) != CrateOwnedBy::None;
}

PickupJudgment PickupNoticeJudge::Judge(const Guid& id, std::string_view eventName,
                                        std::span<const Guid> carried) const {
    return JudgeCarrying(id, eventName, carried.empty() ? PickupCarried {} : CarriedSet(carried));
}

PickupJudgment PickupNoticeJudge::JudgeCarrying(const Guid& id, std::string_view eventName,
                                                const PickupCarried& carried) const {
    PickupJudgment s_Out;
    const PickupItemFacts* s_Item = Facts(id);

    if (!s_Item) {
        s_Out.verdict = PickupVerdict::Unknown;
        return s_Out;
    }

    if (!PickupItemKeepable(*s_Item)) {
        s_Out.verdict = PickupVerdict::NoPlace;
        return s_Out;
    }

    if (Contains(m_Excluded, id)) {
        s_Out.verdict = PickupVerdict::Excluded;
        return s_Out;
    }

    bool s_Twin = false;
    const CrateOwnedBy s_By = Listed(m_Owned, id, *s_Item, &s_Twin);

    if (s_By != CrateOwnedBy::None) {
        s_Out.verdict = s_Twin                     ? PickupVerdict::OwnedTwin
                        : s_By == CrateOwnedBy::Id ? PickupVerdict::OwnedId
                                                   : PickupVerdict::OwnedName;
        return s_Out;
    }

    if (Carrying(id, carried)) {
        s_Out.verdict = PickupVerdict::Carried;
        return s_Out;
    }

    s_Out.verdict = PickupVerdict::Notice;
    const std::string_view s_EventName = Trim(eventName);
    s_Out.notice =
        MakePickupNoticeLines(s_EventName.empty() ? std::string_view(s_Item->name) : s_EventName, s_Item->weapon);
    return s_Out;
}

const char* PickupGateVerdictName(PickupGateVerdict verdict) {
    switch (verdict) {
        case PickupGateVerdict::Show: return "shown";
        case PickupGateVerdict::Cooldown: return "same item shown less than 5 minutes ago";
    }

    return "?";
}

void PickupNoticeGate::Advance(double seconds) {
    if (seconds > 0.0)
        m_Clock += seconds;
}

const PickupNoticeGate::Shown* PickupNoticeGate::Find(const Guid& id) const {
    const std::optional<Guid> s_Twin = PickupTwinOf(id);
    const auto s_It = std::find_if(m_Shown.begin(), m_Shown.end(), [&](const Shown& p_Shown) {
        return p_Shown.id == id || (s_Twin && p_Shown.id == *s_Twin);
    });
    return s_It != m_Shown.end() ? &*s_It : nullptr;
}

double PickupNoticeGate::CooldownLeft(const Guid& id) const {
    const Shown* s_Shown = Find(id);
    return s_Shown ? std::max(0.0, kPickupNoticeCooldownSeconds - (m_Clock - s_Shown->at)) : 0.0;
}

PickupGateVerdict PickupNoticeGate::Offer(const Guid& id) {
    // A microsecond of slack: frame-sized steps of play add up to a hair under the cooldown.
    if (CooldownLeft(id) > 1e-6)
        return PickupGateVerdict::Cooldown;

    if (Shown* s_Shown = const_cast<Shown*>(Find(id)))
        s_Shown->at = m_Clock;
    else
        m_Shown.push_back({id, m_Clock});

    return PickupGateVerdict::Show;
}

void PickupBriefcaseMarks::NewMission() {
    m_Deliveries.clear();
    m_Marks.clear();
}

bool PickupBriefcaseMarks::NewDelivery(uint64_t delivery) {
    if (std::find(m_Deliveries.begin(), m_Deliveries.end(), delivery) != m_Deliveries.end())
        return false;

    m_Deliveries.push_back(delivery);
    return true;
}

void PickupBriefcaseMarks::Mark(const Guid& id) {
    m_Marks.push_back(id);
}

bool PickupBriefcaseMarks::TakeOut(const Guid& id) {
    const std::optional<Guid> s_Twin = PickupTwinOf(id);
    const auto s_It = std::find_if(m_Marks.begin(), m_Marks.end(),
                                   [&](const Guid& p_Mark) { return p_Mark == id || (s_Twin && p_Mark == *s_Twin); });

    if (s_It == m_Marks.end())
        return false;

    m_Marks.erase(s_It);
    return true;
}

} // namespace fr
