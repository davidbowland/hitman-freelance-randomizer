#include "NpcItemLabels.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace fr {

namespace {

std::string Trimmed(std::string_view text) {
    constexpr std::string_view s_Space = " \t\r\n\f\v";
    const size_t s_First = text.find_first_not_of(s_Space);

    if (s_First == std::string_view::npos)
        return {};

    return std::string(text.substr(s_First, text.find_last_not_of(s_Space) - s_First + 1));
}

NpcItemJudgment JudgeOne(const PickupNoticeJudge& judge, const Guid& id, const PickupCarried& carried, bool keys,
                         bool all) {
    NpcItemJudgment s_Out;
    const PickupItemFacts* s_Facts = judge.Facts(id);
    s_Out.why = judge.JudgeCarrying(id, {}, carried).verdict;

    if (!s_Facts)
        return s_Out;

    s_Out.name = Trimmed(s_Facts->display);

    if (s_Out.name.empty())
        s_Out.name = Trimmed(s_Facts->name);

    s_Out.key = s_Facts->key && !s_Facts->merces;
    // A key has no place on the wall (the judge says NoPlace), so of the guns' rule only "carried" applies to it.
    s_Out.carried = s_Out.key && judge.Carrying(id, carried);

    s_Out.verdict = NpcItemVerdictOf(s_Out.why, s_Out.key, s_Out.carried, keys, all);
    return s_Out;
}

} // namespace

NpcItemVerdict NpcItemVerdictOf(PickupVerdict why, bool key, bool carried, bool keys, bool all) {
    if (why == PickupVerdict::Notice)
        return NpcItemVerdict::Unowned;

    if (key && (all || (keys && !carried)))
        return NpcItemVerdict::Key;

    if (all) {
        switch (why) {
            case PickupVerdict::OwnedId:
            case PickupVerdict::OwnedName:
            case PickupVerdict::OwnedTwin:
            case PickupVerdict::Excluded:
            case PickupVerdict::Carried: return NpcItemVerdict::Owned;
            case PickupVerdict::Notice:
            case PickupVerdict::Unknown:
            case PickupVerdict::NoPlace: break;
        }
    }

    return NpcItemVerdict::Skip;
}

NpcItemJudgment JudgeNpcItem(const PickupNoticeJudge& judge, const Guid& id, std::span<const Guid> carried, bool keys,
                             bool all) {
    return JudgeOne(judge, id, judge.CarriedSet(carried), keys, all);
}

std::string NpcItemVerdictName(const NpcItemJudgment& item) {
    switch (item.verdict) {
        case NpcItemVerdict::Unowned: return PickupVerdictName(PickupVerdict::Notice);
        case NpcItemVerdict::Key: return item.carried ? "key (on 47 now)" : "key";
        case NpcItemVerdict::Owned: return std::string(PickupVerdictName(item.why)) + " (labeled: every item)";
        case NpcItemVerdict::Skip: break;
    }

    if (item.key)
        return item.carried ? "key (on 47 now)" : "key (keys off)";

    return PickupVerdictName(item.why);
}

NpcItemLabel JudgeNpcItems(const PickupNoticeJudge& judge, std::span<const Guid> items, std::span<const Guid> carried,
                           bool keys, bool all) {
    return JudgeNpcItemsCarrying(judge, items, judge.CarriedSet(carried), keys, all);
}

NpcItemLabel JudgeNpcItemsCarrying(const PickupNoticeJudge& judge, std::span<const Guid> items,
                                   const PickupCarried& carried, bool keys, bool all) {
    NpcItemLabel s_Out;
    std::set<std::string> s_Unowned;
    std::set<std::string> s_Keys;

    for (const Guid& s_Id : items) {
        if (std::any_of(s_Out.items.begin(), s_Out.items.end(),
                        [&](const auto& p_Item) { return p_Item.first == s_Id; }))
            continue;

        NpcItemJudgment s_Item = JudgeOne(judge, s_Id, carried, keys, all);

        if (!s_Item.name.empty()) {
            if (s_Item.verdict == NpcItemVerdict::Unowned || s_Item.verdict == NpcItemVerdict::Owned)
                s_Unowned.insert(s_Item.name);
            else if (s_Item.verdict == NpcItemVerdict::Key)
                s_Keys.insert(s_Item.name);
        }

        s_Out.items.emplace_back(s_Id, std::move(s_Item));
    }

    std::vector<std::string> s_All(s_Unowned.begin(), s_Unowned.end());

    for (const std::string& s_Name : s_Keys) {
        if (!s_Unowned.contains(s_Name))
            s_All.push_back(s_Name);
    }

    if (s_All.size() <= kNpcLabelMaxLines) {
        s_Out.lines = std::move(s_All);
        return s_Out;
    }

    const size_t s_Shown = kNpcLabelMaxLines - 1;
    s_Out.lines.assign(s_All.begin(), s_All.begin() + static_cast<std::ptrdiff_t>(s_Shown));
    s_Out.lines.push_back("+" + std::to_string(s_All.size() - s_Shown) + " more");
    return s_Out;
}

bool NpcLabelNotable(const NpcItemLabel& label) {
    return std::any_of(label.items.begin(), label.items.end(), [](const auto& p_Item) {
        return p_Item.second.verdict == NpcItemVerdict::Unowned || p_Item.second.key;
    });
}

std::vector<std::string> NpcLabelLines(const PickupNoticeJudge& judge, std::span<const Guid> items,
                                       std::span<const Guid> carried, bool keys, bool all) {
    return JudgeNpcItems(judge, items, carried, keys, all).lines;
}

std::string NpcLabelText(std::span<const std::string> lines) {
    std::string s_Out;

    for (const std::string& s_Line : lines) {
        if (!s_Out.empty())
            s_Out += '\n';
        s_Out += s_Line;
    }

    return s_Out;
}

double ClampNpcLabelRange(double meters) {
    // As the menu's slider writes it (NormalizeSettingNumber): to the nearest end, then the nearest step.
    if (!std::isfinite(meters))
        return kNpcLabelRangeDefault;

    const double s_Clamped = std::clamp(meters, kNpcLabelRangeMin, kNpcLabelRangeMax);
    return std::clamp(std::round(s_Clamped / kNpcLabelRangeStep) * kNpcLabelRangeStep, kNpcLabelRangeMin,
                      kNpcLabelRangeMax);
}

} // namespace fr
