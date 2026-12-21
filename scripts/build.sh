#!/usr/bin/env bash
# Cross-builds one DLL and PDB per edition in the fl-randomizer-build Docker image:
# build/FreelancerRandomizer.{dll,pdb} and build/FreelancerEssentials.{dll,pdb}. FR_EDITIONS picks the
# editions: randomizer and/or essentials, separated by ";", "," or spaces, or "both". It defaults to
# both, so FR_EDITIONS=essentials builds Freelancer Essentials alone. CMake rejects an unknown name.
# FR_DWARF=OFF leaves the DWARF debug info (for GDB under Proton) out of the DLLs, as CI does for
# releases; it defaults to ON.
set -euo pipefail
cd "$(dirname "$0")/.."

# CMake takes a ;-separated list.
editions="${FR_EDITIONS:-randomizer;essentials}"
editions="$(tr ', ' ';;' <<< "${editions}" | tr -s ';')"
editions="${editions#;}"
editions="${editions%;}"
if [ "${editions}" = both ]; then
    editions="randomizer;essentials"
fi

# shellcheck source=scripts/lib/docker.sh
. scripts/lib/docker.sh

# A cache from before FR_DWARF has -gdwarf baked into the RelWithDebInfo flags, which would
# override FR_DWARF; start that build dir's configuration over.
if [ -f build/CMakeCache.txt ] &&
   grep -E '^CMAKE_(C|CXX)_FLAGS_RELWITHDEBINFO[:=].*gdwarf' build/CMakeCache.txt >/dev/null; then
    echo "Removing build/CMakeCache.txt (it predates FR_DWARF)"
    rm -f build/CMakeCache.txt
fi

# shellcheck disable=SC2016 # $1 and $2 expand in the container
docker_run bash -c 'cmake -S /src -B /src/build -G Ninja \
                         -DCMAKE_TOOLCHAIN_FILE=/src/cmake/clang-cl.cmake \
                         -DCMAKE_BUILD_TYPE=RelWithDebInfo \
                         -DFR_DWARF="$1" \
                         -DFR_EDITIONS="$2" \
                     && cmake --build /src/build' build "${FR_DWARF:-ON}" "${editions}"

IFS=';' read -r -a edition_list <<< "${editions}"
for edition in "${edition_list[@]}"; do
    case "${edition}" in
        randomizer) stem=FreelancerRandomizer ;;
        essentials) stem=FreelancerEssentials ;;
        *)
            echo "Unknown edition '${edition}' in FR_EDITIONS; use randomizer, essentials or both" >&2
            exit 1
            ;;
    esac
    for file in "build/${stem}.dll" "build/${stem}.pdb"; do
        if [ ! -f "${file}" ]; then
            echo "Build finished but ${file} is missing" >&2
            exit 1
        fi
    done
    echo "Built $(pwd)/build/${stem}.dll"
done
