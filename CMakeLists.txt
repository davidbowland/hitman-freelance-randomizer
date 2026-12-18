cmake_minimum_required(VERSION 3.24)

# Builds FreelancerRandomizer.dll against the ZHMModSDK v4.2.1
# DevPkg. Cross-built with cmake/clang-cl.cmake inside the fl-randomizer-build
# image (see scripts/build.sh). Host unit tests live in tests/ as a separate project.
# The version is set here only (scripts/version.sh reads this line); the DLL gets it
# as FR_VERSION.
project(FreelancerRandomizer VERSION 1.4.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/devpkg/CMakeLists.txt")
    message(FATAL_ERROR "SDK DevPkg missing -- run scripts/fetch-devpkg.sh")
endif ()

# Defines the imported ZHMModSDK target (and links bare fmt/imgui from release/lib).
add_subdirectory(third_party/devpkg devpkg)

# The SDK headers include <directx/d3d12.h> (Hooks.h, IModSDK.h), which comes from
# microsoft/DirectX-Headers (a vcpkg dependency upstream) and is not in the DevPkg.
# Header-only use: SOURCE_SUBDIR points at a directory without a CMakeLists.txt,
# so its own targets are not added.
include(FetchContent)
FetchContent_Declare(directx_headers
    URL https://github.com/microsoft/DirectX-Headers/archive/refs/tags/v1.721.2.tar.gz
    URL_HASH SHA256=b736c311057f2b426eb465d4e7867da4eb4e76d69be27f45bfa359189f97c0b0
    SOURCE_SUBDIR headers-only
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_MakeAvailable(directx_headers)

# miniz writes the bug report's zip (src/core/BugReportZip.cpp). The release asset is the single-file
# miniz.c/miniz.h with no CMakeLists.txt, so nothing of its own is added; it is built here as a static library
# with its warnings off, so /W4 /WX apply only to our sources. tests/CMakeLists.txt declares the same release.
# MINIZ_NO_STDIO drops miniz's narrow-path file functions (the zip is written through std::filesystem), and
# MINIZ_NO_ZLIB_COMPATIBLE_NAMES keeps its zlib-named macros (compress, crc32, ...) out of our code.
FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
    URL_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
    DOWNLOAD_EXTRACT_TIMESTAMP ON
)
FetchContent_MakeAvailable(miniz)
add_library(miniz STATIC "${miniz_SOURCE_DIR}/miniz.c")
target_include_directories(miniz SYSTEM PUBLIC "${miniz_SOURCE_DIR}")
target_compile_definitions(miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
target_compile_options(miniz PRIVATE /w)

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# Host-testable logic (src/core) and SDK glue (src/mod) go into FreelancerRandomizer,
# with the shared log and guards in src/common.
file(GLOB FR_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/core/*.cpp")
file(GLOB FR_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/mod/*.cpp")
file(GLOB COMMON_SOURCES CONFIGURE_DEPENDS "${SRC}/common/*.cpp")

# No FMA contraction: keeps rolls stable across compiler versions; host test golden values
# may differ from the DLL in the last bit (different math libraries).
set_source_files_properties(${FR_CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "/clang:-ffp-contract=off")

# One mod DLL: C++23, the DirectX headers, ZHMModSDK and implot. implot is needed
# because IPluginInterface::SetupUI (inline) calls ImPlot and the DevPkg's imported
# target does not link it.
function(add_mod_dll p_Name)
    cmake_parse_arguments(MOD "" "" "SOURCES;INCLUDES" ${ARGN})
    add_library(${p_Name} SHARED ${MOD_SOURCES})
    target_include_directories(${p_Name} PRIVATE ${MOD_INCLUDES})
    target_include_directories(${p_Name} SYSTEM PRIVATE "${directx_headers_SOURCE_DIR}/include")
    target_link_libraries(${p_Name} PRIVATE ZHMModSDK implot)
    # Checks fmt format strings at compile time (placeholders against arguments and
    # their types). fmt turns the check off when _MSC_VER < 1940, and clang-cl reports
    # an older MSVC version (its -fms-compatibility-version default), though its
    # consteval works. Raising that version instead would change the STL and SDK headers too.
    target_compile_definitions(${p_Name} PRIVATE FMT_USE_CONSTEVAL=1)
    set_target_properties(${p_Name} PROPERTIES OUTPUT_NAME ${p_Name} PREFIX "")
endfunction()

add_mod_dll(FreelancerRandomizer
    SOURCES ${FR_CORE_SOURCES} ${FR_MOD_SOURCES} ${COMMON_SOURCES}
    INCLUDES "${SRC}/core" "${SRC}/mod" "${SRC}/common"
)
target_compile_definitions(FreelancerRandomizer PRIVATE FR_VERSION="${PROJECT_VERSION}")
# The updater (src/mod/UpdateGlue.cpp): WinHTTP for GitHub, BCrypt for SHA-256, ShellExecuteW for links.
target_link_libraries(FreelancerRandomizer PRIVATE winhttp bcrypt shell32)
# The bug report's zip writer.
target_link_libraries(FreelancerRandomizer PRIVATE miniz)
# /W4 /WX apply to our sources only: ZHMModSDK is an imported target and the DirectX
# headers are SYSTEM, so their headers don't warn. /EHa is on the whole target, so no file
# with __try guards can miss it. clang-cl does not fully model asynchronous exceptions,
# even with /EHa: src/common/Guard.h says what the guards catch.
target_compile_options(FreelancerRandomizer PRIVATE /W4 /WX /EHa)
