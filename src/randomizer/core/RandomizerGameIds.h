#pragma once

// Game ids that more than one of the Randomizer's features uses: runtime resource ids of templates (TEMP) and
// blueprints (TBLU), and a sub-entity id (m_nEntityID) inside one. See core/GameIds.h for the shared ones.

#include <cstdint>

namespace fr {

// setpiece_evergreen_stash_items (the supply crates' shared items).
inline constexpr uint64_t kStashItemsTemp = 0x00100757521CC642ull;
inline constexpr uint64_t kStashItemsTblu = 0x00512EC270635802ull;

// Its crate seed (ZValueInt_Basic, m_nValue): the opened stash's seed is
// copied into it when a crate opens.
inline constexpr uint64_t kStashItemsSeedId = 0xc1d8d4ccc0415c1aull;

// prop_questitem_evergreen_moneyitem_{small,medium,large}_amount_runtime.
inline constexpr uint64_t kMoneyItemSmallTemp = 0x004CFD04E4EAC420ull;
inline constexpr uint64_t kMoneyItemSmallTblu = 0x001A503482CA411Full;
inline constexpr uint64_t kMoneyItemMediumTemp = 0x005B48FA527599F8ull;
inline constexpr uint64_t kMoneyItemMediumTblu = 0x001153C8FE0BC805ull;
inline constexpr uint64_t kMoneyItemLargeTemp = 0x00999B1FC9296C28ull;
inline constexpr uint64_t kMoneyItemLargeTblu = 0x00C6CD7FA1A8DC8Aull;

} // namespace fr
