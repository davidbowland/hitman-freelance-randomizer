#pragma once

// Pure part of the pickup notice (pickup_notice; glue in qol/mod/ItemOwnership.cpp, which judges each ItemPickedUp of
// a Freelancer mission, and qol/mod/PickupNoticeShow.cpp, which shows the text above the held item).
//
// When 47 picks up an item that could go on the gear wall or into the Freelancer tools but the player does not own
// it yet, the screen shows a notice for a few seconds (PickupNoticeLines: "UNOWNED WEAPON" or "UNOWNED TOOL" over the
// item's name): the first time each item is picked up in a mission, and again for that item only once five minutes
// of play have passed since its own last notice (PickupNoticeGate).
//
// - Could be kept (PickupItemKeepable): pro.repo gives it an Evergreen_Rarity (the game drops every item without one
//   before the safehouse; ItemGrants.h) and it is not merces (IsMercesItem: merces is paid out, never kept). Gear
//   wall items and Freelancer tools (ItemKinds.h IsFreelancerTool) both have one.
// - Owned: the CPD's lists as crate_items reads them (CrateOwnedItems: PersistentItems, TransientItems,
//   InventoryItems, AwardedItems), by id or by pro.repo name (CrateItemListed), or through the item's level/wall
//   twin (PickupTwinOf): a level copy and the wall's copy of one item have two ids.
// - Excluded: what the mod itself hands 47 (the random loadout's packed and planned items, wall loans, the free items
//   and the lockpick grant's items), whose deliveries raise ItemPickedUp too.

#include "Guid.h"
#include "HudNotice.h"
#include "ItemKinds.h"
#include "Utf8Cut.h"
#include "WordWrap.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fr {

// What pro.repo says about one item.
struct PickupItemFacts {
    std::string name;    // Title, else CommonName (the owned-by-name match)
    int32_t rarity = 0;  // Evergreen_Rarity (0: none)
    bool merces = false; // IsMercesItem
    bool key = false;    // a key or keycard (PickupItemIsKey)
    bool weapon = false; // a melee weapon or a firearm (PickupItemIsWeapon); else the notice calls it a tool
    std::string nameLoc; // Name_LOC: the localization key of the game's name for it (empty: none)
    std::string display; // the game's name for it, from nameLoc (PickupNoticeJudge::SetDisplay; empty: not known)
};

// Has a place on the gear wall or in the Freelancer tools: a rarity, not merces.
bool PickupItemKeepable(const PickupItemFacts& item);

// A key or keycard by pro.repo's InventoryCategoryIcon and ItemType (LevelItemCategory "key"), and not merces.
bool PickupItemIsKey(std::string_view icon, std::string_view itemType, bool merces);

// The other id of an item the game files hold as a level copy and a wall ("_persistent") copy: the option
// templates named <item> and <item>_persistent in src/randomizer/core/CrateItemBoxes.inc (the ICA Titanium Crowbar, the
// Kalmer 2, the Outstanding Service coin, the Lockpick S3). Empty: no twin known.
std::optional<Guid> PickupTwinOf(const Guid& item);

// A weapon for the notice's heading, by pro.repo's InventoryCategoryIcon (any case): a firearm (IsFirearmIcon:
// pistol, smg, assaultrifle, shotgun, sniperrifle, sniper) or a melee weapon ("melee"). Anything else (poisons,
// explosives, lockpicks, coins, distractions, ...) is a tool.
bool PickupItemIsWeapon(std::string_view icon);

// The notice's two lines: a small heading over the item's name.
struct PickupNoticeLines {
    std::string heading; // "UNOWNED WEAPON" or "UNOWNED TOOL"
    std::string name;    // the item's name, trimmed

    bool Empty() const { return name.empty(); }
};

// The notice for an item of this name (trimmed): "UNOWNED WEAPON" when weapon, else "UNOWNED TOOL".
PickupNoticeLines MakePickupNoticeLines(std::string_view name, bool weapon);

// The notice's place on screen (HudNoticeBox): bottom right, above the game's outline of the held item,
// whose top is at y 638 on the Deck (1280 x 800). A notice card (NoticeCard.h) reaches down over it and is drawn on top
// of it. They meet only when a small mod's update card shows in a mission beside Freelancer Essentials.
inline constexpr float kPickupNoticeRiseUnits = 261.0f; // its bottom edge above the viewport's (174 px on the Deck)
HudBox PickupNoticeBox(float p_PosX, float p_PosY, float p_W, float p_H, float p_BoxWidth, float p_BoxHeight);

// p_Text in at most p_MaxLines lines no wider than p_Width by p_Measure (a string's width), broken at spaces
// (WrapWords). The last line ends in "..." when text is left out after it, and so does a word cut to fit the width.
// Only "..." alone can be wider than p_Width.
template <class Measure>
std::vector<std::string> WrapCapped(std::string_view p_Text, float p_Width, size_t p_MaxLines, Measure&& p_Measure) {
    const std::vector<std::string_view> s_Wrapped = WrapWords(p_Text, p_Width, p_Measure);
    const size_t s_Kept = std::min(s_Wrapped.size(), p_MaxLines);
    const bool s_LeftOut = std::any_of(s_Wrapped.begin() + static_cast<std::ptrdiff_t>(s_Kept), s_Wrapped.end(),
                                       [](std::string_view p_Line) { return !p_Line.empty(); });
    std::vector<std::string> s_Lines;
    s_Lines.reserve(s_Kept);

    for (size_t i = 0; i < s_Kept; ++i) {
        std::string s_Line(s_Wrapped[i]);

        if ((s_LeftOut && i + 1 == s_Kept) || p_Measure(std::string_view(s_Line)) > p_Width) {
            while (!s_Line.empty() && p_Measure(std::string_view(s_Line + "...")) > p_Width)
                s_Line.resize(Utf8Cut(s_Line, s_Line.size() - 1));

            while (!s_Line.empty() && s_Line.back() == ' ')
                s_Line.pop_back();

            s_Line += "...";
        }

        s_Lines.push_back(std::move(s_Line));
    }

    return s_Lines;
}

// For the log: "UNOWNED WEAPON: Sieger 300 Viper".
std::string PickupNoticeLogText(const PickupNoticeLines& lines);

enum class PickupVerdict : uint8_t {
    Notice,    // not yet owned: show it
    Unknown,   // not a pro.repo item (or nothing known yet)
    NoPlace,   // no place on the wall or in the tools (no rarity, or merces)
    OwnedId,   // owned: the lists name this id
    OwnedName, // owned: an item of the same pro.repo name is listed
    OwnedTwin, // owned: its level/wall twin is listed
    Excluded,  // the mod's own item
    Carried,   // 47 carries it now (or an item of the same name, not for keys, or its level/wall twin)
};

// For the log: "not yet owned", "owned (its level/wall twin)", ...
const char* PickupVerdictName(PickupVerdict verdict);

struct PickupJudgment {
    PickupVerdict verdict = PickupVerdict::Unknown;
    PickupNoticeLines notice; // with Notice, MakePickupNoticeLines; else empty
};

// What 47 carries, folded for PickupNoticeJudge::JudgeCarrying (PickupNoticeJudge::CarriedSet).
using PickupCarried = CrateOwnedItems;

// For the log when a mission's judge cannot be built: what is lost, by which features are on ("no pickup notices
// this mission", "no NPC labels this mission", or both).
std::string PickupJudgeLostText(bool notices, bool labels);

// One mission's judge: whether a pickup qualifies. Whether a qualifying pickup is shown is PickupNoticeGate's call.
class PickupNoticeJudge {
public:
    // A new mission: the pro.repo items (any order) and the ids the CPD lists as owned (repeats allowed); what was
    // excluded is forgotten.
    void Reset(std::vector<std::pair<Guid, PickupItemFacts>> items, const std::vector<Guid>& owned);

    // An id the mod hands 47 itself this mission.
    void Exclude(const Guid& id);

    // An ItemPickedUp of id; eventName: the event's ItemName (the name the player knows; pro.repo's when empty).
    // carried: what 47 carries now (HeroItemLedger::Carried), checked after the owned lists by id, by name and
    // through the twin, as they are (Carried); the pickup notice passes none.
    PickupJudgment Judge(const Guid& id, std::string_view eventName, std::span<const Guid> carried = {}) const;

    // What 47 carries, folded once (by id and by pro.repo name, as the owned lists are) for many judgments.
    PickupCarried CarriedSet(std::span<const Guid> carried) const;

    // Whether carried (folded by CarriedSet) holds id, an item of its pro.repo name, or its level/wall twin: Judge's
    // Carried test alone, whatever else Judge would say (for keys, which have no place on the wall). A key
    // (PickupItemFacts::key) matches by id or twin only, never by name: many keys share one ("Keycard").
    bool Carrying(const Guid& id, const PickupCarried& carried) const;

    // Judge with the carried items already folded by CarriedSet.
    PickupJudgment JudgeCarrying(const Guid& id, std::string_view eventName, const PickupCarried& carried) const;

    // pro.repo's facts about id, or null when pro.repo does not know it.
    const PickupItemFacts* Facts(const Guid& id) const;

    // The game's name for id (its nameLoc resolved; the NPC labels show it). False: pro.repo does not know id.
    bool SetDisplay(const Guid& id, std::string display);

    // For the log: the pro.repo items and the distinct owned ids.
    size_t ItemCount() const { return m_Items.size(); }
    size_t OwnedIdCount() const { return m_Owned.ids.size(); }

private:
    // Whether owned (by the lists or the carried items) lists id, an item of its name, or its twin.
    CrateOwnedBy Listed(const CrateOwnedItems& owned, const Guid& id, const PickupItemFacts& item, bool* twin) const;

    std::vector<std::pair<Guid, PickupItemFacts>> m_Items; // sorted by id
    CrateOwnedItems m_Owned;
    std::vector<Guid> m_Excluded;
};

// How long a notice stays on screen.
inline constexpr double kPickupNoticeSeconds = 3.0;
// After an item's notice shows, the same item (or its level/wall twin) shows none for this long (seconds of play: the
// mod's Tick game time). Other items are not held back.
inline constexpr double kPickupNoticeCooldownSeconds = 5.0 * 60.0;

enum class PickupGateVerdict : uint8_t {
    Show,     // shown: the item's own cooldown starts
    Cooldown, // the same item (or its level/wall twin) showed less than kPickupNoticeCooldownSeconds ago this mission
};

// For the log: "shown", "same item shown less than 5 minutes ago".
const char* PickupGateVerdictName(PickupGateVerdict verdict);

// Whether a qualifying pickup (a Notice from PickupNoticeJudge) is shown.
//
// - Per item: an item's first pickup in a mission shows. Its later pickups show again only once
//   kPickupNoticeCooldownSeconds of play have passed since its own last notice. An item and its PickupTwinOf twin
//   are one item. A refused pickup does not restart the item's cooldown.
// - Other items are not held back: each shows when it qualifies, and the newest notice replaces the one on screen.
// - Per mission: NewMission forgets every item's last notice (a restart is a new mission).
class PickupNoticeGate {
public:
    void NewMission() { m_Shown.clear(); }

    // Seconds of play passed (negative counts as none).
    void Advance(double seconds);

    PickupGateVerdict Offer(const Guid& id);

    // Seconds left of id's own cooldown (it or its twin; 0: none, or not shown this mission).
    double CooldownLeft(const Guid& id) const;

private:
    struct Shown {
        Guid id;
        double at = 0.0; // m_Clock when its notice last showed
    };

    // The entry for id or its twin, or null.
    const Shown* Find(const Guid& id) const;

    std::vector<Shown> m_Shown; // this mission's shown items
    double m_Clock = 0.0;       // seconds of play
};

// The supplier's briefcase deliveries of one mission. A large item bought from a supplier reaches 47 inside an ICA
// Briefcase, unless the game puts it on his back: then its own ItemPickedUp is an ordinary pickup. In a briefcase
// ("Purchased item actions".Item -> PlaceIntoContainerItemInstant), ItemPickedUp names only the briefcase,
// and the item's own ItemPickedUp comes when 47 takes it out. The item is judged when the supplier places it (its
// notice then goes to PickupNoticeGate like any pickup's), and its take-out shows no second notice.
//
// - A delivery is one item entity; the game may signal it more than once (NewDelivery says the first time).
// - Each delivery whose item was judged a Notice is marked (whether the gate then showed it or held it back): the
//   next ItemPickedUp of that item (or its level/wall twin) is its take-out and spends the mark (TakeOut). Two
//   deliveries of one item are two marks. Later pickups of it are ordinary pickups (the gate's cooldown applies).
// - NewMission forgets every delivery and mark.
class PickupBriefcaseMarks {
public:
    void NewMission();

    // A purchased item placed into the briefcase; delivery names it (its entity). False: this delivery was seen
    // already this mission.
    bool NewDelivery(uint64_t delivery);

    // A delivery of id was judged a Notice.
    void Mark(const Guid& id);

    // An ItemPickedUp of id: true, and one mark spent, when id or its twin is marked (47 took it out of the
    // briefcase); false: an ordinary pickup.
    bool TakeOut(const Guid& id);

    // For the log: marks not yet spent.
    size_t Marked() const { return m_Marks.size(); }

private:
    std::vector<uint64_t> m_Deliveries; // this mission's delivered item entities
    std::vector<Guid> m_Marks;          // one per noticed delivery not yet taken out
};

} // namespace fr
