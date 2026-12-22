#include <Common.h> // Windows.h with NOMINMAX, as the SDK headers need

#include "EditionPeers.h"

#include "Update.h"

#include <iterator>
#include <string>
#include <string_view>

namespace {

// The Randomizer's exports (src/editions/Randomizer.cpp): FrRandomizerActive and FrRandomizerCardsDone.
using RandomizerBoolExport = bool (*)();

// p_Module's export p_Name, called; empty when it has none.
std::optional<bool> CallBoolExport(HMODULE p_Module, const char* p_Name) {
    const FARPROC s_Proc = GetProcAddress(p_Module, p_Name);

    if (!s_Proc)
        return std::nullopt;

    // Through void (*)(): the cast between unrelated function types that compilers accept without a warning.
    return reinterpret_cast<RandomizerBoolExport>(reinterpret_cast<void (*)()>(s_Proc))();
}

// p_Module's file; empty when unreadable.
std::filesystem::path ModulePath(HMODULE p_Module) {
    wchar_t s_Path[MAX_PATH * 4] = {};
    const DWORD s_Length = GetModuleFileNameW(p_Module, s_Path, static_cast<DWORD>(std::size(s_Path)));

    if (s_Length == 0 || s_Length >= std::size(s_Path))
        return {};

    return std::filesystem::path(s_Path);
}

} // namespace

PeerModule FindPeer(fr::Edition p_Other) {
    PeerModule s_Peer;
    const std::string_view s_Name = fr::EditionOf(p_Other).modName; // ASCII
    std::wstring s_Dll(s_Name.begin(), s_Name.end());
    s_Dll += L".dll";

    // GetModuleHandleW's lookup, with a reference of its own (released below): should the SDK unload the peer
    // meanwhile, the module stays mapped while its export runs.
    HMODULE s_Module = nullptr;

    if (!GetModuleHandleExW(0, s_Dll.c_str(), &s_Module) || !s_Module)
        return s_Peer;

    s_Peer.loaded = true;

    try {
        const std::filesystem::path s_Path = ModulePath(s_Module);

        if (!s_Path.empty())
            s_Peer.path = fr::OnDiskName(s_Path);
    }
    catch (...) {
        // The peer is still loaded; an empty path skips the migration, which reads the settings file beside it.
    }

    if (p_Other == fr::Edition::Randomizer)
        s_Peer.randomizerActive = CallBoolExport(s_Module, "FrRandomizerActive");

    FreeLibrary(s_Module);
    return s_Peer;
}

std::optional<bool> PeerRandomizerCardsDone() {
    const std::string_view s_Name = fr::EditionOf(fr::Edition::Randomizer).modName; // ASCII
    std::wstring s_Dll(s_Name.begin(), s_Name.end());
    s_Dll += L".dll";
    HMODULE s_Module = nullptr;

    // With a reference of its own, as FindPeer's.
    if (!GetModuleHandleExW(0, s_Dll.c_str(), &s_Module) || !s_Module)
        return std::nullopt;

    const std::optional<bool> s_Done = CallBoolExport(s_Module, "FrRandomizerCardsDone");
    FreeLibrary(s_Module);
    return s_Done;
}
