cmake_minimum_required(VERSION 3.24)

# Builds one mod DLL per edition in FR_EDITIONS (FreelancerRandomizer.dll, FreelancerEssentials.dll,
# BackupInvestigations.dll, LoudFootsteps.dll, PersonalizedTimers.dll) against the ZHMModSDK v4.2.1
# DevPkg. Cross-built with cmake/clang-cl.cmake inside the fl-randomizer-build image (see
# scripts/build.sh). Host unit tests live in tests/ as a separate project.
# The version is set here only (scripts/version.sh reads this line); every DLL gets it
# as FR_VERSION.
project(FreelancerRandomizer VERSION 1.7.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The editions to build, each its own DLL: FR_EDITIONS=essentials builds Freelancer Essentials alone.
set(FR_KNOWN_EDITIONS randomizer essentials backup footsteps timers)
set(FR_EDITIONS "${FR_KNOWN_EDITIONS}" CACHE STRING "Editions to build, ;-separated: any of ${FR_KNOWN_EDITIONS}")
if (FR_EDITIONS STREQUAL "")
    message(FATAL_ERROR "FR_EDITIONS names no edition; use any of ${FR_KNOWN_EDITIONS}")
endif ()
foreach (edition IN LISTS FR_EDITIONS)
    if (NOT edition IN_LIST FR_KNOWN_EDITIONS)
        message(FATAL_ERROR "Unknown edition '${edition}' in FR_EDITIONS; use any of ${FR_KNOWN_EDITIONS}")
    endif ()
endforeach ()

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

# miniz, for the bug report's zip (shared with tests/CMakeLists.txt).
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/miniz.cmake")

set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# The shared code: host-testable logic (src/core), SDK glue (src/mod), and the log and guards (src/common).
# Features not every edition has are in folders of their own: the quality-of-life features in src/qol, the timed
# objectives in src/timers, the investigation engine in src/guards, and what the backup guards and the footsteps add to
# it in src/backup and src/footsteps. What only the mods of those two share, running the engine outside Freelancer, is
# in src/small.
# The Randomizer's own files are in core, mod and common under src/randomizer; each edition's one per-edition file
# is in src/editions.
file(GLOB FR_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/core/*.cpp")
file(GLOB FR_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/mod/*.cpp")
file(GLOB COMMON_SOURCES CONFIGURE_DEPENDS "${SRC}/common/*.cpp")
file(GLOB FR_GUARDS_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/guards/core/*.cpp")
file(GLOB FR_GUARDS_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/guards/mod/*.cpp")
file(GLOB FR_QOL_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/qol/core/*.cpp")
file(GLOB FR_QOL_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/qol/mod/*.cpp")
file(GLOB FR_BACKUP_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/backup/core/*.cpp")
file(GLOB FR_BACKUP_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/backup/mod/*.cpp")
file(GLOB FR_FOOTSTEPS_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/footsteps/core/*.cpp")
file(GLOB FR_FOOTSTEPS_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/footsteps/mod/*.cpp")
file(GLOB FR_TIMERS_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/timers/core/*.cpp")
file(GLOB FR_TIMERS_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/timers/mod/*.cpp")
file(GLOB FR_SMALL_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/small/mod/*.cpp")
file(GLOB FR_RANDOMIZER_CORE_SOURCES CONFIGURE_DEPENDS "${SRC}/randomizer/core/*.cpp")
file(GLOB FR_RANDOMIZER_MOD_SOURCES CONFIGURE_DEPENDS "${SRC}/randomizer/mod/*.cpp")
file(GLOB FR_RANDOMIZER_COMMON_SOURCES CONFIGURE_DEPENDS "${SRC}/randomizer/common/*.cpp")

# No FMA contraction: keeps rolls stable across compiler versions; host test golden values
# may differ from the DLL in the last bit (different math libraries). src/qol/core
# includes SpatialMath.cpp's transform math, which must stay bit-identical.
set_source_files_properties(${FR_CORE_SOURCES} ${FR_GUARDS_CORE_SOURCES} ${FR_QOL_CORE_SOURCES}
    ${FR_BACKUP_CORE_SOURCES} ${FR_FOOTSTEPS_CORE_SOURCES} ${FR_TIMERS_CORE_SOURCES} ${FR_RANDOMIZER_CORE_SOURCES}
    PROPERTIES COMPILE_OPTIONS "/clang:-ffp-contract=off")

# Our compile options, on the shared objects and on each DLL's own sources. /W4 /WX apply to our
# sources only: ZHMModSDK is an imported target and the DirectX headers and miniz are SYSTEM, so their
# headers don't warn. /EHa is on every target, so no file with __try guards can miss it. clang-cl does
# not fully model asynchronous exceptions, even with /EHa: src/common/Guard.h says what the guards catch.
#
# FMT_USE_CONSTEVAL checks fmt format strings at compile time (placeholders against arguments and
# their types). fmt turns the check off when _MSC_VER < 1940, and clang-cl reports an older MSVC
# version (its -fms-compatibility-version default), though its consteval works. Raising that version
# instead would change the STL and SDK headers too.
function(fr_compile_options p_Name)
    target_compile_options(${p_Name} PRIVATE /W4 /WX /EHa)
    target_compile_definitions(${p_Name} PRIVATE FMT_USE_CONSTEVAL=1 FR_VERSION="${PROJECT_VERSION}")
    target_include_directories(${p_Name} SYSTEM PRIVATE "${directx_headers_SOURCE_DIR}/include")
    # For the include directories and definitions; implot because IPluginInterface::SetupUI (inline)
    # calls ImPlot and the DevPkg's imported target does not link it. miniz writes the bug report's zip
    # (src/core/BugReportZip.cpp).
    target_link_libraries(${p_Name} PRIVATE ZHMModSDK implot miniz)
endfunction()

# The shared code, compiled once (C++23, as every target here) and linked into each edition's DLL.
# It sees only the shared folders, so a shared file that includes a randomizer header fails to compile,
# and one that calls into randomizer code fails to link in Freelancer Essentials.
add_library(fr_shared OBJECT ${FR_CORE_SOURCES} ${FR_MOD_SOURCES} ${COMMON_SOURCES})
target_include_directories(fr_shared PRIVATE "${SRC}/core" "${SRC}/mod" "${SRC}/common")
fr_compile_options(fr_shared)

# The investigation engine, compiled once and linked into the editions that have it (never Freelancer
# Essentials). It sees the shared folders and its own, so an include of a randomizer, backup or footsteps
# header fails to compile. Built only when an edition links it.
add_library(fr_guards OBJECT EXCLUDE_FROM_ALL ${FR_GUARDS_CORE_SOURCES} ${FR_GUARDS_MOD_SOURCES})
target_include_directories(fr_guards PRIVATE
    "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/guards/core" "${SRC}/guards/mod")
fr_compile_options(fr_guards)

# The quality-of-life features (Randomizer and Essentials), the backup guards, the footsteps and the timed objectives
# (each in the Randomizer and a mod of its own), and what runs the backup guards and the footsteps in their own mods.
# Compiled as fr_guards is. None sees another's folder, but fr_backup, fr_footsteps and fr_small build on src/guards.
add_library(fr_qol OBJECT EXCLUDE_FROM_ALL ${FR_QOL_CORE_SOURCES} ${FR_QOL_MOD_SOURCES})
target_include_directories(fr_qol PRIVATE
    "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/qol/core" "${SRC}/qol/mod")
fr_compile_options(fr_qol)

add_library(fr_backup OBJECT EXCLUDE_FROM_ALL ${FR_BACKUP_CORE_SOURCES} ${FR_BACKUP_MOD_SOURCES})
target_include_directories(fr_backup PRIVATE
    "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/guards/core" "${SRC}/guards/mod"
    "${SRC}/backup/core" "${SRC}/backup/mod")
fr_compile_options(fr_backup)

add_library(fr_footsteps OBJECT EXCLUDE_FROM_ALL ${FR_FOOTSTEPS_CORE_SOURCES} ${FR_FOOTSTEPS_MOD_SOURCES})
target_include_directories(fr_footsteps PRIVATE
    "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/guards/core" "${SRC}/guards/mod"
    "${SRC}/footsteps/core" "${SRC}/footsteps/mod")
fr_compile_options(fr_footsteps)

add_library(fr_timers OBJECT EXCLUDE_FROM_ALL ${FR_TIMERS_CORE_SOURCES} ${FR_TIMERS_MOD_SOURCES})
target_include_directories(fr_timers PRIVATE
    "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/timers/core" "${SRC}/timers/mod")
fr_compile_options(fr_timers)

add_library(fr_small OBJECT EXCLUDE_FROM_ALL ${FR_SMALL_MOD_SOURCES})
target_include_directories(fr_small PRIVATE
    "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/guards/core" "${SRC}/guards/mod" "${SRC}/small/mod")
fr_compile_options(fr_small)

# One mod DLL: the shared objects, those of the object libraries in OBJECTS, the edition's
# own sources, and the libraries every edition links:
# WinHTTP for GitHub, BCrypt for SHA-256 and ShellExecuteW for links (the updater, src/mod/UpdateGlue.cpp),
# and miniz for the bug report's zip.
function(add_mod_dll p_Name)
    cmake_parse_arguments(MOD "" "" "OBJECTS;SOURCES;INCLUDES" ${ARGN})
    add_library(${p_Name} SHARED $<TARGET_OBJECTS:fr_shared> ${MOD_SOURCES})
    foreach (library IN LISTS MOD_OBJECTS)
        target_sources(${p_Name} PRIVATE $<TARGET_OBJECTS:${library}>)
    endforeach ()
    target_include_directories(${p_Name} PRIVATE ${MOD_INCLUDES})
    fr_compile_options(${p_Name})
    target_link_libraries(${p_Name} PRIVATE winhttp bcrypt shell32)
    set_target_properties(${p_Name} PROPERTIES OUTPUT_NAME ${p_Name} PREFIX "")
endfunction()

if ("randomizer" IN_LIST FR_EDITIONS)
    add_mod_dll(FreelancerRandomizer
        OBJECTS fr_guards fr_qol fr_backup fr_footsteps fr_timers
        SOURCES ${FR_RANDOMIZER_CORE_SOURCES} ${FR_RANDOMIZER_MOD_SOURCES} ${FR_RANDOMIZER_COMMON_SOURCES}
            "${SRC}/editions/Randomizer.cpp"
        INCLUDES "${SRC}/core" "${SRC}/mod" "${SRC}/common"
            "${SRC}/guards/core" "${SRC}/guards/mod" "${SRC}/qol/core" "${SRC}/qol/mod"
            "${SRC}/backup/core" "${SRC}/backup/mod" "${SRC}/footsteps/core" "${SRC}/footsteps/mod"
            "${SRC}/timers/core" "${SRC}/timers/mod"
            "${SRC}/randomizer/core" "${SRC}/randomizer/mod" "${SRC}/randomizer/common"
    )
endif ()

if ("essentials" IN_LIST FR_EDITIONS)
    add_mod_dll(FreelancerEssentials
        OBJECTS fr_qol
        SOURCES "${SRC}/editions/Essentials.cpp"
        INCLUDES "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/qol/core" "${SRC}/qol/mod"
    )
endif ()

if ("backup" IN_LIST FR_EDITIONS)
    add_mod_dll(BackupInvestigations
        OBJECTS fr_guards fr_backup fr_small
        SOURCES "${SRC}/editions/Backup.cpp"
        INCLUDES "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/guards/core" "${SRC}/guards/mod"
            "${SRC}/backup/core" "${SRC}/backup/mod" "${SRC}/small/mod"
    )
endif ()

if ("footsteps" IN_LIST FR_EDITIONS)
    add_mod_dll(LoudFootsteps
        OBJECTS fr_guards fr_footsteps fr_small
        SOURCES "${SRC}/editions/Footsteps.cpp"
        INCLUDES "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/guards/core" "${SRC}/guards/mod"
            "${SRC}/footsteps/core" "${SRC}/footsteps/mod" "${SRC}/small/mod"
    )
endif ()

if ("timers" IN_LIST FR_EDITIONS)
    add_mod_dll(PersonalizedTimers
        OBJECTS fr_timers
        SOURCES "${SRC}/editions/Timers.cpp"
        INCLUDES "${SRC}/core" "${SRC}/mod" "${SRC}/common" "${SRC}/timers/core" "${SRC}/timers/mod"
    )
endif ()
