#pragma once

// The overlay's Settings tab: every row of the mod's fr::ModSettings, under section
// headings (fr::SettingSection, never folded) in folding groups (a group that
// stands for its section, fr::SettingGroupIsSection, sits right under the
// heading; a checklist row folds too), with the ini's current value, a tooltip,
// a reset per section (two taps), and a mark on values changed since the mod
// last read the ini. The settings an update added (NewSettings.h) are marked
// there, and a tab of their own (DrawNew) shows them together.
// A mod's own parts (such as rows under headings of their own) come from its
// SettingsMenuExtension. Edits are written at once through the writer (the SDK's
// settings API, which saves the ini); the mod re-reads the ini at the next scene
// load (TakeChanged).

#include "Debounce.h"
#include "ModSettings.h"
#include "NewSettings.h"

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

class SettingsMenu;

// A mod's parts of the Settings and New tabs, called on the render thread while the menu draws. For Mark and
// ChoiceDisabled, an empty p_Choice asks about the row itself (its label's marks; whether the whole row is
// disabled).
class SettingsMenuExtension {
public:
    virtual ~SettingsMenuExtension() = default;
    // Once a frame, before any row is drawn.
    virtual void BeginFrame() {}
    // Under a group's rows in the New tab: the legends of their marks (Mark), and what else the player needs to know
    // about them.
    virtual void DrawLegends(const std::vector<const fr::SettingInfo*>&) const {}
    // Draws a group's rows itself (such as under headings of their own); false: the menu draws them.
    virtual bool DrawGroupRows(SettingsMenu&, const fr::SettingGroup&,
                               const std::vector<const fr::SettingInfo*>& p_Rows) = 0;
    // After a row is written: the mod may change rows that depend on it (each written through the menu).
    virtual void AfterCommit(SettingsMenu&, const fr::SettingInfo&, const std::string& p_Text) = 0;
    // " (unavailable)" after a choice or chance, its tooltip line, and whether the choice can be picked.
    virtual std::string_view Mark(const fr::SettingInfo&, std::string_view p_Choice) const = 0;
    virtual void Tooltip(const fr::SettingInfo&) const = 0;
    virtual bool ChoiceDisabled(const fr::SettingInfo&, std::string_view p_Choice) const = 0;
    // The note under a checkbox something outside the settings decides now, saying why: the checkbox is drawn disabled
    // and unchecked, and its saved value stays as it is, also through a section reset. nullopt: not locked.
    virtual std::optional<std::string_view> RowLock(const fr::SettingInfo&) const { return std::nullopt; }
    // A row disabled because the switch it refines is off says so in words under it.
    virtual bool NotesParentOff() const { return false; }
};

class SettingsMenu {
public:
    // Writes one setting's text to the ini (render thread; the writer takes
    // its own lock around the SDK call).
    using Writer = std::function<void(const fr::SettingInfo&, const std::string&)>;

    void SetWriter(Writer p_Writer) { m_Writer = std::move(p_Writer); }

    // Game thread, after the mod read the ini: the ini's text per key (a
    // missing key: its default). Clears the "changed" marks of settings used from
    // a scene load on.
    void Loaded(std::map<std::string, std::string> p_Values);

    // At Init, before the first Draw: the mod's parts of the Settings and New tabs (null: none). Not owned.
    void SetExtension(SettingsMenuExtension* p_Extension) { m_Extension = p_Extension; }

    // The settings new to the player, in the mod's order. At Init, before the first Draw; then on the render thread.
    void SetNew(std::vector<const fr::SettingInfo*> p_New);
    size_t NewCount() const { return m_New.size(); }

    // Game thread: a syndicate was chosen with the changed settings (SettingApplies::NextSyndicate): they wait no
    // longer.
    void SyndicateChosen();

    // Game thread: true once after any edit since the last call.
    bool TakeChanged() { return m_Changed.exchange(false); }
    // Any thread, after p_Info's text is written to the ini (by Commit, or outside the tab by the
    // mod): the tab shows p_Text at once, marked as waiting unless it applies Now, and the next scene load
    // reads the ini again.
    void Written(const fr::SettingInfo& p_Info, const std::string& p_Text);

    // p_Live: the mod reads the ini again at the next scene load (false while
    // the mod is disabled: everything waits for a restart).
    void Draw(bool p_Live); // render thread
    // What DrawNew drew: the loading note alone, the new settings, or those with Got it tapped.
    enum class NewTab : uint8_t { Loading, Shown, GotIt };
    // Render thread: the New tab: the new settings by group, each with the switches it needs. At GotIt the caller
    // empties the list. p_Live as Draw's.
    NewTab DrawNew(bool p_Live);
    // Render thread: p_Draw's items ignore input while the menu's guard is armed: for what shares the window with it.
    void DrawGuarded(const std::function<void()>& p_Draw);
    // Render thread: the update switches alone (the General rows that apply at once), for a paused Freelancer
    // Essentials' window. p_Live as Draw's.
    void DrawUpdateRows(bool p_Live);

    // Render thread, while Draw or DrawNew runs (for the extension). The text of p_Info this frame (its default when
    // the ini has none), whether a change to it waits, and Draw's p_Live.
    std::string FrameValue(const fr::SettingInfo& p_Info) const;
    bool FramePending(const fr::SettingInfo& p_Info) const;
    bool FrameLive() const { return m_FrameLive; }

    // Render thread: the ini's text per key as last read or written, edits made this frame included.
    std::map<std::string, std::string> Values();

    // p_Rows of p_Group as the menu draws them, in the order given: each indented under its switch when the
    // switch is in p_Group, disabled while the switch is off or its lockedBy switch is on.
    void DrawRows(const fr::SettingGroup& p_Group, const std::vector<const fr::SettingInfo*>& p_Rows);
    // p_Indent: under its switch. p_Shown: the label to show, when not the mod's own (a row
    // under a heading may leave out what the heading says). p_Locked: set by its lockedBy switch, which is on:
    // disabled, with its lockedNote under it.
    void DrawRow(const fr::SettingInfo& p_Info, const std::string& p_Value, bool p_Pending, bool p_ParentOn,
                 bool p_Live, bool p_Indent, std::string_view p_Shown = {}, bool p_Locked = false);
    // Writes one row. p_Extend: the extension's AfterCommit runs after it (false for a reset, which writes
    // every default as is, and for the extension's own writes).
    void Commit(const fr::SettingInfo& p_Info, const std::string& p_Text, bool p_Extend = true);

private:
    // The start of Draw, DrawNew and DrawUpdateRows: copies the values for this frame, keeps p_Live, clears the
    // New-mark and switch-note flags (m_MarkNew, m_NoteSwitchOff), runs the extension's BeginFrame, and arms the guard
    // after a drop-down closed.
    void BeginFrame(bool p_Live);
    // When a change is used, and how to see what a setting does.
    void DrawTimingNote(bool p_Live);
    void DrawSection(const fr::SettingSection& p_Section);
    // p_Heading: under its own folded header (else always open, as Mod enabled is).
    void DrawGroup(const fr::SettingGroup& p_Group, bool p_Heading);
    // The extension's note for a locked row, if it is locked.
    std::optional<std::string_view> RowLock(const fr::SettingInfo& p_Info) const;
    // Opens or closes every group.
    void OpenAll(bool p_Open);
    // p_Choice: a choice shortened to fit its box, shown whole (empty: none).
    void Tooltip(const fr::SettingInfo& p_Info, bool p_Live, std::string_view p_Choice = {});
    // A List of ids with options (fr::SettingListOptions): one checkbox per id
    // under the row's header, while it is open. p_Blocked: drawn inside the guard's block.
    // p_Disabled: the row is disabled, and so is every box.
    void DrawChecklist(const fr::SettingInfo& p_Info, const std::string& p_Value, bool p_Blocked, bool p_Disabled);

    Writer m_Writer;
    SettingsMenuExtension* m_Extension = nullptr;
    std::atomic<bool> m_Changed {false};

    std::mutex m_Mutex;                          // guards the two below
    std::map<std::string, std::string> m_Values; // the ini's text per key, as last read or written
    std::set<std::string> m_Pending;             // keys written and not yet in effect

    // SetNew's settings, and how DrawNew shows them.
    std::vector<const fr::SettingInfo*> m_New;
    std::vector<fr::NewSettingGroup> m_NewGroups;
    bool m_MarkNew = false; // render thread: the rows being drawn mark the new ones (the Settings tab's only)
    // Render thread: the row being drawn, disabled because its switch is off, says so under it, as with the extension's
    // NotesParentOff: a New tab row whose switch is in another group.
    bool m_NoteSwitchOff = false;

    // Render thread only.
    std::map<std::string, std::string> m_FrameValues;   // m_Values, copied each frame
    std::set<std::string> m_FramePending;               // m_Pending, copied each frame
    bool m_FrameLive = true;                            // the p_Live of this frame's draw call
    std::map<std::string, std::string> m_Editing;       // a slider or text being edited (written when released)
    std::set<const fr::SettingGroup*> m_Open;           // the groups unfolded (all start closed)
    const fr::SettingSection* m_ConfirmReset = nullptr; // the section whose reset asks "Yes, reset?" (null: none)
    std::map<std::string, bool> m_ListOpen;             // a checklist row unfolded (closed until tapped)
    // A Deck tap reaches ImGui as two clicks: one accepted per window.
    fr::Debounce m_Tap {fr::kTapDebounceSeconds};
    // Every control ignores input for a while after a drop-down list closes (a choice, or a tap
    // outside it): the list covered the rows below it. Also after Got it, when the Settings tab
    // replaces the New tab under the finger. Checked per control as it is drawn, so one armed
    // earlier in the frame already blocks the rest of it.
    fr::TapGuard m_Guard {fr::kTapGuardSeconds};
    bool m_ComboOpen = false; // a drop-down was open in the last frame drawn

    // A tap on a control counts: not inside the guard's block, and the first of a Deck tap's clicks.
    bool Accept();
    // After a drop-down list closes, or Got it puts the Settings tab in the New tab's place: the controls ignore input
    // for kTapGuardSeconds.
    void ArmGuard();
    bool Guarded() const;
};
