cmake_minimum_required(VERSION 3.24)
project(FreelancerRandomizerTests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

# miniz, built as the root CMakeLists.txt builds it.
include("${REPO_ROOT}/cmake/miniz.cmake")

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS "${REPO_ROOT}/src/core/*.cpp" "${REPO_ROOT}/src/guards/core/*.cpp"
    "${REPO_ROOT}/src/qol/core/*.cpp" "${REPO_ROOT}/src/backup/core/*.cpp" "${REPO_ROOT}/src/footsteps/core/*.cpp"
    "${REPO_ROOT}/src/timers/core/*.cpp" "${REPO_ROOT}/src/randomizer/core/*.cpp")
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
# The pure part of src/randomizer/common (the package format).
set(COMMON_SOURCES
    "${REPO_ROOT}/src/randomizer/common/PatchPackage.cpp"
    "${REPO_ROOT}/src/randomizer/common/RecipeBuild.cpp"
    "${REPO_ROOT}/src/randomizer/common/RpkgRead.cpp"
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
    "${REPO_ROOT}/src/guards/core"
    "${REPO_ROOT}/src/qol/core"
    "${REPO_ROOT}/src/backup/core"
    "${REPO_ROOT}/src/footsteps/core"
    "${REPO_ROOT}/src/timers/core"
    "${REPO_ROOT}/src/randomizer/core"
    "${REPO_ROOT}/src/randomizer/common"
)
target_include_directories(fr_tests SYSTEM PRIVATE "${REPO_ROOT}/third_party/devpkg/include")
target_link_libraries(fr_tests PRIVATE miniz)
target_compile_options(fr_tests PRIVATE -Wall -Wextra -Werror)
