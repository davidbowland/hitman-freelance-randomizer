cmake_minimum_required(VERSION 3.24)
project(FreelancerRandomizerTests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# miniz, as the root CMakeLists.txt declares it (same release and definitions; keep the two in step). Its own
# static library with warnings off, so -Wall -Wextra -Werror apply only to our sources.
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
target_compile_options(miniz PRIVATE -w)

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS "${REPO_ROOT}/src/core/*.cpp")
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
# The pure part of src/common (the package format).
set(COMMON_SOURCES
    "${REPO_ROOT}/src/common/PatchPackage.cpp"
    "${REPO_ROOT}/src/common/RecipeBuild.cpp"
    "${REPO_ROOT}/src/common/RpkgRead.cpp"
)

# Golden roll values must not depend on FMA contraction.
set_source_files_properties(${CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

add_executable(fr_tests ${CORE_SOURCES} ${COMMON_SOURCES} ${TEST_SOURCES})
# The end-to-end recipe test (tests/test_variant_recipes.cpp, off unless FR_RECIPE_E2E is set) finds its game files
# under the repository.
target_compile_definitions(fr_tests PRIVATE FR_REPO_ROOT="${REPO_ROOT}")
target_include_directories(fr_tests PRIVATE
    "${REPO_ROOT}/src/core"
    "${REPO_ROOT}/src/common"
)
target_include_directories(fr_tests SYSTEM PRIVATE "${REPO_ROOT}/third_party/devpkg/include")
target_link_libraries(fr_tests PRIVATE miniz)
target_compile_options(fr_tests PRIVATE -Wall -Wextra -Werror)
