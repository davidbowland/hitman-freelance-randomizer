#include "BriefcaseMelee.h"

#include "Scene.h"

#include <algorithm>

namespace fr {

namespace {

bool HasAny(const std::vector<int32_t>& ids, const std::vector<int32_t>& wanted) {
    return std::any_of(ids.begin(), ids.end(),
                       [&](int32_t id) { return std::find(wanted.begin(), wanted.end(), id) != wanted.end(); });
}

void SortUnique(std::vector<int32_t>& ids) {
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
}

} // namespace

bool BriefcaseBanIds::Complete() const {
    return !melee.empty() && !suitcase.empty() && !detonator.empty();
}

BriefcaseBanIds FindBriefcaseBanIds(const std::vector<KeywordName>& names) {
    std::vector<std::string> s_Melee;

    for (const std::string_view s_Keyword : kLongMeleeKeywords)
        s_Melee.push_back(ToLower(s_Keyword));

    const std::string s_Suitcase = ToLower(kSuitcaseKeyword);
    const std::string s_Detonator = ToLower(kRemoteDetonatorKeyword);
    BriefcaseBanIds s_Ids;

    for (const KeywordName& s_Name : names) {
        const std::string s_Text = ToLower(s_Name.text);

        if (std::find(s_Melee.begin(), s_Melee.end(), s_Text) != s_Melee.end())
            s_Ids.melee.push_back(s_Name.id);
        else if (s_Text == s_Suitcase)
            s_Ids.suitcase.push_back(s_Name.id);
        else if (s_Text == s_Detonator)
            s_Ids.detonator.push_back(s_Name.id);
    }

    SortUnique(s_Ids.melee);
    SortUnique(s_Ids.suitcase);
    SortUnique(s_Ids.detonator);
    return s_Ids;
}

BanListEdit PlanBanListEdit(const std::vector<int32_t>& holderIds, const BriefcaseBanIds& ban) {
    BanListEdit s_Edit;

    if (!ban.Complete() || !HasAny(holderIds, ban.melee) || !HasAny(holderIds, ban.detonator))
        return s_Edit;

    const auto s_Suitcase = std::find_if(holderIds.begin(), holderIds.end(), [&](int32_t id) {
        return std::find(ban.suitcase.begin(), ban.suitcase.end(), id) != ban.suitcase.end();
    });

    if (s_Suitcase == holderIds.end())
        return s_Edit;

    s_Edit.replacement = *s_Suitcase;

    for (size_t i = 0; i < holderIds.size(); ++i)
        if (std::find(ban.melee.begin(), ban.melee.end(), holderIds[i]) != ban.melee.end())
            s_Edit.nodes.push_back(i);

    return s_Edit;
}

bool ShouldRestoreBanNode(const HashSetLayout& now, const HashSetLayout& edited, int32_t current, int32_t written) {
    return now == edited && current == written;
}

} // namespace fr
