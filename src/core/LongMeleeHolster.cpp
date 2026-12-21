#include "LongMeleeHolster.h"

#include "ConcealableMace.h"
#include "Scene.h"

#include <string>

namespace fr {

namespace {

bool NamesNoWeapon(std::string_view name) {
    const std::string s_Lower = ToLower(name);

    for (const std::string_view s_Word : {"extinguisher", "propane", "battery"})
        if (s_Lower.find(s_Word) != std::string::npos)
            return true;

    return false;
}

} // namespace

bool IsLongMelee(std::string_view title, std::string_view commonName, std::string_view icon,
                 std::string_view itemSize) {
    return IsMeleeIcon(icon) && IsLargeItemSize(itemSize) && !IsMaceName(title, commonName) && !NamesNoWeapon(title) &&
           !NamesNoWeapon(commonName);
}

bool ShouldHolsterOnBack(std::string_view title, std::string_view commonName, std::string_view icon,
                         std::string_view itemSize, std::string_view holster) {
    return holster == kCanNotBeHolstered && IsLongMelee(title, commonName, icon, itemSize);
}

} // namespace fr
