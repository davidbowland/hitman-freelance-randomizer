#include "ItemKinds.h"

#include "Scene.h" // ToLower

#include <algorithm>

namespace fr {

bool ContainsLower(std::string_view p_Text, std::string_view p_Lower) {
    if (p_Lower.size() > p_Text.size())
        return false;

    for (size_t i = 0; i + p_Lower.size() <= p_Text.size(); ++i) {
        bool s_Match = true;

        for (size_t k = 0; k < p_Lower.size() && s_Match; ++k) {
            char c = p_Text[i + k];

            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');

            s_Match = c == p_Lower[k];
        }

        if (s_Match)
            return true;
    }

    return false;
}

bool IsMercesItem(std::string_view name, std::string_view icon) {
    return icon == "evergreen_payout" || name.find("Mercer_Pickup") != std::string_view::npos;
}

bool IsFirearmIcon(std::string_view inventoryCategoryIcon) {
    const std::string s_Icon = ToLower(inventoryCategoryIcon);
    return s_Icon == "pistol" || s_Icon == "smg" || s_Icon == "assaultrifle" || s_Icon == "shotgun" ||
           s_Icon == "sniperrifle" || s_Icon == "sniper";
}

bool IsFreelancerTool(bool loseOnWounded, std::string_view icon, std::string_view name) {
    return loseOnWounded && !IsFirearmIcon(icon) && !IsMercesItem(name, icon);
}

std::string FoldCrateItemName(std::string_view name) {
    const auto s_Space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };

    while (!name.empty() && s_Space(name.front()))
        name.remove_prefix(1);

    while (!name.empty() && s_Space(name.back()))
        name.remove_suffix(1);

    std::string s_Out(name);

    for (char& c : s_Out) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    return s_Out;
}

CrateOwnedItems MakeCrateOwnedItems(std::span<const Guid> listed, std::span<const std::pair<Guid, std::string>> named) {
    CrateOwnedItems s_Owned;
    s_Owned.ids.assign(listed.begin(), listed.end());
    std::sort(s_Owned.ids.begin(), s_Owned.ids.end());
    s_Owned.ids.erase(std::unique(s_Owned.ids.begin(), s_Owned.ids.end()), s_Owned.ids.end());

    for (const auto& [s_Id, s_Name] : named) {
        if (!std::binary_search(s_Owned.ids.begin(), s_Owned.ids.end(), s_Id))
            continue;

        std::string s_Folded = FoldCrateItemName(s_Name);

        if (!s_Folded.empty())
            s_Owned.names.push_back(std::move(s_Folded));
    }

    std::sort(s_Owned.names.begin(), s_Owned.names.end());
    s_Owned.names.erase(std::unique(s_Owned.names.begin(), s_Owned.names.end()), s_Owned.names.end());
    return s_Owned;
}

CrateOwnedBy CrateItemListed(const CrateOwnedItems& owned, const Guid& item, std::string_view name) {
    if (std::binary_search(owned.ids.begin(), owned.ids.end(), item))
        return CrateOwnedBy::Id;

    const std::string s_Folded = FoldCrateItemName(name);

    if (!s_Folded.empty() && std::binary_search(owned.names.begin(), owned.names.end(), s_Folded))
        return CrateOwnedBy::Name;

    return CrateOwnedBy::None;
}

std::string LevelItemCategory(std::string_view icon, std::string_view itemType) {
    if (ContainsLower(icon, "key") || ContainsLower(itemType, "keycard"))
        return "key";

    if (icon.empty())
        return "?";

    std::string s_Lower(icon);

    for (char& c : s_Lower) {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    return s_Lower;
}

} // namespace fr
