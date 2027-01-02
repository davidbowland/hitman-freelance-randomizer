#!/usr/bin/env bash
# Prints the mods checked in "Release minor" (.github/workflows/release-minor.yaml) on one line, by edition
# name, in the order of scripts/lib/mods.sh: the mods for release.sh --stable. Prints nothing and fails
# when no mod is checked, or when the checkboxes aren't exactly the mods of scripts/lib/mods.sh.
# Usage: scripts/chosen-mods.sh <json>
#   <json>  the workflow's inputs: {"<edition>": true or false, ...}
# Needs jq.
set -euo pipefail
cd "$(dirname "$0")/.."

# shellcheck source=scripts/lib/mods.sh
. scripts/lib/mods.sh

workflow=.github/workflows/release-minor.yaml

fail() {
    echo "::error::$1" >&2
    exit 1
}

if [ $# -ne 1 ]; then
    echo "usage: $0 <json>" >&2
    exit 1
fi

# One "<true or false> <name>" line per checkbox.
# shellcheck disable=SC2016 # $boxes is jq's
boxes="$(jq -nr --argjson boxes "$1" '$boxes | to_entries[] |
    if .value | type == "boolean" then "\(.value) \(.key)" else error("\(.key) is not true or false") end')" ||
    fail "couldn't read the checkboxes of ${workflow}"

chosen=""
for edition in "${mod_editions[@]}"; do
    if grep -qxF "true ${edition}" <<< "${boxes}"; then
        chosen+=" ${edition}"
    elif ! grep -qxF "false ${edition}" <<< "${boxes}"; then
        fail "${edition} has no checkbox; add one to ${workflow}"
    fi
done
while read -r _ name; do
    if ! printf '%s\n' "${mod_editions[@]}" | grep -xF -- "${name}" > /dev/null; then
        fail "the checkbox ${name} in ${workflow} names no mod in scripts/lib/mods.sh"
    fi
done <<< "${boxes}"
if [ -z "${chosen}" ]; then
    fail "no mod is checked; check at least one to release"
fi
echo "${chosen# }"
