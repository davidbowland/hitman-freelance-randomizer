// Holstering long melee weapons (see MeleeHolster.h). Every engine read and write goes through ProRepository's
// guarded steps.

#include "MeleeHolster.h"

#include "ConcealableMace.h" // ShouldRestoreText
#include "LogTopics.h"
#include "LongMeleeHolster.h"
#include "ModLog.h"

#include <exception>
#include <string>
#include <utility>
#include <vector>

namespace {

std::string NameOf(const RepoConcealEntry& p_Entry) {
    return fmt::format("{} \"{} / {}\"", fr::FormatGuid(p_Entry.guid), p_Entry.title, p_Entry.commonName);
}

} // namespace

void MeleeHolster::Apply(const char* p_When) noexcept {
    try {
        std::string s_Why;

        if (!m_Repo.Ready(s_Why)) {
            LogTo(fr::LogTopic::Weapons, "long melee holster: {}: pro.repo: {}; nothing changed", p_When, s_Why);
            return;
        }

        std::vector<RepoConcealEntry> s_Entries;
        size_t s_Overflow = 0;
        size_t s_Scanned = 0;

        if (const uint32_t s_Code = m_Repo.ScanConcealItems(s_Entries, &s_Overflow, &s_Scanned)) {
            Log("long melee holster: {}: the pro.repo scan faulted (exception 0x{:08X}) after {} entries; nothing "
                "changed",
                p_When, s_Code, s_Scanned);
            return;
        }

        const ZString* s_Donor = nullptr;

        for (const RepoConcealEntry& s_Entry : s_Entries) {
            if (s_Entry.holsterValue && s_Entry.holster == fr::kHolsterTemporarilyOnly) {
                s_Donor = s_Entry.holsterValue;
                break;
            }
        }

        if (!s_Donor) {
            LogTo(fr::LogTopic::Weapons,
                  "long melee holster: {}: none of {} pro.repo items holds HolsterAbility \"{}\"; nothing changed",
                  p_When, s_Entries.size(), fr::kHolsterTemporarilyOnly);
            return;
        }

        size_t s_Written = 0;
        size_t s_Held = 0;
        size_t s_Failed = 0;
        // The changed weapons by name, once per session: the first pass with the topic on lists them.
        const bool s_ListWeapons = !m_LoggedWeapons && fr::LogTopicOn(fr::LogTopic::Weapons);
        std::string s_Weapons;
        const auto s_List = [&](const RepoConcealEntry& p_Entry) {
            if (s_ListWeapons)
                s_Weapons += fmt::format("{}{}", s_Weapons.empty() ? "" : "; ", NameOf(p_Entry));
        };

        for (const RepoConcealEntry& s_Entry : s_Entries) {
            if (s_Entry.holster == fr::kHolsterTemporarilyOnly && m_Written.contains(s_Entry.guid)) {
                ++s_Held;
                s_List(s_Entry);
                continue;
            }

            if (!fr::ShouldHolsterOnBack(s_Entry.title, s_Entry.commonName, s_Entry.icon, s_Entry.itemSize,
                                         s_Entry.holster))
                continue;

            if (!m_HasVanilla) {
                if (const uint32_t s_Code = m_Repo.CopyString(&m_Vanilla, s_Entry.holsterValue)) {
                    ++s_Failed;
                    Log("long melee holster: {}: {}: copying the vanilla HolsterAbility FAULTED (exception 0x{:08X}); "
                        "not changed",
                        p_When, NameOf(s_Entry), s_Code);
                    continue;
                }

                m_HasVanilla = true;
            }

            if (const uint32_t s_Code = m_Repo.CopyString(s_Entry.holsterValue, s_Donor)) {
                ++s_Failed;
                Log("long melee holster: {}: {}: the write FAULTED (exception 0x{:08X})", p_When, NameOf(s_Entry),
                    s_Code);
                continue;
            }

            m_Written.insert(s_Entry.guid);
            ++s_Written;
            s_List(s_Entry);
        }

        if (!s_Weapons.empty()) {
            m_LoggedWeapons = true;
            LogTo(fr::LogTopic::Weapons, "long melee holster: {}: HolsterAbility \"{}\" -> \"{}\": {}", p_When,
                  fr::kCanNotBeHolstered, fr::kHolsterTemporarilyOnly, s_Weapons);
        }

        LogTo(fr::LogTopic::Weapons, "long melee holster: {}: {} weapons written, {} already held{}", p_When, s_Written,
              s_Held, s_Failed ? fmt::format(", {} FAULTED", s_Failed) : std::string());
    }
    catch (const std::exception& e) {
        Log("long melee holster: {}: failed: {}", p_When, e.what());
    }
    catch (...) {
        Log("long melee holster: {}: failed: unknown exception", p_When);
    }
}

void MeleeHolster::Restore(const char* p_When) noexcept {
    try {
        if (m_Written.empty())
            return;

        std::string s_Why;

        if (!m_Repo.Ready(s_Why)) {
            LogTo(fr::LogTopic::Weapons, "long melee holster: {}: pro.repo: {}; nothing put back", p_When, s_Why);
            return;
        }

        std::vector<RepoConcealEntry> s_Entries;
        size_t s_Overflow = 0;
        size_t s_Scanned = 0;

        if (const uint32_t s_Code = m_Repo.ScanConcealItems(s_Entries, &s_Overflow, &s_Scanned)) {
            Log("long melee holster: {}: the pro.repo scan faulted (exception 0x{:08X}); nothing put back", p_When,
                s_Code);
            return;
        }

        size_t s_Restored = 0;
        std::set<fr::Guid> s_Failed;

        for (const RepoConcealEntry& s_Entry : s_Entries) {
            if (!m_Written.contains(s_Entry.guid) || !s_Entry.holsterValue ||
                !fr::ShouldRestoreText(s_Entry.holster, fr::kHolsterTemporarilyOnly, fr::kCanNotBeHolstered))
                continue;

            if (const uint32_t s_Code = m_Repo.CopyString(s_Entry.holsterValue, &m_Vanilla)) {
                s_Failed.insert(s_Entry.guid);
                Log("long melee holster: {}: {}: putting the vanilla HolsterAbility back FAULTED (exception 0x{:08X})",
                    p_When, NameOf(s_Entry), s_Code);
                continue;
            }

            ++s_Restored;
        }

        LogTo(fr::LogTopic::Weapons, "long melee holster: {}: {} of {} weapons put back to vanilla{}", p_When,
              s_Restored, m_Written.size(),
              s_Failed.empty() ? std::string() : fmt::format(", {} FAULTED", s_Failed.size()));
        m_Written = std::move(s_Failed);
    }
    catch (const std::exception& e) {
        Log("long melee holster: {}: restore failed: {}", p_When, e.what());
    }
    catch (...) {
        Log("long melee holster: {}: restore failed: unknown exception", p_When);
    }
}
