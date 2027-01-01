// The Randomizer (see RandomizerMod.h): its event lists and its part of the scene boundaries, its config
// reads, seeds and campaigns, the AI difficulty dials, the Status tab, and its own detours. RepoPatch.cpp has the
// pro.repo writes and restores.

#include "RandomizerMod.h"
#include "EventText.h"

#include "BriefingGraphs.h"
#include "CampaignReset.h"
#include "CaseModels.h" // random_loadout_briefcase_exclude
#include "DialRows.h"
#include "Dials.h"
#include "Edition.h"
#include "EditionPeers.h"
#include "EngineText.h"
#include "EntitlementStore.h"
#include "GearSlots.h"
#include "Guard.h"
#include "FootstepConfigLoad.h"
#include "GuardConfig.h"
#include "OverlayCallout.h"
#include "OverlayStyle.h"
#include "PathText.h"
#include "LoadFaultWatch.h"
#include "LogTopics.h"
#include "RandomizerLogTopics.h"
#include "RandomizerSettings.h" // fr::ReadTimedRandom
#include "ModLog.h"
#include "NoticeCardDraw.h"
#include "ParamNames.h"
#include "Scene.h"
#include "SceneOf.h"
#include "SceneStage.h"
#include "ModSettings.h"
#include "QolLogTopics.h"
#include "SharedFile.h"
#include "TextFit.h"
#include "TextNoCase.h"
#include "TimedConfigLoad.h"
#include "Update.h"
#include "WrappedText.h"

#include <Functions.h>
#include <Globals.h>
#include <Hooks.h>
#include <IconsMaterialDesign.h>

#include <Glacier/EntityFactory.h>
#include <Glacier/Enums.h>
#include <Glacier/Hash.h>
#include <Glacier/SExternalReferences.h>
#include <Glacier/ZEvergreenCampaignManager.h>
#include <Glacier/ZResource.h>

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

namespace {

constexpr const char* kVersion = FR_VERSION;
constexpr std::string_view kCampaign = "campaign";
constexpr std::string_view kMerces = "merces";
constexpr double kHeldCheckSeconds = 60.0; // of play, for the safehouse's live seed to be known
constexpr double kSlowWalkMs = 250.0;      // a walk slower than this is logged as a warning

using fr::ParamLabel;

// Dial row colors (see DialRowColor): one per effect, so no two effects share a
// color. Okabe-Ito, colorblind-safe, tuned for a dark background. "Change" and
// normal rows keep the default text color.
constexpr ImVec4 kMuchHarderColor(0.90f, 0.37f, 0.00f, 1.00f); // vermillion
constexpr ImVec4 kHarderColor(0.94f, 0.89f, 0.26f, 1.00f);     // yellow
constexpr ImVec4 kEasierColor(0.00f, 0.70f, 0.50f, 1.00f);     // bluish green
constexpr ImVec4 kMuchEasierColor(0.34f, 0.71f, 0.91f, 1.00f); // sky blue
constexpr ImVec4 kBigChangeColor(0.80f, 0.47f, 0.65f, 1.00f);  // reddish purple
// The Effect column's header, and its widest cells; the column is fixed to them.
constexpr const char* kEffectHeader = "Effect";
constexpr const char* kWidestEffect[] = {ICON_MD_TRENDING_UP " Much harder", ICON_MD_TRENDING_DOWN " Much easier",
                                         ICON_MD_TRENDING_FLAT " Big change"};
// The icon marks the column's cells as tappable.
constexpr const char* kDialHeader = "AI value " ICON_MD_INFO_OUTLINE;

// The text color for a dial row, or nullptr for the default.
const ImVec4* DialRowColor(const fr::DialRating& p_Rating) {
    if (p_Rating.level == fr::DialLevel::Normal)
        return nullptr;

    const bool s_Much = p_Rating.level == fr::DialLevel::Extreme;

    switch (p_Rating.side) {
        case fr::DialSide::Harder: return s_Much ? &kMuchHarderColor : &kHarderColor;
        case fr::DialSide::Easier: return s_Much ? &kMuchEasierColor : &kEasierColor;
        case fr::DialSide::Neutral: break;
    }

    return s_Much ? &kBigChangeColor : nullptr;
}

// The Effect cell's direction icon: up harder, down easier, flat no known direction.
const char* DialIcon(const fr::DialRating& p_Rating) {
    switch (p_Rating.side) {
        case fr::DialSide::Harder: return ICON_MD_TRENDING_UP;
        case fr::DialSide::Easier: return ICON_MD_TRENDING_DOWN;
        case fr::DialSide::Neutral: break;
    }

    return ICON_MD_TRENDING_FLAT;
}

// The Effect header's tooltip: what the words and colors mean, with this config's thresholds.
void DrawDialLegend(const fr::DialBands& p_Bands) {
    ImGui::BeginTooltip();
    ImGui::TextColored(kMuchHarderColor, ICON_MD_TRENDING_UP " Much harder: a big change, harder for you");
    ImGui::TextColored(kHarderColor, ICON_MD_TRENDING_UP " Harder: harder for you");
    ImGui::TextColored(kEasierColor, ICON_MD_TRENDING_DOWN " Easier: easier for you");
    ImGui::TextColored(kMuchEasierColor, ICON_MD_TRENDING_DOWN " Much easier: a big change, easier for you");
    ImGui::TextColored(kBigChangeColor, ICON_MD_TRENDING_FLAT " Big change: a big change, neither harder nor easier");
    ImGui::TextUnformatted(ICON_MD_TRENDING_FLAT " Change: neither harder nor easier");
    ImGui::Separator();
    ImGui::Text("A change is a multiplier of x%.2f or more, or x%.2f or less", p_Bands.notableHigh, p_Bands.notableLow);
    ImGui::TextUnformatted("(a quarter of the way to the lowest or highest).");
    ImGui::Text("A big change is x%.2f or more, or x%.2f or less", p_Bands.extremeHigh, p_Bands.extremeLow);
    ImGui::TextUnformatted("(three quarters of the way). Smaller changes are left blank.");
    ImGui::EndTooltip();
}

// The Dial cell's tooltip: what the parameter does, its unit and how sure that is.
template <class Row>
void DrawDialAbout(const Row& p_Row) {
    ImGui::BeginTooltip();
    // Wrapped at spaces only (WrappedText), never inside a word.
    const float s_Width = WrapWidthTo(ImGui::GetFontSize() * kTooltipWrapEms);
    WrappedText(p_Row.name, s_Width);
    ImGui::Separator();

    if (const fr::DialInfo* s_Info = p_Row.info) {
        const std::string_view s_Unit = fr::UnitLabel(s_Info->unit);
        const std::string_view s_UnitBasis = fr::BasisLabel(s_Info->unitBasis);
        WrappedText(s_Info->description, s_Width);
        const std::string_view s_UnitName = s_Unit.empty() ? std::string_view("count") : s_Unit;
        WrappedText(fmt::format("Unit: {} ({})", s_UnitName, s_UnitBasis), s_Width);

        if (s_Info->basis == fr::Basis::Documented) {
            WrappedText(fmt::format("Source: {}", s_Info->source), s_Width);
        }
        else {
            WrappedText("What this value does is worked out from its name and its values at each difficulty.", s_Width);

            if (!s_Info->source.empty())
                WrappedText(fmt::format("Unit source: {}", s_Info->source), s_Width);
        }
    }

    WrappedText(fmt::format("Harder when: {}", fr::HarderWhen(p_Row.dir)), s_Width);

    switch (p_Row.freelancer) {
        case fr::FreelancerValue::Written: break;
        case fr::FreelancerValue::Ambiguous:
            WrappedText("This value has several Professional-difficulty copies and it isn't clear which one "
                        "Freelancer uses; tap the value to see each.",
                        s_Width);
            break;
        case fr::FreelancerValue::Uncollected:
            WrappedText("This value has no Professional-difficulty setting, so the mod changed the copy in the "
                        "level instead. In tests the game did not use that copy, so this likely has no effect in "
                        "Freelancer.",
                        s_Width);
            break;
        case fr::FreelancerValue::Zero:
            WrappedText("Its Professional-difficulty value (the one Freelancer uses) is 0, and multiplying 0 "
                        "changes nothing, so this has no effect in Freelancer.",
                        s_Width);
            break;
        case fr::FreelancerValue::TierUnknown:
            WrappedText("The changed value's difficulty is unknown, so it may not be the one Freelancer uses.",
                        s_Width);
            break;
        case fr::FreelancerValue::Missing:
            WrappedText("Freelancer uses Professional-difficulty values, this one has none, and the mod found no "
                        "other copy to change, so the game most likely keeps its built-in value and this has no "
                        "effect.",
                        s_Width);
            break;
    }

    WrappedTextDisabled(p_Row.paramName, s_Width);
    ImGui::EndTooltip();
}

// The Freelancer value cell's tooltip: every written entry.
void DrawDialDetails(const std::vector<std::string>& p_Details) {
    ImGui::BeginTooltip();
    const float s_Width = WrapWidthTo(ImGui::GetFontSize() * kTooltipWrapEms);
    WrappedText("For troubleshooting: every copy the mod changed (difficulty: copy, game value -> new value, "
                "multiplier, check):",
                s_Width);

    for (const std::string& s_Line : p_Details)
        WrappedText(s_Line, s_Width);

    ImGui::EndTooltip();
}

// Successful and failed writes, in that order.
template <class A>
std::pair<size_t, size_t> CountWrites(const std::vector<A>& p_Applied) {
    size_t s_Written = 0;

    for (const auto& s_Applied : p_Applied)
        s_Written += s_Applied.writeOk ? 1 : 0;

    return {s_Written, p_Applied.size() - s_Written};
}

// The text without surrounding ASCII whitespace.
std::string_view Trim(std::string_view p_Text) {
    constexpr std::string_view s_Space = " \t\r\n\f\v";
    const size_t s_First = p_Text.find_first_not_of(s_Space);

    if (s_First == std::string_view::npos)
        return {};

    return p_Text.substr(s_First, p_Text.find_last_not_of(s_Space) - s_First + 1);
}

template <class T>
std::string OptionalText(const std::optional<T>& p_Value) {
    return p_Value ? fmt::format("{}", *p_Value) : std::string("none");
}

// A section heading of the Status tab, as the Settings tab's: never folded, a divider with room above it.
void StatusHeading(const char* p_Name) {
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::SeparatorText(p_Name);
}

// A plain note in place of a section's values (none yet).
void StatusNone(const char* p_Text) {
    WrappedTextAvail(p_Text, &ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
}

// The map variant options that can't come up this session, and why (a full version of theirs can't be picked).
VariantSettingsMenu::UnavailableOptions UnavailableVariantOptions(const VariantPackage& p_Package) {
    VariantSettingsMenu::UnavailableOptions s_Out;

    for (const fr::VariantOption* s_Option : fr::AllVariantOptions()) {
        const fr::FullAvailability s_Why = fr::FullOptionAvailability(
            s_Option->name, [&](const fr::FullVariant& p_Full) { return p_Package.Availability(p_Full); });

        if (s_Why != fr::FullAvailability::Available)
            s_Out.emplace(s_Option->name, s_Why);
    }

    return s_Out;
}

// The bricks the game loads for a scene (m_aLoadedBricks) and the scene config's additional brick factories, as
// runtime resource ids, read guarded (Guard.h).
constexpr size_t kMaxLoggedBricks = 256;

struct LoadedBricksOut {
    size_t loaded;     // as the array reports it
    size_t loadedRead; // at most kMaxLoggedBricks
    uint64_t loadedRids[kMaxLoggedBricks];
    bool loadedEntity[kMaxLoggedBricks]; // the brick has its entity
    size_t config;
    size_t configRead;
    uint64_t configRids[kMaxLoggedBricks];
    uint64_t sceneFactory; // m_SceneConfig.m_ridSceneFactory
    size_t sceneSize;      // m_SceneInitParameters.m_SceneResource, as it reports its size
    char scene[512];       // its first bytes (all of it when sceneSize fits), not terminated
};

__declspec(noinline) void LoadedBricksOf(const ZEntitySceneContext* p_Context, LoadedBricksOut* p_Out) {
    const auto& s_Loaded = p_Context->m_aLoadedBricks;
    p_Out->loaded = s_Loaded.size();
    p_Out->loadedRead = std::min(p_Out->loaded, kMaxLoggedBricks);

    for (size_t i = 0; i < p_Out->loadedRead; ++i) {
        p_Out->loadedRids[i] = s_Loaded[i].m_RuntimeResourceID.GetID();
        p_Out->loadedEntity[i] = s_Loaded[i].m_EntityRef.m_pObj != nullptr;
    }

    const auto& s_Config = p_Context->m_SceneConfig.m_aAdditionalBrickFactoryRIDs;
    p_Out->config = s_Config.size();
    p_Out->configRead = std::min(p_Out->config, kMaxLoggedBricks);

    for (size_t i = 0; i < p_Out->configRead; ++i)
        p_Out->configRids[i] = s_Config[i].GetID();

    p_Out->sceneFactory = p_Context->m_SceneConfig.m_ridSceneFactory.GetID();

    const std::string_view s_Scene = p_Context->m_SceneInitParameters.m_SceneResource.ToStringView();
    p_Out->sceneSize = s_Scene.size();
    std::memcpy(p_Out->scene, s_Scene.data(), std::min(s_Scene.size(), sizeof(p_Out->scene)));
}

__declspec(noinline) DWORD SafeLoadedBricks(const ZEntitySceneContext* p_Context, LoadedBricksOut* p_Out) {
    DWORD s_Code = 0;

    __try {
        LoadedBricksOf(p_Context, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// Missions log, once per load (at eLoading_SceneAllocated): every brick the game loaded for the scene, by path where
// known (the scene's own path, its additional brick resources, the variants' bricks), else by runtime resource id;
// then the scene config's additional brick factories that are not among them.
void LogLoadedBricks(const ZEntitySceneContext* p_Context) {
    if (!p_Context)
        return;

    auto s_Out = std::make_unique<LoadedBricksOut>();

    if (const DWORD s_Code = SafeLoadedBricks(p_Context, s_Out.get())) {
        LogTo(fr::topics::Missions, "loaded bricks: read faulted ({})", FaultText(s_Code));
        return;
    }

    // The paths whose runtime resource ids may show up.
    std::map<uint64_t, std::string> s_Names;
    // A scene path cut to fit would name the wrong brick: then none is named by it.
    const std::string s_Scene =
        s_Out->sceneSize <= sizeof(s_Out->scene) ? std::string(s_Out->scene, s_Out->sceneSize) : std::string();

    if (!s_Scene.empty()) {
        s_Names.emplace(ZRuntimeResourceID::FromString(fr::BrickResourcePath(s_Scene)).GetID(), s_Scene);
        s_Names.emplace(ZRuntimeResourceID::FromString(fr::SceneResourcePath(s_Scene)).GetID(), s_Scene + " (TEMP)");
    }

    const BrickList s_Bricks = ReadBricks(&p_Context->m_SceneInitParameters.m_aAdditionalBrickResources);

    for (const std::string& s_Path : s_Bricks.paths)
        s_Names.emplace(ZRuntimeResourceID::FromString(fr::BrickResourcePath(s_Path)).GetID(), s_Path);

    const auto s_NameOf = [&](uint64_t p_Rid) {
        if (const auto s_It = s_Names.find(p_Rid); s_It != s_Names.end())
            return s_It->second;

        if (const fr::VariantBrick* s_Brick = fr::FindVariantBrick(p_Rid))
            return std::string(s_Brick->path);

        return fmt::format("{:016X}", p_Rid);
    };

    std::string s_Text;
    size_t s_Named = 0;

    for (size_t i = 0; i < s_Out->loadedRead; ++i) {
        const std::string s_Name = s_NameOf(s_Out->loadedRids[i]);
        s_Named += s_Name.starts_with("assembly:") || s_Name.starts_with("[assembly:") ? 1 : 0;
        s_Text +=
            fmt::format("{}{}{}", s_Text.empty() ? "" : ", ", s_Name, s_Out->loadedEntity[i] ? "" : " (no entity)");
    }

    std::string s_ConfigOnly;

    for (size_t i = 0; i < s_Out->configRead; ++i) {
        const uint64_t s_Rid = s_Out->configRids[i];

        if (std::find(s_Out->loadedRids, s_Out->loadedRids + s_Out->loadedRead, s_Rid) ==
            s_Out->loadedRids + s_Out->loadedRead)
            s_ConfigOnly += fmt::format("{}{}", s_ConfigOnly.empty() ? "" : ", ", s_NameOf(s_Rid));
    }

    LogTo(fr::topics::Missions,
          "loaded bricks: {} ({} loaded{}, {} named; scene factory {}; scene config: {} additional brick factory "
          "RIDs{}{})",
          s_Text.empty() ? std::string("none") : s_Text, s_Out->loaded,
          s_Out->loadedRead < s_Out->loaded ? fmt::format(", {} read", s_Out->loadedRead) : std::string(), s_Named,
          s_NameOf(s_Out->sceneFactory), s_Out->config,
          s_Out->configRead < s_Out->config ? fmt::format(" ({} read)", s_Out->configRead) : std::string(),
          s_ConfigOnly.empty() ? std::string() : fmt::format(", not loaded: {}", s_ConfigOnly));
}

// The entity's sub-entity id (0 without a type).
__declspec(noinline) void PinEntityIdOf(ZEntityType** p_Entity, uint64_t* p_Out) {
    const ZEntityImpl* s_Entity = ZEntityRef(p_Entity).GetEntity();
    const ZEntityType* s_Type = s_Entity ? s_Entity->GetType() : nullptr;
    *p_Out = s_Type ? s_Type->m_nEntityID : 0;
}

__declspec(noinline) DWORD SafePinEntityId(ZEntityType** p_Entity, uint64_t* p_Out) {
    DWORD s_Code = 0;

    __try {
        PinEntityIdOf(p_Entity, p_Out);
    }
    __except (CaptureCode(GetExceptionCode(), &s_Code)) {
    }

    return s_Code;
}

// log_missions: the safehouse's Abort Campaign or hardcore toggle (CampaignReset.h). Logging only.
void LogCampaignReset(const ZEntityRef& p_Entity, uint32_t p_PinId) {
    uint64_t s_Id = 0;

    if (!p_Entity.m_pObj || SafePinEntityId(p_Entity.m_pObj, &s_Id))
        return;

    const std::string_view s_Line = fr::CampaignResetLine(fr::CampaignResetOf(s_Id, p_PinId));

    if (!s_Line.empty())
        LogTo(fr::topics::Missions, "{}", s_Line);
}

// The migration notice as the window's callout and the safehouse card show it.
struct MigrationText {
    const char* icon;
    const ImVec4* color;
    std::string title;
    std::string body;
};

// fr::MigrationNoticeText's words, with the tone's icon and color.
MigrationText MigrationNoticeLook(const fr::MigrationNoticeState& p_State) {
    fr::MigrationNoticeCopy s_Copy = fr::MigrationNoticeText(p_State);
    const bool s_Done = s_Copy.tone == fr::MigrationTone::Done;
    return {s_Done ? ICON_MD_CHECK_CIRCLE : ICON_MD_ERROR_OUTLINE, s_Done ? &kGoodColor : &kNotableColor,
            std::move(s_Copy.title), std::move(s_Copy.body)};
}

// "a, b, c" (the migration's log lines).
std::string JoinKeys(const std::vector<std::string>& p_Keys) {
    std::string s_Text;

    for (const std::string& s_Key : p_Keys)
        s_Text += (s_Text.empty() ? "" : ", ") + s_Key;

    return s_Text;
}

// The settings file beside a mod's DLL: the SDK names it after the mod's lowercased mods.ini section.
std::filesystem::path SettingsFileBeside(const std::filesystem::path& p_Dll, fr::Edition p_Edition) {
    return p_Dll.parent_path() / std::filesystem::path(fr::SettingsFilePath(p_Edition)).filename();
}

// A small mod's settings file: its mod may be writing it (the SDK rewrites the file in place), and a read then sees
// only part of it. So it is read until two reads in a row agree; not ok when they never do.
fr::SharedFileRead ReadSettledFile(const std::filesystem::path& p_Path) {
    constexpr int kReads = 6;
    constexpr std::chrono::milliseconds kPause {100};
    fr::SharedFileRead s_Last = fr::ReadSharedFile(p_Path);

    for (int i = 1; i < kReads; ++i) {
        std::this_thread::sleep_for(kPause);
        fr::SharedFileRead s_Read = fr::ReadSharedFile(p_Path);

        if (s_Read.ok == s_Last.ok && s_Read.missing == s_Last.missing && s_Read.bytes == s_Last.bytes)
            return s_Read;

        s_Last = std::move(s_Read);
    }

    return {};
}

} // namespace

RandomizerMod::RandomizerMod(FreelancerMod& p_Core)
    : m_Core(p_Core), m_Repo(p_Core.Repo()), m_Qol(p_Core), m_Ownership(m_Qol.m_Ownership) {
    // The supplier walk's steering is fed from the supplier sites' walk.
    m_Qol.m_SupplierSites.SetExtension(&m_SupplierWalk);

    ListSceneLoads();
    ListStages();
    ListClears();
    ListFrames();
    ListPins();
    ListEvents();
    m_Lists.draw = {&m_Qol.m_NpcLabels, &m_Qol.m_SuspectMarks, &m_Qol.m_PickupNotice};
    ListRestores();
}

void RandomizerMod::ListSceneLoads() {
    // After the holsters.
    Feature* const s_Rarities = m_Steps.OnSceneLoad([this](const SceneLoad& p_Load) {
        if (fr::IsFreelancerScene(p_Load.type))
            m_WeaponRarity.Apply(m_SceneRaritySeed, p_Load.when);
        else
            m_WeaponRarity.Restore(p_Load.restart ? "restart (not a Freelancer scene)"
                                                  : "LoadScene (not a Freelancer scene)");
    });
    Feature* const s_GuardWeapons = m_Steps.OnSceneLoad([this](const SceneLoad& p_Load) {
        m_GuardWeapons.OnSceneLoad(p_Load.scene, p_Load.type, m_SceneSeed, m_RandomizerConfig.guardWeapons);
    });
    // After the rarity shuffle: the plan sees this campaign's rarities and costs.
    Feature* const s_Loadout =
        m_Steps.OnSceneLoad([this](const SceneLoad& p_Load) { m_Loadout.LoadScene(p_Load, m_SceneSeed); });

    // The item ownership first of the features: the loadout's and the free items' censuses and the judge read what it
    // set up.
    m_Lists.load = {
        m_Steps.OnSceneLoad([this](const SceneLoad&) { PrepareLoad(); }),
        &m_Qol.m_Ownership,
        &m_Qol.m_GearReturn,
        m_Qol.m_HolstersOnLoad,
        s_Rarities,
        s_GuardWeapons,
        s_Loadout,
        &m_Qol.m_FreeItems,
        // After the loadout and the free items: the packed items, the given items and the wall loans are excluded from
        // the judge.
        m_Qol.m_PickupJudgeOnLoad,
    };
    m_Lists.restart = {
        m_Steps.OnSceneLoad([this](const SceneLoad&) { PrepareRestart(); }),
        &m_Qol.m_Ownership,
        &m_Qol.m_GearReturn,
        m_Qol.m_HolstersOnLoad,
        s_Rarities,
        s_GuardWeapons,
        m_Steps.OnSceneLoad([this](const SceneLoad& p_Load) {
            m_Variants.OnRestart(p_Load.context->m_SceneInitParameters, p_Load.scene, m_Core.IsMission());
        }),
        s_Loadout,
        &m_Qol.m_FreeItems,
        m_Qol.m_PickupJudgeOnLoad,
    };
}

void RandomizerMod::ListStages() {
    using Stage = ESceneLoadingStage;

    m_Lists.stage = {
        // On a restart too: its seed was resolved in the restart list (EarlyApply). The scene's entities are not built
        // yet.
        m_Steps.OnStage([this](ZEntitySceneContext*, Stage p_Stage) {
            if (p_Stage == Stage::eLoading_AssetsLoaded)
                ApplyFootsteps("eLoading_AssetsLoaded");
        }),
        m_Steps.OnStage(
            [this](ZEntitySceneContext* p_Context, Stage p_Stage) { LogBricksWhenAllocated(p_Context, p_Stage); }),
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) { StageMerces(p_Context, p_Stage); }),
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_TargetPool.OnLoadingStage(p_Stage, p_Context, m_SceneSeed);
        }),
        // After the target pool: it reads the pool as the target pool left it, and waits a stage while the target pool
        // does (so both always see the same possible targets).
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_Enforcers.OnLoadingStage(p_Stage, p_Context, m_SceneSeed, m_TargetPool.WaitingForLaterStage());
        }),
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_DoorLocks.OnLoadingStage(p_Stage, p_Context, m_SceneSeed);
        }),
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) { StageSensors(p_Context, p_Stage); }),
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_MoneyItems.OnLoadingStage(p_Stage, p_Context, m_SceneSeed);
        }),
        &m_CashGains,
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_CrateGuns.OnLoadingStage(p_Stage, p_Context, m_SceneSeed);
        }),
        m_Qol.m_LegalSniperStage,
        m_Qol.m_MeleeBriefcaseStage,
        // After the target pool swap: checks the pool as it was left.
        &m_Variants,
        // After the variants: their start fix has run (the blend start moves and re-points spawns as it left them).
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_BlendStart.OnLoadingStage(p_Stage, p_Context, m_SceneSeed, m_Variants.Applied());
        }),
        // After the variants: reads the variant this load applied.
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_SafeSpots.OnLoadingStage(p_Stage, p_Context, m_Variants.Applied());
        }),
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_CrateLamps.OnLoadingStage(p_Stage, p_Context, m_Variants.Applied());
        }),
        // After the variants, the blend start, the safe spots and the crate lamps: the spots are found as they left the
        // scene.
        &m_Qol.m_SickSpots,
        m_Qol.m_ToiletSwitchFix,
        &m_Qol.m_SupplierSites,
        &m_Qol.m_Ownership,
        &m_Qol.m_GearReturn,
        &m_Loadout,
        // After the loadout armed its delivery (it waits for its CreateItems).
        &m_Qol.m_FreeItems,
        // OnSceneStarted has set the visit's number.
        &m_Qol.m_GearSlots,
        &m_Qol.m_Coin,
        &m_Qol.m_CrateCoin,
        &m_Qol.m_Fishing,
        &m_Qol.m_ShowdownSelect,
        m_Steps.OnStage([this](ZEntitySceneContext* p_Context, Stage p_Stage) {
            m_Investigations.OnLoadingStage(p_Stage, p_Context, m_Core.IsMission(), m_SceneSeed);
        }),
        &m_Prestige,
        &m_Qol.m_Meeting,
        &m_Qol.m_DeathPenalty,
        &m_RolesProbe,
        &m_Qol.m_SuspectMarks,
        // After the target pool: reads the pool it left.
        &m_TargetWatch,
        &m_Timed,
        &m_ClientReqs,
        // A watched load (a full map variant's): the mod's part of this stage is over; what follows until the next
        // stage is the game's.
        m_Steps.OnStage([](ZEntitySceneContext*, Stage p_Stage) { load_fault::StageHandled(StageName(p_Stage)); }),
    };
}

void RandomizerMod::ListClears() {
    m_Lists.clear = {
        &m_Merces,
        &m_Variants,
        &m_BlendStart,
        &m_SafeSpots,
        &m_CrateLamps,
        &m_MoneyItems,
        &m_CashGains,
        &m_CrateGuns,
        &m_Qol.m_SickSpots,
        &m_Qol.m_LegalSniper,
        &m_Qol.m_MeleeBriefcase,
        &m_Qol.m_SupplierSites,
        &m_TargetPool,
        &m_Enforcers,
        &m_DoorLocks,
        m_Steps.OnSceneClear([this](const SceneClear&) {
            m_Sensors.Restore("scene clear");
            PublishSensors();
        }),
        &m_ClientReqs,
        &m_Qol.m_Ownership,
        &m_Qol.m_GearReturn,
        &m_Loadout,
        &m_Qol.m_FreeItems,
        &m_Qol.m_PickupNotice,
        &m_Qol.m_BackAttach,
        &m_Qol.m_NpcLabels,
        &m_Qol.m_GearSlots,
        &m_Qol.m_Coin,
        &m_Qol.m_Fishing,
        &m_Qol.m_ShowdownSelect,
        &m_Investigations,
        m_Steps.OnSceneClear([this](const SceneClear&) { m_Prestige.ClearScene(m_Ownership.LiveOptinObjective()); }),
        &m_Qol.m_Meeting,
        &m_Qol.m_DeathPenalty,
        &m_RolesProbe,
        &m_Qol.m_SuspectMarks,
        &m_TargetWatch,
        &m_Timed,
        &m_Effective, // its readers go with the scene
        m_Steps.OnSceneClear([this](const SceneClear& p_Clear) { ClearDifficulty(p_Clear); }),
    };
}

void RandomizerMod::ListFrames() {
    m_Lists.frame = {
        &m_Merces,
        &m_Variants,
        &m_BlendStart,
        &m_SafeSpots,
        &m_CrateLamps,
        &m_MoneyItems,
        &m_CashGains,
        &m_CrateGuns,
        &m_Qol.m_LegalSniper,
        &m_Qol.m_MeleeBriefcase,
        &m_DoorLocks,
        m_Steps.OnFrame([this](double p_Dt) {
            if (m_Sensors.Tick(p_Dt))
                PublishSensors();
        }),
        &m_Qol.m_SupplierSites,
        m_Steps.OnFrame([this](double) {
            if (ReloadClientReqs())
                m_ClientReqs.OnSettingsChanged();
        }),
        &m_ClientReqs,
        &m_Loadout,
        &m_Qol.m_FreeItems,
        &m_Qol.m_Ownership,
        &m_Qol.m_GearReturn,
        m_Qol.m_GearSlotsFrame,
        &m_Qol.m_Coin,
        &m_Qol.m_Fishing,
        m_Qol.m_ShowdownFrame,
        &m_Investigations,
        &m_Prestige,
        &m_Qol.m_Meeting,
        &m_RolesProbe,
        &m_TargetWatch,
        &m_Effective,
        &m_Qol.m_PickupNotice,
        &m_Qol.m_BackAttach,
        &m_Qol.m_NpcLabels,
        &m_Qol.m_SuspectMarks,
        m_Steps.OnFrame([this](double p_Dt) { FrameChecks(p_Dt); }),
    };
}

void RandomizerMod::ListPins() {
    m_Lists.outputPins = {
        // The Arrange Meeting fix, the campaign reset log and the back attach points first: they see a signal even when
        // a later one blocks it.
        &m_Qol.m_Meeting,
        // Logging only (log_missions): Abort Campaign or the hardcore toggle in the safehouse. OutputPinsOn isn't given
        // the pin, so its id is compared here.
        m_Steps.OnOutputPin([] { return fr::topics::Missions.On(); },
                            [](const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef&) {
                                if (fr::IsCampaignResetPin(p_PinId))
                                    LogCampaignReset(p_Entity, p_PinId);

                                return false;
                            }),
        &m_Qol.m_BackAttach,
        &m_Qol.m_Coin, // may block
        // May block. A map variant's elusive target brick: Diana's fly-in briefing would talk over Freelancer's own,
        // and her other lines belong to the variant's own story.
        &m_Variants,
        // May block. A map variant's own exit: its contract end is replaced by Freelancer's exit flow (VariantExits.h).
        m_Steps.OnOutputPin([this] { return m_Variants.ExitPinsOn(); },
                            [this](const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) {
                                return m_Variants.OnExitPin(p_Entity, p_PinId, p_Data);
                            }),
        &m_Qol.m_DeathPenalty, // may block
        // May block. The safehouse hand-out route (RandomLoadout.h): after a menu exit, the hand-out's PollTrue is sent
        // on as PollFalse, so 47's saved items reach him.
        m_Steps.OnOutputPin([this] { return m_Loadout.RoutePinsOn(); },
                            [this](const ZEntityRef& p_Entity, uint32_t p_PinId, const ZObjectRef&) {
                                return m_Loadout.OnRoutePin(p_Entity, p_PinId);
                            }),
        &m_ClientReqs,
        &m_Qol.m_Fishing,
        &m_Qol.m_Ownership,
        m_Qol.m_HandoutPins,
        &m_Prestige,
        &m_Merces,
        &m_Loadout,
        // Before the engine passes the signal on: a firearm's weight is rewritten on its way to its choice.
        &m_CrateGuns,
        // Before the engine passes the signal on: an eligible gun's weight is held on its way to its choice.
        &m_StockSteer,
        &m_Investigations,
        // Blend starts: the blended setpiece's OnEntered and the like (and probe_blend_start's lines).
        &m_BlendStart,
        // Logging only (probe_effective_values): a spawned difficulty reader's FloatValue.
        &m_Effective,
        // Logging only (log_money): what a money item or the vault's server rack pays.
        &m_MoneyItems,
        &m_Qol.m_SickSpots,
        // Reads only: the actor the showdown camera is handed for its STATUS box.
        &m_Qol.m_SuspectMarks,
    };

    m_Lists.inputPins = {
        &m_Qol.m_Meeting,
        &m_Qol.m_FreeItems, // may block
        // May block. A map variant's Diana lines: its own story (its target escaping or eliminated), never
        // Freelancer's.
        &m_Variants,
        &m_MoneyItems,
        &m_Qol.m_Fishing,
        &m_Prestige,
        &m_Investigations,
    };
}

void RandomizerMod::ListEvents() {
    m_Lists.events = {
        &m_Qol.m_SupplierSites,
        // Before the gear return, the free items and the loadout: the CpdSet is merged and the item ledger has the item
        // event when they read them.
        &m_Qol.m_Ownership,
        // Before the loadout, which leaves the items planned here out of its own save check.
        &m_Qol.m_GearReturn,
        &m_Qol.m_Meeting,
        &m_Qol.m_FreeItems,
        &m_ClientReqs,
        &m_Loadout,
        &m_Investigations,
        &m_CrateGuns,
        &m_Variants,
        // Blend starts: the HeroSpawn_Location of a blended load.
        &m_BlendStart,
        m_Steps.OnEvent(
            [this](uint32_t p_EventIndex, const EventText& p_Event) { m_Variants.OnExitEvent(p_EventIndex, p_Event); }),
        // Logging only (probe_roles): Pacify events for the NPC-down lines.
        &m_RolesProbe,
        // Always (log only): Kill and Pacify events for the target down lines.
        &m_TargetWatch,
        &m_Timed,
    };
}

void RandomizerMod::ListRestores() {
    m_Lists.restore = {
        // The holsters before the rarities (QolFeatures.h).
        m_Qol.m_HolstersRestore,
        &m_WeaponRarity,
        &m_Qol.m_LegalSniper,
        &m_Qol.m_MeleeBriefcase,
        // The laptop's card weights, forced until the safehouse scene clears: unloaded during a safehouse visit, the
        // cards would stay forced until the game restarts.
        &m_Prestige,
        // The sensor dials (their entity is still alive while a scene is loaded).
        &m_Sensors,
        // The supplier's steered weights.
        &m_StockSteer,
        &m_ClientReqs,
        &m_Footsteps,
        m_Steps.Restore([this](const char* p_When) { RestoreDifficulty(p_When); }),
        &m_Qol.m_SupplierSites,
        &m_Qol.m_GearSlots,
        &m_Qol.m_Coin,
        &m_Qol.m_Fishing,
        &m_Qol.m_ShowdownSelect,
    };
}

RandomizerMod::~RandomizerMod() {
    // First: the migration writes the settings through m_Core.
    StopMigration();
    // Unload removed them already; here too, before the members they use go.
    RemoveDetours();
    m_Qol.m_SupplierSites.SetExtension(nullptr);
}

void RandomizerMod::Unload() {
    StopMigration();
    RemoveDetours();
    load_fault::Uninstall();
    // The DLL can stay loaded after this (TimedObjectives::RemoveDetour), and its export would keep Freelancer
    // Essentials and Personalized Timers paused.
    fr::SetRandomizerActive(false);
}

void RandomizerMod::RemoveDetours() {
    m_Timed.RemoveDetour();

    if (m_Detoured) {
        Hooks::ZEvergreenCampaignManager_OnGenerate->RemoveDetoursWithContext(this);
        Hooks::ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory->RemoveDetoursWithContext(this);
        Hooks::ZActorInventoryHandler_StartItemStreamIn->RemoveDetoursWithContext(this);
        Hooks::ZCharacterSubcontrollerInventory_CreateItem->RemoveDetoursWithContext(this);
        m_Detoured = false;
    }

    if (m_HookedPartition) {
        Hooks::IPackageManager_SPartitionInfo_SPartitionInfo->RemoveDetoursWithContext(this);
        m_HookedPartition = false;
    }

    if (m_HookedActivate) {
        Hooks::ZEntityManager_ActivateEntity->RemoveDetoursWithContext(this);
        m_HookedActivate = false;
    }
}

void RandomizerMod::OnModOff() {
    // Off for this session (enabled takes effect at a restart): a loaded Freelancer Essentials or Personalized Timers
    // runs. [migration] is neither read nor written, and no copy notice shows.
    fr::SetRandomizerActive(false);

    // Full map variants off still removes the mod's packages: the way to uninstall them, with or without the rest of
    // the mod on.
    m_RandomizerConfig.fullMapVariants = m_Core.LoadBool("full_map_variants", true);

    if (!m_RandomizerConfig.fullMapVariants) {
        m_VariantPackage.Install(kVersion, false);
        m_VariantMenu.SetUnavailable(UnavailableVariantOptions(m_VariantPackage));
    }
}

void RandomizerMod::BeforeConfig() {
    Contained("migration", "the footsteps' own switch", [&] { KeepFootstepsOff(); });
}

void RandomizerMod::OnStart() {
    // On for this session: a loaded Freelancer Essentials or Personalized Timers pauses.
    fr::SetRandomizerActive(true);
    m_SessionOn.store(true);
    LoadMigrationNotice();

    // Before anything loads: a fault file the last session left goes into this log. Only a full variant's load is
    // watched, so with Full map variants off no exception handler is added.
    load_fault::Install(VariantPackage::BuiltIn() && m_RandomizerConfig.fullMapVariants);
    ResumeClientReqs();

    // The full variants' packages: built from the game's files and written (or, with Full map variants off, removed)
    // before the game creates its partitions; the partition detour only when one is installed. What can't come up is
    // fixed for the session from here on.
    m_Variants.SetVariantPackage(&m_VariantPackage);
    m_Variants.SetRepository(&m_Repo);
    m_VariantPackage.Install(kVersion, m_RandomizerConfig.fullMapVariants);
    m_VariantMenu.SetUnavailable(UnavailableVariantOptions(m_VariantPackage));

    if (m_VariantPackage.Installed()) {
        m_HookedPartition = true;
        Hooks::IPackageManager_SPartitionInfo_SPartitionInfo->AddDetour(
            this, &RandomizerMod::IPackageManager_SPartitionInfo_SPartitionInfo);
        Log("detour added (the full map variants' packages): IPackageManager_SPartitionInfo_SPartitionInfo");
    }

    // DetoursText names these.
    m_Detoured = true;
    Hooks::ZEvergreenCampaignManager_OnGenerate->AddDetour(this, &RandomizerMod::ZEvergreenCampaignManager_OnGenerate);
    Hooks::ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory->AddDetour(
        this, &RandomizerMod::ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory);
    Hooks::ZActorInventoryHandler_StartItemStreamIn->AddDetour(
        this, &RandomizerMod::ZActorInventoryHandler_StartItemStreamIn);
    Hooks::ZCharacterSubcontrollerInventory_CreateItem->AddDetour(
        this, &RandomizerMod::ZCharacterSubcontrollerInventory_CreateItem);

    m_Timed.SetChangeSource([this](const std::map<std::string, std::string>& p_Texts) {
        const fr::TimedRandom s_Random = fr::ReadTimedRandom(p_Texts);
        const int32_t s_Seed = m_NextMissionSeed.load();
        return fr::TimedChange {s_Random.on ? s_Random.amount : 0, s_Seed != 0 ? std::optional(s_Seed) : std::nullopt,
                                &fr::RollTimedOffset};
    });
    m_Timed.AddDetour();
}

void RandomizerMod::Wire() {
    m_Ownership.LoadState();

    // The packs this player is entitled to (crates offer none he is not; the hand-out keeps such ids out).
    Entitlements().Load();
    // The plan's client requirements go highest payout first: what the payout table shows at scene start.
    m_Loadout.SetClientReqPayouts([this] { return m_Merces.ClientReqPayouts(); });
    // Blend starts: the blend hold keeps the briefcase item back while the blend start's entry is under way.
    m_Loadout.SetBlendEntry([this] { return m_BlendStart.EntryInProgress(); });
    // The effective-value check's lines say what this mission wrote to each parameter.
    m_Effective.SetWrittenText([this](int32_t p_Param) { return WrittenText(p_Param); });
    // The crate spot lines (probe_roles) name the load's map variant.
    m_CrateGuns.SetVariantSource([this]() -> const AppliedVariant& { return m_Variants.Applied(); });

    m_Qol.Wire();
}

std::string_view RandomizerMod::DetoursText() const {
    return "ZEvergreenCampaignManager_OnGenerate, ZEntitySceneContext_LoadScene, "
           "ZEntitySceneContext_SetLoadingStage, ZEntitySceneContext_ClearScene, SignalOutputPin, "
           "ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory (map variants: Diana's briefing), "
           "ZActorInventoryHandler_StartItemStreamIn, ZCharacterSubcontrollerInventory_CreateItem (the random "
           "loadout), "
           "ZAchievementManagerSimple_OnEventSent";
}

const char* RandomizerMod::Icon() const {
    return ICON_MD_CASINO;
}

const char* RandomizerMod::StageNotReachedText() const {
    return "The mod was enabled after the game started, so it can't change missions yet. Restart the game to use it.";
}

void RandomizerMod::OnEngineInitialized() {
    Contained("migration", "the OnEngineInitialized check", [&] {
        // Whether the game is starting (assumption A5): a LoadScene came first (at a normal start the main menu can
        // load before OnEngineInitialized), or no scene is loaded yet. A Randomizer loaded from the SDK's mod list
        // mid-session gets OnEngineInitialized right after Init and finds a scene; it copies the other mods'
        // settings only at the next game start.
        const ZEntitySceneContext* s_Context = CurrentSceneContext();
        m_GameStart.OnEngineInitialized(s_Context && s_Context->m_pScene);
        Log("migration: OnEngineInitialized: {}",
            m_GameStart.LoadSceneCameFirst()
                ? "a scene load came first (the game is starting)"
                : (m_GameStart.Starting() ? "no scene loaded yet (the game is starting)"
                                          : "a scene is loaded (the mod was loaded after the game started)"));

        // On this session: at the first LoadScene when it comes later (BeforeLoad).
        if (!m_SessionOn.load() || m_GameStart.BothSeen())
            CheckOtherMods();
    });
}

void RandomizerMod::EnsureDetours() {
    // loot_amounts checks each amount it wrote (a money item's, or the bank vault's server rack's) at its input pins,
    // and writes it again if it changed; the prestige shuffle draws at Picker1's Pick input and counts its selectors'
    // picks. The map variants mute Diana's lines of their own story at each line's Trigger input.
    if (m_Qol.WantsInputPin() || m_RandomizerConfig.lootAmounts || m_Prestige.On() || m_RandomizerConfig.variants)
        m_Core.EnsureInputPin("loot_amounts / fishing_script / prestige_shuffle / log_prestige_cards / "
                              "arrange_meeting_fix / grant_* / variants");

    // crate_guns and the supplier steering watch offers: the activations under options.
    const bool s_Activate = m_RandomizerConfig.lootAmounts || m_CrateGuns.On() || m_StockSteer.On();

    if (s_Activate && !m_HookedActivate) {
        Hooks::ZEntityManager_ActivateEntity->AddDetour(this, &RandomizerMod::ZEntityManager_ActivateEntity);
        m_HookedActivate = true;
        Log("detour added for loot_amounts / crate_guns / supplier_steer / supplier_force_pick: "
            "ZEntityManager_ActivateEntity");
    }

    // footsteps_investigate / backup_guard: the helper's input pins.
    if (m_Investigations.Wanted())
        m_Core.EnsureInputPin("footsteps_investigate / backup_guard");
}

void RandomizerMod::BeforeLoad() {
    // First: every guard mod's footsteps are vanilla before any writes the next scene's. Normally restored at
    // the last ClearScene already.
    m_Footsteps.Restore("LoadScene");
    m_Variants.ClearOverlay();

    // Before OnEngineInitialized, a scene load means the game is starting, and OnEngineInitialized looks for the
    // other mods. After it, the first scene load does.
    m_GameStart.OnLoadScene();

    if (!m_MigrationStarted && m_GameStart.BothSeen())
        Contained("migration", "the first LoadScene check", [&] { CheckOtherMods(); });
}

// LoadScene, before the scene is recorded: FreelancerMod::Scene() is still the last scene.
void RandomizerMod::OnLoadBegin(const SSceneInitParameters& p_Parameters) {
    ResetMapState();

    const std::string s_Scene(p_Parameters.m_SceneResource.ToStringView());

    if (m_FirstSeeds.Find(m_Core.Scene()) && s_Scene != m_Core.Scene())
        LogTo(fr::topics::Missions, "different scene: forgetting the seed {} first started with", m_Core.Scene());

    m_FirstSeeds.ForgetOtherScenes(s_Scene);

    m_Sensors.OnLoadScene();
}

void RandomizerMod::OnSceneRecorded(ZEntitySceneContext* p_Context, const SSceneInitParameters& p_Parameters) {
    // Every scene's own additional bricks (before a variant appends any),
    // so a special assignment's can be copied into a variant. Read guarded (count included).
    const BrickList s_Bricks = ReadBricks(&p_Parameters.m_aAdditionalBrickResources);

    LogTo(fr::topics::Missions, "load scene {} (type \"{}\", {} additional bricks): {}", m_Core.Scene(), m_Core.Type(),
          s_Bricks.count, m_Core.IsMission() ? "Freelancer mission" : "not a Freelancer mission");

    if (s_Bricks.count > 0 || s_Bricks.fault) {
        std::string s_Text;

        for (const std::string& s_Path : s_Bricks.paths)
            s_Text += fmt::format("{}{} {:016X}", s_Text.empty() ? "" : ", ", s_Path,
                                  ZRuntimeResourceID::FromString(fr::BrickResourcePath(s_Path)).GetID());

        LogTo(fr::topics::Missions, "load scene bricks: {}{}{}", s_Text.empty() ? std::string("none") : s_Text,
              s_Bricks.paths.size() < s_Bricks.count
                  ? fmt::format(" ({} of {} read)", s_Bricks.paths.size(), s_Bricks.count)
                  : std::string(),
              s_Bricks.fault ? fmt::format(" (read stopped: {})", FaultText(s_Bricks.fault)) : std::string());
    }

    // Normally restored at the patched mission's ClearScene already.
    if (!m_EntityPatches.Empty() || !m_RepoPatches.Empty())
        RestorePatches(p_Context ? &p_Context->m_aLoadedBricks : nullptr, "before loading a new scene");

    UpdateSnapshot([](OverlaySnapshot& p_Snapshot) { p_Snapshot.readBack.clear(); });
}

void RandomizerMod::ChangeLoad(SSceneInitParameters& p_Parameters) {
    // Its own guard, as it runs after the load's. Scene and type come
    // from the parameters (the scene may be stale after a throw); the seed only
    // when it was resolved for this scene.
    try {
        const std::string s_Scene(p_Parameters.m_SceneResource.ToStringView());
        m_Variants.OnLoadScene(p_Parameters, s_Scene,
                               fr::IsFreelancerMission(p_Parameters.m_Type.ToStringView(), s_Scene),
                               s_Scene == m_Core.Scene() ? m_SceneSeed : std::nullopt, m_RandomizerConfig);
    }
    catch (const std::exception& e) {
        LogError("LoadScene variants failed: {}", e.what());
    }
    catch (...) {
        LogError("LoadScene variants failed: unknown exception");
    }
}

void RandomizerMod::PrepareLoad() {
    // The same mission again (only missions are remembered, until another scene loads): a restart that comes
    // with a LoadScene. Its seed is the one the mission first started with, which the live read may have
    // replaced since, so it says nothing about the rarities' campaign.
    const bool s_Restart = m_FirstSeeds.Find(m_Core.Scene()).has_value();

    // pro.repo is resident and the globaldata difficulty
    // entities are built from it later in this load, so it is written now,
    // before the original LoadScene runs.
    if (m_Core.IsMission())
        EarlyApply("LoadScene");

    // pro.repo too, before the scene is built: the picked campaign's
    // rarities in every Freelancer scene, vanilla elsewhere. A mission
    // whose seed is another campaign's (its pick was missed) rolls new
    // ones; the picked campaign's own seed is bound at the live read.
    if (m_Core.IsMission() && !s_Restart && m_SceneSeed && m_SceneSeed->source != fr::SeedSource::Fallback)
        OnRarityMission(m_SceneSeed->seed, m_SceneSeed->source == fr::SeedSource::Live, "LoadScene");

    // A mission's restart keeps the rarities it loaded with: the player's packed guns must not change.
    if (!s_Restart)
        m_SceneRaritySeed = m_Rarity.seed;
}

void RandomizerMod::PrepareRestart() {
    // Normally restored at ClearScene already.
    if (!m_Core.IsMission())
        m_Footsteps.Restore("load without LoadScene (not a mission)");

    if (!m_Core.IsMission() && (!m_EntityPatches.Empty() || !m_RepoPatches.Empty()))
        RestorePatches(nullptr, "load without LoadScene (not a mission)");

    if (m_Core.IsMission())
        EarlyApply("restart (eLoading_AssetsLoaded)");
}

// The restart, before the scene is recorded: the scene it loads, as FreelancerMod reads it (a swapped load's restart
// reloads the swapped scene: counted as the contract's, SceneOf.h).
void RandomizerMod::BeforeRestart(ZEntitySceneContext* p_Context) {
    const std::string s_Scene = SceneOf(p_Context);
    const std::string s_Type(p_Context->m_SceneInitParameters.m_Type.ToStringView());
    const bool s_IsMission = fr::IsFreelancerMission(s_Type, s_Scene);

    if (s_Scene != m_Core.Scene())
        m_FirstSeeds.ForgetOtherScenes(s_Scene);

    // As at LoadScene: a mission's restart keeps the rarities it loaded with.
    if (!s_IsMission || s_Scene != m_Core.Scene())
        m_SceneRaritySeed = m_Rarity.seed;
}

void RandomizerMod::OnStageEntered(ESceneLoadingStage p_Stage) {
    load_fault::SetStage(StageName(p_Stage));
}

void RandomizerMod::CheckLoadedScene(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    m_GuardWeapons.OnLoadingStage(p_Stage, p_Context);
}

void RandomizerMod::OnSceneStarted(ZEntitySceneContext* p_Context) {
    m_DialsWalkMs.reset();
    StartScene(p_Context);

    if (fr::IsFreelancerScene(m_Core.Type()) && !m_Core.IsMission())
        UpdateGearSlots("safehouse loaded");
}

// eLoading_ScenePlaying (FreelancerMod marks the safehouse playing first, and the status line after).
void RandomizerMod::OnScenePlaying(ZEntitySceneContext* p_Context) {
    if (fr::IsFreelancerScene(m_Core.Type()) && !m_Core.IsMission()) {
        // Which campaign the game loaded shows in its live seed, unless one was generated since.
        m_HeldCheck = {};
        m_HeldCheck.armed = m_Held && !m_GeneratedThisVisit;
        TickHeldCheck(0.0);
    }

    const size_t s_Written = CountWrites(m_Applied).first;

    if (m_SceneSeed && p_Context)
        CheckLateSeed(p_Context->m_aLoadedBricks, "scene playing");

    m_ReadBack = {};
    const size_t s_RepoWritten = m_RepoWrites.size() + m_Footsteps.Writes().size();
    m_ReadBack.readValues = s_Written > 0 || s_RepoWritten > 0;
    m_ReadBack.checkSeed = m_SceneSeed.has_value();
    m_ReadBack.armed = m_ReadBack.readValues || m_ReadBack.checkSeed;

    if (m_ReadBack.readValues) {
        LogTo(fr::topics::AiDifficulty,
              "scene playing: will read back {} written pro.repo entries and {} written entity values after 5 s "
              "and 60 s of play",
              s_RepoWritten, s_Written);
    }

    if (m_ReadBack.checkSeed)
        LogTo(fr::topics::Missions, "scene playing: will read the live seed again after 5 s and 60 s of play");

    // probe_effective_values: the first moment's readers. Not at scene start: no entities are spawned
    // while the scene is still loading.
    m_Effective.OnScenePlaying(p_Context, m_Core.IsMission());
}

// Missions log: the bricks the game loads for this scene, once per load (the list is complete once the scene is
// allocated).
void RandomizerMod::LogBricksWhenAllocated(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    try {
        if (p_Stage == ESceneLoadingStage::eLoading_SceneAllocated && p_Context)
            LogLoadedBricks(p_Context);
    }
    catch (const std::exception& e) {
        LogError("SetLoadingStage loaded bricks failed: {}", e.what());
    }
    catch (...) {
        LogError("SetLoadingStage loaded bricks failed: unknown exception");
    }
}

void RandomizerMod::StageMerces(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    try {
        m_Merces.OnStage(p_Context, p_Stage);

        // The scene start's combined stall: the dials walk and the merces table search.
        if (p_Stage == ESceneLoadingStage::eLoading_SceneStarted) {
            const std::optional<double> s_SearchMs = m_Merces.TakeSearchMs();

            if (m_DialsWalkMs || s_SearchMs) {
                const auto s_Text = [](const std::optional<double>& p_Ms) {
                    return p_Ms ? fmt::format("{:.1f} ms", *p_Ms) : std::string("not run");
                };

                LogTo(fr::topics::Missions, "scene start walks: dials {}, merces table search {}, together {:.1f} ms",
                      s_Text(m_DialsWalkMs), s_Text(s_SearchMs),
                      m_DialsWalkMs.value_or(0.0) + s_SearchMs.value_or(0.0));
            }

            m_DialsWalkMs.reset();
        }
    }
    catch (const std::exception& e) {
        LogError("SetLoadingStage merces failed: {}", e.what());
    }
    catch (...) {
        LogError("SetLoadingStage merces failed: unknown exception");
    }
}

void RandomizerMod::StageSensors(ZEntitySceneContext* p_Context, ESceneLoadingStage p_Stage) {
    // Guard senses: a Freelancer mission rolling AI dials (m_Mode is set by the load's early apply).
    try {
        SensorDials::Plan s_Plan;
        s_Plan.write = m_Core.IsMission() && m_Mode == fr::Mode::Dials && m_RandomizerConfig.sensorDials;
        s_Plan.seed = m_SceneSeed ? m_SceneSeed->seed : 0;
        s_Plan.scene = m_Core.Scene();
        s_Plan.roll = m_RandomizerConfig.roll;
        s_Plan.off = m_RandomizerConfig.sensorOff;

        if (m_Sensors.OnLoadingStage(p_Stage, p_Context, s_Plan))
            PublishSensors();
    }
    catch (const std::exception& e) {
        LogError("SetLoadingStage sensor dials failed: {}", e.what());
    }
    catch (...) {
        LogError("SetLoadingStage sensor dials failed: unknown exception");
    }
}

void RandomizerMod::BeforeClear() {
    // Also during a pending load (the engine clearing the old scene after LoadScene): its footsteps are written
    // after this, or at its scene start.
    m_Footsteps.Restore("scene clear");
    m_FootstepsApplied = false;
    // Here too, not only in the clear list: an exception in another feature's clear skips the rest of that list.
    m_ClientReqs.RestoreBooks("scene clear");
    m_GeneratedThisVisit = false;
    m_HeldCheck = {};
}

void RandomizerMod::ClearDifficulty(const SceneClear& p_Clear) {
    // A clear after LoadScene (the engine normally clears the old scene
    // first). LoadScene restored the old scene's values already;
    // any entity value still recorded is restored and forgotten. pro.repo
    // stays written for the pending load. The overlay keeps "Loading...".
    if (p_Clear.loadPending) {
        try {
            if (!m_EntityPatches.Empty()) {
                LogTo(fr::topics::AiDifficulty, "clear during a pending load: restoring {} entity dial values",
                      m_EntityPatches.Size());
                RestoreEntityPatches(p_Clear.context ? &p_Clear.context->m_aLoadedBricks : nullptr);
            }
        }
        catch (const std::exception& e) {
            LogError("ClearScene: restoring entity dials failed: {}", e.what());
        }
        catch (...) {
            LogError("ClearScene: restoring entity dials failed: unknown exception");
        }

        // Whatever was restored or not, these rows referred to entities of the cleared scene.
        if (!m_Applied.empty()) {
            m_Applied.clear();
            PublishRows();
        }

        return;
    }

    // A failed restore must not skip the state reset below.
    try {
        if (!m_EntityPatches.Empty() || !m_RepoPatches.Empty())
            RestorePatches(p_Clear.context ? &p_Clear.context->m_aLoadedBricks : nullptr, "scene clear");
    }
    catch (const std::exception& e) {
        LogError("ClearScene: restoring patches failed: {}", e.what());
    }
    catch (...) {
        LogError("ClearScene: restoring patches failed: unknown exception");
    }

    // The first-start seed is kept even on a full unload: RestartLevel may
    // fully unload before the same scene's LoadScene, and LoadScene of a
    // different scene forgets it (ForgetOtherScenes).
    ResetMapState();
    m_GuardWeapons.OnSceneClear();
}

void RandomizerMod::FrameChecks(double p_Dt) {
    TickHeldCheck(p_Dt);

    if (!m_ReadBack.armed)
        return;

    m_ReadBack.elapsed += p_Dt;

    const auto s_Check = [this](const char* p_Label) {
        if (m_ReadBack.checkSeed) {
            if (const ZEntitySceneContext* s_Context = CurrentSceneContext())
                CheckLateSeed(s_Context->m_aLoadedBricks, p_Label);
        }

        if (m_ReadBack.readValues)
            ReadBack(p_Label);
    };

    if (!m_ReadBack.did5 && m_ReadBack.elapsed >= 5.0) {
        m_ReadBack.did5 = true;
        s_Check("5 s");
    }

    if (!m_ReadBack.did60 && m_ReadBack.elapsed >= 60.0) {
        m_ReadBack.did60 = true;
        m_ReadBack.armed = false;
        s_Check("60 s");
    }
}

std::string_view RandomizerMod::OnFrameFailed() {
    m_ReadBack.armed = false;
    return "; read-back stopped";
}

void RandomizerMod::RestoreDifficulty(const char* p_When) {
    // Every other value still patched. Restoring pro.repo needs no bricks; entity restores need
    // the current scene's bricks to find the entities again.
    try {
        if (!m_EntityPatches.Empty() || !m_RepoPatches.Empty()) {
            ZEntitySceneContext* s_Context = CurrentSceneContext();
            RestorePatches(s_Context ? &s_Context->m_aLoadedBricks : nullptr, p_When);
            Log("{}: {} entity values and {} pro.repo values still patched after the restore", p_When,
                m_EntityPatches.Size(), m_RepoPatches.Size());
        }
    }
    catch (const std::exception& e) {
        LogError("{}: restore failed: {}", p_When, e.what());
    }
    catch (...) {
        LogError("{}: restore failed: unknown exception", p_When);
    }
}

// Render thread: the Status tab below the disclaimer, while the mod is on. Sections as in the Settings tab: headings
// that never fold, in the order a player checks them (this mission, what the mod rolled, the money, then the mod's own
// bookkeeping); the only fold-outs are the groups inside (each objective's payout, the common objectives).
void RandomizerMod::DrawStatusTab(const ModOverlaySnapshot& p_Core) {
    OverlaySnapshot s_Snapshot;
    {
        std::lock_guard s_Lock(m_SnapshotMutex);
        s_Snapshot = m_Snapshot;
    }

    StatusHeading("This mission");

    if (!p_Core.status.empty())
        WrappedTextAvail(p_Core.status);

    if (!p_Core.scene.empty()) {
        WrappedTextAvail(p_Core.isMission ? "Freelancer mission: yes" : "Freelancer mission: no");
        m_Variants.DrawOverlay();

        if (const std::string s_Limit = m_Timed.StatusText(); !s_Limit.empty())
            WrappedTextAvail(s_Limit);

        if (s_Snapshot.seed)
            WrappedTextAvail(fmt::format("Syndicate seed: {}", s_Snapshot.seed->seed));

        if (s_Snapshot.lateSeed)
            WrappedTextAvail(fmt::format("New syndicate seed: {} (used from the next mission)", *s_Snapshot.lateSeed));
    }

    DrawStatusDials(s_Snapshot);

    StatusHeading("Payouts & objectives");

    if (!m_Merces.HasOverlay() && !m_ClientReqs.HasOverlay())
        StatusNone("Nothing yet: payouts show in a Freelancer mission, the common objectives in the "
                   "safehouse.");

    m_Merces.DrawOverlay();
    m_ClientReqs.DrawOverlay();

    if (p_Core.scene.empty())
        return;

    // The mod's own bookkeeping, last.
    StatusHeading("Troubleshooting");
    WrappedTextAvail(fmt::format("Level: {}", p_Core.scene));

    // A full variant loads its own level in place of this one.
    if (const auto s_Alias = CurrentSceneAlias(); s_Alias && s_Alias->logical == p_Core.scene)
        WrappedTextAvail(fmt::format("Loaded as: {} ({})", s_Alias->actual, s_Alias->name));

    if (!s_Snapshot.mode.empty())
        WrappedTextAvail(fmt::format("Mode: {}", s_Snapshot.mode));

    if (!s_Snapshot.appliedAt.empty())
        WrappedTextAvail(fmt::format("Changes made at: {}", s_Snapshot.appliedAt));

    if (!s_Snapshot.readBack.empty())
        WrappedTextAvail(s_Snapshot.readBack);

    if (!s_Snapshot.repoSummary.empty())
        WrappedTextAvail(s_Snapshot.repoSummary);

    if (!s_Snapshot.entityCheck.empty())
        WrappedTextAvail(s_Snapshot.entityCheck);

    if (!s_Snapshot.sensorSummary.empty())
        WrappedTextAvail(s_Snapshot.sensorSummary);

    if (s_Snapshot.seed)
        WrappedTextAvail(fmt::format("Seed source: {}", fr::SeedSourceName(s_Snapshot.seed->source)));

    WrappedTextAvail(fmt::format("AI difficulty objects found: {}; copies changed: {} ({} values)", s_Snapshot.found,
                                 s_Snapshot.valuesWritten, s_Snapshot.rows ? s_Snapshot.rows->size() : size_t {0}));
}

void RandomizerMod::DrawModOffStatus() {
    if (m_EssentialsCanRun.load())
        WrappedTextAvail("Freelancer Essentials is installed. It can run while Freelancer Randomizer is off. To use "
                         "Freelancer Randomizer instead, turn on Mod enabled and restart the game. Freelancer "
                         "Randomizer then copies your Essentials settings, and Freelancer Essentials pauses.");
}

// Render thread: the Settings tab's notes above the settings.
void RandomizerMod::DrawSettingsNotes() {
    // Full variants that can't be picked: one note per reason, nothing to tap (a mod update fixes the
    // ones the game's files can't build; the log says what is in the way of the others).
    const auto s_AnyIs = [&](fr::FullAvailability p_Why) {
        return std::any_of(fr::FullVariants().begin(), fr::FullVariants().end(), [&](const fr::FullVariant* p_Full) {
            return !p_Full->option.empty() && m_VariantPackage.Availability(*p_Full) == p_Why;
        });
    };

    if (s_AnyIs(fr::FullAvailability::NotBuildable)) {
        WrappedTextAvail("Some map variants don't work with your version of the game yet; they're marked "
                         "(unavailable) under Maps > Map variants.");
        ImGui::Separator();
    }

    if (s_AnyIs(fr::FullAvailability::NotInstalled)) {
        WrappedTextAvail("Some map variants couldn't be installed (the log says why); they're marked "
                         "(unavailable) under Maps > Map variants.");
        ImGui::Separator();
    }

    // A full variant turned off by a load that did not finish: one tap
    // tries it again at its next load.
    for (const fr::FullVariant* s_Full : fr::FullVariants()) {
        if (!m_VariantPackage.TurnedOff(*s_Full))
            continue;

        ImGui::PushID(s_Full->key.data(), s_Full->key.data() + s_Full->key.size());

        const std::string s_Note(fr::FullTurnedOffNote(*s_Full));
        WrappedTextAvail(s_Note);

        const std::string s_Label = fmt::format(ICON_MD_REPLAY " Try {} again", s_Full->display);

        if (ImGui::Button(s_Label.c_str()) && m_RearmDebounce.Accept(ImGui::GetTime()))
            m_VariantPackage.Rearm(*s_Full);

        ImGui::PopID();
        ImGui::Separator();
    }
}

void RandomizerMod::DrawNotices() {
    m_BackupNotice.Draw(m_Investigations);

    PickMigrationCard();
    const bool s_Visible = m_MigrationCard.Visible(ImGui::GetTime());

    // For the paused mods, whose update cards wait until these are over (FrRandomizerCardsDone).
    fr::SessionCards s_Cards;
    s_Cards.shown = m_SessionOn.load();
    s_Cards.editionCardPicked = m_MigrationCardPicked;
    s_Cards.editionCardVisible = s_Visible;
    m_Core.UpdateCardState(s_Cards);
    fr::SetRandomizerCardsDone(fr::SessionCardsDone(s_Cards));

    if (!s_Visible)
        return;

    const MigrationText s_Text = MigrationNoticeLook(ReadMigrationNotice());
    DrawNoticeCard(ImGui::ColorConvertFloat4ToU32(*s_Text.color), s_Text.icon, s_Text.title,
                   "Press ~ and open Freelancer Randomizer to read more.");
}

// The migration notice at the window's top while it is unseen, until "Got it".
void RandomizerMod::DrawWindowTop() {
    // Off this session: no copy notice (an unseen one shows again in a session where the Randomizer is on).
    if (!m_SessionOn.load())
        return;

    const fr::MigrationNoticeState s_State = ReadMigrationNotice();

    if (s_State.notice == fr::MigrationNotice::None || s_State.seen)
        return;

    const MigrationText s_Text = MigrationNoticeLook(s_State);

    ImGui::PushID("fr-migration");
    Callout(*s_Text.color, [&](float p_Width) {
        CalloutHeading(*s_Text.color, s_Text.icon, s_Text.title, p_Width);
        WrappedText(s_Text.body, p_Width);

        if (ImGui::Button(ICON_MD_CHECK " Got it") && m_GotItDebounce.Accept(ImGui::GetTime())) {
            Contained("migration", "saving the notice as seen", [&] {
                std::lock_guard s_Write(m_NoticeWriteMutex);
                {
                    std::lock_guard s_Lock(m_NoticeMutex);

                    // The migration posted another since this was drawn: that one hasn't been seen.
                    if (m_Notice != s_State)
                        return;

                    m_Notice.seen = true;
                }
                m_Core.SetSettingBool(kMigration, "notice_seen", true);
                Log("migration: notice \"{}\" seen (Got it)", fr::MigrationNoticeKey(s_State.notice));
            });
            m_MigrationCard.Hide();
        }
    });
    ImGui::PopID();
    ImGui::Separator();
}

bool RandomizerMod::WantsNoticeCard() {
    PickMigrationCard();

    // Not picked at a safehouse visit: the migration is still at work and may have a notice to show first.
    if (!m_MigrationCardPicked)
        return m_MigrationBusy.load();

    return m_MigrationCard.Visible(ImGui::GetTime());
}

void RandomizerMod::PickMigrationCard() {
    // Off this session: no card (as DrawWindowTop shows no callout).
    if (m_MigrationCardPicked || !m_SessionOn.load() || !m_Core.CardScenePlaying() || m_MigrationBusy.load())
        return;

    // Once per session, at the first safehouse visit.
    m_MigrationCardPicked = true;
    const fr::MigrationNoticeState s_State = ReadMigrationNotice();

    if (s_State.notice == fr::MigrationNotice::None || s_State.seen)
        return;

    m_MigrationCard.Post();
    Log("migration: safehouse notice: {}", fr::MigrationNoticeKey(s_State.notice));
}

void RandomizerMod::LoadMigrationNotice() {
    const fr::MigrationNoticeState s_State =
        fr::LoadedMigrationNotice(m_Core.GetSetting(kMigration, "notice", "").ToStringView(),
                                  m_Core.GetSettingBool(kMigration, "notice_seen", false),
                                  m_Core.GetSetting(kMigration, "notice_mods", "").ToStringView(),
                                  m_Core.GetSetting(kMigration, "notice_off", "").ToStringView());

    if (s_State.notice != fr::MigrationNotice::None)
        Log("migration: notice \"{}\"{}", fr::MigrationNoticeKey(s_State.notice),
            s_State.seen ? ", seen" : ", not seen yet");

    std::lock_guard s_Lock(m_NoticeMutex);
    m_Notice = s_State;
}

fr::MigrationNoticeState RandomizerMod::ReadMigrationNotice() {
    std::lock_guard s_Lock(m_NoticeMutex);
    return m_Notice;
}

void RandomizerMod::WriteMigrationNotice(const fr::MigrationNoticeState& p_State) {
    const std::string s_Mods = fr::NoticeModsText(p_State.mods);
    const std::string s_Off = fr::NoticeModsText(p_State.switchedOff);
    const auto s_WriteMods = [this](std::string_view p_Key, const std::string& p_Text) {
        if (!p_Text.empty())
            m_Core.SetSetting(kMigration, p_Key, p_Text);
        else if (m_Core.HasSetting(kMigration, p_Key))
            m_Core.RemoveSetting(kMigration, p_Key);
    };
    s_WriteMods("notice_mods", s_Mods);
    s_WriteMods("notice_off", s_Off);

    m_Core.SetSetting(kMigration, "notice", std::string(fr::MigrationNoticeKey(p_State.notice)));
    m_Core.SetSettingBool(kMigration, "notice_seen", p_State.seen);
    Log("migration: [{}] notice = {}, notice_seen = {}{}{}", kMigration, fr::MigrationNoticeKey(p_State.notice),
        p_State.seen, s_Mods.empty() ? std::string() : ", notice_mods = " + s_Mods,
        s_Off.empty() ? std::string() : ", notice_off = " + s_Off);
}

void RandomizerMod::SettleNotice(StartRun& p_Run) {
    const fr::MigrationNoticeState s_New = fr::StartNotice(p_Run.results);
    const bool s_Post = s_New.notice != fr::MigrationNotice::None;

    if (s_Post && s_New == p_Run.posted)
        return;

    p_Run.posted = s_New;
    std::lock_guard s_Write(m_NoticeWriteMutex);
    fr::MigrationNoticeState s_After;
    bool s_Changed = false;
    {
        std::lock_guard s_Lock(m_NoticeMutex);
        s_After = fr::NextMigrationNotice(m_Notice, p_Run.results);
        s_Changed = s_After != m_Notice;
        m_Notice = s_After;
    }

    if (s_Post || s_Changed)
        WriteMigrationNotice(s_After);
}

void RandomizerMod::StopMigration() {
    m_MigrationThread.request_stop();

    if (m_MigrationThread.joinable())
        m_MigrationThread.join();
}

void RandomizerMod::StartMigrationWork(StartWork p_Work) {
    // Once per session, on its own thread: no file I/O on the game thread.
    m_MigrationStarted = true;
    m_MigrationBusy.store(true);

    const bool s_Started = Contained("migration", "starting the worker", [&] {
        m_MigrationThread = std::jthread([this, s_Work = std::move(p_Work)](std::stop_token p_Stop) {
            Contained("migration", "the settings copies", [&] { RunStartWork(s_Work, p_Stop); });
            m_MigrationBusy.store(false);
        });
    });

    if (!s_Started)
        m_MigrationBusy.store(false);
}

void RandomizerMod::CheckOtherMods() {
    const PeerModule s_Peer = FindPeer(fr::Edition::Essentials);
    const std::string s_Path = s_Peer.loaded ? fr::LogPathText(s_Peer.path) : std::string();

    if (!m_SessionOn.load()) {
        // Off this session: [migration] is neither read nor written. Its export answers false, so a loaded
        // Essentials can run, and the Status tab says how to switch.
        if (s_Peer.loaded) {
            m_EssentialsCanRun.store(true);
            m_Core.SuppressUpdateCard(); // Essentials may draw one (Timers' waits a turn instead)
            Log("migration: Freelancer Essentials is loaded ({}) and can run; Freelancer Randomizer is off this "
                "session, so it copies nothing",
                s_Path);
        }
        else {
            Log("migration: Freelancer Essentials is not loaded; Freelancer Randomizer is off this session");
        }

        return;
    }

    if (m_MigrationStarted)
        return;

    StartWork s_Work;
    s_Work.starting = m_GameStart.Starting();
    s_Work.essentialsLoaded = s_Peer.loaded;

    if (!s_Peer.loaded) {
        Log("migration: Freelancer Essentials is not loaded; checking whether it is still installed");
    }
    else if (!s_Work.starting) {
        Log("migration: Freelancer Essentials is loaded ({}); the mod was loaded after the game started, so its "
            "settings are copied at the next game start",
            s_Path);
    }
    else if (s_Peer.path.empty()) {
        Log("migration: Freelancer Essentials is loaded, but its file couldn't be found; not copying its settings");
    }
    else {
        Log("migration: Freelancer Essentials is loaded ({}); copying the settings changed since the last copy",
            s_Path);
        s_Work.essentialsDll = s_Peer.path;
    }

    for (const fr::Edition s_Edition : {fr::Edition::Backup, fr::Edition::Footsteps, fr::Edition::Timers}) {
        const PeerModule s_Small = FindPeer(s_Edition);
        StartWork::Peer s_Peer {s_Edition, s_Small.loaded, {}};

        // Loaded: the settings file beside its DLL. Not loaded: the one in the mods folder, if any.
        if (s_Small.loaded && !s_Small.path.empty())
            s_Peer.ini = SettingsFileBeside(s_Small.path, s_Edition);
        else if (!s_Small.loaded)
            s_Peer.ini = ModDirectory() / std::filesystem::path(fr::SettingsFilePath(s_Edition)).filename();

        Log("migration: {} is {}{}", fr::EditionOf(s_Edition).displayName,
            s_Small.loaded ? fmt::format("loaded ({})", fr::LogPathText(s_Small.path)) : std::string("not loaded"),
            s_Work.starting ? "" : "; the mod was loaded after the game started, so its settings are not checked now");
        s_Work.smallMods.push_back(std::move(s_Peer));
    }

    StartMigrationWork(std::move(s_Work));
}

void RandomizerMod::RunStartWork(const StartWork& p_Work, const std::stop_token& p_Stop) {
    StartRun s_Run;

    Contained("migration", "the Freelancer Essentials check", [&] {
        if (!p_Work.essentialsLoaded)
            CheckEssentialsUninstalled(s_Run, p_Stop);
        else if (!p_Work.essentialsDll.empty())
            CopyEssentials(p_Work.essentialsDll, s_Run, p_Stop);
    });

    if (!p_Work.starting)
        return;

    bool s_Done = true;

    for (const StartWork::Peer& s_Peer : p_Work.smallMods) {
        if (p_Stop.stop_requested())
            return;

        s_Done &= Contained("migration", fr::EditionOf(s_Peer.edition).displayName,
                            [&] { CopySmallMod(s_Peer, s_Run, p_Stop); });
    }

    if (p_Stop.stop_requested())
        return;

    s_Run.results.smallDone = s_Done;
    SettleNotice(s_Run);

    // One notice a start: a small mod's result that a more important one hid is said here only.
    const auto s_LogHidden = [&](const std::vector<fr::Edition>& p_Mods, fr::MigrationNotice p_Notice) {
        if (!p_Mods.empty() && s_Run.posted.notice != p_Notice)
            Log("migration: no notice says \"{}\" for {}: \"{}\" is shown instead (one notice a start)",
                fr::MigrationNoticeKey(p_Notice), fr::NoticeModsText(p_Mods),
                fr::MigrationNoticeKey(s_Run.posted.notice));
    };
    s_LogHidden(s_Run.results.smallUnread, fr::MigrationNotice::CouldNotReadSmall);
    s_LogHidden(s_Run.results.smallCopied, fr::MigrationNotice::CopiedSmall);
}

void RandomizerMod::CheckEssentialsUninstalled(StartRun& p_Run, const std::stop_token& p_Stop) {
    // Only an uninstall deletes the snapshot: the DLL gone from disk, not merely not loaded.
    const std::string s_Name = std::string(fr::EditionOf(fr::Edition::Essentials).modName) + ".dll";

    if (fr::DllOnDisk(ModDirectory(), s_Name)) {
        Log("migration: {} is still in the mods folder (turned off in the SDK's mod list, or it loads later); the "
            "snapshot of its settings stays",
            s_Name);
        return;
    }

    if (!p_Stop.stop_requested())
        ForgetEssentials(p_Run);
}

void RandomizerMod::ForgetEssentials(StartRun& p_Run) {
    int s_Removed = 0;
    const auto s_Remove = [&](const std::string& p_Key) {
        if (m_Core.HasSetting(kMigration, p_Key)) {
            m_Core.RemoveSetting(kMigration, p_Key);
            ++s_Removed;
        }
    };

    for (const fr::SettingInfo* s_Info : fr::CopyableSettings())
        s_Remove(fr::SnapshotKey(s_Info->key));

    p_Run.results.essentials = fr::CopyOutcome::EssentialsGone;
    {
        std::lock_guard s_Write(m_NoticeWriteMutex);
        bool s_Essentials = false;
        {
            std::lock_guard s_Lock(m_NoticeMutex);
            s_Essentials = fr::IsEssentialsNotice(m_Notice.notice);
            m_Notice = fr::NextMigrationNotice(m_Notice, p_Run.results);
        }

        // Removed, not written empty. A small mod's notice stays.
        if (s_Essentials) {
            s_Remove("notice");
            s_Remove("notice_seen");
        }
    }

    if (s_Removed == 0)
        return;

    Log("migration: Freelancer Essentials is uninstalled (not in the mods folder); removed {} line(s) from [{}] (the "
        "snapshot of its settings and its notice)",
        s_Removed, kMigration);
}

bool RandomizerMod::WriteCopied(const std::vector<std::pair<std::string, std::string>>& p_Write,
                                std::string_view p_From, const std::stop_token& p_Stop) {
    for (const auto& [s_Key, s_Value] : p_Write) {
        if (p_Stop.stop_requested()) {
            Log("migration: stopped (the mod is unloading); the next game start copies again");
            return false;
        }

        // As the Settings tab's change would be: shown there at once, the updater's keys acted on at once, the
        // rest marked as waiting for the next scene load's re-read. m_SettingsMutex is held by this call alone.
        m_Core.WriteSettingOutsideTab(s_Key, s_Value);
        Log("migration: {} = \"{}\" (from {})", s_Key, s_Value, p_From);
    }

    Log("migration: {} setting(s) copied from {} ({})", p_Write.size(), p_From, fr::CopiedSettingsTiming(p_Write));
    return true;
}

void RandomizerMod::CopyEssentials(const std::filesystem::path& p_Dll, StartRun& p_Run, const std::stop_token& p_Stop) {
    const std::filesystem::path s_Ini = SettingsFileBeside(p_Dll, fr::Edition::Essentials);
    const fr::SharedFileRead s_Read = fr::ReadSharedFile(s_Ini);
    const auto s_Settle = [&](fr::CopyOutcome p_Outcome) {
        p_Run.results.essentials = p_Outcome;
        SettleNotice(p_Run);
    };

    // 1. Read.
    if (s_Read.missing) {
        Log("migration: Freelancer Essentials has no settings file ({}); nothing to copy", fr::LogPathText(s_Ini));
        s_Settle(fr::CopyOutcome::NothingToCopy);
        return;
    }

    if (!s_Read.ok) {
        Log("migration: couldn't read Freelancer Essentials' settings ({}); nothing is copied, and the next game start "
            "tries again",
            fr::LogPathText(s_Ini));
        s_Settle(fr::CopyOutcome::CouldNotRead);
        return;
    }

    // 2. Plan: against the Essentials values seen at the last copy (a row with no line counts as its default).
    fr::SettingsSnapshot s_Snapshot;

    for (const fr::SettingInfo* s_Info : fr::CopyableSettings()) {
        const std::string s_Key = fr::SnapshotKey(s_Info->key);

        if (m_Core.HasSetting(kMigration, s_Key))
            s_Snapshot[std::string(s_Info->key)] = std::string(m_Core.GetSetting(kMigration, s_Key, "").ToStringView());
    }

    const fr::SettingsCopyPlan s_Plan = fr::PlanSettingsCopy(s_Read.bytes, s_Snapshot);

    if (!s_Plan.unknown.empty())
        Log("migration: not copied, unknown to this version (from a newer Freelancer Essentials): {}",
            JoinKeys(s_Plan.unknown));

    if (!s_Plan.invalid.empty())
        Log("migration: not copied, values this version can't read (it keeps its own): {}", JoinKeys(s_Plan.invalid));

    if (!s_Plan.essentialsOn) {
        Log("migration: Freelancer Essentials' Mod enabled is off; not copying");
        s_Settle(fr::CopyOutcome::NothingToCopy);
        return;
    }

    if (s_Plan.write.empty()) {
        Log("migration: no Freelancer Essentials setting changed since the last copy");
        s_Settle(fr::CopyOutcome::NothingToCopy);
    }
    else {
        // 3. Copy.
        if (!WriteCopied(s_Plan.write, "Freelancer Essentials", p_Stop))
            return;

        // 4. Notice.
        s_Settle(fr::CopyOutcome::Copied);
    }

    // 5. Snapshot, last: a copy cut short before it copies the same values again at the next start. Every present
    // row gets a line, copied or not, and only lines that change are written.
    if (s_Plan.snapshotWrite.empty())
        return;

    for (const auto& [s_Key, s_Value] : s_Plan.snapshotWrite)
        m_Core.SetSetting(kMigration, s_Key, s_Value);

    Log("migration: [{}] snapshot updated ({} line(s))", kMigration, s_Plan.snapshotWrite.size());
}

void RandomizerMod::CopySmallMod(const StartWork::Peer& p_Peer, StartRun& p_Run, const std::stop_token& p_Stop) {
    const std::string_view s_Name = fr::EditionOf(p_Peer.edition).displayName;
    const std::string_view s_Flag = fr::CopiedFlagKey(p_Peer.edition);

    // 1. Read.
    const fr::SharedFileRead s_Read = p_Peer.ini.empty() ? fr::SharedFileRead {} : ReadSettledFile(p_Peer.ini);

    if (!s_Read.ok && !s_Read.missing) {
        Log("migration: couldn't read {}'s settings ({}); nothing is copied, and the next game start tries again",
            s_Name, p_Peer.ini.empty() ? std::string("its DLL's file couldn't be found") : fr::LogPathText(p_Peer.ini));
        p_Run.results.smallUnread.push_back(p_Peer.edition);
        SettleNotice(p_Run);
        return;
    }

    // No settings file: nothing to copy, ever, so its snapshot and an earlier release's flag go. A reinstall starts
    // afresh.
    if (s_Read.missing) {
        int s_Removed = 0;

        for (const std::string& s_Key : fr::SmallCopyLines(p_Peer.edition)) {
            if (m_Core.HasSetting(kMigration, s_Key)) {
                m_Core.RemoveSetting(kMigration, s_Key);
                ++s_Removed;
            }
        }

        Log("migration: {}: no settings file ({}); {}", s_Name, fr::LogPathText(p_Peer.ini),
            s_Removed > 0 ? fmt::format("forgot its snapshot ({} line(s) removed from [{}])", s_Removed, kMigration)
                          : std::string("nothing to copy"));
        return;
    }

    // 2. Plan: against the values seen at the last copy (a row with no line counts as its default). An earlier
    // release's flag (its one copy) seeds the rows with no line instead.
    fr::SettingsSnapshot s_Snapshot;

    for (const fr::SettingInfo* s_Info : fr::SmallCopyableSettings(p_Peer.edition)) {
        const std::string s_Key = fr::SmallSnapshotKey(p_Peer.edition, s_Info->key);

        if (m_Core.HasSetting(kMigration, s_Key))
            s_Snapshot[std::string(s_Info->key)] = std::string(m_Core.GetSetting(kMigration, s_Key, "").ToStringView());
    }

    // No flag key: no release ever set one for this mod.
    const bool s_CopiedBefore = !s_Flag.empty() && m_Core.GetSettingBool(kMigration, s_Flag, false);
    const fr::SettingLookup s_Randomizer = [this](std::string_view p_Key) {
        return std::string(m_Core.GetSetting(kSettings, p_Key, "").ToStringView());
    };
    const fr::SmallCopyPlan s_Plan =
        fr::PlanSmallCopy(p_Peer.edition, s_Read.bytes, s_Snapshot, s_CopiedBefore, p_Peer.loaded, s_Randomizer);

    if (!s_Plan.invalid.empty())
        Log("migration: {}: not copied, values this version can't read (it keeps its own): {}", s_Name,
            JoinKeys(s_Plan.invalid));

    const char* const s_State = !p_Peer.loaded ? "not loaded" : (s_Plan.modOn ? "on" : "off (Mod enabled)");

    if (!s_Plan.copies) {
        Log("migration: {} is on: it keeps its own settings; not copied", s_Name);
    }
    else if (s_Plan.write.empty()) {
        Log("migration: {} is {}: no setting changed since the last copy", s_Name, s_State);
    }
    else {
        // 3. Copy.
        Log("migration: {} is {}: copying {} setting(s) into Freelancer Randomizer", s_Name, s_State,
            s_Plan.write.size());

        if (!WriteCopied(s_Plan.write, s_Name, p_Stop))
            return;

        // 4. Notice. The Randomizer's own switch is never copied, so the notice says when it is off.
        p_Run.results.smallCopied.push_back(p_Peer.edition);
        const std::string_view s_Switch = fr::RandomizerSwitchOf(p_Peer.edition);
        const fr::SettingInfo* s_Info = fr::FindSetting(s_Switch);

        if (s_Info && !m_Core.GetSettingBool(kSettings, s_Switch, s_Info->def == "true")) {
            p_Run.results.smallOff.push_back(p_Peer.edition);
            Log("migration: {}: {} is off in Freelancer Randomizer and stays off", s_Name, s_Switch);
        }

        SettleNotice(p_Run);
    }

    // 5. Snapshot, last: a copy cut short before it copies the same values again at the next start. Every present row
    // gets a line, copied or not, and only lines that change are written.
    if (!s_Plan.snapshotWrite.empty()) {
        for (const auto& [s_Key, s_Value] : s_Plan.snapshotWrite)
            m_Core.SetSetting(kMigration, s_Key, s_Value);

        Log("migration: [{}] {} snapshot updated ({} line(s){})", kMigration, s_Name, s_Plan.snapshotWrite.size(),
            s_CopiedBefore ? ", seeded: an earlier version copied these once" : "");
    }

    // 6. The earlier release's flag, once its snapshot lines are written.
    if (s_Plan.dropFlag && m_Core.HasSetting(kMigration, s_Flag)) {
        m_Core.RemoveSetting(kMigration, s_Flag);
        Log("migration: [{}] {} removed: the snapshot replaces it", kMigration, s_Flag);
    }
}

void RandomizerMod::KeepFootstepsOff() {
    constexpr std::string_view kDoneKey = "footsteps_own_switch";

    if (m_Core.HasSetting(kMigration, kDoneKey))
        return;

    const std::optional<bool> s_Dials = m_Core.HasSetting(kSettings, "dials")
                                            ? std::optional(m_Core.GetSettingBool(kSettings, "dials", true))
                                            : std::nullopt;

    if (fr::ShouldTurnFootstepsOff(m_Core.ExistingInstall(), s_Dials)) {
        m_Core.SetSettingBool(kSettings, "footsteps", false);
        Log("migration: footsteps = false: dials (Random AI difficulty) is off, which kept them off before they had "
            "their own switch");
    }

    m_Core.SetSettingBool(kMigration, kDoneKey, true);
}

// The SDK keeps plugin settings in Retail/mods/freelancerrandomizer.ini (FreelancerMod reads the shared keys first).
// Absent keys are written back with their defaults so the player can find them.
void RandomizerMod::LoadConfig() {
    // First: some of the config lines below print these values.
    m_Qol.LoadConfig();
    LoadTimedConfig(m_Core);

    m_RandomizerConfig.dials = m_Core.LoadBool("dials", true);
    m_RandomizerConfig.guardWeapons = m_Core.LoadBool("guard_weapons", true);
    m_RandomizerConfig.variants = m_Core.LoadBool("variants", true);
    m_RandomizerConfig.fullMapVariants = m_Core.LoadBool("full_map_variants", true);

    // One chance per option.
    const std::pair<const fr::VariantOption*, int32_t> s_Chances[] = {
        {&fr::kTheSource, m_Core.LoadInt("variant_chance_the_source", fr::kTheSource.defaultChance)},
        {&fr::kPatientZero, m_Core.LoadInt("variant_chance_patient_zero", fr::kPatientZero.defaultChance)},
        {&fr::kSnowFestival, m_Core.LoadInt("variant_chance_snow_festival", fr::kSnowFestival.defaultChance)},
        {&fr::kReflection, m_Core.LoadInt("variant_chance_reflection", fr::kReflection.defaultChance)},
        {&fr::kTodEbolaNight, m_Core.LoadInt("variant_chance_tod_ebola_night", fr::kTodEbolaNight.defaultChance)},
        {&fr::kLandslide, m_Core.LoadInt("variant_chance_landslide", fr::kLandslide.defaultChance)},
        {&fr::kLightingCopperhead,
         m_Core.LoadInt("variant_chance_lighting_copperhead", fr::kLightingCopperhead.defaultChance)},
        {&fr::kHolidayHoarders, m_Core.LoadInt("variant_chance_holiday_hoarders", fr::kHolidayHoarders.defaultChance)},
        {&fr::kHerbalistParty, m_Core.LoadInt("variant_chance_herbalist_party", fr::kHerbalistParty.defaultChance)},
        {&fr::kTheRage, m_Core.LoadInt("variant_chance_the_rage", fr::kTheRage.defaultChance)},
        {&fr::kHarbinger, m_Core.LoadInt("variant_chance_harbinger", fr::kHarbinger.defaultChance)},
        {&fr::kProcurers, m_Core.LoadInt("variant_chance_procurers", fr::kProcurers.defaultChance)},
        {&fr::kCollector, m_Core.LoadInt("variant_chance_collector", fr::kCollector.defaultChance)},
        {&fr::kTheDrop, m_Core.LoadInt("variant_chance_the_drop", fr::kTheDrop.defaultChance)},
        {&fr::kLiability, m_Core.LoadInt("variant_chance_liability", fr::kLiability.defaultChance)},
        {&fr::kSerialKiller, m_Core.LoadInt("variant_chance_serial_killer", fr::kSerialKiller.defaultChance)},
        {&fr::kHeartbreaker, m_Core.LoadInt("variant_chance_heartbreaker", fr::kHeartbreaker.defaultChance)},
        {&fr::kIconoclast, m_Core.LoadInt("variant_chance_iconoclast", fr::kIconoclast.defaultChance)},
        {&fr::kAppraiser, m_Core.LoadInt("variant_chance_appraiser", fr::kAppraiser.defaultChance)},
        {&fr::kStowaway, m_Core.LoadInt("variant_chance_stowaway", fr::kStowaway.defaultChance)},
        {&fr::kRevolutionary, m_Core.LoadInt("variant_chance_revolutionary", fr::kRevolutionary.defaultChance)},
        {&fr::kGardenShow, m_Core.LoadInt("variant_chance_garden_show", fr::kGardenShow.defaultChance)},
        {&fr::kTheForger, m_Core.LoadInt("variant_chance_the_forger", fr::kTheForger.defaultChance)},
        {&fr::kTheSensation, m_Core.LoadInt("variant_chance_the_sensation", fr::kTheSensation.defaultChance)},
        {&fr::kTheBlackHat, m_Core.LoadInt("variant_chance_the_black_hat", fr::kTheBlackHat.defaultChance)},
        {&fr::kThePharmacist, m_Core.LoadInt("variant_chance_the_pharmacist", fr::kThePharmacist.defaultChance)},
        {&fr::kThePaparazzo, m_Core.LoadInt("variant_chance_the_paparazzo", fr::kThePaparazzo.defaultChance)},
        {&fr::kTheChef, m_Core.LoadInt("variant_chance_the_chef", fr::kTheChef.defaultChance)},
        {&fr::kTheBroker, m_Core.LoadInt("variant_chance_the_broker", fr::kTheBroker.defaultChance)},
        {&fr::kTheIdentityThief,
         m_Core.LoadInt("variant_chance_the_identity_thief", fr::kTheIdentityThief.defaultChance)},
        {&fr::kTheBlackmailer, m_Core.LoadInt("variant_chance_the_blackmailer", fr::kTheBlackmailer.defaultChance)},
        {&fr::kTheDirector, m_Core.LoadInt("variant_chance_the_director", fr::kTheDirector.defaultChance)},
        {&fr::kTheCongressman, m_Core.LoadInt("variant_chance_the_congressman", fr::kTheCongressman.defaultChance)},
        {&fr::kTheGuru, m_Core.LoadInt("variant_chance_the_guru", fr::kTheGuru.defaultChance)},
        {&fr::kThePrince, m_Core.LoadInt("variant_chance_the_prince", fr::kThePrince.defaultChance)},
        {&fr::kTheTwin, m_Core.LoadInt("variant_chance_the_twin", fr::kTheTwin.defaultChance)},
        {&fr::kTheWildcard, m_Core.LoadInt("variant_chance_the_wildcard", fr::kTheWildcard.defaultChance)},
        {&fr::kTheDeceivers, m_Core.LoadInt("variant_chance_the_deceivers", fr::kTheDeceivers.defaultChance)},
        {&fr::kTheEnforcer, m_Core.LoadInt("variant_chance_the_enforcer", fr::kTheEnforcer.defaultChance)},
        {&fr::kTheBadBoy, m_Core.LoadInt("variant_chance_the_bad_boy", fr::kTheBadBoy.defaultChance)},
        {&fr::kTheFixer, m_Core.LoadInt("variant_chance_the_fixer", fr::kTheFixer.defaultChance)},
        {&fr::kTheGunrunner, m_Core.LoadInt("variant_chance_the_gunrunner", fr::kTheGunrunner.defaultChance)},
        {&fr::kTheAngelOfDeath,
         m_Core.LoadInt("variant_chance_the_angel_of_death", fr::kTheAngelOfDeath.defaultChance)},
        {&fr::kTheExtractor, m_Core.LoadInt("variant_chance_the_extractor", fr::kTheExtractor.defaultChance)},
        {&fr::kTheEntertainer, m_Core.LoadInt("variant_chance_the_entertainer", fr::kTheEntertainer.defaultChance)},
        {&fr::kTheWarlord, m_Core.LoadInt("variant_chance_the_warlord", fr::kTheWarlord.defaultChance)},
        {&fr::kTheFoodCritic, m_Core.LoadInt("variant_chance_the_food_critic", fr::kTheFoodCritic.defaultChance)},
        {&fr::kTheExDictator, m_Core.LoadInt("variant_chance_the_ex_dictator", fr::kTheExDictator.defaultChance)},
        {&fr::kTheVeteran, m_Core.LoadInt("variant_chance_the_veteran", fr::kTheVeteran.defaultChance)},
        {&fr::kTheBookkeeper, m_Core.LoadInt("variant_chance_the_bookkeeper", fr::kTheBookkeeper.defaultChance)},
        {&fr::kTheChameleon, m_Core.LoadInt("variant_chance_the_chameleon", fr::kTheChameleon.defaultChance)},
        {&fr::kTheMercenary, m_Core.LoadInt("variant_chance_the_mercenary", fr::kTheMercenary.defaultChance)},
        {&fr::kTheSurgeons, m_Core.LoadInt("variant_chance_the_surgeons", fr::kTheSurgeons.defaultChance)},
        {&fr::kTheFugitive, m_Core.LoadInt("variant_chance_the_fugitive", fr::kTheFugitive.defaultChance)},
        {&fr::kTheController, m_Core.LoadInt("variant_chance_the_controller", fr::kTheController.defaultChance)},
        {&fr::kTheAscensionist, m_Core.LoadInt("variant_chance_the_ascensionist", fr::kTheAscensionist.defaultChance)},
        {&fr::kTheUndying, m_Core.LoadInt("variant_chance_the_undying", fr::kTheUndying.defaultChance)},
        {&fr::kTheUndyingReturns,
         m_Core.LoadInt("variant_chance_the_undying_returns", fr::kTheUndyingReturns.defaultChance)},
        {&fr::kTheBanker, m_Core.LoadInt("variant_chance_the_banker", fr::kTheBanker.defaultChance)},
        {&fr::kTheInfiltrator, m_Core.LoadInt("variant_chance_the_infiltrator", fr::kTheInfiltrator.defaultChance)},
        {&fr::kTheWizard, m_Core.LoadInt("variant_chance_the_wizard", fr::kTheWizard.defaultChance)},
        {&fr::kTheSplitter, m_Core.LoadInt("variant_chance_the_splitter", fr::kTheSplitter.defaultChance)},
        {&fr::kIllusionsOfGrandeur,
         m_Core.LoadInt("variant_chance_illusions_of_grandeur", fr::kIllusionsOfGrandeur.defaultChance)},
        {&fr::kABitterPill, m_Core.LoadInt("variant_chance_a_bitter_pill", fr::kABitterPill.defaultChance)},
        {&fr::kEmbraceOfTheSerpent,
         m_Core.LoadInt("variant_chance_embrace_of_the_serpent", fr::kEmbraceOfTheSerpent.defaultChance)},
        {&fr::kASilverTongue, m_Core.LoadInt("variant_chance_a_silver_tongue", fr::kASilverTongue.defaultChance)},
        {&fr::kGluttony, m_Core.LoadInt("variant_chance_gluttony", fr::kGluttony.defaultChance)},
        {&fr::kEnvy, m_Core.LoadInt("variant_chance_envy", fr::kEnvy.defaultChance)},
        {&fr::kLust, m_Core.LoadInt("variant_chance_lust", fr::kLust.defaultChance)},
        {&fr::kSloth, m_Core.LoadInt("variant_chance_sloth", fr::kSloth.defaultChance)},
        {&fr::kTheMutiny, m_Core.LoadInt("variant_chance_the_mutiny", fr::kTheMutiny.defaultChance)},
    };
    static_assert(std::size(s_Chances) == fr::kVariantOptionCount);
    std::string s_ChanceText;

    for (const auto& [s_Option, s_Percent] : s_Chances) {
        fr::SetChance(m_RandomizerConfig.variantChances, *s_Option, s_Percent);
        s_ChanceText += fmt::format("{}{} {}%", s_ChanceText.empty() ? "" : ", ", s_Option->name, s_Percent);
    }

    fr::LogTopic& s_SafeSpotTopic = fr::topics::SafeSpots;
    const bool s_LogSafeSpots = m_Core.LoadBool(s_SafeSpotTopic.Key(), fr::LogTopic::kOnByDefault);
    s_SafeSpotTopic.Set(s_LogSafeSpots);
    m_SafeSpots.Configure(s_LogSafeSpots);
    Log("config: log_safe_spots {}", s_LogSafeSpots);
    m_RandomizerConfig.lootAmounts = m_Core.LoadBool("loot_amounts", true);
    LoadLootBounds(fr::MoneyKind::Vault, m_Core.LoadInt("loot_amount_vault_min", 4000),
                   m_Core.LoadInt("loot_amount_vault_max", 25000));
    LoadLootBounds(fr::MoneyKind::Safe, m_Core.LoadInt("loot_amount_safe_min", 1500),
                   m_Core.LoadInt("loot_amount_safe_max", 10000));
    LoadLootBounds(fr::MoneyKind::Crate, m_Core.LoadInt("loot_amount_crate_min", 250),
                   m_Core.LoadInt("loot_amount_crate_max", 5000));
    LoadLootBounds(fr::MoneyKind::Mule, m_Core.LoadInt("loot_amount_mule_min", 250),
                   m_Core.LoadInt("loot_amount_mule_max", 3500));
    m_MoneyItems.Configure(m_RandomizerConfig.lootAmounts, m_RandomizerConfig.lootBounds);
    Log("config: loot_amounts {} (vault {}-{}, safe {}-{}, crate {}-{}, mule {}-{})", m_RandomizerConfig.lootAmounts,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Vault)].min,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Vault)].max,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Safe)].min,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Safe)].max,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Crate)].min,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Crate)].max,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Mule)].min,
        m_RandomizerConfig.lootBounds[static_cast<size_t>(fr::MoneyKind::Mule)].max);
    m_RandomizerConfig.crateGuns.on = m_Core.LoadBool("crate_guns", true);
    m_RandomizerConfig.crateGuns.poolChance = m_Core.LoadPercent("crate_gun_chance", fr::CrateGunsConfig {}.poolChance);
    m_RandomizerConfig.crateGuns.gunShare = m_Core.LoadPercent("crate_guns_share", fr::CrateGunsConfig {}.gunShare);
    m_RandomizerConfig.crateGuns.rarityMult[0] =
        m_Core.LoadDouble("crate_guns_mult_common", fr::CrateGunsConfig {}.rarityMult[0]);
    m_RandomizerConfig.crateGuns.rarityMult[1] =
        m_Core.LoadDouble("crate_guns_mult_rare", fr::CrateGunsConfig {}.rarityMult[1]);
    m_RandomizerConfig.crateGuns.rarityMult[2] =
        m_Core.LoadDouble("crate_guns_mult_epic", fr::CrateGunsConfig {}.rarityMult[2]);
    m_RandomizerConfig.crateGuns.rarityMult[3] =
        m_Core.LoadDouble("crate_guns_mult_legendary", fr::CrateGunsConfig {}.rarityMult[3]);
    m_RandomizerConfig.crateItems.on = m_Core.LoadBool("crate_items", true);
    m_RandomizerConfig.crateItems.toolsChance =
        m_Core.LoadPercent("crate_all_tools_chance", fr::CrateItemsConfig {}.toolsChance);
    m_RandomizerConfig.crateItems.mercesChance =
        m_Core.LoadPercent("crate_merces_chance", fr::CrateItemsConfig {}.mercesChance);
    m_RandomizerConfig.crateItems.unloaded = m_Core.LoadBool("crate_items_unloaded", fr::CrateItemsConfig {}.unloaded);
    m_RandomizerConfig.crateItems.evenBoxes = m_Core.LoadBool("crate_even_boxes", fr::CrateItemsConfig {}.evenBoxes);
    m_RandomizerConfig.crateItems.levelItems = m_Core.LoadBool("crate_level_items", fr::CrateItemsConfig {}.levelItems);
    m_CrateGuns.Configure(m_RandomizerConfig.crateItems, m_RandomizerConfig.crateGuns,
                          [this] { return m_Ownership.OwnedItemIds(); });
    Log("config: crate_items {} (unloaded {}, even boxes {}, level items {}), crate_guns {}",
        m_RandomizerConfig.crateItems.on, m_RandomizerConfig.crateItems.unloaded,
        m_RandomizerConfig.crateItems.evenBoxes, m_RandomizerConfig.crateItems.levelItems,
        m_RandomizerConfig.crateGuns.on);
    m_RandomizerConfig.supplierSteer = m_Core.LoadBool("supplier_steer", true);
    m_RandomizerConfig.supplierSteerGear = m_Core.LoadBool("supplier_steer_gear", true);
    m_RandomizerConfig.supplierForcePick = m_Core.LoadBool("supplier_force_pick", true);
    m_StockSteer.Configure(m_RandomizerConfig.supplierSteer, m_RandomizerConfig.supplierSteerGear,
                           m_RandomizerConfig.supplierForcePick);
    // The steering, the force pick and the zone work from the supplier walk: any of them runs it in missions.
    m_SupplierWalk.SetSteer(&m_StockSteer);
    Log("config: supplier_steer {}, supplier_steer_gear {}, supplier_force_pick {}, supplier_small_zone {}",
        m_RandomizerConfig.supplierSteer, m_RandomizerConfig.supplierSteerGear, m_RandomizerConfig.supplierForcePick,
        m_Qol.m_Config.supplierSmallZone);
    m_RandomizerConfig.targetPool = m_Core.LoadBool("target_pool", true);
    m_RandomizerConfig.targetPoolSwapMin = m_Core.LoadPercent("target_pool_swap_min", fr::kDefaultTargetPoolSwapMin);
    m_RandomizerConfig.targetPoolSwapMax = m_Core.LoadPercent("target_pool_swap_max", fr::kDefaultTargetPoolSwapMax);
    m_RandomizerConfig.targetPoolAnyGuard = m_Core.LoadBool("target_pool_any_guard", fr::kDefaultTargetPoolAnyGuard);
    m_TargetPool.Configure(m_RandomizerConfig.targetPool, m_RandomizerConfig.targetPoolSwapMin,
                           m_RandomizerConfig.targetPoolSwapMax, m_RandomizerConfig.targetPoolAnyGuard);
    Log("config: target_pool {}, target_pool_swap_min {}, target_pool_swap_max {}, target_pool_any_guard {}",
        m_RandomizerConfig.targetPool, fr::PercentText(m_RandomizerConfig.targetPoolSwapMin),
        fr::PercentText(m_RandomizerConfig.targetPoolSwapMax), m_RandomizerConfig.targetPoolAnyGuard);
    m_RandomizerConfig.enforcers = m_Core.LoadBool("enforcers", true);
    m_RandomizerConfig.enforcersShareMin = m_Core.LoadPercent("enforcers_share_min", fr::kDefaultEnforcerShareMin);
    m_RandomizerConfig.enforcersShareMax = m_Core.LoadPercent("enforcers_share_max", fr::kDefaultEnforcerShareMax);
    m_RandomizerConfig.enforcersAnyBrick = m_Core.LoadBool("enforcers_any_brick", fr::kDefaultEnforcerAnyBrick);
    m_RandomizerConfig.enforcersIncludeTargets =
        m_Core.LoadBool("enforcers_include_targets", fr::kDefaultEnforcerIncludeTargets);
    m_RandomizerConfig.enforcersIncludeLate =
        m_Core.LoadBool("enforcers_include_late", fr::kDefaultEnforcerIncludeLate);
    m_RandomizerConfig.enforcersIncludeSentries =
        m_Core.LoadBool("enforcers_include_sentries", fr::kDefaultEnforcerIncludeSentries);
    m_Enforcers.Configure(m_RandomizerConfig.enforcers, m_RandomizerConfig.enforcersShareMin,
                          m_RandomizerConfig.enforcersShareMax, m_RandomizerConfig.enforcersAnyBrick,
                          {m_RandomizerConfig.enforcersIncludeTargets, m_RandomizerConfig.enforcersIncludeLate,
                           m_RandomizerConfig.enforcersIncludeSentries});
    Log("config: enforcers {}, enforcers_share_min {}, enforcers_share_max {}, enforcers_any_brick {}, "
        "enforcers_include_targets {}, enforcers_include_late {}, enforcers_include_sentries {}",
        m_RandomizerConfig.enforcers, fr::PercentText(m_RandomizerConfig.enforcersShareMin),
        fr::PercentText(m_RandomizerConfig.enforcersShareMax), m_RandomizerConfig.enforcersAnyBrick,
        m_RandomizerConfig.enforcersIncludeTargets, m_RandomizerConfig.enforcersIncludeLate,
        m_RandomizerConfig.enforcersIncludeSentries);
    LoadDoorLocksConfig();

    LoadClientReqsConfig();
    LoadWeaponRarityConfig();
    LoadRandomLoadoutConfig();
    LoadGearSlotsConfig();
    LoadInvestigationConfig(m_Core, m_RandomizerConfig.investigations);
    LoadPrestigeShuffleConfig();
    LoadTimedRandomConfig();
    LoadPayoutConfig();
    LoadSensesConfig();
    // After LoadSensesConfig, which reads the footsteps switch.
    m_Investigations.Configure(
        fr::WithFootstepsSwitch(m_RandomizerConfig.investigations, m_RandomizerConfig.footsteps.on));

    const fr::RollConfig s_Defaults = fr::RandomizerConfig {}.roll;
    const fr::RollConfig s_Loaded {
        m_Core.LoadDouble("dials_sigma", s_Defaults.sigma),
        m_Core.LoadDouble("dials_lean", s_Defaults.lean),
        m_Core.LoadDouble("dials_min", s_Defaults.clampMin),
        m_Core.LoadDouble("dials_max", s_Defaults.clampMax),
    };
    m_RandomizerConfig.roll = fr::SanitizeRollConfig(s_Loaded, s_Defaults);

    if (!m_Core.HasSetting(kSettings, "dials_off"))
        m_Core.SetSetting(kSettings, "dials_off", "");

    const ZString s_Off = m_Core.GetSetting(kSettings, "dials_off", "");
    std::vector<std::string> s_Unknown;
    m_RandomizerConfig.off = fr::ParseOffList(s_Off.ToStringView(), s_Unknown);

    for (const auto& s_Name : s_Unknown)
        Log("settings: unknown parameter \"{}\" in dials_off; ignored", s_Name);

    std::string s_OffNames;

    for (const int32_t s_Param : m_RandomizerConfig.off)
        s_OffNames += fmt::format("{}{}", s_OffNames.empty() ? "" : ", ", fr::ParamName(s_Param));

    if (!m_Core.HasSetting(kSettings, "variant_force"))
        m_Core.SetSetting(kSettings, "variant_force", "");

    const ZString s_Force = m_Core.GetSetting(kSettings, "variant_force", "");
    const auto s_ForceName = fr::ParseVariantForce(s_Force.ToStringView());
    m_RandomizerConfig.variantForce = s_ForceName.value_or("");

    if (!s_ForceName) {
        Log("settings: variant_force = \"{}\" is not one of {}; ignored", s_Force.ToStringView(),
            fr::VariantForceNames());
    }

    Log("config: enabled true, dials {}, guard_weapons {}, variants {}, full_map_variants {}, variant chances [{}], "
        "variant_force \"{}\", dials_sigma {}, dials_lean {}, dials_min {}, dials_max {}, dials_off [{}]",
        m_RandomizerConfig.dials, m_RandomizerConfig.guardWeapons, m_RandomizerConfig.variants,
        m_RandomizerConfig.fullMapVariants, s_ChanceText, m_RandomizerConfig.variantForce,
        m_RandomizerConfig.roll.sigma, m_RandomizerConfig.roll.lean, m_RandomizerConfig.roll.clampMin,
        m_RandomizerConfig.roll.clampMax, s_OffNames);

    // The log file's switches (log_safe_spots is read above with its feature).
    m_Core.LoadLogSwitches();
    // Not a topic: the NPC movement recorder and the variant and crate spot lines (probe_roles,
    // "Record NPC movement (for mapping new variants)").
    m_RandomizerConfig.probeRoles = m_Core.LoadBool("probe_roles", false);
    m_RolesProbe.Configure(m_RandomizerConfig.probeRoles);
    m_Variants.SetSpotReports(m_RandomizerConfig.probeRoles);
    m_CrateGuns.SetCrateSpots(m_RandomizerConfig.probeRoles);
    // Not a topic either: the effective-value check (it spawns the game's difficulty readers).
    m_RandomizerConfig.probeEffectiveValues = m_Core.LoadBool("probe_effective_values", false);
    m_Effective.Configure(m_RandomizerConfig.probeEffectiveValues);
    // Not a topic either: the blend start probe (it moves a hero spawn and blends 47 in; BlendStart.h).
    m_RandomizerConfig.probeBlendStart = m_Core.LoadBool("probe_blend_start", false);
    // Not a topic either: the spawn probe (it starts 47 at the scene's next hero spawn; BlendStart.h).
    m_RandomizerConfig.probeHeroSpawn = m_Core.LoadBool("probe_hero_spawn", false);
    // Starting locations: blend starts (BlendStart.h, randomizer/core/BlendStartPlan.h).
    m_RandomizerConfig.evenStartingLocations = m_Core.LoadBool("even_starting_locations", true);
    m_RandomizerConfig.blendStarts = m_Core.LoadBool("blend_starts", true);
    m_RandomizerConfig.blendStartChance = m_Core.LoadPercent("blend_start_chance", 0.35);
    m_BlendStart.Configure(m_RandomizerConfig.probeBlendStart, m_RandomizerConfig.probeHeroSpawn,
                           fr::BlendStartSettingsOf(m_RandomizerConfig));
    LogTo(fr::topics::Missions,
          "blend start: config: even_starting_locations {}, blend_starts {}, blend_start_chance {}%",
          m_RandomizerConfig.evenStartingLocations, m_RandomizerConfig.blendStarts,
          std::lround(fr::FractionToPercent(m_RandomizerConfig.blendStartChance)));

    Log("config: log switches off: [{}]; probe_roles {}, probe_effective_values {}, probe_blend_start {}, "
        "probe_hero_spawn {}",
        fr::LogTopicsOff(fr::BuiltSettings().topicsToShow), m_RandomizerConfig.probeRoles,
        m_RandomizerConfig.probeEffectiveValues, m_RandomizerConfig.probeBlendStart, m_RandomizerConfig.probeHeroSpawn);
}

// One kind's loot_amount_<kind>_min / _max into m_RandomizerConfig.lootBounds: rounded
// to the amount step and swapped when min > max (logged). Both are in the
// settable range already, as their rows are.
void RandomizerMod::LoadLootBounds(fr::MoneyKind p_Kind, int32_t p_Min, int32_t p_Max) {
    const fr::LootBoundsFix s_Fix = fr::SanitizeLootAmountBounds(p_Min, p_Max);
    m_RandomizerConfig.lootBounds[static_cast<size_t>(p_Kind)] = s_Fix.bounds;

    if (!s_Fix.rounded && !s_Fix.swapped)
        return;

    std::string s_Why;
    const auto s_Add = [&s_Why](const std::string& p_Part) { s_Why += (s_Why.empty() ? "" : "; ") + p_Part; };

    if (s_Fix.rounded)
        s_Add(fmt::format("each a multiple of {}", fr::kLootAmountStep));

    if (s_Fix.swapped)
        s_Add("the least was above the most: swapped");

    Log("settings: loot_amount_{0}_min {1} / loot_amount_{0}_max {2} used as {3} / {4} ({5})",
        fr::LootAmountKey(p_Kind), p_Min, p_Max, s_Fix.bounds.min, s_Fix.bounds.max, s_Why);
}

void RandomizerMod::ClearTooLongExclude(std::string_view p_Key, std::string_view p_Saved, std::set<int32_t>& p_Ids,
                                        const std::set<int32_t>* p_PrestigeExclude) {
    const fr::SettingInfo* const s_Info = fr::FindSetting(p_Key);

    if (!s_Info || !fr::SettingListMustClear(fr::BuiltSettings(), *s_Info, p_Ids, p_PrestigeExclude))
        return;

    Log("settings: {} \"{}\" leaves too few to pick from; list cleared and saved, so everything is allowed", p_Key,
        p_Saved);
    p_Ids.clear();
    m_Core.SetSetting(kSettings, p_Key, "");
}

// client_reqs (the client requirements shuffle) and its settings.
void RandomizerMod::LoadClientReqsConfig() {
    m_RandomizerConfig.clientReqs = m_Core.LoadBool("client_reqs", true);

    if (!m_Core.HasSetting(kSettings, "client_reqs_exclude"))
        m_Core.SetSetting(kSettings, "client_reqs_exclude", std::string(fr::kDefaultClientReqExclude));

    const ZString s_Exclude = m_Core.GetSetting(kSettings, "client_reqs_exclude", "");
    std::vector<std::string> s_Bad;
    m_RandomizerConfig.clientReqsExclude = fr::ParseClientReqIds(s_Exclude.ToStringView(), s_Bad);

    for (const auto& s_Entry : s_Bad)
        Log("settings: client_reqs_exclude entry \"{}\" is not a requirement id; ignored", s_Entry);

    ClearTooLongExclude("client_reqs_exclude", s_Exclude.ToStringView(), m_RandomizerConfig.clientReqsExclude);

    if (!m_Core.HasSetting(kSettings, "client_reqs_mode"))
        m_Core.SetSetting(kSettings, "client_reqs_mode", std::string(fr::ClientReqModeName(fr::kDefaultClientReqMode)));

    const ZString s_Mode = m_Core.GetSetting(kSettings, "client_reqs_mode", "");
    const std::optional<fr::ClientReqMode> s_ParsedMode = fr::ParseClientReqMode(s_Mode.ToStringView());
    m_RandomizerConfig.clientReqsMode = s_ParsedMode.value_or(fr::kDefaultClientReqMode);

    if (!s_ParsedMode)
        Log("settings: client_reqs_mode = \"{}\" is not campaign or mission; using {}", s_Mode.ToStringView(),
            fr::ClientReqModeName(fr::kDefaultClientReqMode));

    m_ClientReqs.Configure(
        {m_RandomizerConfig.clientReqs, m_RandomizerConfig.clientReqsMode, m_RandomizerConfig.clientReqsExclude});
}

void RandomizerMod::OnMenuSetting(const fr::SettingInfo& p_Info) {
    if (p_Info.applies == fr::SettingApplies::NextSyndicate)
        m_ClientReqsChanged.store(true);
}

bool RandomizerMod::ReloadClientReqs() noexcept {
    // Taken before the read: a change written after it is read next time.
    if (!m_ClientReqsChanged.exchange(false))
        return false;

    return Contained("client reqs", "reading the changed settings", [&] {
        const auto s_Lock = m_Core.LockSettings();
        const auto s_Exclude = [&] {
            return std::string(m_Core.GetSetting(kSettings, "client_reqs_exclude", "").ToStringView());
        };
        const std::string s_Before = s_Exclude();
        LoadClientReqsConfig();

        // Cleared by ClearTooLongExclude: a full reload republishes the Settings tab, this one shows it itself.
        if (const std::string s_After = s_Exclude(); s_After != s_Before)
            m_Core.WriteSettingOutsideTab("client_reqs_exclude", s_After);
    });
}

// weapon_rarity (the firearm rarity shuffle) and its settings.
void RandomizerMod::LoadWeaponRarityConfig() {
    m_RandomizerConfig.weaponRarity = m_Core.LoadBool("weapon_rarity", true);
    const double s_Min = m_Core.LoadPercent("weapon_rarity_keep_min", fr::kDefaultWeaponRarityKeepMin);
    const double s_Max = m_Core.LoadPercent("weapon_rarity_keep_max", fr::kDefaultWeaponRarityKeepMax);
    const fr::KeepRange s_Keep = fr::SanitizeKeepRange(s_Min, s_Max);

    if (s_Keep.min != s_Min || s_Keep.max != s_Max)
        Log("settings: weapon_rarity_keep_min {} / weapon_rarity_keep_max {} used as {} / {} (the smallest "
            "was above the largest: swapped)",
            fr::PercentText(s_Min), fr::PercentText(s_Max), fr::PercentText(s_Keep.min), fr::PercentText(s_Keep.max));

    m_RandomizerConfig.weaponRarityKeepMin = s_Keep.min;
    m_RandomizerConfig.weaponRarityKeepMax = s_Keep.max;
    m_RandomizerConfig.weaponRarityCapacity = m_Core.LoadBool("weapon_rarity_capacity", true);
    m_WeaponRarity.Configure(m_RandomizerConfig.weaponRarity, s_Keep, m_RandomizerConfig.weaponRarityCapacity);
    Log("config: weapon_rarity {}, weapon_rarity_keep_min {}, weapon_rarity_keep_max {}, weapon_rarity_capacity {}, "
        "concealable_mace {}",
        m_RandomizerConfig.weaponRarity, fr::PercentText(s_Keep.min), fr::PercentText(s_Keep.max),
        m_RandomizerConfig.weaponRarityCapacity, m_Qol.m_Config.concealableMace);
}

// random_loadout (the random loadout) and its settings.
void RandomizerMod::LoadRandomLoadoutConfig() {
    m_RandomizerConfig.randomLoadout = m_Core.LoadBool("random_loadout", true);
    // Not in the Settings tab: a troubleshooting value set by hand in the ini.
    double s_DelaySeconds = m_Core.ReadIniOnlyDouble("random_loadout_delay", 1.0);

    if (!(s_DelaySeconds >= 0.0 && s_DelaySeconds <= 60.0)) {
        Log("settings: random_loadout_delay = {} is outside 0..60 seconds; using 1", s_DelaySeconds);
        s_DelaySeconds = 1.0;
    }

    m_RandomizerConfig.randomLoadoutDelay = s_DelaySeconds;
    m_RandomizerConfig.randomLoadoutHolsterableOnly = m_Core.LoadBool("random_loadout_holsterable_only", false);
    m_RandomizerConfig.randomLoadoutLockpickFirst = m_Core.LoadBool("random_loadout_lockpick_first", true);
    m_RandomizerConfig.randomLoadoutObjectiveItems = m_Core.LoadBool("random_loadout_objective_items", true);
    m_Loadout.Configure(m_RandomizerConfig.randomLoadout, s_DelaySeconds,
                        !m_RandomizerConfig.randomLoadoutHolsterableOnly, m_RandomizerConfig.randomLoadoutLockpickFirst,
                        m_RandomizerConfig.randomLoadoutObjectiveItems);
    const double s_BriefcaseChance =
        m_Core.LoadPercent("random_loadout_briefcase_chance", fr::RandomizerConfig {}.randomLoadoutBriefcaseChance);
    m_RandomizerConfig.randomLoadoutBriefcaseChance = s_BriefcaseChance;

    const ZString s_BriefcaseExclude = m_Core.GetSetting(kSettings, "random_loadout_briefcase_exclude", "");
    std::vector<std::string> s_BadBriefcases;
    m_RandomizerConfig.randomLoadoutBriefcaseExclude =
        fr::ParseCaseModelIds(s_BriefcaseExclude.ToStringView(), s_BadBriefcases);

    for (const std::string& s_Entry : s_BadBriefcases)
        Log("settings: random_loadout_briefcase_exclude entry \"{}\" names no briefcase, bouquet or bag; ignored",
            s_Entry);

    ClearTooLongExclude("random_loadout_briefcase_exclude", s_BriefcaseExclude.ToStringView(),
                        m_RandomizerConfig.randomLoadoutBriefcaseExclude);
    const std::set<int32_t> s_BriefcasesOn = fr::CaseModelIdsOn(m_RandomizerConfig.randomLoadoutBriefcaseExclude);
    m_Loadout.ConfigureBriefcaseModels(s_BriefcaseChance, s_BriefcasesOn);
    Log("config: random_loadout {}, random_loadout_delay {}, random_loadout_holsterable_only {}, "
        "random_loadout_briefcase_chance {}%, "
        "random_loadout_briefcase_exclude \"{}\", random_loadout_lockpick_first {}, "
        "random_loadout_objective_items {}, "
        "pickup_notice {}, npc_item_labels {}, "
        "npc_item_labels_range {}, npc_item_labels_keys {}, probe_npc_item_labels_all {}, suspect_look_marks {}",
        m_RandomizerConfig.randomLoadout, s_DelaySeconds, m_RandomizerConfig.randomLoadoutHolsterableOnly,
        std::lround(fr::FractionToPercent(s_BriefcaseChance)),
        fr::FormatClientReqIds(m_RandomizerConfig.randomLoadoutBriefcaseExclude),
        m_RandomizerConfig.randomLoadoutLockpickFirst, m_RandomizerConfig.randomLoadoutObjectiveItems,
        m_Qol.m_Config.pickupNotice, m_Qol.m_Config.npcItemLabels, m_Qol.m_Config.npcItemLabelsRange,
        m_Qol.m_Config.npcItemLabelsKeys, m_Qol.m_Config.probeNpcItemLabelsAll, m_Qol.m_Config.suspectLookMarks);
}

// prestige_shuffle (the laptop's prestige cards drawn from the campaign seed)
// and its persisted pick state ([campaign] prestige_shuffle).
void RandomizerMod::LoadPrestigeShuffleConfig() {
    m_RandomizerConfig.prestigeShuffle = m_Core.LoadBool("prestige_shuffle", true);

    if (!m_Core.HasSetting(kSettings, "prestige_exclude"))
        m_Core.SetSetting(kSettings, "prestige_exclude", std::string(fr::kDefaultPrestigeExclude));

    const ZString s_Exclude = m_Core.GetSetting(kSettings, "prestige_exclude", "");
    std::vector<std::string> s_Bad;
    std::set<int32_t> s_Ids = fr::ParseClientReqIds(s_Exclude.ToStringView(), s_Bad);

    for (const auto& s_Entry : s_Bad)
        Log("settings: prestige_exclude entry \"{}\" is not an objective id; ignored", s_Entry);

    const auto s_Options = fr::PrestigeExcludeOptions();

    for (auto s_It = s_Ids.begin(); s_It != s_Ids.end();) {
        if (std::find(s_Options.begin(), s_Options.end(), *s_It) != s_Options.end()) {
            ++s_It;
            continue;
        }

        Log("settings: prestige_exclude entry {} is not a prestige objective the shuffle can draw; ignored",
            fr::PrestigeChoiceText(*s_It));
        s_It = s_Ids.erase(s_It);
    }

    // Before the showdown list, which counts what this one leaves for card A.
    ClearTooLongExclude("prestige_exclude", s_Exclude.ToStringView(), s_Ids);
    m_RandomizerConfig.prestigeExclude = s_Ids;
    m_RandomizerConfig.showdownPrestigeShuffle = m_Core.LoadBool("showdown_prestige_shuffle", true);

    if (!m_Core.HasSetting(kSettings, "showdown_prestige_exclude"))
        m_Core.SetSetting(kSettings, "showdown_prestige_exclude", std::string(fr::kDefaultShowdownPrestigeExclude));

    const ZString s_ShowdownExclude = m_Core.GetSetting(kSettings, "showdown_prestige_exclude", "");
    std::vector<std::string> s_ShowdownBad;
    std::set<int32_t> s_ShowdownIds = fr::ParseClientReqIds(s_ShowdownExclude.ToStringView(), s_ShowdownBad);

    for (const auto& s_Entry : s_ShowdownBad)
        Log("settings: showdown_prestige_exclude entry \"{}\" is not an objective id; ignored", s_Entry);

    const auto s_ShowdownOptions = fr::ShowdownPrestigeExcludeOptions();

    for (auto s_It = s_ShowdownIds.begin(); s_It != s_ShowdownIds.end();) {
        if (std::find(s_ShowdownOptions.begin(), s_ShowdownOptions.end(), *s_It) != s_ShowdownOptions.end()) {
            ++s_It;
            continue;
        }

        Log("settings: showdown_prestige_exclude entry {} is not a showdown objective the shuffle can draw; ignored",
            fr::PrestigeChoiceText(*s_It));
        s_It = s_ShowdownIds.erase(s_It);
    }

    ClearTooLongExclude("showdown_prestige_exclude", s_ShowdownExclude.ToStringView(), s_ShowdownIds,
                        &m_RandomizerConfig.prestigeExclude);
    m_RandomizerConfig.showdownPrestigeExclude = s_ShowdownIds;
    std::optional<fr::PrestigePickState> s_State;

    if (m_Core.HasSetting(kCampaign, "prestige_shuffle")) {
        const ZString s_Raw = m_Core.GetSetting(kCampaign, "prestige_shuffle", "");
        s_State = fr::ParsePrestigePickState(s_Raw.ToStringView());

        if (!s_State && !Trim(s_Raw.ToStringView()).empty())
            Log("prestige shuffle: persisted state \"{}\" is not \"<seed> <counter> <taken 0|1>\"; starting over",
                s_Raw.ToStringView());
    }

    std::optional<fr::PrestigeLastMission> s_LastMission;

    if (m_Core.HasSetting(kCampaign, "prestige_last_mission")) {
        const ZString s_Raw = m_Core.GetSetting(kCampaign, "prestige_last_mission", "");
        s_LastMission = fr::ParsePrestigeLastMission(s_Raw.ToStringView());

        if (!s_LastMission && !Trim(s_Raw.ToStringView()).empty())
            Log("prestige shuffle: persisted last mission \"{}\" is not \"<seed|-> <step> <mild|hot>\"; none recorded",
                s_Raw.ToStringView());
    }

    m_Prestige.Configure(
        m_RandomizerConfig.prestigeShuffle, m_RandomizerConfig.prestigeExclude,
        m_RandomizerConfig.showdownPrestigeShuffle, m_RandomizerConfig.showdownPrestigeExclude, s_State,
        // The safehouse's seed: generated this session > persisted (the live seed entity reads 0 until the scene
        // plays; a campaign it shows to be the held one is persisted then, ContinueHeldCampaign).
        [this]() { return SafehouseSeed(); },
        [this](const std::string& p_Text) { m_Core.SetSetting(kCampaign, "prestige_shuffle", p_Text); },
        [this]() { return m_Ownership.LiveInt("CPD_CampaignStep"); }, s_LastMission,
        [this](const std::string& p_Text) { m_Core.SetSetting(kCampaign, "prestige_last_mission", p_Text); });
    const auto s_Names = [](const std::set<int32_t>& p_Ids) {
        std::string s_Text;

        for (const int32_t s_Id : p_Ids)
            s_Text += fmt::format("{}{}", s_Text.empty() ? "" : ", ", fr::PrestigeChoiceText(s_Id));

        return s_Text;
    };

    Log("config: prestige_shuffle {} (pick state {}), prestige_exclude [{}], showdown_prestige_shuffle {} (last "
        "mission {}), showdown_prestige_exclude [{}], arrange_meeting_fix {}",
        m_RandomizerConfig.prestigeShuffle, s_State ? fr::FormatPrestigePickState(*s_State) : std::string("none"),
        s_Names(m_RandomizerConfig.prestigeExclude), m_RandomizerConfig.showdownPrestigeShuffle,
        s_LastMission ? fr::FormatPrestigeLastMission(*s_LastMission) : std::string("none"),
        s_Names(m_RandomizerConfig.showdownPrestigeExclude), m_Qol.m_Config.arrangeMeetingFix);
}

// timed_random (each mission's change to the timed objectives' limits) and its amount.
void RandomizerMod::LoadTimedRandomConfig() {
    const fr::TimedRandom s_Defaults;
    m_RandomizerConfig.timedRandom.on = m_Core.LoadBool("timed_random", s_Defaults.on);
    m_RandomizerConfig.timedRandom.amount = m_Core.LoadInt("timed_random_seconds", s_Defaults.amount);
    Log("config: timed_random {}, timed_random_seconds {}", m_RandomizerConfig.timedRandom.on,
        fr::FormatClock(m_RandomizerConfig.timedRandom.amount));
}

// door_locks (the door lock shuffle) and its settings.
void RandomizerMod::LoadDoorLocksConfig() {
    m_RandomizerConfig.doorLocks = m_Core.LoadBool("door_locks", true);
    m_RandomizerConfig.doorLocksShareMin = m_Core.LoadPercent("door_locks_share_min", fr::kDefaultDoorLockShareMin);
    m_RandomizerConfig.doorLocksShareMax = m_Core.LoadPercent("door_locks_share_max", fr::kDefaultDoorLockShareMax);
    m_DoorLocks.Configure(m_RandomizerConfig.doorLocks, m_RandomizerConfig.doorLocksShareMin,
                          m_RandomizerConfig.doorLocksShareMax);
    Log("config: door_locks {}, door_locks_share_min {}, door_locks_share_max {}", m_RandomizerConfig.doorLocks,
        fr::PercentText(m_RandomizerConfig.doorLocksShareMin), fr::PercentText(m_RandomizerConfig.doorLocksShareMax));
}

std::optional<int32_t> RandomizerMod::SafehouseSeed() {
    const fr::SeedResolution s_Seed = m_Core.IsMission() && m_SceneSeed
                                          ? *m_SceneSeed
                                          : fr::ResolveSeed(std::nullopt, m_GeneratedSeed, ReadPersistedSeed());

    if (s_Seed.source == fr::SeedSource::Fallback)
        return std::nullopt;

    return s_Seed.seed;
}

fr::SeedResolution RandomizerMod::SafehousePayoutSeed(std::optional<int32_t> p_Persisted) {
    return fr::ResolvePayoutSeed(m_PayoutCampaign, fr::ResolveSeed(std::nullopt, m_GeneratedSeed, p_Persisted));
}

// random_gear_slots (each campaign's own number of gear slots) and its settings.
void RandomizerMod::LoadGearSlotsConfig() {
    m_RandomizerConfig.randomGearSlots = m_Core.LoadBool("random_gear_slots", true);
    const int32_t s_Min = m_Core.LoadInt("random_gear_slots_min", fr::kDefaultGearSlotsFewest);
    const int32_t s_Max = m_Core.LoadInt("random_gear_slots_max", fr::kDefaultGearSlotsMost);
    const fr::GearSlotRange s_Range = fr::ClampGearSlotRange(s_Min, s_Max);

    if (s_Range.min != s_Min || s_Range.max != s_Max)
        Log("settings: random_gear_slots_min {} / random_gear_slots_max {} used as {} / {} (the most was below "
            "the fewest: raised to it)",
            s_Min, s_Max, s_Range.min, s_Range.max);

    m_RandomizerConfig.randomGearSlotsMin = s_Range.min;
    m_RandomizerConfig.randomGearSlotsMax = s_Range.max;
    m_Qol.m_GearSlots.Configure(m_RandomizerConfig.randomGearSlots);
    Log("config: random_gear_slots {}, random_gear_slots_min {}, random_gear_slots_max {}",
        m_RandomizerConfig.randomGearSlots, s_Range.min, s_Range.max);
}

void RandomizerMod::UpdateGearSlots(const char* p_Why) {
    // Off, no visit starts a hold (GearSlotTotal::Configure). Turned on, the next safehouse load comes here first.
    if (!m_RandomizerConfig.randomGearSlots)
        return;

    const fr::SeedResolution s_Seed = SafehousePayoutSeed(ReadPersistedSeed());

    if (s_Seed.source == fr::SeedSource::Fallback) {
        m_Qol.m_GearSlots.SetWanted(std::nullopt, "no campaign seed known");
        return;
    }

    const fr::GearSlotRange s_Range {m_RandomizerConfig.randomGearSlotsMin, m_RandomizerConfig.randomGearSlotsMax};
    m_Qol.m_GearSlots.SetWanted(fr::GearSlotsForSeed(s_Seed.seed, s_Range), p_Why);
}

// payouts (random per-objective scale) and its settings.
void RandomizerMod::LoadPayoutConfig() {
    m_RandomizerConfig.payouts = m_Core.LoadBool("payouts", true);
    const fr::PayoutScaleConfig s_Defaults = fr::RandomizerConfig {}.payoutScale;
    const fr::PayoutScaleConfig s_Loaded {
        m_Core.LoadDouble("payout_sigma", s_Defaults.sigma),
        m_Core.LoadDouble("payout_min", s_Defaults.min),
        m_Core.LoadDouble("payout_max", s_Defaults.max),
        m_Core.LoadDouble("payout_lean", s_Defaults.lean),
        m_Core.LoadPercent("payout_jackpot_chance", s_Defaults.jackpotChance),
        m_Core.LoadDouble("payout_jackpot_bonus", s_Defaults.jackpotBonus),
        m_Core.LoadBool("payout_same_base", s_Defaults.sameBase),
    };
    m_RandomizerConfig.payoutScale = fr::SanitizePayoutScaleConfig(s_Loaded, s_Defaults);
    const fr::PayoutScaleConfig& s_Safe = m_RandomizerConfig.payoutScale;

    // The only value in its row's range that changes.
    if (s_Loaded.jackpotBonus != s_Safe.jackpotBonus)
        Log("settings: payout_jackpot_bonus = {} is off its step of {}; using {}", s_Loaded.jackpotBonus,
            fr::kPayoutStep, s_Safe.jackpotBonus);

    const fr::PayoutMode s_Mode = fr::ChoosePayoutMode(m_RandomizerConfig.payouts);

    Log("config: payouts {}, payout_sigma {}, payout_lean {}, payout_min {}, payout_max {}, payout_jackpot_chance {}, "
        "payout_jackpot_bonus {}, payout_same_base {}: payout table {}",
        m_RandomizerConfig.payouts, s_Safe.sigma, s_Safe.lean, s_Safe.min, s_Safe.max,
        fr::PercentText(s_Safe.jackpotChance), s_Safe.jackpotBonus, s_Safe.sameBase, fr::PayoutModeName(s_Mode));

    // Once configured, a reload configures it again even when it is now off.
    if (s_Mode != fr::PayoutMode::Off || m_MercesConfigured) {
        m_MercesConfigured = true;
        m_Merces.Configure(
            s_Mode, m_RandomizerConfig.payoutScale, ReadPrestigeMemory(),
            [this](const fr::PrestigeMemory& p_Memory) { SavePrestigeMemory(p_Memory); },
            // In a mission, the seed the dials settled for the scene (resolved
            // before it loaded; a restart reuses it). Elsewhere (the safehouse)
            // generated > persisted: the live seed entity reads 0 at scene start.
            // Either way the payout seed paired with it, if any.
            // MercesPayouts keeps the result per scene; nothing is persisted here.
            [this]() {
                if (m_Core.IsMission() && m_SceneSeed) {
                    LogTo(fr::topics::Money, "merces scale: using the dials' seed for this mission");
                    return fr::ResolvePayoutSeed(m_PayoutCampaign, *m_SceneSeed);
                }

                const std::optional<int32_t> s_Persisted = ReadPersistedSeed();
                LogTo(fr::topics::Money,
                      "merces scale: seed sources: live not read (0 at scene start), generated {}, persisted {}",
                      OptionalText(m_GeneratedSeed), OptionalText(s_Persisted));
                return SafehousePayoutSeed(s_Persisted);
            },
            // As the next late-seed check pairs it (CheckLateSeed).
            [this](int32_t p_Live) -> std::optional<int32_t> {
                if (!m_Core.IsMission())
                    return std::nullopt;

                return fr::ResolvePayoutSeed(fr::PayoutOnMission(m_PayoutCampaign, m_SceneSeed, p_Live),
                                             {fr::SeedSource::Live, p_Live})
                    .seed;
            });
    }
}

// Footsteps (Footsteps.h), whatever dials says, and sensor dials (SensorDials.h), only with dials.
void RandomizerMod::LoadSensesConfig() {
    LoadFootstepConfig(m_Core, m_RandomizerConfig.footsteps);

    m_RandomizerConfig.sensorDials = m_Core.LoadBool("sensor_dials", true);

    if (!m_Core.HasSetting(kSettings, "sensor_dials_off"))
        m_Core.SetSetting(kSettings, "sensor_dials_off", "");

    const ZString s_Off = m_Core.GetSetting(kSettings, "sensor_dials_off", "");
    std::vector<std::string> s_Unknown;
    m_RandomizerConfig.sensorOff = fr::ParseSensorOffList(s_Off.ToStringView(), s_Unknown);

    for (const auto& s_Key : s_Unknown)
        Log("settings: unknown sensor dial \"{}\" in sensor_dials_off; ignored", s_Key);

    std::string s_OffKeys;

    for (const std::string& s_Key : m_RandomizerConfig.sensorOff)
        s_OffKeys += fmt::format("{}{}", s_OffKeys.empty() ? "" : ", ", s_Key);

    Log("config: sensor_dials {}, sensor_dials_off [{}]", m_RandomizerConfig.sensorDials, s_OffKeys);
}

// The persisted seed only when the key exists and holds a 32-bit integer
// (never the SDK's default value standing in for a missing or bad entry).
std::optional<int32_t> RandomizerMod::ReadPersistedSeed() {
    if (!m_Core.HasSetting(kCampaign, "seed"))
        return std::nullopt;

    const ZString s_Raw = m_Core.GetSetting(kCampaign, "seed", "");
    const std::string_view s_Text = Trim(s_Raw.ToStringView());
    int32_t s_Seed = 0;
    const auto [s_End, s_Error] = std::from_chars(s_Text.data(), s_Text.data() + s_Text.size(), s_Seed);

    if (s_Error != std::errc() || s_End != s_Text.data() + s_Text.size()) {
        Log("persisted seed \"{}\" is not a 32-bit integer; ignored", s_Text);
        return std::nullopt;
    }

    return s_Seed;
}

// [campaign] rarity_seed: the campaign the player picked; rarity_live: the
// seed its missions run with, once one was seen. An ini of an earlier build
// starts from the persisted campaign seed (written back) and binds the live
// seed at the next mission.
void RandomizerMod::LoadRaritySeed() {
    const auto s_Read = [this](std::string_view p_Key) {
        return m_Core.HasSetting(kCampaign, p_Key) ? std::string(m_Core.GetSetting(kCampaign, p_Key, "").ToStringView())
                                                   : std::string();
    };
    const std::string s_Raw = s_Read("rarity_seed");
    m_Rarity.seed = fr::InitialRaritySeed(s_Raw, ReadPersistedSeed());
    m_Rarity.live = fr::InitialRaritySeed(s_Read("rarity_live"), std::nullopt);

    if (m_Rarity.seed && Trim(s_Raw) != fmt::format("{}", *m_Rarity.seed)) {
        LogTo(fr::topics::Weapons,
              "weapon rarity: no picked campaign persisted (rarity_seed \"{}\"); starting from the persisted campaign "
              "seed {}",
              s_Raw, *m_Rarity.seed);
        m_Core.SetSettingInt(kCampaign, "rarity_seed", *m_Rarity.seed);
    }

    LogTo(fr::topics::Weapons,
          "weapon rarity: the rarities follow the picked campaign, seed {}, whose missions run with seed {} (they "
          "change only when another campaign is picked)",
          OptionalText(m_Rarity.seed), m_Rarity.live ? fmt::format("{}", *m_Rarity.live) : "not seen yet");
}

void RandomizerMod::SetRarityCampaign(const fr::RarityCampaign& p_Campaign) {
    m_Rarity = p_Campaign;
    m_Core.SetSetting(kCampaign, "rarity_seed", m_Rarity.seed ? fmt::format("{}", *m_Rarity.seed) : std::string());
    m_Core.SetSetting(kCampaign, "rarity_live", m_Rarity.live ? fmt::format("{}", *m_Rarity.live) : std::string());
}

void RandomizerMod::LoadPayoutCampaign() {
    const auto s_Read = [this](std::string_view p_Key) {
        return m_Core.HasSetting(kCampaign, p_Key) ? std::string(m_Core.GetSetting(kCampaign, p_Key, "").ToStringView())
                                                   : std::string();
    };
    m_PayoutCampaign = fr::LoadPayoutCampaign(s_Read("payout_seed"), s_Read("payout_live"));
    LogTo(fr::topics::Money,
          "merces scale: the last paired campaign's payouts use seed {}, its missions run with seed {}; any other "
          "campaign's payouts use its own seed",
          OptionalText(m_PayoutCampaign.seed), OptionalText(m_PayoutCampaign.live));
}

void RandomizerMod::SetPayoutCampaign(const fr::PayoutCampaign& p_Campaign, const char* p_When) {
    if (p_Campaign == m_PayoutCampaign)
        return;

    LogTo(fr::topics::Money, "merces scale: {}: payout seed {} for missions with seed {} (was {} for {})", p_When,
          OptionalText(p_Campaign.seed), OptionalText(p_Campaign.live), OptionalText(m_PayoutCampaign.seed),
          OptionalText(m_PayoutCampaign.live));
    m_PayoutCampaign = p_Campaign;
    m_Core.SetSetting(kCampaign, "payout_seed", p_Campaign.seed ? fmt::format("{}", *p_Campaign.seed) : std::string());
    m_Core.SetSetting(kCampaign, "payout_live", p_Campaign.live ? fmt::format("{}", *p_Campaign.live) : std::string());
}

bool RandomizerMod::OnCampaignPicked(int32_t p_Seed, const char* p_How) {
    // The safehouse's live seed entity (CPD_RandomSeed) holds the picked
    // campaign's own seed at the pick, which its missions run with; the
    // generated seed (p_Seed) is not it.
    std::optional<int32_t> s_Live;

    if (const ZEntitySceneContext* s_Context = CurrentSceneContext())
        s_Live = ReadLiveSeed(s_Context->m_aLoadedBricks);

    LogTo(fr::topics::Weapons, "weapon rarity: live seed entity at the pick: {} (bound: {})", OptionalText(s_Live),
          OptionalText(m_Rarity.live));

    // A pick awaited since an earlier session: the picks found are the held
    // campaign's when the game went back to it. After a generation in this
    // visit the live seed may still be the aborted campaign's.
    if (!m_GeneratedThisVisit && ContinueHeldCampaign(s_Live, "campaign pick"))
        return false;

    const fr::RarityDecision s_Decision = fr::RarityOnPick(m_Rarity, p_Seed);
    // A rerolled campaign's bound seed is the previous campaign's: a live
    // seed equal to it was not updated yet.
    const std::optional<int32_t> s_Previous = s_Decision.step == fr::RarityStep::Reroll ? m_Rarity.live : std::nullopt;

    if (s_Decision.step != fr::RarityStep::Reroll) {
        LogTo(fr::topics::Weapons, "weapon rarity: campaign seed {} picked ({}): {}", p_Seed, p_How,
              p_Seed == 0 ? "unknown seed; the rarities stay" : "already the rarities' campaign; nothing changes");
    }
    else {
        LogTo(fr::topics::Weapons,
              "weapon rarity: campaign seed {} picked ({}): the rarities change from campaign {} to it, once, until "
              "the next pick; its missions' own seed is bound now when the live seed holds it, else at the first one",
              p_Seed, p_How, OptionalText(m_Rarity.seed));
        SetRarityCampaign(s_Decision.next);

        // In the safehouse the gear wall reads pro.repo, so the new rarities
        // show at once.
        if (fr::IsFreelancerScene(m_Core.Type()) && !m_Core.IsMission()) {
            m_Qol.ApplyHolsters("campaign picked");
            m_WeaponRarity.Apply(m_Rarity.seed, "campaign picked");
        }
    }

    const std::optional<int32_t> s_Persisted = ReadPersistedSeed();

    const fr::PickSeed s_Pick = fr::DecidePickSeed(s_Live, s_Persisted, s_Previous);

    // The payouts keep the seed the campaign was generated with, which the
    // safehouse showed: paired with its missions' seed now when the live seed
    // holds it, else at the first mission (CheckLateSeed).
    const bool s_OwnSeed = s_Pick == fr::PickSeed::Same || s_Pick == fr::PickSeed::Adopt;
    SetPayoutCampaign(fr::PayoutOnPick(m_PayoutCampaign, p_Seed, s_OwnSeed ? s_Live : std::nullopt), "campaign pick");

    if (fr::IsFreelancerScene(m_Core.Type()) && !m_Core.IsMission())
        m_Merces.OnCampaignPicked(p_Seed);

    switch (s_Pick) {
        case fr::PickSeed::Unknown:
            LogTo(fr::topics::Missions,
                  "campaign pick: live seed {} unknown; missions use seed {} until the live seed is read in one",
                  OptionalText(s_Live), OptionalText(m_GeneratedSeed ? m_GeneratedSeed : s_Persisted));
            return true;
        case fr::PickSeed::Same:
            LogTo(fr::topics::Missions, "campaign pick: live seed {} is already the persisted campaign seed", *s_Live);
            break;
        case fr::PickSeed::Stale:
            LogTo(fr::topics::Missions,
                  "campaign pick: live seed {} is still the previous campaign's mission seed; not used (the first "
                  "mission reads it again)",
                  *s_Live);
            return true;
        case fr::PickSeed::Adopt:
            LogTo(fr::topics::Missions,
                  "campaign pick: live seed {} is the picked campaign's own seed (generated {}, persisted {}): its "
                  "missions run with it from the first",
                  *s_Live, OptionalText(m_GeneratedSeed), OptionalText(s_Persisted));
            break;
    }

    AdoptCampaignSeed(*s_Live, p_Seed);

    // Its missions' seed is known now: bound to the picked campaign, so the
    // first mission's LoadScene keeps the rarities.
    if (!m_Rarity.live)
        OnRarityMission(*s_Live, true, "campaign pick");

    return true;
}

// An ini of an earlier build has no started_seed: the campaign counts as
// started when its own seed was bound to its rarities. The key is written
// either way, so that rule runs once.
void RandomizerMod::LoadHeldCampaign() {
    if (m_Core.HasSetting(kCampaign, "started_seed")) {
        m_StartedSeed =
            fr::InitialRaritySeed(m_Core.GetSetting(kCampaign, "started_seed", "").ToStringView(), std::nullopt);
    }
    else {
        m_StartedSeed = m_Rarity.live && m_Rarity.live == ReadPersistedSeed() ? m_Rarity.live : std::nullopt;
        m_Core.SetSetting(kCampaign, "started_seed", m_StartedSeed ? fmt::format("{}", *m_StartedSeed) : std::string());
    }

    if (m_Core.HasSetting(kCampaign, "held")) {
        const ZString s_Raw = m_Core.GetSetting(kCampaign, "held", "");
        m_Held = fr::ParseHeldCampaign(Trim(s_Raw.ToStringView()));

        if (!m_Held && !Trim(s_Raw.ToStringView()).empty())
            Log("campaign: persisted held campaign \"{}\" can't be read; none held", s_Raw.ToStringView());
    }

    LogTo(fr::topics::Missions, "campaign: last started campaign {}; held campaign {}", OptionalText(m_StartedSeed),
          m_Held ? fr::FormatHeldCampaign(*m_Held) : std::string("none"));
}

void RandomizerMod::SetHeldCampaign(const std::optional<fr::HeldCampaign>& p_Held) {
    if (p_Held == m_Held)
        return;

    m_Held = p_Held;
    m_Core.SetSetting(kCampaign, "held", m_Held ? fr::FormatHeldCampaign(*m_Held) : std::string());
}

fr::CampaignState RandomizerMod::FollowedCampaign() {
    const auto s_Read = [this](std::string_view p_Key) {
        return m_Core.HasSetting(kCampaign, p_Key)
                   ? std::string(Trim(m_Core.GetSetting(kCampaign, p_Key, "").ToStringView()))
                   : std::string();
    };
    return {ReadPersistedSeed(), m_Rarity, m_PayoutCampaign, s_Read("client_reqs_checked"), s_Read("prestige_shuffle")};
}

bool RandomizerMod::ContinueHeldCampaign(std::optional<int32_t> p_Live, const char* p_When) {
    if (!m_Held)
        return false;

    const std::optional<int32_t> s_Discarded = ReadPersistedSeed();

    if (!fr::ContinuesHeld(m_Held, FollowedCampaign(), p_Live))
        return false;

    const fr::CampaignState s_State = fr::RestoredState(*m_Held, m_Core.IsMission());
    const int32_t s_Seed = m_Held->mission;

    LogTo(fr::topics::Missions,
          "campaign: {}: the game continues the started campaign {}; campaign {} was never started and is discarded: "
          "rarities from seed {} again{}",
          p_When, s_Seed, OptionalText(s_Discarded), OptionalText(s_State.rarity.seed),
          m_Core.IsMission() ? " from the next scene load (this mission keeps what it loaded with)" : "");

    m_GeneratedSeed.reset();
    m_SeedAlias.reset();
    m_HeldCheck = {}; // nothing is held from here on
    SetRarityCampaign(s_State.rarity);
    SetPayoutCampaign(s_State.payout, p_When);
    m_Core.SetSetting(kCampaign, "client_reqs_checked", s_State.clientReqsChecked);
    m_ClientReqs.ContinueCampaign(s_Seed, s_State.clientReqsChecked);
    m_Prestige.RestoreState(fr::ParsePrestigePickState(s_State.prestige).value_or(fr::PrestigePickState {}));
    // Last: until then the campaign still counts as held (fr::ContinuesHeld), so an interrupted restore runs again
    // at the next live read. Nothing above reads the persisted seed.
    PersistSeed(s_Seed);
    OnCampaignStarted(s_Seed);
    UpdateGearSlots("campaign continued");

    // The safehouse shows both at once, before the player packs.
    if (fr::IsFreelancerScene(m_Core.Type()) && !m_Core.IsMission()) {
        m_Qol.ApplyHolsters("campaign continued");
        m_WeaponRarity.Apply(m_Rarity.seed, "campaign continued");
        m_Merces.OnCampaignGenerated(fr::ResolvePayoutSeed(m_PayoutCampaign, {fr::SeedSource::Persisted, s_Seed}).seed,
                                     true, "started campaign continued");
    }

    return true;
}

void RandomizerMod::OnCampaignStarted(int32_t p_Live) {
    if (m_StartedSeed != p_Live) {
        m_StartedSeed = p_Live;
        m_Core.SetSettingInt(kCampaign, "started_seed", p_Live);
        LogTo(fr::topics::Missions, "campaign: campaign {} is started", p_Live);
    }

    SetHeldCampaign(std::nullopt);
}

void RandomizerMod::TickHeldCheck(double p_Dt) noexcept {
    if (!m_HeldCheck.armed)
        return;

    m_HeldCheck.elapsed += p_Dt;

    if (m_HeldCheck.elapsed < m_HeldCheck.nextRead)
        return;

    const bool s_Ok = Contained("campaign", "the safehouse's live seed check", [&] {
        const bool s_First = m_HeldCheck.nextRead == 0.0;
        m_HeldCheck.nextRead = m_HeldCheck.elapsed + 1.0;
        std::optional<int32_t> s_Live;

        // Why it can't be read is logged at the first read only.
        if (const ZEntitySceneContext* s_Context = CurrentSceneContext())
            s_Live = ReadLiveSeed(s_Context->m_aLoadedBricks, s_First);

        const bool s_Known = fr::IsKnownSeed(s_Live);

        if (!s_Known && m_HeldCheck.elapsed < kHeldCheckSeconds)
            return;

        LogTo(fr::topics::Missions, "campaign: the safehouse's live seed is {} after {:.1f} s of play{}",
              OptionalText(s_Live), m_HeldCheck.elapsed,
              s_Known ? "" : "; not read again this visit (the first mission tells which campaign continues)");
        m_HeldCheck = {};
        ContinueHeldCampaign(s_Live, "safehouse");
    });

    if (!s_Ok)
        m_HeldCheck = {};
}

void RandomizerMod::AdoptCampaignSeed(int32_t p_Seed, std::optional<int32_t> p_Generated) {
    if (ReadPersistedSeed() != p_Seed) {
        PersistSeed(p_Seed);
        LogTo(fr::topics::Missions, "persisted campaign seed {}", p_Seed);
    }

    // The generated seed no longer outranks it (fr::ResolveSeed: live >
    // generated > persisted).
    if (m_GeneratedSeed && *m_GeneratedSeed != p_Seed) {
        LogTo(fr::topics::Missions, "generated seed {} replaced by campaign seed {} for the rest of this session",
              *m_GeneratedSeed, p_Seed);
        m_GeneratedSeed.reset();
        UpdateNextMissionSeed();
    }

    if (!fr::IsKnownSeed(p_Generated) || *p_Generated == p_Seed)
        return;

    // What was stored under the generated seed is the same campaign's.
    const int32_t s_Generated = *p_Generated;
    m_SeedAlias = fr::SeedAlias {s_Generated, p_Seed};

    if (m_Core.HasSetting(kCampaign, "client_reqs_checked") &&
        Trim(m_Core.GetSetting(kCampaign, "client_reqs_checked", "").ToStringView()) ==
            fr::ClientReqCheckedText(s_Generated)) {
        m_Core.SetSetting(kCampaign, "client_reqs_checked", fr::ClientReqCheckedText(p_Seed));
        LogTo(fr::topics::CommonObjectives,
              "client reqs: client_reqs_checked \"{}\" now reads \"{}\" (the same campaign)",
              fr::ClientReqCheckedText(s_Generated), fr::ClientReqCheckedText(p_Seed));
    }

    m_Prestige.RekeyCampaign(s_Generated, p_Seed);
}

void RandomizerMod::OnRarityMission(int32_t p_Seed, bool p_Live, const char* p_When) {
    const fr::RarityDecision s_Decision = fr::RarityOnMission(m_Rarity, p_Seed, p_Live);

    switch (s_Decision.step) {
        case fr::RarityStep::Keep: return;
        case fr::RarityStep::Bind:
            LogTo(fr::topics::Weapons,
                  "weapon rarity: {}: live campaign seed {} is the picked campaign's (rarities from seed {}): bound; "
                  "the rarities stay",
                  p_When, p_Seed, OptionalText(s_Decision.next.seed));
            SetRarityCampaign(s_Decision.next);
            return;
        case fr::RarityStep::Reroll:
            LogTo(fr::topics::Weapons,
                  "weapon rarity: {}: campaign seed {} ({}) is not the rarities' campaign (seed {}, missions {}): its "
                  "pick was not seen; the rarities change to it{}",
                  p_When, p_Seed, p_Live ? "live" : "resolved", OptionalText(m_Rarity.seed),
                  OptionalText(m_Rarity.live), p_Live ? " from the next scene load" : "");
            SetRarityCampaign(s_Decision.next);
            return;
    }
}

// A generated campaign whose picks were not seen yet ([campaign]
// client_reqs_pending) is watched again in this session while it is still the
// persisted campaign.
void RandomizerMod::ResumeClientReqs() {
    UpdateNextMissionSeed();
    LoadRaritySeed();
    LoadPayoutCampaign();
    LoadHeldCampaign();
    m_ClientReqs.SetOnPicked([this](int32_t p_Seed) {
        const bool s_Picked = OnCampaignPicked(p_Seed, "the campaign pick was seen");

        // No pick: the held campaign continues, and ContinueHeldCampaign did it.
        if (s_Picked) {
            UpdateGearSlots("campaign picked");

            // Not one changed since the pick: it still waits for the next syndicate.
            if (!m_ClientReqsChanged.load() && m_ClientReqs.UsesLatestSettings())
                m_Core.OnSyndicateChosen();
        }

        return s_Picked;
    });
    m_ClientReqs.SetPersist([this](int32_t p_Seed) {
        m_Core.SetSetting(kCampaign, "client_reqs_pending", p_Seed ? fmt::format("{}", p_Seed) : std::string());
    });
    // The seed the campaign was generated with, which the safehouse previewed its objectives from: paired with its
    // missions' seed whether or not the payouts are on.
    m_ClientReqs.SetPlanSeed([this](int32_t p_Seed) {
        return fr::ResolvePayoutSeed(m_PayoutCampaign, {fr::SeedSource::Persisted, p_Seed}).seed;
    });
    m_ClientReqs.SetKept(
        m_Core.GetSetting(kCampaign, "client_reqs_settings", "").ToStringView(),
        [this](const std::string& p_Text) { m_Core.SetSetting(kCampaign, "client_reqs_settings", p_Text); });
    m_ClientReqs.SetCampaign(ReadPersistedSeed(),
                             m_Core.HasSetting(kCampaign, "client_reqs_checked")
                                 ? std::string(m_Core.GetSetting(kCampaign, "client_reqs_checked", "").ToStringView())
                                 : std::string(),
                             // The watch keys the campaign by its generated seed; once the
                             // campaign's own seed is adopted, that is what the next session reads.
                             [this](int32_t p_Seed) {
                                 const int32_t s_Seed = fr::ApplySeedAlias(p_Seed, m_SeedAlias);
                                 m_Core.SetSetting(kCampaign, "client_reqs_checked", fr::ClientReqCheckedText(s_Seed));
                             });
    // What the campaign's missions roll their map variants with (Variants::LoadScene), so the plan leaves out
    // requirements a predicted variant can't support (fr::PredictClientReqVariants).
    m_ClientReqs.SetVariantContext([this] {
        fr::ClientReqVariantContext s_Context;
        s_Context.variantsOn = m_RandomizerConfig.variants;
        // A mission's LoadScene resolves its seed before the live seed entity exists: generated > persisted.
        const fr::SeedResolution s_Seed = fr::ResolveSeed(std::nullopt, m_GeneratedSeed, ReadPersistedSeed());

        if (s_Seed.source != fr::SeedSource::Fallback)
            s_Context.seed = s_Seed.seed;

        // Settled: the campaign's own mission seed (adopted at the pick or at a mission's live read, and bound
        // to the weapon rarities' campaign then), not a generated seed the first live read replaces.
        s_Context.settled = s_Seed.source == fr::SeedSource::Persisted && m_Rarity.live == s_Seed.seed;
        s_Context.chances = m_RandomizerConfig.variantChances;
        s_Context.force = m_RandomizerConfig.variantForce;
        s_Context.available = [this](const fr::FullVariant& p_Full) { return m_VariantPackage.Available(p_Full); };
        return s_Context;
    });
    ResumeClientReqsPick();
    m_ClientReqs.KeepUnknownSettings();
}

void RandomizerMod::ResumeClientReqsPick() {
    if (!m_Core.HasSetting(kCampaign, "client_reqs_pending"))
        return;

    const ZString s_Raw = m_Core.GetSetting(kCampaign, "client_reqs_pending", "");
    const std::optional<int32_t> s_Persisted = ReadPersistedSeed();

    if (const std::optional<int32_t> s_Seed = fr::ResumableClientReqSeed(s_Raw.ToStringView(), s_Persisted))
        m_ClientReqs.Resume(*s_Seed);
    else if (!Trim(s_Raw.ToStringView()).empty())
        Log("client reqs: persisted client_reqs_pending \"{}\" is not the persisted campaign seed ({}); dropped",
            s_Raw.ToStringView(), OptionalText(s_Persisted));

    if (!m_ClientReqs.Waiting())
        m_Core.SetSetting(kCampaign, "client_reqs_pending", std::string());
}

// 0 means "unknown" and is never stored.
void RandomizerMod::PersistSeed(int32_t p_Seed) {
    if (p_Seed == 0) {
        LogTo(fr::topics::Missions, "seed 0 means unknown; not persisted");
        return;
    }

    m_Core.SetSettingInt(kCampaign, "seed", p_Seed);
    UpdateNextMissionSeed();
}

// As a mission's LoadScene resolves it before the live seed can be read. Never the scene's own seed (m_SceneSeed): the
// fetch may be another campaign's. This seed can be another campaign's too, briefly: a safehouse visit generates
// campaign B while the started campaign A is held and the live seed can't be read.
void RandomizerMod::UpdateNextMissionSeed() {
    m_NextMissionSeed.store(fr::ResolveSeed(std::nullopt, m_GeneratedSeed, ReadPersistedSeed()).seed);
}

// What the mod saw of the payout table's prestige entries, written by it in
// [merces]. Bad entries are logged and skipped.
fr::PrestigeMemory RandomizerMod::ReadPrestigeMemory() {
    fr::PrestigeMemory s_Memory;

    if (m_Core.HasSetting(kMerces, "prestige_bonus")) {
        const ZString s_Raw = m_Core.GetSetting(kMerces, "prestige_bonus", "");
        const std::string_view s_Text = Trim(s_Raw.ToStringView());
        int32_t s_Bonus = 0;
        const auto [s_End, s_Error] = std::from_chars(s_Text.data(), s_Text.data() + s_Text.size(), s_Bonus);

        if (s_Error == std::errc() && s_End == s_Text.data() + s_Text.size() && s_Bonus >= 0)
            s_Memory.bonus = s_Bonus;
        else if (!s_Text.empty())
            Log("merces: persisted prestige_bonus \"{}\" is not a non-negative 32-bit integer; ignored", s_Text);
    }

    for (const auto& [s_Key, s_Into] : {std::pair {std::string_view("prestige_ids"), &s_Memory.prestige},
                                        std::pair {std::string_view("normal_ids"), &s_Memory.normal}}) {
        if (!m_Core.HasSetting(kMerces, s_Key))
            continue;

        std::vector<std::string> s_Bad;
        *s_Into = fr::ParseIdList(m_Core.GetSetting(kMerces, s_Key, "").ToStringView(), s_Bad);

        for (const auto& s_Entry : s_Bad)
            Log("merces: persisted {} entry \"{}\" is not an entity id; ignored", s_Key, s_Entry);
    }

    // An id in both lists (a hand edit) counts as neither.
    for (auto s_It = s_Memory.prestige.begin(); s_It != s_Memory.prestige.end();) {
        if (s_Memory.normal.erase(*s_It) > 0) {
            Log("merces: persisted id {:016x} is in both prestige_ids and normal_ids; ignored", *s_It);
            s_It = s_Memory.prestige.erase(s_It);
        }
        else {
            ++s_It;
        }
    }

    return s_Memory;
}

void RandomizerMod::SavePrestigeMemory(const fr::PrestigeMemory& p_Memory) {
    m_Core.SetSetting(kMerces, "prestige_bonus", p_Memory.bonus ? fmt::format("{}", *p_Memory.bonus) : std::string());
    m_Core.SetSetting(kMerces, "prestige_ids", fr::FormatIdList(p_Memory.prestige));
    m_Core.SetSetting(kMerces, "normal_ids", fr::FormatIdList(p_Memory.normal));
}

DEFINE_DETOUR_WITH_CONTEXT(RandomizerMod, ZEvergreenCampaignManager*, ZEvergreenCampaignManager_OnGenerate,
                           ZEvergreenCampaignManager* th) {
    (void)p_Hook; // declared by DEFINE_DETOUR_WITH_CONTEXT
    // First: the original, after this, draws the campaigns' objectives from the lists the books show.
    m_ClientReqs.RestoreBooks("campaign generated");
    // A setting changed since the last frame counts for this campaign; its preview follows below.
    ReloadClientReqs();

    try {
        // The live seed may be the aborted campaign's from here until the pick.
        m_GeneratedThisVisit = true;
        m_HeldCheck = {};
        const auto s_Seed = th ? ReadProperty<int32_t>(th->m_rSeed.m_entityRef, "m_nValue") : std::nullopt;

        if (!s_Seed) {
            LogTo(fr::topics::Missions, "campaign generated: seed not readable");
        }
        else if (*s_Seed == 0) {
            LogTo(fr::topics::Missions,
                  "campaign generated with seed 0 (unknown); not used or persisted (previously persisted: {})",
                  OptionalText(ReadPersistedSeed()));
        }
        else {
            LogTo(fr::topics::Missions, "campaign generated with seed {} (previously persisted: {})", *s_Seed,
                  OptionalText(ReadPersistedSeed()));
            // Before anything follows the new campaign: the started one may still continue.
            SetHeldCampaign(fr::HoldOnGenerate(m_Held, FollowedCampaign(), m_StartedSeed));

            if (m_Held)
                LogTo(fr::topics::Missions, "campaign: holding the started campaign {} until a mission starts",
                      m_Held->mission);

            // Not the seed the campaign's missions run with: it stands in
            // (and keys the client reqs watch and a pending pick across
            // sessions) until the pick, where OnCampaignPicked adopts the
            // live one.
            m_GeneratedSeed = s_Seed;
            PersistSeed(*s_Seed);
            LogTo(fr::topics::Missions, "persisted generated seed {}", *s_Seed);
            SetPayoutCampaign(fr::PayoutOnGenerate(m_PayoutCampaign, *s_Seed), "campaign generated");
            UpdateGearSlots("campaign generated");
            // The payouts follow it before any pick: the safehouse shows what the campaign pays if it is picked.
            m_Merces.OnCampaignGenerated(*s_Seed, fr::IsFreelancerScene(m_Core.Type()) && !m_Core.IsMission(),
                                         "campaign generated");
            // The weapon rarities wait for the pick (OnCampaignPicked): the
            // game generates a new campaign at every safehouse visit until
            // one is picked.
        }

        // Reads the game's picks once they are there (a frame update later).
        m_ClientReqs.OnCampaignGenerated(s_Seed);
    }
    catch (const std::exception& e) {
        LogError("OnGenerate hook failed: {}", e.what());
    }
    catch (...) {
        LogError("OnGenerate hook failed: unknown exception");
    }

    return HookResult<ZEvergreenCampaignManager*>(HookAction::Continue());
}

// Forgets everything that refers to the current scene's entities.
// What this mission did to a parameter, for the effective-value lines: every
// pro.repo entry written (with its original), the entity values seen at scene
// start, and any fallback entity writes.
std::string RandomizerMod::WrittenText(int32_t p_Param) const {
    std::string s_Repo;

    for (const RepoWrite* s_Write : RepoWrites()) {
        if (s_Write->param == p_Param)
            s_Repo +=
                fmt::format("{}{:.9g} (original {:.9g})", s_Repo.empty() ? "" : " / ", s_Write->written, s_Write->base);
    }

    std::string s_Entities;

    for (const auto& s_Applied : m_Applied) {
        if (s_Applied.param == p_Param && s_Applied.writeOk)
            s_Entities += fmt::format("{}{:.9g} (original {:.9g})", s_Entities.empty() ? "" : " / ", s_Applied.written,
                                      s_Applied.base);
    }

    const auto s_Seen = m_EntityValues.find(p_Param);
    std::string s_Text =
        s_Repo.empty() ? std::string("pro.repo not written this mission") : "pro.repo written " + s_Repo;

    if (s_Seen != m_EntityValues.end())
        s_Text += "; entities at scene start " + s_Seen->second;

    if (!s_Entities.empty())
        s_Text += "; entities written " + s_Entities;

    return s_Text;
}

void RandomizerMod::ResetMapState() {
    m_Effective.Reset();
    m_SceneStartedHandled = false;
    m_Applied.clear();
    m_RepoWrites.clear();
    m_HiddenRows.clear();
    m_RepoApplied = false;
    m_FootstepsApplied = false;
    m_AppliedAt.clear();
    m_Mode = fr::Mode::NotMission;
    m_EntityValues.clear();
    m_ReadBack = {};
    m_SceneSeed.reset();
    m_LateSeed.reset();

    UpdateSnapshot([](OverlaySnapshot& p_Snapshot) {
        p_Snapshot.mode.clear();
        p_Snapshot.appliedAt.clear();
        p_Snapshot.repoSummary.clear();
        p_Snapshot.entityCheck.clear();
        p_Snapshot.seed.reset();
        p_Snapshot.lateSeed.reset();
        p_Snapshot.found = 0;
        p_Snapshot.rows.reset();
        p_Snapshot.hiddenRows = 0;
        p_Snapshot.valuesWritten = 0;
    });
}

void RandomizerMod::StartScene(ZEntitySceneContext* p_Context) {
    if (m_SceneStartedHandled) {
        LogTo(fr::topics::Missions, "scene start seen again for the same load; ignored so values are not rolled twice");
        return;
    }

    // FreelancerMod ended the pending load before this (FreelancerMod::LoadPending).
    m_SceneStartedHandled = true;

    // The scene context is authoritative for the scene being started; it
    // differs from the LoadScene record only if a load bypassed LoadScene.
    // A full variant's swapped scene counts as the contract's (SceneOf.h, and
    // matched by name below).
    const std::string_view s_LoadedScene = p_Context->m_SceneInitParameters.m_SceneResource.ToStringView();
    const std::string s_ContextScene = SceneOf(p_Context);

    if (!s_ContextScene.empty() && s_ContextScene != m_Core.Scene() && s_LoadedScene != m_Variants.SwappedScene()) {
        m_Core.SetScene(s_ContextScene, std::string(p_Context->m_SceneInitParameters.m_Type.ToStringView()));
        LogTo(fr::topics::Missions,
              "scene start without a matching LoadScene call; using the scene context's {} (type \"{}\")",
              m_Core.Scene(), m_Core.Type());

        // The footsteps were rolled for the other scene too: restored, or rolled again, below.
        m_FootstepsApplied = false;

        // What was applied before the load was for another scene: applied
        // again below (the patch books keep that from stacking).
        if (m_RepoApplied) {
            LogTo(fr::topics::AiDifficulty,
                  "values applied at {} were for another scene; applying again at scene start", m_AppliedAt);
            m_RepoApplied = false;
            m_AppliedAt.clear();
            m_RepoWrites.clear();
        }
    }

    const auto& s_Bricks = p_Context->m_aLoadedBricks;
    LogTo(fr::topics::Missions, "scene started: {} ({} loaded bricks)",
          IsSwappedScene(s_LoadedScene) ? SceneLabelOf(s_LoadedScene) : m_Core.Scene(), s_Bricks.size());

    std::vector<FoundParam> s_Found;
    WalkScene(s_Bricks, s_Found);

    if (!s_Found.empty()) {
        std::map<uint64_t, size_t> s_PerBrick;
        size_t s_Incomplete = 0; // a value, count or toggle not read

        for (const auto& s_Param : s_Found) {
            ++s_PerBrick[s_Param.brickRid];

            if (!s_Param.value || !s_Param.count || !s_Param.toggle)
                ++s_Incomplete;
        }

        std::string s_ByBrick;

        for (const auto& [s_Rid, s_Count] : s_PerBrick)
            s_ByBrick += fmt::format("{}{:016X} {}", s_ByBrick.empty() ? "" : ", ", s_Rid, s_Count);

        LogTo(fr::topics::AiDifficulty, "difficulty entities: {} found (by brick: {}; {} without a value/count/toggle)",
              s_Found.size(), s_ByBrick, s_Incomplete);
    }

    const bool s_Walked = fr::IsFreelancerScene(m_Core.Type());

    if (s_Found.empty() && s_Walked)
        LogTo(fr::topics::AiDifficulty, "difficulty parameters not found in loaded bricks");

    if (!m_Core.IsMission())
        m_Mode = fr::Mode::NotMission;
    else if (!m_RepoApplied)
        m_Mode = fr::ChooseMode(m_RandomizerConfig, true);

    m_Core.UpdateSnapshot([&](FreelancerMod::OverlaySnapshot& p_Snapshot) {
        p_Snapshot.scene = m_Core.Scene();
        p_Snapshot.type = m_Core.Type();
        p_Snapshot.isMission = m_Core.IsMission();
        p_Snapshot.status =
            s_Found.empty() && s_Walked ? "No AI difficulty values found in this level." : "Level started.";
    });
    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
        p_Snapshot.mode = fr::ModeName(m_Mode);
        p_Snapshot.found = s_Found.size();
    });

    if (!m_Core.IsMission()) {
        m_Footsteps.Restore("non-mission scene start");

        if (!m_EntityPatches.Empty() || !m_RepoPatches.Empty())
            RestorePatches(&s_Bricks, "non-mission scene start");

        LogTo(fr::topics::Missions, "not a Freelancer mission: no changes");
        return;
    }

    if (m_RepoApplied) {
        // Applied before the scene loaded: nothing is written again. The live
        // seed is read (a seed found late is kept for the next mission), and
        // the freshly built entities are checked against pro.repo.
        LogTo(fr::topics::AiDifficulty, "scene start: values were applied at {} ({}); not written again", m_AppliedAt,
              fr::ModeName(m_Mode));
        CheckLateSeed(s_Bricks, "scene start");
        ApplyFootsteps("scene start (fallback)");
        CheckEntities(s_Found);
        PublishRows();
        return;
    }

    // Fallback: pro.repo could not be written before the scene loaded (no
    // LoadScene or eLoading_AssetsLoaded apply ran). Scene start is likely
    // too late for the entities built from pro.repo, so they are written as well.
    LogTo(fr::topics::AiDifficulty,
          "scene start: pro.repo was not written before the scene loaded; applying at scene start instead "
          "(likely too late for entities built from pro.repo)");
    const fr::SeedResolution s_Seed = ResolveSceneSeed(ReadLiveSeed(s_Bricks), nullptr);
    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.seed = s_Seed; });
    ApplyFootsteps("scene start (fallback)");
    m_Footsteps.CheckEntities(s_Found);

    if (fr::ModeWrites(m_Mode)) {
        if (m_Mode == fr::Mode::Dials && s_Seed.source == fr::SeedSource::Fallback)
            LogTo(fr::topics::Missions,
                  "no seed known yet: rolling dials with the fallback seed 0 so the mission still varies");

        if (ApplyRepo(m_Mode, s_Seed.seed, "scene start (fallback)"))
            m_AppliedAt = "scene start (fallback)";

        ApplyEntities(m_Mode, s_Found, s_Seed.seed);

        if (m_AppliedAt.empty() && !m_Applied.empty())
            m_AppliedAt = "scene start (fallback, entities only)";
    }
    else {
        LogTo(fr::topics::Missions, "AI values: {}; nothing written", fr::ModeName(m_Mode));
    }

    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.appliedAt = m_AppliedAt; });
    PublishRows();
}

// The fallback's entity writes: each found entity of a parameter the mode
// changes gets the mode's multiplier on its own base.
void RandomizerMod::ApplyEntities(fr::Mode p_Mode, const std::vector<FoundParam>& p_Found, int32_t p_Seed) {
    size_t s_Unreadable = 0;

    for (const auto& s_Param : p_Found) {
        if (!s_Param.param || !s_Param.value) {
            ++s_Unreadable;
            continue;
        }

        const float s_Base = BaseOf(s_Param);
        const auto s_Factor =
            fr::ModeFactor(p_Mode, m_RandomizerConfig, p_Seed, m_Core.Scene(), *s_Param.param, s_Base);

        if (s_Factor)
            Write(s_Param, s_Base, *s_Factor, static_cast<float>(s_Base * *s_Factor));
    }

    const auto [s_Written, s_Failed] = CountWrites(m_Applied);
    LogTo(fr::topics::AiDifficulty, "entities (fallback): {} written, {} write failed, {} unreadable", s_Written,
          s_Failed, s_Unreadable);
}

// The walk fr::BrickMemory::PlanWalk chooses: none outside Freelancer scenes,
// one full walk per mission scene and session, otherwise the remembered bricks
// when any is loaded (falling back to every loaded brick when that finds too
// little). Remembers where parameters were found.
WalkStats RandomizerMod::WalkScene(const TArray<SBrickAllocationInfo>& p_Bricks, std::vector<FoundParam>& p_Found) {
    std::vector<uint64_t> s_Loaded;
    s_Loaded.reserve(p_Bricks.size());

    for (size_t i = 0; i < p_Bricks.size(); ++i)
        s_Loaded.push_back(p_Bricks[i].m_RuntimeResourceID.GetID());

    const fr::WalkPlan s_Plan =
        m_ParamBricks.PlanWalk(m_Core.Scene(), fr::IsFreelancerScene(m_Core.Type()), m_Core.IsMission(), s_Loaded);
    WalkStats s_Stats {};

    if (s_Plan.kind == fr::WalkKind::None) {
        if (!m_LoggedNoWalk) {
            m_LoggedNoWalk = true;
            LogTo(fr::topics::AiDifficulty,
                  "scene type \"{}\" is not evergreen: no entity walk in non-Freelancer scenes (logged once)",
                  m_Core.Type());
        }

        return s_Stats;
    }

    bool s_FullWalk = s_Plan.kind == fr::WalkKind::Full;

    if (s_FullWalk && m_Core.IsMission() && !m_ParamBricks.LastFullWalk(m_Core.Scene()) && !m_ParamBricks.Empty())
        LogTo(fr::topics::AiDifficulty,
              "first start of this mission scene this session: walking all loaded bricks once");

    if (!s_FullWalk) {
        s_Stats = TimedWalk(p_Bricks, p_Found, &s_Plan.bricks);

        if (m_ParamBricks.RememberedWalkShort(m_Core.Scene(), p_Found.size())) {
            if (p_Found.empty()) {
                LogTo(fr::topics::AiDifficulty,
                      "remembered bricks gave no difficulty parameters; walking all loaded bricks");
            }
            else {
                LogTo(fr::topics::AiDifficulty,
                      "remembered bricks gave {} difficulty parameters, fewer than the {} of this scene's last full "
                      "walk; walking all loaded bricks",
                      p_Found.size(), m_ParamBricks.LastFullWalk(m_Core.Scene()).value_or(0));
            }

            p_Found.clear();
            s_FullWalk = true;
        }
    }

    if (s_FullWalk) {
        s_Stats = TimedWalk(p_Bricks, p_Found, nullptr);
        m_ParamBricks.RecordFullWalk(m_Core.Scene(), p_Found.size());
    }

    // Every brick with a match is remembered, not only the first.
    for (const auto& s_Param : p_Found) {
        if (!m_ParamBricks.Contains(s_Param.brickRid)) {
            m_ParamBricks.Remember(s_Param.brickRid);
            LogTo(fr::topics::AiDifficulty, "remembering brick {:016X} for later scenes (holds difficulty parameters)",
                  s_Param.brickRid);
        }
    }

    if (s_FullWalk)
        LogTo(fr::topics::AiDifficulty, "{} bricks with difficulty parameters remembered this session",
              m_ParamBricks.Size());

    return s_Stats;
}

WalkStats RandomizerMod::TimedWalk(const TArray<SBrickAllocationInfo>& p_Bricks, std::vector<FoundParam>& p_Found,
                                   const std::vector<uint64_t>* p_OnlyBricks) {
    const fr::WalkKind s_Kind = p_OnlyBricks ? fr::WalkKind::Remembered : fr::WalkKind::Full;
    // A full walk of a large mission passes 2,000,000 entities.
    const size_t s_Cap = p_OnlyBricks ? kWalkEntityCap : kWideWalkEntityCap;
    const auto s_Start = std::chrono::steady_clock::now();
    const WalkStats s_Stats =
        FindDifficultyParams(p_Bricks, p_Found, p_OnlyBricks, m_ParamBricks.VisitedEstimate(s_Kind), s_Cap);
    const double s_Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s_Start).count();
    m_ParamBricks.RecordVisited(s_Kind, s_Stats.visited);
    m_DialsWalkMs = m_DialsWalkMs.value_or(0.0) + s_Ms;

    size_t s_MatchedBricks = 0;

    for (const auto& s_Brick : s_Stats.bricks) {
        if (s_Brick.matched == 0 && !s_Brick.faultStep)
            continue;

        s_MatchedBricks += s_Brick.matched > 0 ? 1 : 0;
        LogTo(fr::topics::AiDifficulty, "brick {:016X}: {} entities visited, {} difficulty parameters{}",
              s_Brick.brickRid, s_Brick.visited, s_Brick.matched,
              s_Brick.faultStep ? fmt::format(" (aborted: fault in {})", s_Brick.faultStep) : "");
    }

    LogTo(fr::topics::AiDifficulty,
          "entity walk ({}): {} bricks walked, {} with difficulty parameters, {} entities visited, {} difficulty "
          "parameters, {} faults{}, {:.1f} ms",
          p_OnlyBricks ? "remembered bricks only" : "all loaded bricks", s_Stats.bricks.size(), s_MatchedBricks,
          s_Stats.visited, s_Stats.matched, s_Stats.faults,
          s_Stats.capped ? fmt::format(", stopped at the {}-entity cap", s_Cap) : std::string(), s_Ms);

    if (s_Ms > kSlowWalkMs) {
        LogTo(fr::topics::AiDifficulty, "warning: entity walk took {:.0f} ms (over {:.0f} ms); {}", s_Ms, kSlowWalkMs,
              s_Stats.capped ? fmt::format("it stopped at the {}-entity cap", s_Cap)
                             : std::string("it ran to the end"));
    }

    return s_Stats;
}

// p_Live is the live seed entity's value, or empty with p_LiveNote saying why
// it was not read (before the scene loads, the seed entity does not exist).
fr::SeedResolution RandomizerMod::ResolveSceneSeed(const std::optional<int32_t>& p_Live, const char* p_LiveNote) {
    const auto s_Persisted = ReadPersistedSeed();

    // Every seed source side by side, before anything is persisted.
    LogTo(fr::topics::Missions, "seed sources: live {}, generated {}, persisted {} (0 means unknown)",
          p_LiveNote ? std::string(p_LiveNote) : OptionalText(p_Live), OptionalText(m_GeneratedSeed),
          OptionalText(s_Persisted));

    if (const auto s_First = m_FirstSeeds.Find(m_Core.Scene())) {
        m_SceneSeed = *s_First;
        LogTo(fr::topics::Missions, "reusing seed {} from this scene's first load (source {})", s_First->seed,
              fr::SeedSourceName(s_First->source));
        return *s_First;
    }

    const fr::SeedResolution s_Resolution = fr::ResolveSeed(p_Live, m_GeneratedSeed, s_Persisted);
    m_SceneSeed = s_Resolution;
    m_FirstSeeds.Remember(m_Core.Scene(), s_Resolution);

    if (s_Resolution.source == fr::SeedSource::Fallback) {
        LogTo(fr::topics::Missions, "no known seed (every source missing or 0): seed {} ({}); nothing persisted",
              s_Resolution.seed, fr::SeedSourceName(s_Resolution.source));
    }
    else if (fr::ShouldPersist(s_Resolution)) {
        PersistSeed(s_Resolution.seed);
        LogTo(fr::topics::Missions, "seed {} (source {}); persisted", s_Resolution.seed,
              fr::SeedSourceName(s_Resolution.source));
    }
    else {
        LogTo(fr::topics::Missions, "seed {} (source {})", s_Resolution.seed, fr::SeedSourceName(s_Resolution.source));
    }

    return s_Resolution;
}

// Reads the live seed entity again after scene start. A live seed that differs
// from a non-live seed used at scene start (persisted, generated or the
// fallback 0) is persisted for the next mission; when the live seed itself was
// used at scene start, a difference is only logged.
void RandomizerMod::CheckLateSeed(const TArray<SBrickAllocationInfo>& p_Bricks, const char* p_Label) {
    const auto s_Live = ReadLiveSeed(p_Bricks);
    LogTo(fr::topics::Missions, "live seed at {}: {}", p_Label, OptionalText(s_Live));

    // The weapon rarities' campaign: bound to (or, for another campaign, rolled from) the mission's live seed.
    // The payouts' seed of this mission is paired with it unless the pick did that, so later missions (which start
    // with the live seed persisted below) pay the same.
    // First, a campaign the game went back to is restored: those two then find its seed bound already.
    if (m_Core.IsMission() && fr::IsKnownSeed(s_Live)) {
        ContinueHeldCampaign(s_Live, p_Label);
        OnRarityMission(*s_Live, true, p_Label);
        SetPayoutCampaign(fr::PayoutOnMission(m_PayoutCampaign, m_SceneSeed, s_Live), p_Label);
        // After every load, restarts included: the load recorded the mission under the seed it started with.
        m_Prestige.SetLastMissionSeed(*s_Live);
    }

    if (!m_SceneSeed)
        return;

    switch (fr::DecideLateSeed(*m_SceneSeed, s_Live)) {
        case fr::LateSeed::FoundLate:
            if (m_LateSeed != s_Live) {
                m_LateSeed = s_Live;
                LogTo(fr::topics::Missions,
                      "new seed found late: {} (was {} from {}; will be used from the next mission)", *s_Live,
                      m_SceneSeed->seed, fr::SeedSourceName(m_SceneSeed->source));
                PersistSeed(*s_Live);
                LogTo(fr::topics::Missions, "persisted late seed {}", *s_Live);
                // The next mission of this session too, not the generated seed.
                AdoptCampaignSeed(*s_Live, m_SceneSeed->source == fr::SeedSource::Generated
                                               ? std::optional(m_SceneSeed->seed)
                                               : std::nullopt);
                UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.lateSeed = s_Live; });
            }
            break;
        case fr::LateSeed::Differs:
            LogTo(fr::topics::Missions,
                  "live seed {} differs from the seed {} ({}) used at scene start; this mission keeps its rolls",
                  *s_Live, m_SceneSeed->seed, fr::SeedSourceName(m_SceneSeed->source));
            break;
        case fr::LateSeed::None: break;
    }

    if (m_Core.IsMission() && fr::IsKnownSeed(s_Live))
        OnCampaignStarted(*s_Live);
}

// The value to roll from: the entity's current value, or its original base
// when it still holds what this mod wrote and has not restored (a missed
// restore, or a re-apply at scene start).
float RandomizerMod::BaseOf(const FoundParam& p_Found) {
    const fr::PatchKey s_Key {reinterpret_cast<uintptr_t>(p_Found.entity.GetEntity()), 0};

    if (!m_EntityPatches.WouldRestoreBase(s_Key, *p_Found.param, *p_Found.value))
        return *p_Found.value;

    const auto s_Base = static_cast<float>(m_EntityPatches.BaseFor(s_Key, *p_Found.param, *p_Found.value));
    LogTo(fr::topics::AiDifficulty, "{}: base restored (was rolled previously): now {:.9g}, base {:.9g}",
          ParamLabel(p_Found.param), *p_Found.value, s_Base);
    return s_Base;
}

void RandomizerMod::Write(const FoundParam& p_Found, float p_Base, double p_Multiplier, float p_Value) {
    ZEntityRef s_Entity = p_Found.entity; // SetProperty is not const
    const bool s_Ok = s_Entity.SetProperty("m_fValue", ZObjectRef::From<float>(p_Value));
    const char* s_Status = s_Ok ? "written" : "write failed";

    if (s_Ok) {
        m_EntityPatches.Record({reinterpret_cast<uintptr_t>(p_Found.entity.GetEntity()), 0}, *p_Found.param, p_Base,
                               p_Value);
    }

    LogTo(fr::topics::AiDifficulty, "{}: entity base {:.9g} x{:.4f} -> {:.9g} {}", ParamLabel(p_Found.param), p_Base,
          p_Multiplier, p_Value, s_Status);
    m_Applied.push_back(
        {p_Found.entity, *p_Found.param, p_Base, p_Multiplier, p_Value, s_Ok, s_Status, false, p_Found.repoId});
}

void RandomizerMod::ReadBack(const char* p_Label) {
    size_t s_Held = 0;
    size_t s_Reset = 0;
    size_t s_Unreadable = 0;

    for (Applied& s_Applied : m_Applied) {
        if (!s_Applied.writeOk)
            continue;

        if (s_Applied.readBackStopped) {
            ++s_Unreadable;
            continue;
        }

        const RawRead32 s_Now = ReadPropertyRaw32(s_Applied.entity, "m_fValue");

        if (s_Now.status == RawRead32::Status::Fault) {
            ++s_Unreadable;
            s_Applied.readBackStopped = true;
            s_Applied.status =
                fmt::format("fault (exception 0x{:08X}), read-back stopped ({})", s_Now.faultCode, p_Label);
        }
        else if (s_Now.status != RawRead32::Status::Ok) {
            ++s_Unreadable;
            s_Applied.status = fmt::format("unreadable ({})", p_Label);
        }
        else if (const float s_Value = std::bit_cast<float>(s_Now.bits); s_Value == s_Applied.written) {
            ++s_Held;
            s_Applied.status = fmt::format("held ({})", p_Label);
        }
        else {
            ++s_Reset;
            s_Applied.status = fmt::format("reset by game (now {:.9g}) ({})", s_Value, p_Label);
        }

        LogTo(fr::topics::AiDifficulty, "read-back {}: {} entity wrote {:.9g}: {}", p_Label,
              ParamLabel(s_Applied.param), s_Applied.written, s_Applied.status);
    }

    // The pro.repo entries: the dials' and the footsteps'.
    RepoReadBack s_Repo = ReadBackWrites(m_Repo, m_RepoWrites, p_Label);
    const RepoReadBack s_Steps = m_Footsteps.ReadBack(p_Label);
    s_Repo.held += s_Steps.held;
    s_Repo.changed += s_Steps.changed;
    s_Repo.unreadable += s_Steps.unreadable;

    LogTo(fr::topics::AiDifficulty,
          "read-back {}: pro.repo: {} held, {} changed, {} unreadable; entities: {} held, {} reset by game, {} "
          "unreadable",
          p_Label, s_Repo.held, s_Repo.changed, s_Repo.unreadable, s_Held, s_Reset, s_Unreadable);
    PublishRows();
    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
        const size_t s_RepoTotal = s_Repo.held + s_Repo.changed + s_Repo.unreadable;
        p_Snapshot.readBack =
            fmt::format("AI values still in place after {} of play: {} of {}{}", p_Label, s_Repo.held, s_RepoTotal,
                        m_Applied.empty() ? std::string()
                                          : fmt::format("; copies in this level: {} of {} kept", s_Held,
                                                        s_Held + s_Reset + s_Unreadable));
    });
}

std::vector<const RepoWrite*> RandomizerMod::RepoWrites() const {
    std::vector<const RepoWrite*> s_Writes;

    for (const RepoWrite& s_Write : m_RepoWrites)
        s_Writes.push_back(&s_Write);

    for (const RepoWrite& s_Write : m_Footsteps.Writes())
        s_Writes.push_back(&s_Write);

    return s_Writes;
}

std::vector<fr::DialEntry> RandomizerMod::DialEntries() const {
    std::vector<fr::DialEntry> s_Entries;
    const std::vector<const RepoWrite*> s_Writes = RepoWrites();
    s_Entries.reserve(s_Writes.size() + m_Applied.size());

    // Tier and collection parameter from the pro.repo table (RepoEntries.h); both empty for an entry it does not know.
    const auto s_Known = [](const std::optional<fr::Guid>& p_Guid) {
        return p_Guid ? fr::FindRepoEntry(*p_Guid) : std::nullopt;
    };

    for (const RepoWrite* s_Write : s_Writes) {
        const auto s_Info = s_Known(s_Write->guid);
        // The GUID's first 8 characters are enough to find it in the log.
        s_Entries.push_back({s_Write->param, "table entry " + fr::FormatGuid(s_Write->guid).substr(0, 8),
                             s_Info ? std::optional(s_Info->tiers) : std::nullopt,
                             s_Info ? s_Info->feeds : std::nullopt, s_Write->base, s_Write->multiplier,
                             s_Write->written, s_Write->status});
    }

    for (const auto& s_Applied : m_Applied) {
        // The entity is the collection's entity, so it feeds its own parameter.
        const auto s_Info = s_Known(s_Applied.repoId);
        s_Entries.push_back({s_Applied.param, "level copy", s_Info ? std::optional(s_Info->tiers) : std::nullopt,
                             s_Applied.param, s_Applied.base, s_Applied.multiplier, s_Applied.written,
                             s_Applied.status});
    }

    return s_Entries;
}

void RandomizerMod::PublishRows() {
    const std::vector<fr::DialEntry> s_Entries = DialEntries();
    auto s_Rows = std::make_shared<std::vector<OverlayRow>>();

    // Rows whose roll most likely changes nothing are left out of the table; the log
    // gets one line each when it first leaves (m_HiddenRows), not on every publish.
    std::set<std::string> s_Hidden;

    for (const fr::DialSummary& s_Summary : fr::SummarizeDials(s_Entries)) {
        const std::string s_Multiplier =
            s_Summary.multipliersDiffer ? std::string("varies") : fmt::format("x{:.4f}", s_Summary.multiplier);

        if (fr::NoEffect(s_Summary)) {
            s_Hidden.insert(fmt::format(
                "random values: {} hidden from the table: no effect ({}) {}", ParamLabel(s_Summary.param),
                s_Summary.freelancer == fr::FreelancerValue::Zero ? "zero" : "no Professional copy", s_Multiplier));
            continue;
        }

        const fr::DialInfo* s_Info = fr::FindDialInfo(s_Summary.param);
        const fr::DialSpec* s_Dial = fr::FindDial(s_Summary.param);
        OverlayRow s_Row {
            fr::DialDisplayName(s_Summary.param),
            ParamLabel(s_Summary.param),
            s_Info,
            s_Dial ? s_Dial->dir : int8_t {0},
            s_Summary.freelancer,
            fr::FreelancerValueText(s_Summary, false),
            s_Info ? std::string(fr::UnitLabel(s_Info->unit)) : std::string(),
            s_Info && s_Info->unitBasis == fr::Basis::Inferred,
            s_Multiplier,
            s_Summary.status,
            {},
            fr::RateDial(s_Summary.param, s_Summary.multiplier, m_RandomizerConfig.roll),
        };

        for (const fr::DialEntry& s_Entry : s_Summary.entries) {
            s_Row.details.push_back(
                fmt::format("{}: {} {:.9g} -> {:.9g} x{:.4f}, {}",
                            s_Entry.tiers ? fr::RepoTierLabel(*s_Entry.tiers) : "difficulty unknown", s_Entry.copy,
                            s_Entry.base, s_Entry.written, s_Entry.multiplier, s_Entry.status));
        }

        s_Rows->push_back(std::move(s_Row));
    }

    // Guard senses: one row per sensor dial written this load and still held.
    for (const SensorDials::Row& s_Sensor : m_Sensors.Rows()) {
        if (!s_Sensor.ok || !s_Sensor.held) {
            s_Hidden.insert(fmt::format("random values: {} hidden from the table: no effect ({}) x{:.4f}",
                                        fr::SensorDialLabel(*s_Sensor.dial), s_Sensor.ok ? "not held" : "not written",
                                        s_Sensor.multiplier));
            continue;
        }

        const fr::DialInfo& s_Info = s_Sensor.dial->info;
        OverlayRow s_Row {
            std::string(s_Info.name),
            fr::SensorDialLabel(*s_Sensor.dial),
            &s_Info,
            s_Sensor.dial->dir,
            fr::FreelancerValue::Written,
            fr::FormatDialValues(s_Sensor.base, s_Sensor.written, s_Info.unit),
            std::string(fr::UnitLabel(s_Info.unit)),
            s_Info.unitBasis == fr::Basis::Inferred,
            fmt::format("x{:.4f}", s_Sensor.multiplier),
            s_Sensor.status,
            {fmt::format("guard sense: found {:.9g}, game value {:.9g}, new value {:.9g} x{:.4f}, {}", s_Sensor.found,
                         s_Sensor.base, s_Sensor.written, s_Sensor.multiplier, s_Sensor.status)},
            fr::RateMultiplier(s_Sensor.multiplier, s_Sensor.dial->dir, m_RandomizerConfig.roll),
        };
        s_Rows->push_back(std::move(s_Row));
    }

    for (const std::string& s_Line : s_Hidden) {
        if (!m_HiddenRows.contains(s_Line))
            LogTo(fr::topics::AiDifficulty, "{}", s_Line);
    }

    m_HiddenRows = std::move(s_Hidden);

    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) {
        p_Snapshot.rows = std::move(s_Rows);
        p_Snapshot.hiddenRows = m_HiddenRows.size();
        p_Snapshot.valuesWritten = s_Entries.size();
        p_Snapshot.bands = fr::BandsFor(m_RandomizerConfig.roll);
    });
}

void RandomizerMod::PublishSensors() {
    UpdateSnapshot([&](OverlaySnapshot& p_Snapshot) { p_Snapshot.sensorSummary = m_Sensors.Summary(); });
    PublishRows();
}

// The Status tab's Random values section: the AI values this mission rolled. "Biggest first" (on
// by default) lists the wildest first; off, by effect from much harder to much easier. Either way
// ties go by name. Rows with no effect are not shown (PublishRows logs them).
void RandomizerMod::DrawStatusDials(const OverlaySnapshot& p_Snapshot) {
    StatusHeading("Random values");

    if (!p_Snapshot.rows || p_Snapshot.rows->empty()) {
        if (p_Snapshot.hiddenRows > 0)
            StatusNone("No rolled values change anything this mission.");
        else
            StatusNone("Nothing rolled yet: the AI values this Freelancer mission rolled show here.");

        return;
    }

    // No ScrollY: the table is as tall as its rows and the window scrolls them (a
    // scrolling table under content taller than the window gets no height).
    constexpr ImGuiTableFlags s_TableFlags =
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;

    bool s_ExtremeFirst = m_ExtremeFirst;

    if (ImGui::Checkbox("Biggest first", &s_ExtremeFirst) && m_ExtremeFirstDebounce.Accept(ImGui::GetTime()))
        m_ExtremeFirst = s_ExtremeFirst;

    ImGui::SameLine();
    WrappedTextAvail("Tap Effect for what the words and colors mean, a row for what it does.");

    // Pointers into the shared rows, in display order.
    std::vector<const OverlayRow*> s_Order;

    for (const OverlayRow& s_Row : *p_Snapshot.rows)
        s_Order.push_back(&s_Row);

    // "Biggest first" on: fr::WilderFirst; off: fr::HarderFirst (much harder down to much
    // easier). Ties go by name, ignoring case, then by enumerator name, so the order never
    // depends on the input order.
    std::stable_sort(s_Order.begin(), s_Order.end(), [this](const OverlayRow* a, const OverlayRow* b) {
        const auto s_First = m_ExtremeFirst ? fr::WilderFirst : fr::HarderFirst;

        if (s_First(a->rating, b->rating))
            return true;

        if (s_First(b->rating, a->rating))
            return false;

        if (!fr::EqualsNoCase(a->name, b->name))
            return std::ranges::lexicographical_compare(a->name, b->name, {}, fr::LowerAscii, fr::LowerAscii);

        return a->paramName < b->paramName;
    });

    if (ImGui::BeginTable("##Dials", 6, s_TableFlags)) {
        const float s_Padding = 2.0f * ImGui::GetStyle().CellPadding.x;
        const auto s_Fit = [s_Padding](std::initializer_list<const char*> p_Texts) {
            float s_Width = 0.0f;

            for (const char* s_Text : p_Texts)
                s_Width = std::max(s_Width, ImGui::CalcTextSize(s_Text).x);

            return s_Width + s_Padding;
        };

        // Fixed columns sized to their content, so the stretch columns get the rest even at
        // 512 px. The stretch columns wrap their text at spaces; a status longer than its
        // column is shortened with "..." (the whole entry is in the row's tooltip).
        ImGui::TableSetupColumn(kEffectHeader, ImGuiTableColumnFlags_WidthFixed,
                                s_Fit({kEffectHeader, kWidestEffect[0], kWidestEffect[1], kWidestEffect[2]}));
        ImGui::TableSetupColumn(kDialHeader, ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("Freelancer value", ImGuiTableColumnFlags_WidthStretch, 4.0f);
        ImGui::TableSetupColumn("Unit", ImGuiTableColumnFlags_WidthFixed,
                                s_Fit({"Unit", "attention " ICON_MD_HELP_OUTLINE}));
        ImGui::TableSetupColumn("Multiplier", ImGuiTableColumnFlags_WidthFixed,
                                s_Fit({"Multiplier", "x0.0000", "varies"}));
        ImGui::TableSetupColumn("Kept?", ImGuiTableColumnFlags_WidthFixed, s_Fit({"Kept?", "held (60 s)"}));

        // TableHeadersRow by hand, so headers can explain themselves (a tap hovers on the Deck).
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);

        for (int i = 0; i < ImGui::TableGetColumnCount(); ++i) {
            ImGui::TableSetColumnIndex(i);
            ImGui::TableHeader(ImGui::TableGetColumnName(i));

            if (i == 0 && ImGui::IsItemHovered())
                DrawDialLegend(p_Snapshot.bands);
            else if (i == 1 && ImGui::IsItemHovered())
                ImGui::SetTooltip("Tap a value's name for what it does, or the rest of its row for "
                                  "every copy the mod changed.");
            else if (i == 3 && ImGui::IsItemHovered())
                ImGui::SetTooltip(ICON_MD_HELP_OUTLINE " marks a unit the mod worked out, not one the game confirmed.");
            else if (i == 5 && ImGui::IsItemHovered())
                ImGui::SetTooltip("Whether the game still had the new value when the mod checked.");
        }

        for (size_t i = 0; i < s_Order.size(); ++i) {
            const OverlayRow& s_Row = *s_Order[i];
            const ImVec4* s_Color = DialRowColor(s_Row.rating);

            if (s_Color)
                ImGui::PushStyleColor(ImGuiCol_Text, *s_Color);

            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            // One selectable spans the row, so a tap anywhere on it hovers; the column says which tooltip.
            ImGui::PushID(static_cast<int>(i));
            ImGui::Selectable("##row", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
            // Not while a drag that started on the row scrolls the window.
            const bool s_RowHovered = ImGui::IsItemHovered() && !m_Core.WindowDragging();
            ImGui::PopID();
            ImGui::SameLine(0.0f, 0.0f);

            if (s_Row.rating.level != fr::DialLevel::Normal)
                ImGui::Text("%s %s", DialIcon(s_Row.rating), fr::DialMarker(s_Row.rating).c_str());

            ImGui::TableNextColumn();
            WrappedTextAvail(s_Row.name);
            ImGui::TableNextColumn();
            WrappedTextAvail(s_Row.value);
            ImGui::TableNextColumn();
            WrappedTextAvail(fmt::format("{}{}", s_Row.unit.empty() ? "count" : s_Row.unit,
                                         s_Row.unitInferred ? " " ICON_MD_HELP_OUTLINE : ""));
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(s_Row.multiplier.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(FitText(s_Row.status, ImGui::GetContentRegionAvail().x).c_str());

            if (s_Color)
                ImGui::PopStyleColor();

            // After the pop, so tooltips use the default text color.
            if (s_RowHovered) {
                const int s_Column = ImGui::TableGetHoveredColumn();

                if (s_Column <= 1)
                    DrawDialAbout(s_Row);
                else
                    DrawDialDetails(s_Row.details);
            }
        }

        ImGui::EndTable();
    }
}

// Every template blueprint factory the game builds: while a map variant's load
// is armed, the blueprints that may hold Diana's briefing are copied (the game
// drops the blueprint once the factory is built). Otherwise one relaxed load.
DEFINE_DETOUR_WITH_CONTEXT(RandomizerMod, ZTemplateEntityBlueprintFactory*,
                           ZTemplateEntityBlueprintFactory_ZTemplateEntityBlueprintFactory,
                           ZTemplateEntityBlueprintFactory* th, STemplateEntityBlueprint* pTemplateEntityBlueprint,
                           ZResourcePending& /*ResourcePending*/
) {
    (void)p_Hook; // declared by DEFINE_DETOUR_WITH_CONTEXT
    load_fault::NoteFactoryBuilt();
    briefing_graphs::OnBlueprintBuilt(th, pTemplateEntityBlueprint);
    return HookResult<ZTemplateEntityBlueprintFactory*>(HookAction::Continue());
}

// Added with loot_amounts, crate_guns or the supplier walk, before the engine
// activates the entity: money items get their amount written (loot amounts)
// first; crate guns and the supplier walk hand offers spawned under options
// to their steering.
DEFINE_DETOUR_WITH_CONTEXT(RandomizerMod, void, ZEntityManager_ActivateEntity, ZEntityManager* /*th*/,
                           ZEntityRef* entity, void* /*a3*/) {
    (void)p_Hook; // declared by DEFINE_DETOUR_WITH_CONTEXT
    if (m_MoneyItems.OutputPinsOn())
        m_MoneyItems.OnActivateEntity(entity);

    if (m_CrateGuns.OutputPinsOn())
        m_CrateGuns.OnActivateEntity(entity);

    if (m_SupplierWalk.OffersOn())
        m_SupplierWalk.OnActivateEntity(entity);

    return HookResult<void>(HookAction::Continue());
}
