// Keys and keycards, legal in any disguise as key_legality says (see KeyLegal.h). Engine reads and writes only through
// the guarded helpers of EntityWalk.h and EntityReads.h.

#include "KeyLegal.h"

#include "EngineText.h"
#include "EntityReads.h"
#include "EntityWalk.h"
#include "EventName.h"
#include "EventText.h"
#include "JsonScan.h"
#include "LogTopics.h"
#include "ModLog.h"
#include "Scene.h"
#include "SceneOf.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <unordered_map>

namespace {

constexpr std::string_view kTag = "key legality";
constexpr const char* kIllegalClass = "ZIllegalActionEntity";
constexpr std::string_view kIllegalFlag = "m_bIsIllegal";

constexpr int kRetryFrames = 30;
constexpr size_t kMaxKeyEntities = 1'000; // entities walked under one key

// An entity with the factory its sub-entities come from.
struct Node {
    ZEntityType** entity = nullptr;
    ZEntityBlueprintFactoryBase* factory = nullptr;
};

enum class Result {
    MadeLegal,
    AlreadyLegal,
    Incomplete, // something on the way isn't there (yet)
    Failed,     // not built as expected, or the write didn't take
};

struct Outcome {
    Result result = Result::Incomplete;
    ZEntityType** illegalAction = nullptr; // with MadeLegal: the ZIllegalActionEntity and its sub-entity id
    uint64_t id = 0;
    std::string why {}; // with Incomplete and Failed
};

std::string_view FlagText(const std::optional<bool>& p_Flag) {
    return p_Flag ? (*p_Flag ? "true" : "false") : "unreadable";
}

// The entity has no blueprint to look further in, or wasn't found.
std::string MissingText(const SubEntityLookup& p_Lookup) {
    return p_Lookup.entity && !p_Lookup.faultStep ? std::string("has no blueprint") : LookupText(p_Lookup);
}

// The flag false, when it is true.
Outcome MakeLegal(ZEntityType** p_Illegal) {
    EntityClassCheck s_Check {};

    if (const uint32_t s_Code = CheckEntityClass(p_Illegal, kIllegalClass, &s_Check))
        return {.why = "the illegal action entity's class: " + FaultText(s_Code)};

    if (!s_Check.hasType)
        return {.why = "the illegal action entity has no type"};

    if (!s_Check.matches)
        return {.result = Result::Failed, .why = "the illegal action entity is a " + EntityText(p_Illegal)};

    const std::optional<bool> s_Before = ReadBoolProperty(p_Illegal, kIllegalFlag);

    if (!s_Before)
        return {.result = Result::Failed, .why = "m_bIsIllegal is unreadable"};

    if (!*s_Before)
        return {.result = Result::AlreadyLegal};

    bool s_Ok = false;
    const uint32_t s_Code = WriteBoolProperty(p_Illegal, kIllegalFlag, false, &s_Ok);
    const std::optional<bool> s_After = ReadBoolProperty(p_Illegal, kIllegalFlag);

    if (s_After != false)
        return {.result = Result::Failed,
                .why = fmt::format("the write didn't take ({}); m_bIsIllegal is {}",
                                   s_Code ? FaultText(s_Code) : std::string(s_Ok ? "accepted" : "refused"),
                                   FlagText(s_After))};

    return {.result = Result::MadeLegal, .illegalAction = p_Illegal, .id = s_Check.id};
}

// The action p_Action of a reader or an item core, made legal.
Outcome MakeActionLegal(const Node& p_Owner, uint64_t p_Action) {
    SubEntityLookup s_At = LookUpSubEntity(p_Owner.entity, p_Owner.factory, p_Action);

    for (bool s_Inner = false;; s_Inner = true) {
        if (!s_At.entity || !s_At.factory)
            return {.why = fmt::format("the {}interaction: {}", s_Inner ? "inner " : "", MissingText(s_At))};

        uint64_t s_Rid = 0;

        if (const uint32_t s_Code = ReadFactoryRid(s_At.factory, &s_Rid))
            return {.why = "the interaction's blueprint: " + FaultText(s_Code)};

        const std::optional<fr::InteractionStep> s_Step = fr::NextInInteraction(s_Rid, s_Inner);

        if (!s_Step)
            return {.result = Result::Failed, .why = fmt::format("an interaction of blueprint {:016X}", s_Rid)};

        const SubEntityLookup s_Next = LookUpSubEntity(s_At.entity, s_At.factory, s_Step->id);

        if (!s_Step->isIllegalAction) {
            s_At = s_Next;
            continue;
        }

        if (!s_Next.entity)
            return {.why = "the illegal action entity: " + LookupText(s_Next)};

        return MakeLegal(s_Next.entity);
    }
}

// The key's item core, or none (*p_Why).
Node FindItemCore(ZEntityType** p_Key, uint64_t p_Blueprint, std::string* p_Why) {
    Node s_Core;
    const WalkStats s_Walk = VisitEntityTree(
        p_Key, p_Blueprint,
        [&](const VisitedEntity& p_Visit) {
            uint64_t s_Rid = 0;

            if (s_Core.entity || !p_Visit.factory || ReadFactoryRid(p_Visit.factory, &s_Rid) ||
                s_Rid != fr::kItemCoreTblu)
                return false;

            s_Core = {p_Visit.entity, p_Visit.factory};
            return true;
        },
        kMaxKeyEntities);

    if (!s_Core.entity)
        *p_Why = fmt::format("no item core among its {} entities{}{}", s_Walk.visited,
                             s_Walk.faults ? ", the walk faulted" : "", s_Walk.capped ? ", the walk was capped" : "");

    return s_Core;
}

} // namespace

// --- Scene (game thread) ---

void KeyLegal::OnStage(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) noexcept {
    if (p_Stage == ESceneLoadingStage::eLoading_AssetsLoaded) {
        Contained(kTag, "assets loaded", [&] { StartScene(p_Context); });
    }
    else if (p_Stage == ESceneLoadingStage::eLoading_ScenePlaying &&
             m_SceneMode.load(std::memory_order_relaxed) != fr::KeyLegality::Off) {
        Contained(kTag, "the queued keys", [&] { RetryAndLog(false); });
        Contained(kTag, "the keycard readers", [&] { WalkReaders(p_Context); });
    }
}

// A new load (a restart may come without a clear).
void KeyLegal::StartScene(ZEntitySceneContext* p_Context) {
    Forget();

    if (!p_Context ||
        !fr::IsFreelancerMission(p_Context->m_SceneInitParameters.m_Type.ToStringView(), SceneOf(p_Context)))
        return;

    std::lock_guard s_Lock(m_Mutex);
    m_SceneMode.store(m_Mode, std::memory_order_relaxed);
}

std::vector<KeyLegal::Record> KeyLegal::Forget() {
    std::lock_guard s_Lock(m_Mutex);
    m_SceneMode.store(fr::KeyLegality::Off, std::memory_order_relaxed);
    m_Waiting.store(false, std::memory_order_relaxed);
    m_Queue.clear();
    m_AlreadyLegal.clear();
    return std::exchange(m_Records, {});
}

void KeyLegal::OnSceneClear(const SceneClear&) noexcept {
    Contained(kTag, "scene clear", [&] { Forget(); });
}

void KeyLegal::WalkReaders(ZEntitySceneContext* p_Context) {
    if (!p_Context)
        return;

    const auto s_Start = std::chrono::steady_clock::now();
    std::vector<Node> s_Readers;
    std::unordered_map<ZEntityBlueprintFactoryBase*, bool> s_IsReader; // each factory's id is read once

    const WalkStats s_Walk = VisitAllEntities(p_Context->m_aLoadedBricks, [&](const VisitedEntity& p_Visit) {
        if (!p_Visit.factory)
            return false;

        const auto [s_It, s_New] = s_IsReader.try_emplace(p_Visit.factory, false);

        if (s_New) {
            uint64_t s_Rid = 0;
            s_It->second = !ReadFactoryRid(p_Visit.factory, &s_Rid) && s_Rid == fr::kCardReaderTblu;
        }

        if (s_It->second)
            s_Readers.push_back({p_Visit.entity, p_Visit.factory});

        return s_It->second;
    });

    size_t s_Made = 0;
    size_t s_Already = 0;
    size_t s_Failed = 0;

    for (const Node& s_Reader : s_Readers) {
        for (const uint64_t s_Swipe : fr::kCardSwipeIds) {
            const Outcome s_Outcome = MakeActionLegal(s_Reader, s_Swipe);

            switch (s_Outcome.result) {
                case Result::MadeLegal:
                    ++s_Made;
                    Add({.illegalAction = s_Outcome.illegalAction, .id = s_Outcome.id});
                    break;
                case Result::AlreadyLegal: ++s_Already; break;
                case Result::Incomplete:
                case Result::Failed:
                    ++s_Failed;
                    LogTo(fr::topics::Missions, "key legality: reader {}, swipe {}: left as the game has it: {}",
                          EntityText(s_Reader.entity), IdText(s_Swipe), s_Outcome.why);
                    break;
            }
        }
    }

    LogTo(fr::topics::Missions,
          "key legality: {} keycard readers found; swipe actions: {} made legal, {} already legal, {} failed; {:.1f} "
          "ms{}{}",
          s_Readers.size(), s_Made, s_Already, s_Failed,
          std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count(),
          s_Walk.faults ? fmt::format("; {} bricks faulted", s_Walk.faults) : std::string(),
          s_Walk.capped ? "; the walk was capped" : "");
}

// --- Keys ---

void KeyLegal::OnActivateEntity(const ZEntityRef* p_Entity) noexcept {
    if (!p_Entity || !p_Entity->m_pObj || !ActivationsOn())
        return;

    Contained(kTag, "activate entity", [&] {
        // The cheap filter first: every activation's own blueprint id.
        uint64_t s_Rid = 0;

        if (ReadBlueprintRid(p_Entity->m_pObj, &s_Rid) || !fr::IsIllegalKeyBlueprint(s_Rid))
            return;

        const Key s_Key {.entity = p_Entity->m_pObj, .blueprint = s_Rid};
        std::string s_Why; // logged only if the key never gets complete

        if (!TryKey(s_Key, &s_Why))
            Queue(s_Key);
    });
}

bool KeyLegal::TryKey(const Key& p_Key, std::string* p_Why) {
    const Node s_Core = FindItemCore(p_Key.entity, p_Key.blueprint, p_Why);

    if (!s_Core.entity)
        return false;

    Key s_Key = p_Key;
    s_Key.core = s_Core.entity;
    Outcome s_Outcome = MakeActionLegal(s_Core, fr::kItemPickupId);

    switch (s_Outcome.result) {
        case Result::MadeLegal:
            Add({.illegalAction = s_Outcome.illegalAction, .id = s_Outcome.id, .key = s_Key});
            break;
        case Result::AlreadyLegal:
            if (NoteAlreadyLegal(s_Key))
                LogTo(fr::topics::Missions, "key legality: key {:016X}: already legal to pick up when activated",
                      p_Key.blueprint);
            break;
        case Result::Incomplete: *p_Why = std::move(s_Outcome.why); return false;
        case Result::Failed:
            LogTo(fr::topics::Missions, "key legality: key {:016X}: its pickup is left as the game has it: {}",
                  p_Key.blueprint, s_Outcome.why);
            break;
    }

    return true;
}

bool KeyLegal::NoteAlreadyLegal(const Key& p_Key) {
    std::lock_guard s_Lock(m_Mutex);

    // The scene was cleared meanwhile.
    if (!ActivationsOn())
        return false;

    const auto s_Same = [&p_Key](const Key& p_Known) {
        return p_Known.entity == p_Key.entity && p_Known.blueprint == p_Key.blueprint;
    };

    if (std::any_of(m_Records.begin(), m_Records.end(),
                    [&s_Same](const Record& p_Record) { return s_Same(p_Record.key); }) ||
        std::any_of(m_AlreadyLegal.begin(), m_AlreadyLegal.end(), s_Same))
        return false;

    m_AlreadyLegal.push_back(p_Key);
    return true;
}

void KeyLegal::Queue(const Key& p_Key) {
    std::lock_guard s_Lock(m_Mutex);

    // The scene was cleared meanwhile.
    if (!ActivationsOn())
        return;

    const auto s_Same = std::find_if(m_Queue.begin(), m_Queue.end(),
                                     [&p_Key](const Key& p_Queued) { return p_Queued.entity == p_Key.entity; });

    if (s_Same != m_Queue.end())
        *s_Same = p_Key;
    else
        m_Queue.push_back(p_Key);

    m_Waiting.store(true, std::memory_order_relaxed);
}

void KeyLegal::Add(Record p_Record) {
    std::lock_guard s_Lock(m_Mutex);

    // Disarmed since the write. After a scene clear, the entity goes with the scene. In the unlikely case that Restore
    // (an unload, or Essentials pausing as another scene loads) ran in between, it didn't know of this action, which
    // stays legal until the scene goes.
    if (m_SceneMode.load(std::memory_order_relaxed) == fr::KeyLegality::Off)
        return;

    if (p_Record.key.entity)
        m_Waiting.store(true, std::memory_order_relaxed);

    // Recorded before: the game set the flag again, or freed that entity and made this one at its address.
    const auto s_Same = std::find_if(m_Records.begin(), m_Records.end(), [&p_Record](const Record& p_Known) {
        return p_Known.illegalAction == p_Record.illegalAction;
    });

    if (s_Same != m_Records.end())
        *s_Same = std::move(p_Record);
    else
        m_Records.push_back(std::move(p_Record));
}

void KeyLegal::OnFrame(double) noexcept {
    if (m_Waiting.load(std::memory_order_relaxed))
        Contained(kTag, "frame", [&] { RetryAndLog(true); });
}

void KeyLegal::RetryAndLog(bool p_CountFrame) {
    std::vector<Key> s_Queue;
    {
        std::lock_guard s_Lock(m_Mutex);
        s_Queue.swap(m_Queue);
        m_Waiting.store(false, std::memory_order_relaxed);
    }

    for (Key& s_Key : s_Queue) {
        uint64_t s_Rid = 0;

        // Freed since.
        if (ReadBlueprintRid(s_Key.entity, &s_Rid) || s_Rid != s_Key.blueprint) {
            LogTo(fr::topics::Missions, "key legality: key {:016X}: gone before its pickup was complete",
                  s_Key.blueprint);
            continue;
        }

        std::string s_Why;

        if (TryKey(s_Key, &s_Why))
            continue;

        s_Key.frames += p_CountFrame ? 1 : 0;

        if (s_Key.frames < kRetryFrames)
            Queue(s_Key);
        else
            LogTo(fr::topics::Missions,
                  "key legality: key {:016X}: its pickup is left as the game has it: still incomplete after {} frames: "
                  "{}",
                  s_Key.blueprint, kRetryFrames, s_Why);
    }

    LogNewKeys();
}

void KeyLegal::LogNewKeys() {
    std::vector<Record> s_New;
    {
        std::lock_guard s_Lock(m_Mutex);

        for (Record& s_Record : m_Records) {
            if (!s_Record.key.entity || s_Record.logged)
                continue;

            s_Record.logged = true;
            s_New.push_back(s_Record);
        }
    }

    for (const Record& s_Record : s_New) {
        uint64_t s_Rid = 0;
        std::optional<fr::Guid> s_Item;

        // Still the same key, not freed since.
        if (!ReadBlueprintRid(s_Record.key.entity, &s_Rid) && s_Rid == s_Record.key.blueprint) {
            s_Item = ReadItemRepositoryId(s_Record.key.entity);

            if (!s_Item)
                s_Item = ReadItemRepositoryId(s_Record.key.core);
        }

        const std::string s_Name = s_Item ? m_Name(*s_Item) : std::string();
        LogTo(fr::topics::Missions, "key legality: key {:016X}, item {}{}: made legal to pick up",
              s_Record.key.blueprint, s_Item ? fr::FormatGuid(*s_Item) : std::string("unread"),
              s_Name.empty() ? std::string() : fmt::format(" ({})", s_Name));

        if (!s_Item)
            continue;

        std::lock_guard s_Lock(m_Mutex);

        for (Record& s_Known : m_Records) {
            if (s_Known.illegalAction == s_Record.illegalAction && s_Known.key.entity == s_Record.key.entity)
                s_Known.item = s_Item;
        }
    }
}

// --- Events (any thread) ---

void KeyLegal::OnEvent(uint32_t, const EventText& p_Event) noexcept {
    if (!ActivationsOn() || !fr::topics::Missions.On())
        return;

    Contained(kTag, "event", [&] {
        EventNameOut s_Event {};

        if (SafeEventName(&p_Event.Event(), &s_Event) || std::string_view(s_Event.name) != "ItemPickedUp")
            return;

        const std::optional<std::string_view> s_Text = fr::JsonStringField(p_Event.JsonOrEmpty(), "RepositoryId");
        const std::optional<fr::Guid> s_Item = s_Text ? fr::ParseGuid(*s_Text) : std::nullopt;

        if (!s_Item)
            return;

        size_t s_Copies = 0;
        {
            std::lock_guard s_Lock(m_Mutex);
            s_Copies = static_cast<size_t>(
                std::count_if(m_Records.begin(), m_Records.end(),
                              [&s_Item](const Record& p_Record) { return p_Record.item == s_Item; }));
        }

        if (s_Copies == 0)
            return;

        const std::string s_Name = m_Name(*s_Item);
        LogTo(fr::topics::Missions, "key legality: 47 picked up item {}{}; copies made legal this mission: {}",
              fr::FormatGuid(*s_Item), s_Name.empty() ? std::string() : fmt::format(" ({})", s_Name), s_Copies);
    });
}

// --- Unload, or Essentials pausing ---

void KeyLegal::Restore(const char* p_When) noexcept {
    Contained(kTag, "restore", [&] {
        const std::vector<Record> s_Records = Forget();
        size_t s_Restored = 0;

        for (const Record& s_Record : s_Records) {
            EntityClassCheck s_Check {};
            uint64_t s_Rid = 0;

            // Every ZIllegalActionEntity of these actions has the same id, so a key's own blueprint is checked too: its
            // address may hold another item by now.
            if (CheckEntityClass(s_Record.illegalAction, kIllegalClass, &s_Check) || !s_Check.matches ||
                s_Check.id != s_Record.id || ReadBoolProperty(s_Record.illegalAction, kIllegalFlag) != false ||
                (s_Record.key.entity &&
                 (ReadBlueprintRid(s_Record.key.entity, &s_Rid) || s_Rid != s_Record.key.blueprint)))
                continue;

            bool s_Ok = false;
            WriteBoolProperty(s_Record.illegalAction, kIllegalFlag, true, &s_Ok);
            s_Restored += ReadBoolProperty(s_Record.illegalAction, kIllegalFlag) == true ? 1 : 0;
        }

        if (!s_Records.empty())
            LogTo(fr::topics::Missions, "key legality: {}: {} of {} actions are the game's again", p_When, s_Restored,
                  s_Records.size());
    });
}
