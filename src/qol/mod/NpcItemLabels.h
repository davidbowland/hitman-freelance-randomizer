#pragma once

// The NPC item labels (npc_item_labels, npc_item_labels_range, npc_item_labels_keys, and the testing tool
// probe_npc_item_labels_all; the pure part is qol/core/NpcItemLabels.h, the judging is ItemOwnership::NpcLabelLines).
//
// Game thread (OnFrame, every frame of play): every kNpcLabelRefreshSeconds of game time it walks the activated actors;
// each non-crowd one within range of 47 has its live items read (ReadActorItems) and judged (a dead one too, for the
// log), and a living one gets a label when the judge names any. Between walks, the labeled actors' positions are
// re-read every frame. The labels go to the render thread under m_CacheMutex. The labels name the items as the game
// does (ItemOwnership::NpcLabelLines resolves each item's pro.repo Name_LOC through the game's text lookup, UiText.h),
// else by pro.repo's name.
//
// The one write to the game: a position read with a stale (dirty) world-transform cache has the engine refresh it
// (ReadPosition(..., true): ZSpatialEntity_UpdateCachedWorldMat, as GetObjectToWorldMatrix would). Only 47's and the
// actors labeled at the latest walk (alive then) are read that way, and between walks only while the engine still
// lists them as activated actors (re-read each frame: the SEH guard catches a fault, not a write into reused memory);
// the walk's distance filter reads the others' cache raw, and skips one that is stale.
//
// Render thread (Draw): each label is projected with WorldToScreen (skipped off screen) and drawn on ImGui's
// background draw list, its bottom edge at the projected point. Its lines are fr::JudgeNpcItems' (not-yet-owned items,
// then keys, each sorted by name; at most kNpcLabelMaxLines, the last "+N more" when more remain), one per line, each
// centered, white at kNpcLabelTextScale of the font size the HUD notices scale theirs from (HudNoticeFontScale), on
// a black box at kNpcLabelBgAlpha opacity.
// Nothing is drawn when OnFrame has not run for kNpcLabelStaleSeconds (pause, menus).
//
// The log ("npc labels:", log_loadout): the first ready walk, each actor once a mission (alive, items, label), item,
// label and alive changes, faults once per step, and a summary at scene clear. Actor lines and change lines are capped
// per mission, actor lines with a larger cap for actors that carry a not-yet-owned item or a key
// (fr::NpcLabelNotable); the summary counts the lines the caps suppressed.

#include "Feature.h"
#include "Guid.h"
#include "../core/NpcItemLabels.h"

#include <Glacier/ZEntity.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

class ZActor;

class NpcItemLabels final : public Feature {
public:
    // The mission's answer for one NPC's items (nullopt: not a Freelancer mission, or the judge is not ready).
    // p_All: every item (probe_npc_item_labels_all). p_NewWalk: the walk's first call (what 47 carries is read once
    // per walk).
    using LinesFn = std::function<std::optional<fr::NpcLabelReply>(std::span<const fr::Guid> p_Items, bool p_Keys,
                                                                   bool p_All, bool p_NewWalk)>;
    // pro.repo's name of an item, for the log (empty: unknown).
    using NameFn = std::function<std::string(const fr::Guid& p_Id)>;

    NpcItemLabels(LinesFn p_Lines, NameFn p_Name) : m_Lines(std::move(p_Lines)), m_Name(std::move(p_Name)) {}

    // At config load. p_All: label every item (probe_npc_item_labels_all; p_On is then on too).
    void Configure(bool p_On, bool p_Keys, double p_Range, bool p_All);

    // Game thread: forget the actors, clear the labels, log the mission's summary.
    void OnSceneClear(const SceneClear&) noexcept override;

    // Game thread, every frame of play.
    void OnFrame(double p_GameSeconds) noexcept override;

    // Render thread.
    void Draw() override;

    // Any thread: the NPCs seen carrying key p_Id this mission ("\"name\", ..."; empty: none).
    std::string KeySeenBy(const fr::Guid& p_Id) const;

private:
    struct Label {
        std::string text;
        float x, y, z; // the label's anchor: kNpcLabelHeadHeight above the actor's origin
        float distance;
    };

    struct Labeled {
        ZEntityType** entity;
        std::string text;
        float x, y, z; // the actor's origin
        float distance;
    };

    // One actor seen within range this mission.
    struct Seen {
        std::string name;
        std::string entityId;
        std::vector<fr::Guid> ids; // sorted, each once
        std::string text;
        bool alive = false;
        bool labeled = false;
    };

    void Refresh();
    void MoveLabels();
    void ClearLabels();
    void Publish();
    void Fault(const char* p_Step, uint32_t p_Code);
    std::string ItemText(const fr::Guid& p_Id) const;

    LinesFn m_Lines;
    NameFn m_Name;

    std::atomic<bool> m_On {false};
    std::atomic<bool> m_Keys {false};
    std::atomic<bool> m_All {false};
    std::atomic<double> m_Range {fr::kNpcLabelRangeDefault};
    std::atomic<int64_t> m_LastTick {0}; // steady_clock ticks of the last OnFrame

    // Game thread.
    double m_Since = 0.0; // game seconds since the last walk
    std::vector<Labeled> m_Labeled;
    std::map<ZEntityType**, Seen> m_Seen;
    std::set<std::string> m_FaultSteps;
    bool m_LoadLogged = false;
    uint32_t m_ActorLines = 0;        // actors that are not NpcLabelNotable
    uint32_t m_NotableActorLines = 0; // NpcLabelNotable actors
    uint32_t m_ChangeLines = 0;
    uint32_t m_ActorLinesSuppressed = 0;
    uint32_t m_ChangeLinesSuppressed = 0;
    uint32_t m_StaleSkips = 0; // walk reads skipped for a stale position cache
    uint32_t m_Refreshes = 0;
    uint32_t m_Faults = 0;
    double m_SlowestMs = 0.0;

    // The keys seen on NPCs this mission (m_KeyMutex): id -> actor names.
    mutable std::mutex m_KeyMutex;
    std::map<fr::Guid, std::set<std::string>> m_KeySeen;

    // The labels to draw (m_CacheMutex), far to near.
    std::mutex m_CacheMutex;
    std::vector<Label> m_Cache;
};
