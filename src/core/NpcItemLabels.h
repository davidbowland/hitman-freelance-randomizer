#pragma once

// Pure part of the NPC item labels (npc_item_labels; glue in mod/NpcItemLabels.cpp, which reads the actors and draws,
// and mod/RandomLoadout.cpp, which owns the mission's PickupNoticeJudge and 47's item ledger).
//
// In a Freelancer mission, each living, non-crowd NPC near 47 gets a short label over the head naming the items it
// carries that the player could keep (PickupItemKeepable) but does not own: not in the CPD's lists (by id, name or
// level/wall twin), not one of the mod's own items, and not carried by 47 now. With npc_item_labels_keys, the label
// also names the NPC's keys and keycards (PickupItemFacts::key) that 47 does not carry now (by id or level/wall twin
// only, not by name as for the other items: many keys share a name; a key has no place on the wall, so only carrying
// it counts).

#include "Guid.h"
#include "PickupNotice.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace fr {

inline constexpr double kNpcLabelRefreshSeconds = 0.25; // game seconds between walks of the actors
inline constexpr double kNpcLabelStaleSeconds = 0.2;    // real seconds without a Tick: labels hidden
inline constexpr float kNpcLabelHeadHeight = 2.1f;      // m above the actor's origin (Z is up)
inline constexpr float kNpcLabelTextScale = 0.85f;      // of the pickup notice's text size
inline constexpr float kNpcLabelBgAlpha = 0.85f;        // the label box's background opacity (1: opaque black)
inline constexpr size_t kNpcLabelMaxLines = 3;          // then "+N more"
inline constexpr double kNpcLabelRangeDefault = 20.0;
inline constexpr double kNpcLabelRangeMin = 5.0;
inline constexpr double kNpcLabelRangeMax = 50.0;
inline constexpr double kNpcLabelRangeStep = 5.0; // the range moves in steps of this (the menu's slider too)

enum class NpcItemVerdict : uint8_t { Unowned, Key, Skip };

struct NpcItemJudgment {
    NpcItemVerdict verdict = NpcItemVerdict::Skip;
    PickupVerdict why = PickupVerdict::Unknown; // the judge's verdict, for the log
    // The game's name (PickupItemFacts::display), else pro.repo's; trimmed (empty: not a pro.repo item).
    std::string name;
    bool key = false;     // a key or keycard (PickupItemFacts::key)
    bool carried = false; // a key 47 carries now (PickupNoticeJudge::Carrying)
};

// One item an NPC carries: Unowned (the judge says Notice), else Key (keys on, a key, and 47 does not carry it), else
// Skip.
NpcItemJudgment JudgeNpcItem(const PickupNoticeJudge& judge, const Guid& id, std::span<const Guid> carried, bool keys);

// For the log: "not yet owned", "key", "key (on 47 now)", "key (keys off)", else the judge's PickupVerdictName.
std::string NpcItemVerdictName(const NpcItemJudgment& item);

// One NPC's items judged: each distinct id once (in the order given), and the label's lines.
struct NpcItemLabel {
    std::vector<std::pair<Guid, NpcItemJudgment>> items;
    std::vector<std::string> lines; // empty: no label
};

// The label's lines: distinct names (NpcItemJudgment::name: the game's where known), Unowned ones first, then Key
// ones, each group sorted by name; at most kNpcLabelMaxLines, the last replaced by "+N more" when more remain.
NpcItemLabel JudgeNpcItems(const PickupNoticeJudge& judge, std::span<const Guid> items, std::span<const Guid> carried,
                           bool keys);

// The mission's answer for one NPC (RandomLoadout::NpcLabelLines), with the judge's sizes for the log.
struct NpcLabelReply {
    NpcItemLabel label;
    size_t repoItems = 0; // pro.repo items the judge knows
    size_t ownedIds = 0;  // distinct ids the CPD lists as owned
    size_t carried = 0;   // ids 47 carries now
};

// JudgeNpcItems with what 47 carries already folded (PickupNoticeJudge::CarriedSet): one fold for a walk's actors.
NpcItemLabel JudgeNpcItemsCarrying(const PickupNoticeJudge& judge, std::span<const Guid> items,
                                   const PickupCarried& carried, bool keys);

// For the log's caps: the NPC carries an item the label names as not yet owned, or a key (keys on or off).
bool NpcLabelNotable(const NpcItemLabel& label);

// JudgeNpcItems' lines alone.
std::vector<std::string> NpcLabelLines(const PickupNoticeJudge& judge, std::span<const Guid> items,
                                       std::span<const Guid> carried, bool keys);

// The lines joined with '\n'.
std::string NpcLabelText(std::span<const std::string> lines);

// The range from the ini, as the menu's slider writes it (NormalizeSettingNumber): clamped to [kNpcLabelRangeMin,
// kNpcLabelRangeMax] (3 is 5, 51 is 50) and snapped to the nearest multiple of kNpcLabelRangeStep (12 is 10, 12.5 is
// 15); NaN or infinite: the default.
double ClampNpcLabelRange(double meters);

} // namespace fr
