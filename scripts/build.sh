#!/usr/bin/env bash
# Cross-builds one DLL and PDB per mod in the fl-randomizer-build Docker image, in build/:
# FreelancerRandomizer, FreelancerEssentials, BackupInvestigations, LoudFootsteps and
# PersonalizedTimers (.dll and .pdb).
# FR_EDITIONS picks the mods: any of randomizer, essentials, backup, footsteps and timers, separated by ";",
# "," or spaces; "all" (the default); or "both" for randomizer and essentials. So
# FR_EDITIONS=essentials builds Freelancer Essentials alone. CMake rejects an unknown name.
# FR_DWARF=ON also puts DWARF debug info (for GDB under Proton) in the DLLs, which makes them several
# times larger; it defaults to OFF, as in releases. The PDBs are built either way.
# It fails when a DLL depends on a file scripts/lib/mods.sh says it isn't built from.
set -euo pipefail
cd "$(dirname "$0")/.."

# shellcheck source=scripts/lib/mods.sh
. scripts/lib/mods.sh

# CMake takes a ;-separated list.
editions="${FR_EDITIONS:-all}"
editions="$(tr ', ' ';;' <<< "${editions}" | tr -s ';')"
editions="${editions#;}"
editions="${editions%;}"
case "${editions}" in
    all) editions="$(IFS=';'; echo "${mod_editions[*]}")" ;;
    both) editions="randomizer;essentials" ;;
esac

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
                     && cmake --build /src/build' build "${FR_DWARF:-OFF}" "${editions}"

IFS=';' read -r -a edition_list <<< "${editions}"
for edition in "${edition_list[@]}"; do
    if ! pick_mod "--${edition}"; then
        echo "Unknown edition '${edition}' in FR_EDITIONS; use ${mod_editions[*]}, both or all" >&2
        exit 1
    fi
    stem="${mod_stems[$mod_index]}"
    for file in "build/${stem}.dll" "build/${stem}.pdb"; do
        if [ ! -f "${file}" ]; then
            echo "Build finished but ${file} is missing" >&2
            exit 1
        fi
    done
    set_not_compiled "${mod_index}"
    docker_run python3 -I scripts/check_mod_sources.py --build-dir build --mod "${stem}" \
        --not-compiled "${not_compiled[@]}"
    echo "Built $(pwd)/build/${stem}.dll"
done
