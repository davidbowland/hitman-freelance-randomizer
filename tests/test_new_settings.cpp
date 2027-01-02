#include "doctest.h"

#include "NewSettings.h"
#include "support/ModSettingsTestUtil.h"

#include <algorithm>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using fr::test::kEditions;
using fr::test::SettingsOf;
using Keys = std::vector<std::string_view>;

namespace {

const fr::ModSettings& Randomizer() {
    return SettingsOf(fr::Edition::Randomizer);
}

// The keys of an ini every row was written to, without p_Missing.
std::set<std::string_view> IniWithout(const fr::ModSettings& p_Mod, const Keys& p_Missing) {
    std::set<std::string_view> s_Ini;

    for (const fr::SettingInfo* s_Info : p_Mod.rows)
        s_Ini.insert(s_Info->key);

    for (const std::string_view s_Key : p_Missing)
        REQUIRE(s_Ini.erase(s_Key) == 1);

    return s_Ini;
}

Keys KeysOf(const std::vector<const fr::SettingInfo*>& p_Rows) {
    Keys s_Keys;

    for (const fr::SettingInfo* s_Info : p_Rows)
        s_Keys.push_back(s_Info->key);

    return s_Keys;
}

Keys FindNew(const fr::ModSettings& p_Mod, bool p_ExistingInstall, const std::set<std::string_view>& p_Ini,
             std::string_view p_Stored = {}) {
    return KeysOf(fr::FindNewSettings(
        p_Mod, p_ExistingInstall, [&](std::string_view p_Key) { return p_Ini.contains(p_Key); }, p_Stored));
}

// The New tab's rows, group by group, for these new keys.
std::vector<fr::NewSettingGroup> Arranged(const fr::ModSettings& p_Mod, std::string_view p_New) {
    return fr::ArrangeNewSettings(p_Mod, fr::StoredNewSettings(p_Mod, p_New));
}

// "+key" for a new row, "+key?" with its help, "key" for a switch shown for context.
std::vector<std::string> RowsText(const fr::NewSettingGroup& p_Group) {
    std::vector<std::string> s_Out;

    for (const fr::NewSettingRow& s_Row : p_Group.rows)
        s_Out.push_back((s_Row.isNew ? "+" : "") + std::string(s_Row.info->key) + (s_Row.showHelp ? "?" : ""));

    return s_Out;
}

} // namespace

TEST_CASE("new settings: a new install has none") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        CHECK(FindNew(SettingsOf(e), false, {}).empty());
        // Mod enabled is written before the list is made.
        CHECK(FindNew(SettingsOf(e), false, {"enabled"}).empty());
    }
}

TEST_CASE("new settings: an ini whose mod was never on has none") {
    // What a start with the mod off writes.
    std::set<std::string_view> ini {"full_map_variants"};

    for (const fr::SettingInfo* info : fr::SettingGroupRows(Randomizer(), fr::groups::General))
        ini.insert(info->key);

    CHECK(FindNew(Randomizer(), true, ini).empty());

    // The first start with the mod on writes the rest, the logs included: a key missing after that is new.
    ini = IniWithout(Randomizer(), {"grant_fish"});
    CHECK(FindNew(Randomizer(), true, ini) == Keys {"grant_fish"});
}

TEST_CASE("new settings: the keys an existing ini lacks, in the tab's order, never a log or testing tool") {
    CHECK(FindNew(Randomizer(), true, IniWithout(Randomizer(), {})).empty());
    CHECK(FindNew(Randomizer(), true,
                  IniWithout(Randomizer(), {"walk_past_npcs", "grant_fish", "log_money", "probe_roles"})) ==
          Keys {"grant_fish", "walk_past_npcs"});
    // One of General's is announced too.
    CHECK(FindNew(Randomizer(), true, IniWithout(Randomizer(), {"update_channel"})) == Keys {"update_channel"});

    // In every mod, each row but the logs and testing tools is new when it alone is missing.
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::ModSettings& mod = SettingsOf(e);

        for (const fr::SettingInfo* info : mod.rows) {
            CAPTURE(info->key);
            const bool advanced = fr::SettingSectionOf(mod, fr::DisplayGroup(mod, *info)) == &fr::sections::Advanced;
            CHECK(FindNew(mod, true, IniWithout(mod, {info->key})) == (advanced ? Keys {} : Keys {info->key}));
        }
    }
}

TEST_CASE("new settings: the stored list is kept and grows") {
    const std::set<std::string_view> full = IniWithout(Randomizer(), {});

    // No longer missing from the ini: still new until the player says so.
    CHECK(FindNew(Randomizer(), true, full, "grant_fish,walk_past_npcs") == Keys {"grant_fish", "walk_past_npcs"});
    // Another update, one of whose keys is stored already.
    CHECK(FindNew(Randomizer(), true, IniWithout(Randomizer(), {"door_locks", "grant_fish"}),
                  "walk_past_npcs,grant_fish") == Keys {"grant_fish", "door_locks", "walk_past_npcs"});
    // Keys the mod doesn't have, its log rows, repeats and stray spaces.
    CHECK(FindNew(Randomizer(), true, full, " walk_past_npcs , no_such_key,,log_money,grant_fish,walk_past_npcs,") ==
          Keys {"grant_fish", "walk_past_npcs"});
    CHECK(FindNew(SettingsOf(fr::Edition::Footsteps), true, IniWithout(SettingsOf(fr::Edition::Footsteps), {}),
                  "grant_fish")
              .empty());
}

TEST_CASE("new settings: the stored text reads back as the same list") {
    for (const Keys& missing : {Keys {}, Keys {"grant_fish"}, Keys {"walk_past_npcs", "door_locks", "grant_fish"}}) {
        const std::set<std::string_view> ini = IniWithout(Randomizer(), missing);
        const auto rows =
            fr::FindNewSettings(Randomizer(), true, [&](std::string_view key) { return ini.contains(key); }, {});
        CHECK(rows.size() == missing.size());
        CHECK(fr::StoredNewSettings(Randomizer(), fr::NewSettingsText(rows)) == rows);
    }
}

TEST_CASE("new settings: a switch that isn't new is shown above its new row, without help") {
    const auto groups = Arranged(Randomizer(), "door_locks_share_max");
    REQUIRE(groups.size() == 1);
    CHECK(RowsText(groups[0]) == std::vector<std::string> {"door_locks", "+door_locks_share_max?"});

    // Every switch up the chain, the topmost first; once for two rows that share one.
    const auto steps = Arranged(Randomizer(), "footsteps_investigate_chance,footsteps_walk_range");
    REQUIRE(steps.size() == 1);
    CHECK(RowsText(steps[0]) == std::vector<std::string> {"footsteps", "footsteps_investigate",
                                                          "+footsteps_investigate_chance?", "+footsteps_walk_range?"});
}

TEST_CASE("new settings: a new row under a new switch leaves its help to the tooltip") {
    const auto groups = Arranged(Randomizer(), "door_locks,door_locks_share_min,door_locks_share_max");
    REQUIRE(groups.size() == 1);
    CHECK(RowsText(groups[0]) ==
          std::vector<std::string> {"+door_locks?", "+door_locks_share_min", "+door_locks_share_max"});
}

TEST_CASE("new settings: a switch two groups need is shown in the first only") {
    // Random loadout is in Loadout; Random briefcase chance, which it also switches, is in Briefcases.
    const auto alone = Arranged(Randomizer(), "random_loadout_briefcase_chance");
    REQUIRE(alone.size() == 1);
    CHECK(alone[0].group == &fr::groups::Briefcases);
    CHECK(RowsText(alone[0]) == std::vector<std::string> {"random_loadout", "+random_loadout_briefcase_chance?"});

    const auto both = Arranged(Randomizer(), "random_loadout_lockpick_first,random_loadout_briefcase_chance");
    REQUIRE(both.size() == 2);
    CHECK(RowsText(both[0]) == std::vector<std::string> {"random_loadout", "+random_loadout_lockpick_first?"});
    CHECK(RowsText(both[1]) == std::vector<std::string> {"+random_loadout_briefcase_chance?"});
}

TEST_CASE("new settings: each new row is arranged once, under every switch it needs") {
    for (const fr::Edition e : kEditions) {
        CAPTURE(e);
        const fr::ModSettings& mod = SettingsOf(e);

        for (const fr::SettingInfo* info : mod.rows) {
            CAPTURE(info->key);
            std::vector<std::string_view> shown;
            size_t news = 0;

            for (const fr::NewSettingGroup& group : Arranged(mod, info->key)) {
                for (const fr::NewSettingRow& row : group.rows) {
                    // Its switch, if the mod has it, came before it.
                    const std::string_view parent = fr::SettingParent(mod, *row.info);

                    if (fr::FindSetting(mod, parent))
                        CHECK(std::find(shown.begin(), shown.end(), parent) != shown.end());

                    CHECK(std::find(shown.begin(), shown.end(), row.info->key) == shown.end());
                    shown.push_back(row.info->key);
                    news += row.isNew ? 1 : 0;
                }
            }

            const bool advanced = fr::SettingSectionOf(mod, fr::DisplayGroup(mod, *info)) == &fr::sections::Advanced;
            CHECK(news == (advanced ? 0 : 1));
        }
    }
}

TEST_CASE("new settings: a heading names the section unless the group stands for it") {
    const auto groups = Arranged(Randomizer(), "door_locks,auto_update");
    REQUIRE(groups.size() == 2);
    CHECK(groups[0].heading == fr::groups::General.name);
    CHECK(groups[1].heading == std::string(fr::sections::Maps.name) + " > " + std::string(fr::groups::Doors.name));

    const auto lone = Arranged(SettingsOf(fr::Edition::Essentials), "grant_fish");
    REQUIRE(lone.size() == 1);
    CHECK(lone[0].heading == fr::groups::FreeItems.name);
}

TEST_CASE("new settings: the count in words") {
    CHECK(fr::NewSettingsCount(1) == "1 new setting");
    CHECK(fr::NewSettingsCount(2) == "2 new settings");
    CHECK(fr::NewSettingsCount(12) == "12 new settings");
}
