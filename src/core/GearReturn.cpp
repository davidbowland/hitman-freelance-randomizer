#include "GearReturn.h"

#include "PickupNotice.h" // PickupTwinOf

#include <algorithm>

namespace fr {

namespace {

GearPlan LeaveAlone(const char* why) {
    GearPlan s_Plan;
    s_Plan.why = why;
    return s_Plan;
}

// One copy in list, the loadout as the game fills it.
GearPlan PutOne(GearHome list, const char* why) {
    GearPlan s_Plan;
    s_Plan.act = true;
    s_Plan.list = list;
    s_Plan.why = why;
    return s_Plan;
}

// One copy in list, keep in the loadout.
GearPlan PutOneKeep(GearHome list, size_t carried, size_t keep, const char* why) {
    GearPlan s_Plan = PutOne(list, why);
    s_Plan.trim = true;
    s_Plan.keep = keep;
    // Enough to empty the loadout when each remove takes one copy: the copies the game adds and the ones an earlier
    // round pushed. At least one, because the item events miss some items (a weapon in a closed briefcase), and such an
    // item would be saved in its home and in the loadout.
    s_Plan.removes = std::max<size_t>(carried, 1) + keep;
    return s_Plan;
}

GearPlan PlanWallItem(PutAway mode, const GearFacts& facts) {
    if (facts.packed > 0)
        return LeaveAlone("the player brought it");
    // touched, not carried: right whether or not 47 still has it, so a copy the item events missed does no harm.
    if (facts.wall == 1 && facts.touched)
        return PutOneKeep(GearHome::Wall, facts.carried, 0, "it belongs on the wall");
    if (facts.wall > 1)
        return LeaveAlone("the wall had more than one");
    if (facts.twinOwned)
        return LeaveAlone("the wall had the same item under its other id");
    if (facts.wall == 1)
        return LeaveAlone("it never left the wall");
    if (mode == PutAway::Owned)
        return LeaveAlone("the player doesn't own it, so 47 keeps it");
    if (facts.carried == 0)
        return LeaveAlone("47 no longer has it");
    return PutOneKeep(GearHome::Wall, facts.carried, 0, "new for the wall");
}

GearPlan PlanCaseItem(const GearFacts& facts) {
    if (facts.inCase > 1)
        return LeaveAlone("the case had more than one");
    // As on the wall: touched, not carried.
    if (facts.inCase == 1) {
        return facts.touched ? PutOne(GearHome::Case, "the case keeps its own, 47 keeps the rest")
                             : LeaveAlone("it never left the case");
    }
    if (facts.twinOwned)
        return LeaveAlone("the case had the same item under its other id");
    if (facts.carried <= facts.packed)
        return LeaveAlone("47 has no more than the player brought");
    return PutOneKeep(GearHome::Case, facts.carried, facts.carried - 1, "its spot in the case was empty");
}

} // namespace

std::optional<PutAway> ParsePutAway(std::string_view text) {
    if (text == "all")
        return PutAway::All;
    if (text == "owned")
        return PutAway::Owned;
    if (text == "off")
        return PutAway::Off;
    return std::nullopt;
}

GearHome GearHomeOf(size_t caseCopies, size_t wallCopies, bool storable, bool tool) {
    if (caseCopies > 0)
        return GearHome::Case;
    if (wallCopies > 0)
        return GearHome::Wall;
    if (!storable)
        return GearHome::None;
    return tool ? GearHome::Case : GearHome::Wall;
}

bool GearTwinOwned(std::span<const Guid> homeList, const Guid& id) {
    const auto s_Holds = [homeList](const Guid& item) {
        return std::find(homeList.begin(), homeList.end(), item) != homeList.end();
    };
    const std::optional<Guid> s_Twin = PickupTwinOf(id);
    return s_Twin && s_Holds(*s_Twin) && !s_Holds(id);
}

GearPlan PlanGear(PutAway mode, const GearFacts& facts) {
    if (facts.excluded)
        return LeaveAlone("the player isn't entitled to it, so it stays out of the save");
    if (facts.home == GearHome::None)
        return LeaveAlone("it has no place on the wall or in the case");
    if (facts.home == GearHome::Wall && facts.wallWiped)
        return LeaveAlone("the wall was empty at departure");

    // A lent weapon goes back whatever the setting. carried may be 0: dropped, or missed by the item events.
    if (facts.lentWall && facts.packed == 0 && facts.wall == 1 && facts.carried <= 1)
        return PutOneKeep(GearHome::Wall, facts.carried, 0, "lent from the wall");
    if (mode == PutAway::Off)
        return LeaveAlone("put_gear_away is off");

    return facts.home == GearHome::Wall ? PlanWallItem(mode, facts) : PlanCaseItem(facts);
}

std::vector<GearListEdit> GearRoundSignals(const GearPlan& plan, bool exitRound) {
    if (!plan.act || (exitRound && plan.keep > 0))
        return {};

    // One remove then one push: one copy, whether the list held it or the game had taken it off.
    std::vector<GearListEdit> s_Edits;
    s_Edits.push_back({plan.list == GearHome::Case ? GearList::Case : GearList::Wall, 1, 1});

    if (plan.trim)
        s_Edits.push_back({GearList::Loadout, plan.removes, plan.keep});

    return s_Edits;
}

GearVerdict JudgeGearSave(const GearPlan& plan, std::optional<size_t> savedHome, std::optional<size_t> savedLoadout) {
    if (!savedHome || !savedLoadout)
        return GearVerdict::Unknown;
    // An untrimmed loadout is the game's: any count is right.
    if (*savedHome == 1 && (!plan.trim || *savedLoadout == plan.keep))
        return GearVerdict::Ok;
    if (*savedHome == 0)
        return *savedLoadout > plan.keep ? GearVerdict::NotPutAway : GearVerdict::Missing;
    if (plan.trim && *savedLoadout < plan.keep)
        return GearVerdict::Missing;
    return GearVerdict::Doubled;
}

const char* GearVerdictText(GearVerdict verdict) {
    switch (verdict) {
        case GearVerdict::Unknown: return "UNKNOWN: this save lacks the loadout, or the item's home couldn't be read";
        case GearVerdict::Ok: return "OK";
        case GearVerdict::NotPutAway:
            return "NOT PUT AWAY: saved in the loadout only (the game saved before the mod's rounds)";
        case GearVerdict::Missing: return "MISSING: fewer copies than planned; please send this log";
        case GearVerdict::Doubled: return "DOUBLED: more copies than planned; please send this log";
    }
    return "?";
}

} // namespace fr
