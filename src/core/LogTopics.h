#pragma once

// The log file's switches: each line the mod writes about a feature belongs to one topic, and the topic's setting
// (groups::Logs, "Advanced: Logs") turns its lines on or off. The mod writes such a line with LogTo(fr::topics::...,
// ...) (common/ModLog.h); the essential lines (the mod loading, the settings it read, errors, and the few a feature
// says are always written) use Log.
//
// Each switch (log_*, "Log: ...", on by default) is for troubleshooting: one per feature a player can name (a settings
// group or two), holding the feature's decisions and every reason it did nothing or failed, enough to tell from a
// player's log what went wrong. A feature may log under its own setting instead of a topic (LogIf).
//
// This file defines only the topics that shared code or several mods' features write to. The others are beside their
// owners' settings: qol/core/QolLogTopics.h and randomizer/core/RandomizerLogTopics.h.

#include <atomic>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace fr {

struct ModSettings; // ModSettings.h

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

// Level loads, campaign seeds, which features run, keycard readers and keys made legal.
inline constinit LogTopic Missions {"log_missions"};
// How NPCs behave: whatever the mod changes in it.
inline constinit LogTopic AiDifficulty {"log_ai_difficulty"};

} // namespace topics

// Sets each of the mod's topics from its switch, in the mod's read order (ModSettings::topicsToLoad). p_LoadBool reads
// a key given its default, and writes the default when the ini doesn't hold the key. A topic whose switch the mod has
// no settings row for is neither read nor changed.
void LoadLogTopics(const ModSettings& p_Mod,
                   const std::function<bool(std::string_view p_Key, bool p_Default)>& p_LoadBool);

// The keys of the topics that are off, in p_Topics' order: "log_loadout, log_money".
std::string LogTopicsOff(std::span<LogTopic* const> p_Topics);

} // namespace fr
