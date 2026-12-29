#pragma once

#include "Update.h"

namespace fr {

// The settings the plugin core reads: the mod switch and the updater. The log switches are in their topics
// (LogTopics.h). A feature's own settings are in its owner's config.
struct Config {
    bool enabled = true;
    // The updater (check_for_updates, update_channel, auto_update). The plugin
    // reads them once at game start and the menu changes them at once; these
    // fields hold what was read from the ini, for the settings table.
    bool checkForUpdates = true;
    bool autoUpdate = false;
    UpdateChannel updateChannel = UpdateChannel::Stable;
};

} // namespace fr
