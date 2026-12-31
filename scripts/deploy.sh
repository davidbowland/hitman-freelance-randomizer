#!/usr/bin/env bash
# Copies build/FreelancerRandomizer.dll to the Steam Deck (or another Linux machine running the game
# over SSH) and enables it in Retail/mods.ini. --essentials, --backup, --footsteps or --timers deploys
# Freelancer Essentials, Backup Investigations, Loud Footsteps or Personalized Timers instead. Requires
# SSH on the target. Host and game folder come from DECK_HOST and GAME_DIR, set in the environment or in
# scripts/local.env (see scripts/local.env.example); the environment wins.
# Usage: scripts/deploy.sh [--essentials | --backup | --footsteps | --timers]
set -euo pipefail
cd "$(dirname "$0")/.."

# shellcheck source=scripts/lib/mods.sh
. scripts/lib/mods.sh
if ! pick_mod "$@"; then
    echo "usage: $0 [--essentials | --backup | --footsteps | --timers] (deploys FreelancerRandomizer.dll without an option)" >&2
    exit 1
fi
stem="${mod_stems[$mod_index]}"
# The SDK reads mods.ini sections lowercased.
section="$(tr '[:upper:]' '[:lower:]' <<< "${stem}")"
fetch_log_args=""
if [ $# -gt 0 ]; then
    fetch_log_args=" $1"
fi
play="Play a Freelancer mission."
case "${mod_editions[$mod_index]}" in
    backup | footsteps) play="Play a mission of a type turned on under Where it works." ;;
    timers) play="Play a Freelancer mission with a timed prestige objective." ;;
esac

# shellcheck source=scripts/lib/deck.sh
. scripts/lib/deck.sh
RETAIL="${GAME_DIR}/Retail"

if [ ! -f "build/${stem}.dll" ]; then
    echo "build/${stem}.dll not found -- run scripts/build.sh first" >&2
    exit 1
fi

if hitman_running; then
    echo "HITMAN is running on ${DECK_HOST} -- quit HITMAN first" >&2
    exit 1
fi

if ! ssh -- "${DECK_HOST}" "test -f $(printf '%q' "${RETAIL}/HITMAN3.exe")"; then
    echo "HITMAN3.exe not found in ${RETAIL} on ${DECK_HOST} -- set GAME_DIR" >&2
    exit 1
fi

# Deletes the updater's .old/.new files and any other spelling of the DLL. Wine matches names
# ignoring case, so a second spelling beside the deployed DLL could load instead. Never deletes
# the exact ${stem}.dll.
ssh -- "${DECK_HOST}" "mkdir -p $(printf '%q' "${RETAIL}/mods") && find $(printf '%q' "${RETAIL}/mods") -maxdepth 1 -type f \
    \\( -iname ${stem}.dll -o -iname ${stem}.dll.old -o -iname ${stem}.dll.new \\) \
    ! -name ${stem}.dll -print -delete" | sed 's|.*/|Deleted |'

# Stream to a temp file and rename, so a dropped connection never leaves a partial DLL.
dest="$(printf '%q' "${RETAIL}/mods/${stem}.dll")"
ssh -- "${DECK_HOST}" "mkdir -p $(printf '%q' "${RETAIL}/mods") && cat > ${dest}.tmp && mv -f ${dest}.tmp ${dest}" \
    < "build/${stem}.dll"
echo "Copied build/${stem}.dll to ${DECK_HOST}:${RETAIL}/mods/"

# Adds the mod's mods.ini section (its DLL's name in lower case) when it is missing. New
# lines use the file's line ending (CRLF if it already has one).
ssh -- "${DECK_HOST}" "bash -s -- $(printf '%q' "${RETAIL}") $(printf '%q' "${section}")" <<'EOF'
set -euo pipefail
retail="$1"
section="$2"
ini="${retail}/mods.ini"
if [ ! -f "${ini}" ]; then
    echo "mods.ini not found in ${retail} -- start the game once with the SDK installed" >&2
    exit 1
fi
eol='\n'
if grep -q $'\r$' "${ini}"; then
    eol='\r\n'
fi
if [ "${section}" != freelancerrandomizer ] && grep -qix '\[freelancerrandomizer\][[:space:]]*' "${ini}"; then
    case "${section}" in
        freelanceressentials)
            echo "Warning: Freelancer Randomizer is enabled in mods.ini: Freelancer Essentials pauses while it's on, and the Randomizer copies Essentials' changed settings at game start" >&2
            ;;
        personalizedtimers)
            echo "Warning: Freelancer Randomizer is enabled in mods.ini: Personalized Timers pauses while it's on, and the Randomizer copies Personalized Timers' changed settings at game start" >&2
            ;;
        *)
            echo "Warning: Freelancer Randomizer is enabled in mods.ini: while it's on, this mod does nothing in Freelancer, and once this mod is off, the Randomizer copies its changed settings at game start" >&2
            ;;
    esac
fi
if grep -qix "\[${section}\][[:space:]]*" "${ini}"; then
    echo "[${section}] already present in mods.ini"
    exit 0
fi
# Make sure the new section starts on its own line.
if [ -s "${ini}" ] && [ -n "$(tail -c1 "${ini}")" ]; then
    printf '%b' "${eol}" >> "${ini}"
fi
printf '[%s]%b' "${section}" "${eol}" >> "${ini}"
echo "Added [${section}] to mods.ini"
EOF

cat <<EOF

Next steps:
  1. Start HITMAN (a mod must be enabled in mods.ini before the game starts).
  2. ${play}
  3. Run scripts/fetch-log.sh${fetch_log_args} to copy the logs back.
EOF
