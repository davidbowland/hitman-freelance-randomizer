#include "HandoutRoute.h"

#include <vector>

namespace fr {

HandoutRoute JudgeHandoutRoute(std::optional<int32_t> gameflowIndex) {
    return gameflowIndex == kGameflowExitedToMenu ? HandoutRoute::ToHero : HandoutRoute::Keep;
}

std::string DescribeGameflowIndex(int32_t gameflowIndex) {
    const char* s_Name = nullptr;

    switch (gameflowIndex) {
        case 2: s_Name = "mild mission"; break;
        case 3: s_Name = "showdown"; break;
        case kGameflowExitedToMenu: s_Name = "exited to menu"; break;
        case 12: s_Name = "mild mission lost"; break;
        case 13: s_Name = "mild mission won"; break;
        case 15: s_Name = "showdown lost"; break;
        case 16: s_Name = "showdown won"; break;
        case 17: s_Name = "alerted mission lost"; break;
        case 21: s_Name = "alerted mild mission"; break;
        case 31: s_Name = "alerted showdown"; break;
        default: break;
    }

    const std::string s_Number = std::to_string(gameflowIndex);
    return s_Name ? s_Number + " (" + s_Name + ")" : s_Number;
}

namespace {

std::string JoinTexts(const std::vector<const HandoutItemArrival*>& items) {
    std::string s_Out;
    for (const HandoutItemArrival* s_Item : items)
        s_Out += (s_Out.empty() ? "" : ", ") + s_Item->text;
    return s_Out;
}

std::string SlotsText(int32_t slots) {
    return std::to_string(slots) + (slots == 1 ? " slot" : " slots");
}

} // namespace

HandoutArrival JudgeHandoutArrival(std::span<const HandoutItemArrival> items, int32_t slotsBefore,
                                   std::optional<int32_t> slotsNow) {
    if (items.empty())
        return {HandoutVerdict::None, "nothing was handed out"};

    std::vector<const HandoutItemArrival*> s_NotPicked;
    bool s_CostsKnown = true;
    int32_t s_Total = 0;
    int32_t s_PickedCost = 0;

    for (const HandoutItemArrival& s_Item : items) {
        if (!s_Item.pickedUp)
            s_NotPicked.push_back(&s_Item);
        if (!s_Item.cost) {
            s_CostsKnown = false;
            continue;
        }
        s_Total += *s_Item.cost;
        if (s_Item.pickedUp)
            s_PickedCost += *s_Item.cost;
    }

    const std::string s_Count = std::to_string(items.size());

    if (s_NotPicked.empty())
        return {HandoutVerdict::AllPickedUp, "all " + s_Count + " arrived (each sent ItemPickedUp)"};

    const std::string s_NoPickup = "no ItemPickedUp for: " + JoinTexts(s_NotPicked);

    if (!slotsNow)
        return {HandoutVerdict::Unknown, s_NoPickup + "; GearSlotsUsed was not seen, so they may still have arrived"};

    const std::string s_Went =
        "GearSlotsUsed went from " + std::to_string(slotsBefore) + " to " + std::to_string(*slotsNow);

    if (!s_CostsKnown)
        return {HandoutVerdict::Unknown,
                s_NoPickup + "; " + s_Went + " (some slot costs are unknown), so they may still have arrived"};

    const int32_t s_Rise = *slotsNow - slotsBefore;
    const size_t s_PickedCount = items.size() - s_NotPicked.size();

    if (s_Rise >= s_Total) {
        // A free item adds no slots, so the rise can't show it.
        std::vector<const HandoutItemArrival*> s_Free;
        for (const HandoutItemArrival* s_Item : s_NotPicked) {
            if (*s_Item->cost <= 0)
                s_Free.push_back(s_Item);
        }

        const std::string s_Covers = s_Went + ", which covers the " + SlotsText(s_Total) +
                                     " they cost (ItemPickedUp for " + std::to_string(s_PickedCount) + " of them)";

        if (s_Free.empty())
            return {HandoutVerdict::AllBySlots, "all " + s_Count + " arrived: " + s_Covers};

        return {
            HandoutVerdict::AllBySlots,
            std::to_string(items.size() - s_Free.size()) + " of " + s_Count + " arrived: " + s_Covers +
                "; these cost no slots and sent no ItemPickedUp, so neither can confirm them: " + JoinTexts(s_Free)};
    }

    std::string s_Text = "NOT all arrived: " + s_Went + ", " + SlotsText(s_Total - s_Rise) + " short of the " +
                         SlotsText(s_Total) + " they cost";

    std::vector<const HandoutItemArrival*> s_Costly; // no ItemPickedUp, and they cost slots
    for (const HandoutItemArrival* s_Item : s_NotPicked) {
        if (*s_Item->cost > 0)
            s_Costly.push_back(s_Item);
    }

    if (s_Costly.empty())
        s_Text += "; yet every item that costs slots sent ItemPickedUp, so the costs may be off";
    else if (s_Rise <= s_PickedCost)
        s_Text += "; missing: " + JoinTexts(s_Costly) + " (no ItemPickedUp, and no slots are left for them)";
    else if (s_Costly.size() == 1)
        s_Text += "; missing: " + JoinTexts(s_Costly) + " (the only item without ItemPickedUp that costs slots)";
    else
        s_Text += "; one or more of these may be missing (no ItemPickedUp): " + JoinTexts(s_Costly);

    return {HandoutVerdict::Short, s_Text};
}

} // namespace fr
