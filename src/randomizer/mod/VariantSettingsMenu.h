#pragma once

// The Randomizer's parts of the Settings and New tabs (SettingsMenuExtension): the map
// variant chances under a heading per map, each map's chances kept at 100 %
// at most as one is edited, and the variants that can't come up this session
// marked (unavailable), grayed out, and kept out of variant_force's list.
// Owned by RandomizerMod, which hands it to the settings menu
// (Mod::MenuExtension).

#include "FullVariant.h"
#include "SettingsMenu.h"

#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

class VariantSettingsMenu final : public SettingsMenuExtension {
public:
    // The map variant options (VariantOption::name) that can't come up this
    // session, and why (fr::FullOptionAvailability, never Available).
    using UnavailableOptions = std::map<std::string, fr::FullAvailability>;

    // Game thread, at Init: their chances are grayed out, and variant_force
    // can't pick them.
    void SetUnavailable(UnavailableOptions p_Options);

    // Render thread (SettingsMenuExtension).
    void BeginFrame() override;
    void DrawLegends(const std::vector<const fr::SettingInfo*>& p_Rows) const override;
    bool DrawGroupRows(SettingsMenu& p_Menu, const fr::SettingGroup& p_Group,
                       const std::vector<const fr::SettingInfo*>& p_Rows) override;
    void AfterCommit(SettingsMenu& p_Menu, const fr::SettingInfo& p_Info, const std::string& p_Text) override;
    std::string_view Mark(const fr::SettingInfo& p_Info, std::string_view p_Choice) const override;
    void Tooltip(const fr::SettingInfo& p_Info) const override;
    bool ChoiceDisabled(const fr::SettingInfo& p_Info, std::string_view p_Choice) const override;

private:
    // The legends of the marks these rows have, in both tabs.
    void DrawMarkLegends(const std::vector<const fr::SettingInfo*>& p_Rows) const;
    // The map variant chances among p_Rows, under a heading per map.
    void DrawVariantPlaces(SettingsMenu& p_Menu, const std::vector<const fr::SettingInfo*>& p_Rows);
    // A variant chance also lowers the other chances of its map so they add up to 100 % at most (each lowered
    // one written too).
    void FitVariantChances(SettingsMenu& p_Menu, const fr::SettingInfo& p_Info, const std::string& p_Text);
    // A variant chance row whose option can't come up this session.
    bool RowMissing(const fr::SettingInfo& p_Info) const;

    std::mutex m_Mutex;           // guards m_Missing
    UnavailableOptions m_Missing; // SetUnavailable's options

    // Render thread only.
    UnavailableOptions m_MissingNow; // m_Missing, copied once a frame (BeginFrame)
};
