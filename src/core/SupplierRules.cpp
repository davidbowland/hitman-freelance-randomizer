#include "SupplierRules.h"

#include "TextNoCase.h"
#include "WeaponRarity.h"

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <utility>

namespace fr {

namespace {

bool Contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

} // namespace

bool IsStockFlagClass(std::string_view c) {
    if (c.starts_with("ZEvergreen"))
        return true;

    for (const std::string_view part :
         {"Mastery", "Unlock", "_Repository", "Entitlement", "DLC", "Owned", "Inventory", "Available", "Comparator",
          "Condition", "Poll", "SelectorChoice", "MathMultiplyDivide", "ItemRepositoryKey"}) {
        if (Contains(c, part))
            return true;
    }

    return c == "ZValueInt_Basic" || c == "ZValueBool_Basic" || c == "ZValueFloat_Basic";
}

bool IsStockSelectorClass(std::string_view c) {
    return Contains(c, "Selector") && !Contains(c, "Choice");
}

StockItemKind ClassifyStockItem(std::string_view commonName, std::string_view title, std::string_view icon) {
    for (const std::string_view name : {commonName, title}) {
        if (ContainsNoCase(name, "mercer_") || ContainsNoCase(name, "merces"))
            return StockItemKind::Merces;
    }

    return IsFirearmIcon(icon) ? StockItemKind::Weapon : StockItemKind::Other;
}

bool IsSupplierVisitEvent(std::string_view name) {
    return name == "SupplierVisited";
}

namespace {

// Derived from the game's templates (setpiece_evergreen_supplierroom and its
// helper_evergreen_vendorcategory_consumables / _melee / _tools) and checked
// against the positions the supplier probe logged for 279 (2026-11-08 to
// 2026-11-12: each consumable sits 215 positions after its copy in A).
constexpr std::array<LooseLayout, 2> kLooseLayouts {{
    {279, {64, 88, 146, 158, 216}, "before the 2026-11-26 game update"},
    {287, {66, 90, 150, 162, 222}, "since the 2026-11-26 game update"},
}};

} // namespace

std::span<const LooseLayout> KnownLooseLayouts() {
    return kLooseLayouts;
}

const LooseLayout* LooseLayoutOf(size_t count) {
    for (const LooseLayout& s_Layout : kLooseLayouts) {
        if (s_Layout.count == count)
            return &s_Layout;
    }

    return nullptr;
}

char LooseBlockOf(size_t position, size_t count) {
    const LooseLayout* s_Layout = LooseLayoutOf(count);

    if (!s_Layout || position >= count)
        return '?';

    size_t s_Block = 0;

    while (s_Block < s_Layout->starts.size() && position >= s_Layout->starts[s_Block])
        ++s_Block;

    return static_cast<char>('A' + s_Block);
}

std::string LooseLayoutText(size_t count) {
    std::string s_Text = std::to_string(count) + " options in no selector: ";
    const LooseLayout* s_Layout = LooseLayoutOf(count);

    if (!s_Layout) {
        std::string s_Known;

        for (const LooseLayout& s_Each : kLooseLayouts)
            s_Known += (s_Known.empty() ? "" : ", ") + std::to_string(s_Each.count) + " " + s_Each.source;

        return s_Text + "no known layout (known: " + s_Known +
               "), so every one is block '?', which counts as an alternative stand: the force pick leaves any visit "
               "alone where one of them was offered (add the layout to kLooseLayouts in SupplierRules.cpp)";
    }

    s_Text += std::string("the layout ") + s_Layout->source + ":";

    for (size_t i = 0; i <= s_Layout->starts.size(); ++i) {
        const size_t s_First = i == 0 ? 0 : s_Layout->starts[i - 1];
        const size_t s_Last = (i < s_Layout->starts.size() ? s_Layout->starts[i] : count) - 1;
        s_Text += std::string(i == 0 ? " " : ", ") + static_cast<char>('A' + i) + " " + std::to_string(s_First) + "-" +
                  std::to_string(s_Last);
    }

    return s_Text;
}

std::string TallyText(std::span<const std::string> keys) {
    std::map<std::string, size_t> s_Counts;

    for (const std::string& s_Key : keys)
        ++s_Counts[s_Key.empty() ? std::string("?") : s_Key];

    if (s_Counts.empty())
        return "none";

    std::vector<std::pair<std::string, size_t>> s_Sorted(s_Counts.begin(), s_Counts.end());
    std::stable_sort(s_Sorted.begin(), s_Sorted.end(),
                     [](const auto& a, const auto& b) { return a.second > b.second; });

    std::string s_Text;

    for (const auto& [s_Key, s_Count] : s_Sorted)
        s_Text += (s_Text.empty() ? "" : ", ") + s_Key + " " + std::to_string(s_Count);

    return s_Text;
}

} // namespace fr
