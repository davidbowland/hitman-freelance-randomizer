#pragma once

// Pin and property ids only the Randomizer uses, each pinned to its value like PinIds.h, which has the ones the
// quality-of-life features use too.

#include <Glacier/Hash.h>

#include <cstdint>

namespace fr {

// Random selectors and pickers (ZRandomSelector, ZVsTargetPicker, ...).
inline constexpr uint32_t kPinOnSelected = Hash::Crc32("OnSelected");
static_assert(kPinOnSelected == 0x1C676CD4);

// Generic flow.
inline constexpr uint32_t kPinOut01 = Hash::Crc32("Out01");
static_assert(kPinOut01 == 0x9D009E6E);
inline constexpr uint32_t kPinOut02 = Hash::Crc32("Out02");
static_assert(kPinOut02 == 0x0409CFD4);
inline constexpr uint32_t kPinOut03 = Hash::Crc32("Out03");
static_assert(kPinOut03 == 0x730EFF42);
inline constexpr uint32_t kPinOut04 = Hash::Crc32("Out04");
static_assert(kPinOut04 == 0xED6A6AE1);
inline constexpr uint32_t kPinOut05 = Hash::Crc32("Out05");
static_assert(kPinOut05 == 0x9A6D5A77);
inline constexpr uint32_t kPinOut06 = Hash::Crc32("Out06");
static_assert(kPinOut06 == 0x03640BCD);
inline constexpr uint32_t kPinPoll = Hash::Crc32("Poll");
static_assert(kPinPoll == 0x248E557B);
// A ValueBool_Poll's other answer (the safehouse hand-out's "Poll gameflow index", randomizer/core/HandoutRoute.h);
// PollTrue is a shared id.
inline constexpr uint32_t kPinPollFalse = Hash::Crc32("PollFalse");
static_assert(kPinPollFalse == 0x829EBE56);
inline constexpr uint32_t kPinOnFailed = Hash::Crc32("OnFailed");
static_assert(kPinOnFailed == 0x66F33F72);

// Value entities.
inline constexpr uint32_t kPinValue = Hash::Crc32("Value");
static_assert(kPinValue == 0xDCB67730);
inline constexpr uint32_t kPinSetValue = Hash::Crc32("SetValue");
static_assert(kPinSetValue == 0xED2287F4);
inline constexpr uint32_t kPinGetValue = Hash::Crc32("GetValue");
static_assert(kPinGetValue == 0x15D3B825);
// A ValueInt_Poll's input: it emits its value on GetValue ("MildCPDsLoaded" .OnTrue -> "ValueInt_Poll" .Get).
inline constexpr uint32_t kPinGet = Hash::Crc32("Get");
static_assert(kPinGet == 0xC5766890);
inline constexpr uint32_t kPinOnValue = Hash::Crc32("OnValue");
static_assert(kPinOnValue == 0x074534E9);
inline constexpr uint32_t kPinOnFalse = Hash::Crc32("OnFalse");
static_assert(kPinOnFalse == 0x31FF04ED);

// Objectives.
inline constexpr uint32_t kPinObjectiveId = Hash::Crc32("ObjectiveId");
static_assert(kPinObjectiveId == 0x7F808678);
inline constexpr uint32_t kPinCompleted = Hash::Crc32("Completed");
static_assert(kPinCompleted == 0xB809DECD);

// Doors.
inline constexpr uint32_t kPinLockDoor = Hash::Crc32("LockDoor");
static_assert(kPinLockDoor == 0x0DFF2B60);
inline constexpr uint32_t kPinUnlockDoor = Hash::Crc32("UnlockDoor");
static_assert(kPinUnlockDoor == 0xB9BDE913);

// Items, repository keys and spawners.
inline constexpr uint32_t kPinSetItem = Hash::Crc32("SetItem");
static_assert(kPinSetItem == 0x4557A18E);
inline constexpr uint32_t kPinPickup = Hash::Crc32("Pickup");
static_assert(kPinPickup == 0x46323CCB);
inline constexpr uint32_t kPinPickupIntoPocket = Hash::Crc32("PickupIntoPocket");
static_assert(kPinPickupIntoPocket == 0xDD16D11F);
inline constexpr uint32_t kPinDrop = Hash::Crc32("Drop");
static_assert(kPinDrop == 0xD027AA1C);
inline constexpr uint32_t kPinItemSpawned = Hash::Crc32("ItemSpawned");
static_assert(kPinItemSpawned == 0x3F83265F);
inline constexpr uint32_t kPinOnContainerItemSet = Hash::Crc32("OnContainerItemSet");
static_assert(kPinOnContainerItemSet == 0x624440BF);

// Exits and Freelancer's hijackers.
inline constexpr uint32_t kPinExitActivated = Hash::Crc32("exitActivated");
static_assert(kPinExitActivated == 0xBE21300A);
inline constexpr uint32_t kPinSequenceDone = Hash::Crc32("sequenceDone");
static_assert(kPinSequenceDone == 0xA7564B0A);

// The safehouse's campaign controls (Abort Campaign and the hardcore toggle; CampaignReset.h).
inline constexpr uint32_t kPinAbortCampaign = Hash::Crc32("AbortCampaign");
static_assert(kPinAbortCampaign == 0xB498F65B);
inline constexpr uint32_t kPinEnableHardcore = Hash::Crc32("enableHardcore");
static_assert(kPinEnableHardcore == 0xFC98D8FB);
inline constexpr uint32_t kPinDisableHardcore = Hash::Crc32("disableHardcore");
static_assert(kPinDisableHardcore == 0xEB6CD5D2);

// HIPS setpieces (setpieces_hideinplainsight; blend starts, BlendStart.h).
inline constexpr uint32_t kPinOnEntering = Hash::Crc32("OnEntering");
static_assert(kPinOnEntering == 0xCD9708DC);
inline constexpr uint32_t kPinOnEntered = Hash::Crc32("OnEntered");
static_assert(kPinOnEntered == 0x030499A6);
inline constexpr uint32_t kPinInLoop = Hash::Crc32("InLoop");
static_assert(kPinInLoop == 0x9FBE5EE7);
inline constexpr uint32_t kPinOnLeaving = Hash::Crc32("OnLeaving");
static_assert(kPinOnLeaving == 0x7C7908D5);
inline constexpr uint32_t kPinOnLeft = Hash::Crc32("OnLeft");
static_assert(kPinOnLeft == 0x92DF477C);
inline constexpr uint32_t kPinForceEject = Hash::Crc32("ForceEject");
static_assert(kPinForceEject == 0x6CCA4B4C);
// A SequenceDirector's (and a HeroSpawnSequenceDirector's) stop (herospawn director templates: TimerSimple 1 Out ->
// SequenceDirector Stop).
inline constexpr uint32_t kPinStop = Hash::Crc32("Stop");
static_assert(kPinStop == 0x1964B988);
// A HIPS setpiece instance's visibility conditions (randomizer/core/BlendStart.h, BlendVisibilityProperties): the
// setpiece helper's ValueBool_OtherConditions_Visible / _Usable m_aValues, or a wrapper's own alias.
inline constexpr uint32_t kPropConditionsVisible = Hash::Crc32("m_aValuesconditionsvisible");
static_assert(kPropConditionsVisible == 0x07119314);
inline constexpr uint32_t kPropOtherCond = Hash::Crc32("m_aValuesothercond");
static_assert(kPropOtherCond == 0xD2201DC0);
inline constexpr uint32_t kPropVisibilityConditions = Hash::Crc32("VisibilityConditions");
static_assert(kPropVisibilityConditions == 0x85CB105B);

// Properties.
inline constexpr uint32_t kPropStartEnabled = Hash::Crc32("m_bStartEnabled");
static_assert(kPropStartEnabled == 0xB98FCBEA);
inline constexpr uint32_t kPropDamage = Hash::Crc32("m_fDamage");
static_assert(kPropDamage == 0x88E31A11);
inline constexpr uint32_t kPropInterval = Hash::Crc32("m_fInterval");
static_assert(kPropInterval == 0x12331DCC);
inline constexpr uint32_t kPropVisibilitySetting = Hash::Crc32("m_VisibilitySetting");
static_assert(kPropVisibilitySetting == 0xA7D017C9);

} // namespace fr
