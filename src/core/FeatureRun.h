#pragma once

// How the plugin core runs a mod's per-event lists: pointers to the features that act on an event, in the order they
// act. F is the feature type; the list is fixed while anything runs it.
//
// Nothing here allocates, locks, copies a list or keeps state, since a pin list runs for every signal in the game, on
// several threads. So a handler may set off the same event again on its own thread: the inner run finishes, then the
// outer one goes on. An exception leaves the rest of the list unrun and reaches the caller as thrown.

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace fr {

// Calls p_Run(feature) for each feature.
template <typename F, typename Run>
void RunAll(std::span<F* const> p_List, Run&& p_Run) {
    for (F* const s_Feature : p_List)
        p_Run(*s_Feature);
}

// Calls p_Run(feature) for each feature p_Armed(feature) is true for, asked right before its call, until one returns
// true (it blocks the event). Returns whether one did.
template <typename F, typename Armed, typename Run>
bool RunUntilBlocked(std::span<F* const> p_List, Armed&& p_Armed, Run&& p_Run) {
    for (F* const s_Feature : p_List) {
        if (p_Armed(*s_Feature) && p_Run(*s_Feature))
            return true;
    }

    return false;
}

// Makes a list safe for the two above, once it is filled: drops null entries and every repeat of an earlier one, and
// returns how many it dropped.
template <typename F>
size_t CleanList(std::vector<F*>& p_List) {
    auto s_End = p_List.begin(); // of the entries kept

    for (F* const s_Feature : p_List) {
        if (s_Feature && std::find(p_List.begin(), s_End, s_Feature) == s_End)
            *s_End++ = s_Feature;
    }

    const size_t s_Dropped = static_cast<size_t>(p_List.end() - s_End);
    p_List.erase(s_End, p_List.end());
    return s_Dropped;
}

} // namespace fr
