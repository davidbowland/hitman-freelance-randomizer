# shellcheck shell=bash
# shellcheck disable=SC2034 # the scripts that source this file use the arrays
# The mods this repository builds and what each one is made of. Sourced by build.sh, package.sh,
# release.sh, deploy.sh and fetch-log.sh, from the repository root. Works with macOS's Bash 3.2.

# One entry per mod, in the same order in every array: the file name of its DLL, PDB, zip and log; the
# name players see; its CMake edition name (also deploy.sh's and fetch-log.sh's --<edition>); its file
# in src/editions; its install steps; and its update manifest.
mod_stems=(FreelancerRandomizer FreelancerEssentials BackupInvestigations LoudFootsteps PersonalizedTimers)
mod_names=("Freelancer Randomizer" "Freelancer Essentials" "Backup Investigations" "Loud Footsteps"
    "Personalized Timers")
mod_editions=(randomizer essentials backup footsteps timers)
mod_edition_files=(Randomizer Essentials Backup Footsteps Timers)
mod_installs=(packaging/INSTALL.txt packaging/INSTALL-essentials.txt packaging/INSTALL-backup.txt
    packaging/INSTALL-footsteps.txt packaging/INSTALL-timers.txt)
mod_manifests=(manifest.json essentials-manifest.json backup-manifest.json footsteps-manifest.json
    timers-manifest.json)

# Sets not_compiled to the paths under src/ that mod <index>'s DLL is not built from (CMakeLists.txt):
# folders, and other mods' own files with any extension. It lists what is left out, not what is
# compiled, so a new folder counts for every mod until it is listed here. A folder may be listed before
# it exists. build.sh fails when a DLL depends on a path listed for it (check_mod_sources.py).
set_not_compiled() {
    local mod="$1" other
    case "${mod_editions[$mod]}" in
        # Game data generated locally; package.sh checks that nothing includes it.
        randomizer) not_compiled=(src/randomizer/mod/generated src/small) ;;
        essentials) not_compiled=(src/randomizer src/guards src/backup src/footsteps src/timers src/small) ;;
        backup) not_compiled=(src/randomizer src/qol src/footsteps src/timers) ;;
        footsteps) not_compiled=(src/randomizer src/qol src/backup src/timers) ;;
        timers) not_compiled=(src/randomizer src/guards src/qol src/backup src/footsteps src/small) ;;
        *)
            echo "scripts/lib/mods.sh doesn't say what ${mod_stems[$mod]} leaves out" >&2
            exit 1
            ;;
    esac
    for other in "${!mod_stems[@]}"; do
        if [ "${other}" -ne "${mod}" ]; then
            not_compiled+=("src/editions/${mod_edition_files[$other]}.*")
        fi
    done
}

# Sets mod_index from a script's arguments: none is Freelancer Randomizer, --<edition> that mod.
# Fails on anything else.
pick_mod() {
    local i
    mod_index=0
    if [ $# -eq 0 ]; then
        return 0
    fi
    if [ $# -eq 1 ]; then
        for i in "${!mod_editions[@]}"; do
            if [ "$1" = "--${mod_editions[$i]}" ]; then
                mod_index="${i}"
                return 0
            fi
        done
    fi
    return 1
}
