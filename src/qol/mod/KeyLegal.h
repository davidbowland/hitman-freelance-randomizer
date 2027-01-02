#pragma once

// Keys and keycards, legal in any disguise as key_legality says (the pure part is qol/core/KeyLegality.h). In
// Freelancer missions, the ZIllegalActionEntity of each action gets m_bIsIllegal = false:
// - "use" and "pickup_and_use": both swipe actions of every keycard reader, found by one walk of the loaded bricks at
//   eLoading_ScenePlaying.
// - "pickup_and_use": the pickup action of each key the game makes illegal to pick up, as the game activates the key.
//   Items are made at run time, out of that walk's reach. Placed ones come before eLoading_ScenePlaying, so the
//   feature is armed at eLoading_AssetsLoaded. A key whose tree isn't complete yet is tried again at
//   eLoading_ScenePlaying and on the next play-mode frames.
//
// The entities go with the scene, so a clear only forgets them; Restore (an unload, or Essentials pausing) makes the
// actions illegal again. An action that is legal already is left alone.
//
// Threads: keys are activated on any thread and made legal there. The mutex guards the lists of keys and actions, and is
// never held during an engine call or a call into another feature. The keys' names and ids are read and logged on the
// game thread, at eLoading_ScenePlaying or the next frame: an item may not know its id yet when it is activated.
//
// Lines: "key legality:" under log_missions, none outside Freelancer missions or with the setting off. Every engine
// read and write is guarded, and the entry points catch everything.

#include "Feature.h"
#include "Guid.h"
#include "KeyLegality.h"

#include <Glacier/ZEntity.h>
#include <Glacier/ZScene.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class KeyLegal final : public Feature {
public:
    // An item's name, or empty (ItemOwnership::NpcItemName). Game thread, or an event's.
    using ItemName = std::function<std::string(const fr::Guid&)>;

    explicit KeyLegal(ItemName p_Name) : m_Name(std::move(p_Name)) {}

    // At config load. A mission under way keeps what it loaded with.
    void Configure(fr::KeyLegality p_Mode) { m_Mode = p_Mode; }

    // Whether the ZEntityManager_ActivateEntity detour is needed.
    bool WantsActivateEntity() const { return m_Mode == fr::KeyLegality::PickupAndUse; }

    void OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept override;
    void OnSceneClear(const SceneClear&) noexcept override;
    void OnFrame(double) noexcept override;

    bool ActivationsOn() const override {
        return m_SceneMode.load(std::memory_order_relaxed) == fr::KeyLegality::PickupAndUse;
    }
    void OnActivateEntity(const ZEntityRef* p_Entity) noexcept override;

    // ItemPickedUp of a key made legal: how many copies of it were. It can't tell which one 47 took.
    void OnEvent(uint32_t p_EventIndex, const EventText& p_Event) noexcept override;

    void Restore(const char* p_When) noexcept override;

private:
    // An activated key.
    struct Key {
        ZEntityType** entity = nullptr;
        uint64_t blueprint = 0;
        ZEntityType** core = nullptr; // its item core, once found
        int frames = 0;               // play-mode frames it was tried on again
    };

    // An action this made legal.
    struct Record {
        ZEntityType** illegalAction = nullptr; // its ZIllegalActionEntity
        uint64_t id = 0;                       // that entity's sub-entity id
        Key key {};                            // for a pickup; no entity for a reader's swipe
        std::optional<fr::Guid> item {};       // the key's repository id, once read
        bool logged = false;                   // a key's line was written
    };

    void StartScene(ZEntitySceneContext* p_Context);
    // Disarms and returns what was recorded, leaving nothing.
    std::vector<Record> Forget();
    void WalkReaders(ZEntitySceneContext* p_Context);
    // Makes the key legal to pick up; false when its tree isn't complete yet (*p_Why: what is missing).
    bool TryKey(const Key& p_Key, std::string* p_Why);
    // Whether a key found legal is new: neither made legal by this nor noted before. Notes it.
    bool NoteAlreadyLegal(const Key& p_Key);
    void Queue(const Key& p_Key);
    void Add(Record p_Record);
    // Game thread: the queued keys once more (p_CountFrame: as one of their play-mode frames), then the lines of the
    // keys made legal since.
    void RetryAndLog(bool p_CountFrame);
    void LogNewKeys();

    const ItemName m_Name;
    fr::KeyLegality m_Mode = fr::KeyLegality::Off; // the setting (game thread)
    // The scene's: the setting at eLoading_AssetsLoaded in a Freelancer mission, else Off. Written under m_Mutex.
    std::atomic<fr::KeyLegality> m_SceneMode {fr::KeyLegality::Off};
    std::atomic<bool> m_Waiting {false}; // RetryAndLog has something to do. Written under m_Mutex.

    std::mutex m_Mutex;
    std::vector<Key> m_Queue;
    std::vector<Record> m_Records;
    std::vector<Key> m_AlreadyLegal; // keys this had no need to change, each logged once
};
