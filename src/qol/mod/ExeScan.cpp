#include "ExeScan.h"

#include "EntityWalk.h" // ReadEngineBytes

fr::MemReader GameMemory() {
    return [](uint64_t p_Address, void* p_Out, size_t p_Size) {
        if (p_Address < 0x10000 || p_Address + p_Size < p_Address)
            return false;

        return ReadEngineBytes(static_cast<uintptr_t>(p_Address), p_Out, p_Size) == 0;
    };
}

std::vector<uint64_t> FindInCode(const fr::ImageInfo& p_Image, std::string_view p_Pattern, std::string_view p_Mask,
                                 size_t p_MaxPerSection) {
    const fr::MemReader s_Read = GameMemory();
    std::vector<uint64_t> s_Found;

    for (const fr::ImageSection& s_Section : p_Image.sections) {
        if (!s_Section.executable)
            continue;

        for (const uint64_t s_At :
             fr::FindPattern(s_Read, s_Section.start, s_Section.size, p_Pattern, p_Mask, p_MaxPerSection))
            s_Found.push_back(s_At);
    }

    return s_Found;
}
