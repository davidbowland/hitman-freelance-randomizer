#pragma once

// The Arrange Meeting fix (arrange_meeting_fix, on by default) for the
// showdown prestige objective 135 "Arrange Meeting" (vanilla-buggy). Its lines
// are written under log_prestige_cards (fr::topics::PrestigeCards) and start
// with "meeting fix" or "meeting watch".
//
// In every Freelancer mission (from eLoading_SceneStarted), while the live
// prestige objective is 135:
// - Each burner phone 47 picks up (its item's OwnedByHitman or OnEquip
//   output): the item's owners are climbed until one holds a phone core
//   (Evergreen_Phone_MeetingStarted), and that phone's burner phone and phone
//   core entities are watched ("meeting watch phone").
// - The contract events say whether Evergreen_Phone_MeetingStarted was sent,
//   whether the leader is escaping, and how many burner phones were picked up.
// - fr::MeetingFix decides, kMeetingFixDelaySeconds after Feature_ArrangeMeeting's
//   success receiver, whether to fire the used phone's
//   Evergreen_Phone_MeetingStarted .Trigger (the vanilla path: the contract's
//   state machine completes the objective). Every decision is logged
//   ("meeting fix:").
// With arrange_meeting_fix off, it still runs with log_prestige_cards on, and
// logs why it skips.

#include "Feature.h"
#include "../core/MeetingWatch.h"
#include "PinWatchTable.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

class EventText;

class MeetingWatch final : public Feature {
public:
    using ObjectiveSource = std::function<std::optional<int32_t>()>;

    // At init. p_Objective: the live OptinPayoutObjective (any time on the game thread).
    void SetObjectiveSource(ObjectiveSource p_Objective);

    // At config load: arrange_meeting_fix.
    void Configure(bool p_Fix) { m_FixOn.store(p_Fix, std::memory_order_relaxed); }

    // Whether log_prestige_cards is on: with the fix off, nothing is armed otherwise.
    static bool Wanted();

    // Game thread, from the SetLoadingStage detour.
    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;

    // Game thread, at a scene clear.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Game thread, every frame.
    void OnFrame(double p_Dt) noexcept override;

    // Hot path: one relaxed load when nothing is watched.
    bool OutputPinsOn() const noexcept override { return m_PinsOn.load(std::memory_order_relaxed); }
    bool InputPinsOn() const noexcept override { return m_PinsOn.load(std::memory_order_relaxed); }
    bool OnOutputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& /*p_Data*/) noexcept override {
        OnPin(p_Entity, p_PinId, false);
        return false;
    }
    bool OnInputPin(ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& /*p_Data*/) noexcept override {
        OnPin(p_Entity, p_PinId, true);
        return false;
    }

    // One relaxed load unless the mission's objective is 135.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

private:
    void OnPin(const ZEntityRef& p_Entity, uint32_t p_PinId, bool p_Input) noexcept;

    static constexpr size_t kMaxPhones = 8;            // burner phones 47 picks up, watched per load
    static constexpr size_t kMaxPhoneCandidates = 256; // items 47 picks up or equips, searched per load
    static constexpr size_t kPhoneClimb = 6;           // owners climbed from an item to its phone core
    static constexpr size_t kPhoneWalkCap = 4'000;     // entities one owner's walk visits
    static constexpr size_t kMaxPhoneLines = 80;
    static constexpr size_t kMaxFixLines = 40;
    // Game time after a fire to say whether the event came, and after a burner phone's ItemPickedUp to say
    // whether its phone was found.
    static constexpr double kFixCheckSeconds = 3.0;
    static constexpr double kPickupCheckSeconds = 3.0;
    static constexpr double kObjectiveEverySeconds = 1.0;

    void LoadingStage(ESceneLoadingStage p_Stage, ZEntitySceneContext* p_Context);
    void Arm(ZEntitySceneContext* p_Context);
    void Disarm();
    void CheckObjective();
    ZEntityType** SetupEntity(uint64_t p_Id) const; // a found evergreen_setup entity, or null

    // A burner phone 47 picked up: its entities by fr::MeetingWatchEntities() index (null when not found).
    struct Phone {
        uint32_t number = 0;           // 1, 2, ...: the instance number of its watched entities
        ZEntityType** item = nullptr;  // the entity whose OwnedByHitman / OnEquip found it
        ZEntityType** owner = nullptr; // the owner whose tree holds its phone core
        double pickedAt = 0.0;         // game seconds
        std::vector<ZEntityType**> entities;
        ZEntityType** Entity(uint64_t p_Id) const;
    };

    // An item that sent OwnedByHitman or OnEquip (p_Pin), searched for a phone core at the next tick.
    struct Candidate {
        ZEntityType** entity = nullptr;
        uint32_t pin = 0;
    };

    void QueueCandidate(ZEntityType** p_Entity, uint32_t p_Pin);
    void SearchPhones();
    void SearchPhone(ZEntityType** p_Item, uint32_t p_Pin);
    std::string PhoneStateText(const Phone& p_Phone) const;
    const Phone* UsedPhone(std::string* p_How) const;
    fr::MeetingLeader ReadLeader(std::string* p_Text) const;
    void FixTick(double p_Now);
    void Fire(const Phone& p_Phone, const std::string& p_How, double p_Now);
    bool TakeLine(std::atomic<size_t>& p_Count, size_t p_Max, const char* p_What);

    ObjectiveSource m_Objective;

    // This load (game thread, unless atomic).
    std::string m_Scene; // as the stage's context named it
    bool m_Armed = false;
    std::optional<int32_t> m_LastObjective;
    bool m_ObjectiveLogged = false; // m_LastObjective was read this arm
    double m_ObjectiveIn = 0.0;
    std::vector<ZEntityType**> m_Entities; // the setup brick's, by fr::MeetingWatchEntities() index

    // The fallback and the phone search (game thread, unless atomic).
    std::atomic<bool> m_FixOn {true};           // arrange_meeting_fix
    std::atomic<bool> m_PhoneSearch {false};    // the objective is 135: items 47 picks up are searched
    std::atomic<bool> m_SuccessPending {false}; // the success receiver fired since the last tick
    std::atomic<bool> m_MeetingSent {false};    // Evergreen_Phone_MeetingStarted was seen this load
    std::atomic<uint8_t> m_Escape {0};          // fr::LeaderEscape
    std::atomic<uint32_t> m_LastStarted {0};    // the phone number whose Started was last set (0: none)
    std::atomic<uint32_t> m_BurnerPickups {0};  // ItemPickedUp events of a burner phone this load
    std::mutex m_CandidateMutex;
    std::vector<Candidate> m_Candidates; // every item queued this load (under m_CandidateMutex)
    size_t m_CandidatesTaken = 0;        // how many of them the ticks have searched (under m_CandidateMutex)
    std::vector<Phone> m_Phones;
    fr::MeetingFix m_Fix;
    double m_FireCheckAt = -1.0;   // game seconds; < 0: no fire to check
    uint32_t m_PickupsChecked = 0; // burner phone pickups checked against the phones found
    double m_PickupCheckAt = -1.0;
    std::atomic<size_t> m_PhoneLines {0};
    std::atomic<size_t> m_FixLines {0};

    std::atomic<bool> m_PinsOn {false};
    std::atomic<bool> m_EventsOn {false};
    std::atomic<double> m_PlaySeconds {0.0};
    // entity -> (index + 1 into fr::MeetingWatchEntities()) | (instance number << 8)
    fr::PinWatchTable<2048> m_Watch;
};
