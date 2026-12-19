# miniz writes the bug report's zip (src/core/BugReportZip.cpp). Included by the root CMakeLists.txt (the DLL) and
# by tests/CMakeLists.txt (the host tests), so both build the same pinned release with the same definitions.
#
# The release asset is the single-file miniz.c/miniz.h with no CMakeLists.txt, so nothing of its own is added; it is
# built here as a static library with its warnings off, so /W4 /WX (or -Wall -Wextra -Werror) apply only to our
# sources. MINIZ_NO_STDIO drops miniz's narrow-path file functions (the zip is written through std::filesystem), and
# MINIZ_NO_ZLIB_COMPATIBLE_NAMES keeps its zlib-named macros (compress, crc32, ...) out of our code.

include(FetchContent)
FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
    URL_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_MakeAvailable(miniz)
add_library(miniz STATIC "${miniz_SOURCE_DIR}/miniz.c")
target_include_directories(miniz SYSTEM PUBLIC "${miniz_SOURCE_DIR}")
target_compile_definitions(miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
# MSVC and clang-cl take /w; gcc and clang take -w.
if(MSVC)
    target_compile_options(miniz PRIVATE /w)
else()
    target_compile_options(miniz PRIVATE -w)
endif()
