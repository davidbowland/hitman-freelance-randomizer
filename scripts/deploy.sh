#!/usr/bin/env bash
# Copies build/FreelancerRandomizer.dll to the Steam Deck (or another Linux machine running the game
# over SSH) and enables it in Retail/mods.ini. With --essentials it deploys
# build/FreelancerEssentials.dll and enables [freelanceressentials] instead. Requires SSH on the
# target. Host and game folder come from DECK_HOST and GAME_DIR, set in the environment or in
# scripts/local.env (see scripts/local.env.example); the environment wins.
# Usage: scripts/deploy.sh [--essentials]
set -euo pipefail

stem=FreelancerRandomizer
if [ $# -eq 1 ] && [ "$1" = --essentials ]; then
    stem=FreelancerEssentials
elif [ $# -gt 0 ]; then
    echo "usage: $0 [--essentials] (deploys build/FreelancerRandomizer.dll, or build/FreelancerEssentials.dll)" >&2
    exit 1
fi
# The SDK reads mods.ini sections lowercased.
section="$(tr '[:upper:]' '[:lower:]' <<< "${stem}")"
fetch_log_args=""
if [ "${stem}" = FreelancerEssentials ]; then
    fetch_log_args=" --essentials"
fi

cd "$(dirname "$0")/.."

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

# Adds the mod's mods.ini section ([freelancerrandomizer] or [freelanceressentials]) when it is
# missing. New lines use the file's line ending (CRLF if it already has one).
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
if [ "${section}" = freelanceressentials ] && grep -qix '\[freelancerrandomizer\][[:space:]]*' "${ini}"; then
    echo "Warning: Freelancer Randomizer is enabled in mods.ini: Freelancer Essentials pauses while it's on, and the Randomizer copies Essentials' changed settings at game start" >&2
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
  2. Play a Freelancer mission.
  3. Run scripts/fetch-log.sh${fetch_log_args} to copy the logs back.
EOF
