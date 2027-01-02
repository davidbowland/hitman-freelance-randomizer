#include "KeyLegality.h"

#include <algorithm>

namespace fr {

namespace {

// interaction_subaction, which only wraps the other, and interaction_subaction_noinvestigate (their TBLUs); the second's
// id inside the first, and the ZIllegalActionEntity's inside the second.
constexpr uint64_t kSubactionTblu = 0x0001DA791B3E0ADFull;
constexpr uint64_t kSubactionNoInvestigateTblu = 0x000EDE848016CBE4ull;
constexpr uint64_t kSubactionInnerId = 0x94efbdb3d72b0fb9ull;
constexpr uint64_t kIllegalActionId = 0xf869d166ed038c5bull;

// Ascending, for the binary search. The comments are pro.repo's names.
constexpr auto kIllegalKeys = std::to_array<uint64_t>({
    0x0000ED096FB5A473ull, // Key_Ancestral_SafeKey
    0x0004848A8596A49Aull, // Dugong Cooks Key
    0x00085CAB92E5F813ull, // Golden_Gecko_Locker_Key
    0x000F7856C559291Cull, // Dugong Militia Boat Exit Key
    0x0012181F7554A3C9ull, // Lambic_Key_PaddedCell
    0x00206FB89C1CC969ull, // Keycard_Gecko_Evacuation
    0x002114CEF38948E9ull, // Key (The Island Courtyard Storage Room)
    0x00222F0945B923BDull, // Golden_Gecko_Janitor_key
    0x00237691FBF4BBEDull, // Keycard_Raccoon_HighSecurity
    0x00239E8BA250B686ull, // Dugong Submarine Exit Key
    0x0024690131A97C39ull, // Wet_Rat_Apartment_key
    0x00371898007AA52Dull, // Dugong Dungeon Cell Key
    0x003F85F1E7976F6Eull, // Keycard (High Security)
    0x00529269149558E5ull, // Keycard_Hokkaido_Bellini_WalkInFreezer
    0x0054CA10A3ECE269ull, // Dugong Village Master Key
    0x00555BA4F2256BF2ull, // Dugong Hostage Hut Key
    0x005AE5FA677E4373ull, // Key_Ancestral_RebeccasRoom
    0x00607DAB5833164Full, // Key (Palace Master)
    0x006221DA575F3D13ull, // Opulent_Stingray_Keycard_Underground
    0x0067B64283AD2175ull, // Key (Negroni Snail Key)
    0x006E91A142B37DD6ull, // Golden_Gecko_Penthouse_key
    0x006F5D12825F8B85ull, // Wet_Rat_Arcade_key
    0x0070AED171E6BE34ull, // Keycard_Bangkok_SkeletonKey
    0x0078D3E9E6EECB15ull, // Keycard (Hokkaido Freezer)
    0x00818A77340DDB1Cull, // Key_Ancestral_EmmaAndGregorysRoom
    0x008198D0094E2381ull, // Key_Ancestral_ButlersOffice
    0x008C0AC7F5DAF13Cull, // Sheep_Key_Driveway_Exit
    0x008D53C8F89E4D9Full, // Marrakech_Key_Members_Club
    0x008F48EF7C5613ECull, // Golden_Gecko_Helicopter_key
    0x009024BDC717F547ull, // Opulent_Stingray_Key_Villa
    0x0092CF9A40588984ull, // Key_Ancestral_Master
    0x00940C62014B34C6ull, // Keycard (Colombia Botany Lab)
    0x009D3CA29B805D3Full, // Exit Key (Speedboat)
    0x00A69EDABD1599BEull, // Keycard_Gecko_F3
    0x00AD57154991CBFEull, // Key_Ancestral_Greenhouse
    0x00ADE18EE5D25D6Bull, // Keycard (Mumbai Luxury)
    0x00B4449D14E0BEB6ull, // Keycard_Bangkok_Managers_Office
    0x00B58D47C1FA7D42ull, // Key_Ancestral_Hearse
    0x00BBA4BC9A10E45Dull, // Key_Raccoon_Janitor
    0x00BF93C39BFC3966ull, // Keycard (Embassy)
    0x00C285050797EE0Dull, // Keycard (Mansion Lab)
    0x00CA95F0D292C0E3ull, // Grog Target Hut A Key
    0x00DC9E7F189EAF1Eull, // Key_Ancestral_LockerKey
    0x00E1C428C317E7F3ull, // French Martini Key (Safe)
    0x00E5DA947B6E308Aull, // Keycard_Raccoon_VaultKeycard
    0x00EBD117B51934C9ull, // Golden_Gecko_Security_key
    0x00ECE96A38501BFFull, // Key_Ancestral_Boat
    0x00F0D4DD41DDBE2Dull, // Keycard_Bangkok_Room206
    0x00FE1FE32B0CB826ull, // Keycard (Colombia Caves)
});

} // namespace

std::optional<KeyLegality> ParseKeyLegality(std::string_view text) {
    if (text == "off")
        return KeyLegality::Off;
    if (text == "use")
        return KeyLegality::Use;
    if (text == "pickup_and_use")
        return KeyLegality::PickupAndUse;
    return std::nullopt;
}

bool IsIllegalKeyBlueprint(uint64_t blueprint) {
    return std::binary_search(kIllegalKeys.begin(), kIllegalKeys.end(), blueprint);
}

std::span<const uint64_t> IllegalKeyBlueprints() {
    return kIllegalKeys;
}

std::optional<InteractionStep> NextInInteraction(uint64_t blueprint, bool inner) {
    if (blueprint == kSubactionNoInvestigateTblu)
        return InteractionStep {kIllegalActionId, true};

    if (blueprint == kSubactionTblu && !inner)
        return InteractionStep {kSubactionInnerId, false};

    return std::nullopt;
}

} // namespace fr
