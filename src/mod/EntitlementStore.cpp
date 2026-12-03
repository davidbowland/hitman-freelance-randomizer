// The entitlement book on disk and pro.repo's pack strings (see EntitlementStore.h).

#include "EntitlementStore.h"

#include "LogTopics.h"
#include "ModLog.h"
#include "Repository.h"

#include <filesystem>
#include <fstream>

namespace {

constexpr const char* kFileName = "freelancerrandomizer-entitlements.txt";
constexpr std::string_view kKey = "entitlements=";

std::filesystem::path StorePath() {
    const std::filesystem::path s_Directory = ModDirectory();
    return s_Directory.empty() ? s_Directory : s_Directory / kFileName;
}

} // namespace

EntitlementStore& Entitlements() {
    static EntitlementStore s_Store;
    return s_Store;
}

void EntitlementStore::Load() {
    std::lock_guard s_Lock(m_Mutex);
    const std::filesystem::path s_Path = StorePath();
    std::error_code s_Error;

    if (s_Path.empty() || !std::filesystem::exists(s_Path, s_Error)) {
        LogTo(fr::LogTopic::Loadout,
              "entitlements: no {} yet (learned from the supplier's and the crates' entitled flags in a mission)",
              kFileName);
        return;
    }

    std::ifstream s_In(s_Path, std::ios::binary);
    std::string s_Line;

    while (std::getline(s_In, s_Line)) {
        if (s_Line.rfind(kKey, 0) == 0)
            m_Book = fr::EntitlementBook::Parse(std::string_view(s_Line).substr(kKey.size()));
    }

    LogTo(fr::LogTopic::Loadout, "entitlements: {}: {}", s_Path.string(), fr::DescribeEntitlementBook(m_Book));
}

void EntitlementStore::Save() {
    const std::filesystem::path s_Path = StorePath();

    if (s_Path.empty())
        return;

    const std::string s_Text = "# Freelancer Randomizer: the packs (pro.repo Evergreen_UnlockEntitlement) this player "
                               "is entitled to (1) or not (0), learned from the game's entitled flags\n" +
                               std::string(kKey) + m_Book.Serialize() + "\n";
    std::filesystem::path s_Temp = s_Path;
    s_Temp += ".tmp";
    bool s_Written = false;
    {
        std::ofstream s_Out(s_Temp, std::ios::binary | std::ios::trunc);

        if (s_Out) {
            s_Out.write(s_Text.data(), static_cast<std::streamsize>(s_Text.size()));
            s_Out.close();
            s_Written = static_cast<bool>(s_Out);
        }
    }

    std::error_code s_Error;

    if (s_Written)
        std::filesystem::rename(s_Temp, s_Path, s_Error);

    if (!s_Written || s_Error) {
        std::filesystem::remove(s_Temp, s_Error);
        LogError("entitlements: could not write {}", s_Path.string());
    }
}

void EntitlementStore::Learn(std::string_view p_Entitlement, bool p_Entitled, std::string_view p_Source) {
    std::lock_guard s_Lock(m_Mutex);
    const fr::EntitlementBook::Learned s_Learned = m_Book.Learn(p_Entitlement, p_Entitled);

    if (s_Learned != fr::EntitlementBook::Learned::New && s_Learned != fr::EntitlementBook::Learned::Changed)
        return;

    LogTo(fr::LogTopic::SupplierCrates, "entitlements: learned {} {} (from {}){}", p_Entitlement,
          p_Entitled ? "owned" : "NOT owned", p_Source,
          s_Learned == fr::EntitlementBook::Learned::Changed ? " (was not owned)" : "");
    Save();
}

fr::EntitlementBook EntitlementStore::Book() {
    std::lock_guard s_Lock(m_Mutex);
    return m_Book;
}

fr::Entitled EntitlementStore::Of(std::string_view p_Entitlement) {
    std::lock_guard s_Lock(m_Mutex);
    return m_Book.Of(p_Entitlement);
}

void EntitlementStore::NoteItems(std::span<const RepoLoadoutEntry> p_Entries) {
    std::map<fr::Guid, std::string> s_Items;

    for (const RepoLoadoutEntry& s_Entry : p_Entries) {
        if (s_Entry.entitlement[0])
            s_Items.emplace(s_Entry.guid, std::string(s_Entry.entitlement));
    }

    if (p_Entries.empty())
        return;

    std::lock_guard s_Lock(m_Mutex);
    m_Items = std::move(s_Items);
    m_HasItems = true;
}

bool EntitlementStore::HasItems() {
    std::lock_guard s_Lock(m_Mutex);
    return m_HasItems;
}

std::string EntitlementStore::EntitlementOf(const fr::Guid& p_Id) {
    std::lock_guard s_Lock(m_Mutex);
    const auto s_Found = m_Items.find(p_Id);
    return s_Found == m_Items.end() ? std::string() : s_Found->second;
}

std::map<fr::Guid, std::string> EntitlementStore::ItemEntitlements() {
    std::lock_guard s_Lock(m_Mutex);
    return m_Items;
}
