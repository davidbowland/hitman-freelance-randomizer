// The timed objectives' limits (see TimedObjectives.h). Raw engine steps run through Guarded, which follows the guard
// pattern in Guard.h.

#include "TimedObjectives.h"

#include "EventName.h"
#include "EventText.h"
#include "FreelancerMod.h"
#include "Guard.h"
#include "LogTopics.h"
#include "MissionTimesStore.h"
#include "ModLog.h"
#include "TimersSettings.h"

#include <Glacier/ZObject.h>
#include <Glacier/ZString.h>

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

struct TimedObjectives::State {
    explicit State(std::filesystem::path p_File) : times(std::move(p_File)) {}

    fr::RunTimer timer;
    fr::MissionTimesStore times;
    std::atomic<bool> threadsLogged {false};

    std::mutex mutex; // the rest; nothing is called with it held
    uint32_t fetches = 0;
    fr::FetchedSeed seed;
    std::vector<fr::TimedOutcome> outcomes; // the last fetch's, once it was answered
    std::string scene;                      // the loaded one (FreelancerMod::Scene, which is the game thread's)
};

namespace {

using fr::JsonNode;
using Kind = fr::JsonNode::Kind;
using Pairs = TArray<SDynamicObjectKeyValuePair>;
using Items = TArray<ZDynamicObject>;

constexpr const char* kTag = "timed objectives";
constexpr const char* kFileName = "FreelancerTimes.txt";
constexpr size_t kMaxDepth = 64;
constexpr size_t kMaxNodes = 2'000'000; // walked in one response
constexpr size_t kMaxFound = 32;

std::filesystem::path TimesPath() {
    const std::filesystem::path s_Directory = ModDirectory();
    return s_Directory.empty() ? s_Directory : s_Directory / kFileName;
}

// --- Guards ---

__declspec(noinline) DWORD SafeRun(void (*p_Step)(void*), void* p_Args) {
    DWORD s_Code = 0;

    __try {
        p_Step(p_Args);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// Runs p_Step, which holds no lock and logs nothing: a fault may leave it anywhere. 0, or the fault's code; a C++
// exception goes on to the caller.
template <class F>
DWORD Guarded(F&& p_Step) {
    using Step = std::remove_reference_t<F>;
    return SafeRun([](void* p_Args) { (*static_cast<Step*>(p_Args))(); }, &p_Step);
}

std::string FaultNote(DWORD p_Code) {
    return fmt::format("fault 0x{:08X}", static_cast<uint32_t>(p_Code));
}

// A copy the engine can't free is leaked, rather than let the fault reach the game.
struct CopyDeleter {
    void operator()(ZDynamicObject* p_Copy) const noexcept {
        Contained(kTag, "freeing the changed contract", [&] {
            if (const DWORD s_Code = Guarded([&] { delete p_Copy; }))
                LogError("{}: freeing the changed contract: {}", kTag, FaultNote(s_Code));
        });
    }
};
using ContractCopy = std::unique_ptr<ZDynamicObject, CopyDeleter>;

// --- The engine's JSON (every function here runs in Guarded) ---

size_t ChildCount(const ZObjectRef& p_Value) {
    if (const Pairs* s_Pairs = p_Value.As<Pairs>())
        return s_Pairs->size();

    const Items* s_Items = p_Value.As<Items>();
    return s_Items ? s_Items->size() : 0;
}

ZDynamicObject* Child(const ZObjectRef& p_Value, size_t p_Index) {
    if (Pairs* s_Pairs = p_Value.As<Pairs>())
        return p_Index < s_Pairs->size() ? &(*s_Pairs)[p_Index].value : nullptr;

    Items* s_Items = p_Value.As<Items>();
    return s_Items && p_Index < s_Items->size() ? &(*s_Items)[p_Index] : nullptr;
}

ZDynamicObject* Follow(ZDynamicObject* p_Root, const fr::JsonPath& p_Path) {
    for (const size_t s_Index : p_Path) {
        if (!p_Root)
            return nullptr;

        p_Root = Child(*p_Root, s_Index);
    }

    return p_Root;
}

bool ReadNumber(const ZObjectRef& p_Value, double* p_Out) {
    if (const double* s_Double = p_Value.As<double>())
        *p_Out = *s_Double;
    else if (const float* s_Float = p_Value.As<float>())
        *p_Out = *s_Float;
    else if (const int32_t* s_Int = p_Value.As<int32_t>())
        *p_Out = *s_Int;
    else if (const uint32_t* s_UInt = p_Value.As<uint32_t>())
        *p_Out = *s_UInt;
    else
        return false;

    return true;
}

JsonNode ToNode(const ZObjectRef& p_Value, size_t p_Depth = 0) {
    JsonNode s_Node;

    if (p_Value.IsEmpty())
        return s_Node;

    if (const Pairs* s_Pairs = p_Value.As<Pairs>(); s_Pairs && p_Depth < kMaxDepth) {
        s_Node.kind = Kind::Object;

        for (size_t i = 0; i < s_Pairs->size(); ++i)
            s_Node.Add((*s_Pairs)[i].sKey.ToStringView(), ToNode((*s_Pairs)[i].value, p_Depth + 1));
    }
    else if (const Items* s_Items = p_Value.As<Items>(); s_Items && p_Depth < kMaxDepth) {
        s_Node.kind = Kind::Array;

        for (size_t i = 0; i < s_Items->size(); ++i)
            s_Node.items.push_back(ToNode((*s_Items)[i], p_Depth + 1));
    }
    else if (const ZString* s_Text = p_Value.As<ZString>()) {
        s_Node = JsonNode::Of(s_Text->ToStringView());
    }
    else if (const bool* s_Bool = p_Value.As<bool>()) {
        s_Node.kind = Kind::Bool;
        s_Node.boolean = *s_Bool;
    }
    else if (ReadNumber(p_Value, &s_Node.number)) {
        s_Node.kind = Kind::Number;
    }
    else {
        s_Node.kind = Kind::Other;
        s_Node.text = p_Value.GetTypeID()->GetTypeInfo()->pszTypeName;
    }

    return s_Node;
}

// The engine types of an edit's values, taken from the response itself: whatever the game's reader makes.
struct Types {
    STypeID* text = nullptr;
    STypeID* array = nullptr;
    STypeID* object = nullptr;
};

void FindTypes(const ZObjectRef& p_Value, Types* p_Out, size_t p_Depth = 0) {
    if (p_Value.Is<ZString>())
        p_Out->text = p_Value.GetTypeID();
    else if (p_Value.Is<Items>())
        p_Out->array = p_Value.GetTypeID();
    else if (p_Value.Is<Pairs>())
        p_Out->object = p_Value.GetTypeID();

    for (size_t i = 0; p_Depth < kMaxDepth && i < ChildCount(p_Value); ++i)
        FindTypes(*Child(p_Value, i), p_Out, p_Depth + 1);
}

template <class T>
bool AssignNumber(ZDynamicObject& p_Out, const ZObjectRef& p_Like, double p_Value) {
    if (!p_Like.Is<T>())
        return false;

    T s_Value = static_cast<T>(p_Value);
    p_Out.Assign(p_Like.GetTypeID(), &s_Value);
    return true;
}

// p_Out (empty) becomes p_Node; false when the response held no value of a type it needs.
bool Build(const JsonNode& p_Node, const Types& p_Types, const ZObjectRef& p_NumberLike, ZDynamicObject& p_Out) {
    switch (p_Node.kind) {
        case Kind::Number:
            return AssignNumber<double>(p_Out, p_NumberLike, p_Node.number) ||
                   AssignNumber<float>(p_Out, p_NumberLike, p_Node.number) ||
                   AssignNumber<int32_t>(p_Out, p_NumberLike, p_Node.number) ||
                   AssignNumber<uint32_t>(p_Out, p_NumberLike, p_Node.number);
        case Kind::String: {
            if (!p_Types.text)
                return false;

            ZString s_Text(p_Node.text); // from a std::string: its own copy
            p_Out.Assign(p_Types.text, &s_Text);
            return true;
        }
        case Kind::Array: {
            if (!p_Types.array)
                return false;

            Items s_Items;

            for (const JsonNode& s_Item : p_Node.items) {
                ZDynamicObject s_Value;

                if (!Build(s_Item, p_Types, p_NumberLike, s_Value))
                    return false;

                s_Items.push_back(s_Value);
            }

            p_Out.Assign(p_Types.array, &s_Items);
            return true;
        }
        case Kind::Object: {
            if (!p_Types.object)
                return false;

            Pairs s_Pairs;

            for (size_t i = 0; i < p_Node.items.size(); ++i) {
                SDynamicObjectKeyValuePair s_Pair;
                s_Pair.sKey = ZString(p_Node.keys[i]);

                if (!Build(p_Node.items[i], p_Types, p_NumberLike, s_Pair.value))
                    return false;

                s_Pairs.push_back(s_Pair);
            }

            p_Out.Assign(p_Types.object, &s_Pairs);
            return true;
        }
        default: return false;
    }
}

struct Found {
    fr::JsonPath path;
    const fr::TimedObjective* objective;
};

// Every object whose Id is a timed objective's, and every ScenePath.
struct Walk {
    fr::JsonPath path;
    size_t nodes = 0;
    bool cut = false; // it stopped at one of its limits, so a place may be missing
    std::vector<Found> found;
    std::vector<std::string> scenePaths;

    void Visit(const ZObjectRef& p_Value) {
        if (++nodes > kMaxNodes || path.size() >= kMaxDepth || found.size() >= kMaxFound) {
            cut = true;
            return;
        }

        if (const Pairs* s_Pairs = p_Value.As<Pairs>())
            VisitKeys(*s_Pairs);

        const size_t s_Count = ChildCount(p_Value);

        for (size_t i = 0; i < s_Count && !cut; ++i) {
            path.push_back(i);
            Visit(*Child(p_Value, i));
            path.pop_back();
        }
    }

    void VisitKeys(const Pairs& p_Pairs) {
        const fr::TimedObjective* s_Known = nullptr;

        for (size_t i = 0; i < p_Pairs.size(); ++i) {
            const std::string_view s_Key = p_Pairs[i].sKey.ToStringView();
            const ZString* s_Text = s_Key == "Id" || s_Key == "ScenePath" ? p_Pairs[i].value.As<ZString>() : nullptr;

            if (!s_Text)
                continue;

            if (s_Key == "ScenePath")
                scenePaths.emplace_back(s_Text->ToStringView());
            else if (!s_Known)
                s_Known = fr::FindTimedObjective(s_Text->ToStringView());
        }

        if (s_Known)
            found.push_back({path, s_Known});
    }
};

// One objective in the response.
struct Group {
    fr::TimedOutcome outcome;
    std::vector<fr::JsonPath> paths;
    std::vector<JsonNode> places; // the objective at each path
};

// EditCopy's answer for a copy that may share data with the response.
constexpr char kNotDeep[] = "the contract's copy is not a deep one";

// The group's edits in p_Copy, checked by reading them back; why the copy can't be used, or null.
const char* EditCopy(const ZDynamicObject& p_Response, ZDynamicObject* p_Copy, const Group& p_Group) {
    for (size_t i = 0; i < p_Group.paths.size(); ++i) {
        ZDynamicObject* const s_Original = Follow(const_cast<ZDynamicObject*>(&p_Response), p_Group.paths[i]);
        ZDynamicObject* const s_Copy = Follow(p_Copy, p_Group.paths[i]);

        if (!s_Original || !s_Copy)
            return "the contract's copy differs from it";

        const std::vector<fr::JsonEdit>& s_Edits = p_Group.outcome.plans[i].edits;
        Types s_Types;
        FindTypes(*s_Original, &s_Types);

        for (const fr::JsonEdit& s_Edit : s_Edits) {
            const ZDynamicObject* const s_From = Follow(s_Original, s_Edit.path);
            const ZDynamicObject* const s_Like = Follow(s_Original, s_Edit.numberLike);
            ZDynamicObject* const s_To = Follow(s_Copy, s_Edit.path);

            if (!s_From || !s_Like || !s_To || s_To == s_From || s_To->GetData() == s_From->GetData())
                return kNotDeep;

            ZDynamicObject s_Value;

            if (!Build(s_Edit.value, s_Types, *s_Like, s_Value))
                return "a value of the change couldn't be made";

            *s_To = std::move(s_Value);
        }

        JsonNode s_Expected = p_Group.places[i];

        if (!fr::ApplyEdits(s_Expected, s_Edits) || ToNode(*s_Copy) != s_Expected)
            return "the change reads back wrong";
    }

    return nullptr;
}

// --- One response ---

struct Fetch {
    fr::TimedFetch inputs;
    uint32_t number = 0;
    DWORD thread = 0;
};

void ReadPlaces(const ZDynamicObject& p_Response, const fr::TimedFetch& p_Inputs, const fr::FreelancerMap* p_Map,
                Group* p_Group) {
    const DWORD s_Code = Guarded([&] {
        for (const fr::JsonPath& s_Path : p_Group->paths)
            p_Group->places.push_back(ToNode(*Follow(const_cast<ZDynamicObject*>(&p_Response), s_Path)));
    });

    if (s_Code)
        p_Group->outcome.Keep("reading it: " + FaultNote(s_Code));
    else
        p_Group->outcome = fr::OutcomeFor(*p_Group->outcome.objective, p_Group->places, p_Inputs, p_Map);
}

// A copy with every group's edits, or null when none is left to change. A group that fails keeps the game's limit, and
// the copy, which may hold part of its edits, is made anew for the others.
ContractCopy MakeCopy(const ZDynamicObject& p_Response, std::vector<Group>* p_Groups) {
    const auto s_Changes = [](const Group& p_Group) { return !p_Group.outcome.plans.empty(); };

    while (std::any_of(p_Groups->begin(), p_Groups->end(), s_Changes)) {
        ZDynamicObject* s_Raw = nullptr;

        if (const DWORD s_Code = Guarded([&] { s_Raw = new ZDynamicObject(p_Response); })) {
            for (Group& s_Group : *p_Groups) {
                if (s_Changes(s_Group))
                    s_Group.outcome.Keep("copying the contract: " + FaultNote(s_Code));
            }

            return nullptr;
        }

        ContractCopy s_Copy(s_Raw);
        bool s_Good = true;

        for (Group& s_Group : *p_Groups) {
            if (!s_Changes(s_Group))
                continue;

            const char* s_Why = nullptr;

            if (const DWORD s_Code = Guarded([&] { s_Why = EditCopy(p_Response, s_Copy.get(), s_Group); })) {
                (void)s_Copy.release(); // perhaps half changed: leaked rather than destroyed
                s_Group.outcome.Keep("changing it: " + FaultNote(s_Code));
                s_Good = false;
            }
            else if (s_Why) {
                if (s_Why == kNotDeep)
                    (void)s_Copy.release(); // leaked: destroying it could free the response's data

                s_Group.outcome.Keep(s_Why);
                s_Good = false;
            }

            if (!s_Good)
                break;
        }

        if (s_Good)
            return s_Copy;
    }

    return nullptr;
}

// The changed contract for the game, or null for the response itself.
ContractCopy Rewrite(const ZDynamicObject& p_Response, const Fetch& p_Fetch,
                     std::vector<fr::TimedOutcome>* p_Outcomes) {
    Walk s_Walk;

    if (const DWORD s_Code = Guarded([&] { s_Walk.Visit(p_Response); })) {
        LogError("{}: fetch #{}: searching the contract: {}; every limit stays the game's own", kTag, p_Fetch.number,
                 FaultNote(s_Code));
        *p_Outcomes = fr::UnreadOutcomes("searching the contract: " + FaultNote(s_Code));
        return nullptr;
    }

    if (s_Walk.cut) {
        LogError("{}: fetch #{}: the contract is too big to search; every limit stays the game's own", kTag,
                 p_Fetch.number);
        *p_Outcomes = fr::UnreadOutcomes("the contract is too big to search");
        return nullptr;
    }

    if (s_Walk.found.empty()) {
        LogTo(fr::topics::Missions, "{}: fetch #{}: the contract has none", kTag, p_Fetch.number);
        return nullptr;
    }

    const fr::FreelancerMap* const s_Map = fr::MapOfContract(s_Walk.scenePaths);

    if (!s_Map)
        LogTo(fr::topics::Missions,
              "{}: fetch #{}: the contract names {}: the pace isn't used, and any random change goes by the contract",
              kTag, p_Fetch.number, s_Walk.scenePaths.empty() ? "no scene" : "no single known map");

    std::vector<Group> s_Groups;

    for (const Found& s_Found : s_Walk.found) {
        auto s_Group = std::find_if(s_Groups.begin(), s_Groups.end(), [&](const Group& p_Group) {
            return p_Group.outcome.objective == s_Found.objective;
        });

        if (s_Group == s_Groups.end()) {
            s_Group = s_Groups.emplace(s_Groups.end());
            s_Group->outcome.objective = s_Found.objective;
        }

        s_Group->paths.push_back(s_Found.path);
    }

    for (Group& s_Group : s_Groups)
        ReadPlaces(p_Response, p_Fetch.inputs, s_Map, &s_Group);

    ContractCopy s_Copy = MakeCopy(p_Response, &s_Groups);

    for (Group& s_Group : s_Groups) {
        const std::string s_Text = fr::OutcomeText(s_Group.outcome);

        // The status line sends the player to the log for the reason, so that is always written.
        if (s_Group.outcome.limits.empty())
            Log("{}: fetch #{}: {}", kTag, p_Fetch.number, s_Text);
        else
            LogTo(fr::topics::Missions, "{}: fetch #{}: {}", kTag, p_Fetch.number, s_Text);

        p_Outcomes->push_back(std::move(s_Group.outcome));
    }

    return s_Copy;
}

} // namespace

TimedObjectives::TimedObjectives(FreelancerMod& p_Core, ObjectiveSource p_Objective)
    : m_Core(p_Core), m_Objective(std::move(p_Objective)), m_State(std::make_shared<State>(TimesPath())) {}

void TimedObjectives::AddDetour() {
    if (m_Hooked || !Hooks::ZUserChannelContractsProxyBase_GetForPlay2)
        return;

    Hooks::ZUserChannelContractsProxyBase_GetForPlay2->AddDetour(
        this, &TimedObjectives::ZUserChannelContractsProxyBase_GetForPlay2);
    m_Hooked = true;
    Log("detour added for the timed objectives: ZUserChannelContractsProxyBase_GetForPlay2");
}

void TimedObjectives::RemoveDetour() {
    if (!m_Hooked)
        return;

    Hooks::ZUserChannelContractsProxyBase_GetForPlay2->RemoveDetoursWithContext(this);
    m_Hooked = false;

    // No detour makes another wrapper from here on.
    if (m_State.use_count() <= 1)
        return;

    HMODULE s_Module = nullptr;

    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&SafeRun), &s_Module))
        Log("{}: unloaded while the game still holds a contract's callback; the DLL stays loaded until the game closes",
            kTag);
    else
        LogError("{}: the DLL couldn't be kept loaded for a contract's callback (error {})", kTag, GetLastError());
}

std::string TimedObjectives::StatusText() const {
    if (!m_Mission.load(std::memory_order_relaxed))
        return {};

    // Before State's mutex: each takes its own.
    const std::optional<int32_t> s_Live = m_Objective ? m_Objective() : m_State->timer.Objective();
    const std::optional<int> s_Targets = m_State->timer.Targets();
    std::lock_guard s_Lock(m_State->mutex);
    return fr::OutcomeStatus(m_State->outcomes, s_Live, s_Targets);
}

void TimedObjectives::OnStage(ZEntitySceneContext*, ESceneLoadingStage) noexcept {
    // Every stage: whichever way the scene was loaded, FreelancerMod has recorded it by one of them.
    Contained(kTag, "loading stage", [&] {
        const bool s_Mission = m_Core.IsMission();
        {
            std::lock_guard s_Lock(m_State->mutex);
            m_State->scene = m_Core.Scene();
        }

        m_Mission.store(s_Mission, std::memory_order_relaxed);
    });
}

void TimedObjectives::OnSceneClear(const SceneClear&) noexcept {
    Contained(kTag, "scene clear", [&] { m_State->timer.ForgetRun(); });
}

void TimedObjectives::OnEvent(uint32_t, const EventText& p_Event) noexcept {
    if (!m_Mission.load(std::memory_order_relaxed))
        return;

    Contained(kTag, "event", [&] {
        EventNameOut s_Name {};

        if (SafeEventName(&p_Event.Event(), &s_Name) || !fr::IsRunEvent(s_Name.name))
            return;

        std::string s_Scene;
        {
            std::lock_guard s_Lock(m_State->mutex);
            s_Scene = m_State->scene;
        }

        std::optional<fr::RunResult> s_Result = m_State->timer.OnEvent(p_Event.JsonOrEmpty(), s_Scene);

        if (!s_Result)
            return;

        if (s_Result->run) {
            int s_Limit = 0;
            {
                std::lock_guard s_Lock(m_State->mutex);
                s_Limit = fr::CountdownSeconds(m_State->outcomes, s_Result->run->objective);
            }
            s_Result = fr::CountWaits(std::move(*s_Result->run), s_Limit);
        }

        if (!s_Result->run) {
            LogTo(fr::topics::Missions, "{}: won; the times aren't saved: {}", kTag, s_Result->problem);
            return;
        }

        const std::string s_Run = fr::RunText(*s_Result->run);
        // Here, as the item ownership saves its state: once per win, at most about 0.9 MB.
        const fr::MissionTimesStore::Saved s_Saved = m_State->times.Save(std::move(*s_Result->run));

        if (s_Saved.saved)
            LogTo(fr::topics::Missions, "{}: won; saved in {}: {}{}{}", kTag, kFileName, s_Run,
                  s_Saved.note.empty() ? "" : "; ", s_Saved.note);
        else
            LogError("{}: won; not saved in {}: {}; {}", kTag, kFileName, s_Run, s_Saved.note);
    });
}

std::function<void(const ZDynamicObject&)>
TimedObjectives::Wrap(std::string_view p_ContractId, const std::function<void(const ZDynamicObject&)>& p_OnOk) {
    const std::map<std::string, std::string> s_Texts = m_Core.MenuValues();
    const auto s_Fetch = std::make_shared<Fetch>();
    s_Fetch->thread = GetCurrentThreadId();
    s_Fetch->inputs.contractId = p_ContractId;
    s_Fetch->inputs.settings = fr::ReadTimedSettings(s_Texts);

    if (m_ChangeSource)
        s_Fetch->inputs.change = m_ChangeSource(s_Texts);

    {
        std::lock_guard s_Lock(m_State->mutex);
        s_Fetch->number = ++m_State->fetches;
        m_State->outcomes.clear();

        if (std::optional<fr::TimedChange>& s_Change = s_Fetch->inputs.change)
            s_Change->seed = m_State->seed.For(p_ContractId, s_Change->seed);
    }
    m_State->timer.Fetched(p_ContractId);

    if (!s_Fetch->inputs.settings.on) {
        LogTo(fr::topics::Missions, "{}: fetch #{}: timed_objectives is off: every limit stays the game's own", kTag,
              s_Fetch->number);
        return {};
    }

    fr::MissionTimesStore::History s_History = m_State->times.Load();
    s_Fetch->inputs.history = std::move(s_History.runs);

    if (!s_History.note.empty())
        Log("{}: fetch #{}: {}: {}", kTag, s_Fetch->number, kFileName, s_History.note);

    if (const auto& s_Change = s_Fetch->inputs.change; s_Change && s_Change->amount > 0 && !s_Change->seed)
        LogTo(fr::topics::Missions, "{}: fetch #{}: no campaign seed is known, so no random change", kTag,
              s_Fetch->number);

    return [s_State = m_State, s_OnOk = p_OnOk,
            s_Fetch = std::shared_ptr<const Fetch>(s_Fetch)](const ZDynamicObject& p_Response) {
        ContractCopy s_Copy;
        const bool s_Done = Contained(kTag, "changing the contract", [&] {
            if (!s_State->threadsLogged.exchange(true))
                Log("{}: contracts are fetched on thread {} and answered on thread {}", kTag, s_Fetch->thread,
                    GetCurrentThreadId());

            std::vector<fr::TimedOutcome> s_Outcomes;
            s_Copy = Rewrite(p_Response, *s_Fetch, &s_Outcomes);
            std::lock_guard s_Lock(s_State->mutex);

            // Not when another contract was fetched meanwhile.
            if (s_State->fetches == s_Fetch->number)
                s_State->outcomes = std::move(s_Outcomes);
        });

        if (!s_Done)
            s_Copy.reset();

        // The one call, outside every guard: what the game's own callback throws or faults is the game's.
        s_OnOk(s_Copy ? *s_Copy : p_Response);
    };
}

DEFINE_PLUGIN_DETOUR(TimedObjectives, void, ZUserChannelContractsProxyBase_GetForPlay2, const ZString& id,
                     const ZString& locationId, const ZDynamicObject& extraGameChangedIds, int difficulty,
                     const std::function<void(const ZDynamicObject&)>& onOk, const std::function<void(int)>& onError,
                     ZAsyncContext* ctx, const SHttpRequestBehavior& behavior) {
    if (!m_Core.Active() || !onOk)
        return HookResult<void>(HookAction::Continue());

    std::function<void(const ZDynamicObject&)> s_Wrapped;

    if (!Contained(kTag, "a contract's fetch", [&] { s_Wrapped = Wrap(id.ToStringView(), onOk); }) || !s_Wrapped)
        return HookResult<void>(HookAction::Continue());

    // The only way to hand on another onOk. Other mods' detours after this one in the hook's list are skipped.
    p_Hook->CallOriginal(id, locationId, extraGameChangedIds, difficulty, s_Wrapped, onError, ctx, behavior);
    return HookResult<void>(HookAction::Return());
}
