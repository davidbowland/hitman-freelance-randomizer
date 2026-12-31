#pragma once

// Pin and property ids: the CRC-32 of the name, as the engine hashes it.
// Each one is pinned to its value, so a misspelled name fails the build.
// Names that differ only in case are different pins (ItemSpawned and
// itemSpawned).
// The ids only the Randomizer uses are in src/randomizer/common/RandomizerPinIds.h.

#include <Glacier/Hash.h>

#include <cstdint>

namespace fr {

// Random selectors and pickers (ZRandomSelector, ZVsTargetPicker, ...).
inline constexpr uint32_t kPinPick = Hash::Crc32("Pick");
static_assert(kPinPick == 0x39FFA0A5);
inline constexpr uint32_t kPinOnPickDone = Hash::Crc32("OnPickDone");
static_assert(kPinOnPickDone == 0xA24B3FBC);
inline constexpr uint32_t kPinOnPickFailed = Hash::Crc32("OnPickFailed");
static_assert(kPinOnPickFailed == 0x8D645AC2);
inline constexpr uint32_t kPinOnPicked = Hash::Crc32("OnPicked");
static_assert(kPinOnPicked == 0xE9FE63D4);

// Generic flow.
inline constexpr uint32_t kPinIn = Hash::Crc32("In");
static_assert(kPinIn == 0xCA68AAEC);
inline constexpr uint32_t kPinOut = Hash::Crc32("Out");
static_assert(kPinOut == 0x81A72B79);
// A ValueBool_Poll's answer.
inline constexpr uint32_t kPinPollTrue = Hash::Crc32("PollTrue");
static_assert(kPinPollTrue == 0x12847961);
inline constexpr uint32_t kPinTrigger = Hash::Crc32("Trigger");
static_assert(kPinTrigger == 0xD5D636C1);
inline constexpr uint32_t kPinEventOccurred = Hash::Crc32("EventOccurred");
static_assert(kPinEventOccurred == 0x16E4A6B6);
inline constexpr uint32_t kPinOnStart = Hash::Crc32("OnStart");
static_assert(kPinOnStart == 0x854B3952);
inline constexpr uint32_t kPinOnEnd = Hash::Crc32("OnEnd");
static_assert(kPinOnEnd == 0x008814F6);
inline constexpr uint32_t kPinOnDone = Hash::Crc32("OnDone");
static_assert(kPinOnDone == 0xF89540BF);
inline constexpr uint32_t kPinOnReached = Hash::Crc32("OnReached");
static_assert(kPinOnReached == 0x5760AAAD);

// Value entities.
inline constexpr uint32_t kPinNoValue = Hash::Crc32("NoValue");
static_assert(kPinNoValue == 0x6A6EECF8);
inline constexpr uint32_t kPinSetTrue = Hash::Crc32("SetTrue");
static_assert(kPinSetTrue == 0xA7B0C81D);
inline constexpr uint32_t kPinOnTrue = Hash::Crc32("OnTrue");
static_assert(kPinOnTrue == 0x1544EC99);

// The safehouse's "HUD": sends GearSlotsTotal and GearSlotsUsed (qol/mod/GearSlotTotal.h).
inline constexpr uint32_t kPinUpdateBoth = Hash::Crc32("UpdateBoth");
static_assert(kPinUpdateBoth == 0x8EB9F166);

// The safehouse map's TravelDestinationTransmitter (qol/mod/ShowdownSelect.h): true selects its location, false cancels.
inline constexpr uint32_t kPinSetTravelDestination = Hash::Crc32("SetTravelDestination");
static_assert(kPinSetTravelDestination == 0x876CEA2D);

// Items, repository keys and spawners.
inline constexpr uint32_t kPinItem = Hash::Crc32("Item");
static_assert(kPinItem == 0xBF298A20);
inline constexpr uint32_t kPinSpawnerItemSpawned = Hash::Crc32("itemSpawned");
static_assert(kPinSpawnerItemSpawned == 0xB91FA988);
inline constexpr uint32_t kPinDebugSpawnItem = Hash::Crc32("debug_SpawnItem");
static_assert(kPinDebugSpawnItem == 0x905F0FB7);
inline constexpr uint32_t kPinOnRepositoryId = Hash::Crc32("OnRepositoryId");
static_assert(kPinOnRepositoryId == 0xF08183E1);
inline constexpr uint32_t kPinPushRepositoryId = Hash::Crc32("PushRepositoryId");
static_assert(kPinPushRepositoryId == 0x11C51774);
inline constexpr uint32_t kPinRemoveRepositoryId = Hash::Crc32("RemoveRepositoryId");
static_assert(kPinRemoveRepositoryId == 0x946484E5);
// A weapon's, as it comes into a hand.
inline constexpr uint32_t kPinOnAttach = Hash::Crc32("OnAttach");
static_assert(kPinOnAttach == 0x26B1E084);
inline constexpr uint32_t kPinEquipped = Hash::Crc32("Equipped");
static_assert(kPinEquipped == 0xEC16B35E);
inline constexpr uint32_t kPinWeaponPlayerEquipped = Hash::Crc32("WeaponPlayerEquipped");
static_assert(kPinWeaponPlayerEquipped == 0xFF178A3B);

// Actors and acts.
inline constexpr uint32_t kPinOnIActorChanged = Hash::Crc32("OnIActorChanged");
static_assert(kPinOnIActorChanged == 0x3521D729);
inline constexpr uint32_t kPinOnActorCast = Hash::Crc32("OnActorCast");
static_assert(kPinOnActorCast == 0x87CDEBD6);
inline constexpr uint32_t kPinOnCastRole = Hash::Crc32("OnCastRole");
static_assert(kPinOnCastRole == 0xC5B22F1A);
inline constexpr uint32_t kPinOnActTimeout = Hash::Crc32("OnActTimeout");
static_assert(kPinOnActTimeout == 0xD49C8E35);
inline constexpr uint32_t kPinOnEnterDrama = Hash::Crc32("OnEnterDrama");
static_assert(kPinOnEnterDrama == 0xAF7AE64D);
inline constexpr uint32_t kPinOnLeaveDrama = Hash::Crc32("OnLeaveDrama");
static_assert(kPinOnLeaveDrama == 0xAD84D865);
inline constexpr uint32_t kPinOnPauseDrama = Hash::Crc32("OnPauseDrama");
static_assert(kPinOnPauseDrama == 0x6733F879);
inline constexpr uint32_t kPinFXActivatePuke = Hash::Crc32("FXActivatePuke");
static_assert(kPinFXActivatePuke == 0xF2A2D229);

// Events and items (the meeting watch: a suspect's call received, an item 47 picks up or equips).
inline constexpr uint32_t kPinEventReceived = Hash::Crc32("EventReceived");
static_assert(kPinEventReceived == 0x727B58B6);
inline constexpr uint32_t kPinOwnedByHitman = Hash::Crc32("OwnedByHitman");
static_assert(kPinOwnedByHitman == 0xE6677C91);
inline constexpr uint32_t kPinOnEquip = Hash::Crc32("OnEquip");
static_assert(kPinOnEquip == 0xE841AF6D);

// The showdown camera (qol/mod/SuspectView.h): the actor its STATUS box is about.
inline constexpr uint32_t kPinOnGetIActor = Hash::Crc32("OnGetIActor");
static_assert(kPinOnGetIActor == 0xB007896B);

// evergreen_setup's charge for a non-target's death (qol/core/DeathCharge.h): the dead actor, and what ActorData tells.
inline constexpr uint32_t kPinActor = Hash::Crc32("Actor");
static_assert(kPinActor == 0x85B479FD);
inline constexpr uint32_t kPinDeathContext = Hash::Crc32("DeathContext");
static_assert(kPinDeathContext == 0x49DB559F);
inline constexpr uint32_t kPinKillClass = Hash::Crc32("KillClass");
static_assert(kPinKillClass == 0xACE21AD2);

} // namespace fr
