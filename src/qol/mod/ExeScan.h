#pragma once

// The running game's exe: a guarded reader of its memory for the pure reads of PeImage.h, and the search for the code
// a feature relies on. Any thread.

#include "PeImage.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

// Reads game memory guarded (ReadEngineBytes); false for a fault or an address that can't be one.
fr::MemReader GameMemory();

// The matches of p_Pattern (fr::FindPattern) in the image's executable sections, at most p_MaxPerSection from each.
std::vector<uint64_t> FindInCode(const fr::ImageInfo& p_Image, std::string_view p_Pattern, std::string_view p_Mask,
                                 size_t p_MaxPerSection);
