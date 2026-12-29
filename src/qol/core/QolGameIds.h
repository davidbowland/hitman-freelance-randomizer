#pragma once

// Game ids that more than one quality-of-life feature uses, or one of them and the Randomizer (see core/GameIds.h),
// and the event the game sends at a supplier visit (IsSupplierVisitEvent).

#include <cstdint>
#include <string_view>

namespace fr {

// The safehouse brick ([assembly:/_pro/scenes/missions/snug/mission_vanilla.brick]).
inline constexpr uint64_t kSafehouseBrickRid = 0x00A9B93A825F5BDCull;

// "Purchased item actions" in evergreen_setup.
inline constexpr uint64_t kPurchasedActionsId = 0x5e8a8e9d261a2a22ull;

// The option helper of the supplier and the supply crates: one instance per
// offered item (its TEMP id is unknown).
inline constexpr uint64_t kCrateOptionTblu = 0x00BCA591C00A579Dull;

// Each supplier's package helper (its privateVolume is his busy box):
// [assembly:/_pro/design/gamecore/helpers_evergreen.template?/helper_evergreen_supplierpackage.entitytemplate].pc_entityblueprint
inline constexpr uint64_t kSupplierPackageTblu = 0x001A45D430502A4Aull;

// The supplier's stock is rolled when 47 first reaches the supplier: the game
// sends SupplierVisited then.
constexpr bool IsSupplierVisitEvent(std::string_view name) {
    return name == "SupplierVisited";
}

} // namespace fr
