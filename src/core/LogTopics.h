#pragma once

// The log file's switches: each line the mod writes about a feature belongs
// to one topic, and the topic's setting (SettingGroup::Logs, "Advanced:
// Logs") turns its lines on or off. The mod writes such a line with
// LogTo(fr::topics::..., ...) (common/ModLog.h); the essential lines (the
// mod loading, the settings it read, errors, the load fault recorder, and the
// target watch's few "target picks (game):", "target pool (mod):" and
// "target down" lines, randomizer/mod/TargetWatch.h) use Log and are always written.
//
// Each switch (log_*, "Log: ...", on by default) is for troubleshooting: one
// per feature a player can name (a settings group or two), holding the
// feature's decisions and every reason it did nothing or failed, enough to
// tell from a player's log what went wrong. Two features log under their own
// setting rather than a topic (LogIf): footsteps_investigate and
// backup_guard, whose lines are written whenever they run. So do four
// probes in Advanced > Testing tools (SettingGroup::Testing, off by default):
// the NPC movement recorder, probe_roles ("Record NPC movement (for mapping new variants)":
// randomizer/mod/RolesProbe.h, with the variant and crate spot lines), the effective-value
// check (probe_effective_values), the blend start probe (probe_blend_start) and
// the spawn probe (probe_hero_spawn).
// The fifth Testing tool, probe_npc_item_labels_all, changes what the NPC item
// labels show; their "npc labels:" lines stay under log_loadout.

#include <atomic>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

enum class Edition : uint8_t;

// One topic: its [settings] key and whether its lines are written. Each is an object in fr::topics, defined by the
// folder whose features write to it, so a new topic changes only its owner.
class LogTopic {
public:
    // Every topic is on until its switch is read, and when the ini doesn't hold it.
    static constexpr bool kOnByDefault = true;

    constexpr explicit LogTopic(std::string_view p_Key) : m_Key(p_Key) {}

    // Thread-safe, as is Set (the hooks run on several threads): one relaxed load.
    bool On() const noexcept { return m_On.load(std::memory_order_relaxed); }
    void Set(bool p_On) noexcept { m_On.store(p_On, std::memory_order_relaxed); }
    std::string_view Key() const noexcept { return m_Key; }

private:
    std::string_view m_Key;
    std::atomic<bool> m_On {kOnByDefault};
};

// constinit: ready before any code runs, whichever file logs first.
namespace topics {

// Level loads, campaign seeds, which features run.
inline constinit LogTopic Missions {"log_missions"};
// AI difficulty, guard senses, footsteps, sick spots, New York toilet fix.
inline constinit LogTopic AiDifficulty {"log_ai_difficulty"};

// The quality-of-life features' (Randomizer and Essentials); the randomizer's own features write to them too.

// Random loadout, free items, lockpick when you bring none, gear put away.
inline constinit LogTopic Loadout {"log_loadout"};
// Supplier steering and force pick, supply crate items and guns.
inline constinit LogTopic SupplierCrates {"log_supplier_crates"};
// Weapon rarities, holstering, melee in briefcases, legal sniper rifles.
inline constinit LogTopic Weapons {"log_weapons"};
// The prestige card shuffle, the Arrange Meeting fix.
inline constinit LogTopic PrestigeCards {"log_prestige_cards"};
// Payouts and loot amounts set, loot paid, merces gains, read faults, death penalties.
inline constinit LogTopic Money {"log_money"};
// The bird's nest coin, the supply crate's coin, the fishing script and gear slots.
inline constinit LogTopic Safehouse {"log_safehouse"};

} // namespace topics

// The topics above in the order a mod reads their switches (LoadLogTopics). The Randomizer has more
// (RandomizerLogTopics.h).
std::span<LogTopic* const> SharedLogTopics();

// Sets each topic from its switch, in p_Topics' order. p_LoadBool reads a key given its default, and writes the
// default when the ini doesn't hold the key. A topic whose switch p_Edition has no settings row for is neither read
// nor changed: Freelancer Essentials' ini holds no Randomizer-only log_* key.
void LoadLogTopics(std::span<LogTopic* const> p_Topics, Edition p_Edition,
                   const std::function<bool(std::string_view p_Key, bool p_Default)>& p_LoadBool);

// The keys of the topics that are off, in p_Topics' order: "log_loadout, log_money".
std::string LogTopicsOff(std::span<LogTopic* const> p_Topics);

} // namespace fr
