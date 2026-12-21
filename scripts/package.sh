#!/usr/bin/env bash
# Packs each edition's DLL for players: build/FreelancerRandomizer.dll into
# build/FreelancerRandomizer-<version>.zip and build/FreelancerEssentials.dll into
# build/FreelancerEssentials-<version>.zip, each a Retail/mods folder to copy into the game's folder
# plus its install steps (packaging/INSTALL.txt or packaging/INSTALL-essentials.txt). Also writes each
# edition's update manifest, which its updater reads from its channel's release: build/manifest.json
# (Freelancer Randomizer) and build/essentials-manifest.json (Freelancer Essentials), holding the
# version, the oldest ZHMModSDK it runs on (the DevPkg it was built against), and the DLL's size and
# SHA-256. The version is the one CMakeLists.txt sets (scripts/version.sh). At the end it prints the
# quality-of-life features from README.md and the features from ESSENTIALS.md, one after the other,
# for the person packaging to compare by eye; it checks nothing in them. Run after scripts/build.sh
# with both editions (the default); needs zip.
set -euo pipefail
cd "$(dirname "$0")/.."

# Each edition: its DLL stem, its install steps and its update manifest.
stems=(FreelancerRandomizer FreelancerEssentials)
installs=(packaging/INSTALL.txt packaging/INSTALL-essentials.txt)
manifests=(manifest.json essentials-manifest.json)

if [ $# -gt 0 ]; then
    echo "usage: $0 (takes no arguments; packs build/FreelancerRandomizer.dll and build/FreelancerEssentials.dll)" >&2
    exit 1
fi
# A failed run must not leave an older manifest behind to be published.
for manifest in "${manifests[@]}"; do
    rm -f "build/${manifest}"
done
for stem in "${stems[@]}"; do
    if [ ! -f "build/${stem}.dll" ]; then
        echo "build/${stem}.dll not found -- run scripts/build.sh first (with both editions)" >&2
        exit 1
    fi
done
for install in "${installs[@]}"; do
    if [ ! -f "${install}" ]; then
        echo "${install} not found" >&2
        exit 1
    fi
done
# The DLLs carry only recipes (src/randomizer/mod/VariantRecipes.inc); game data generated locally
# (src/randomizer/mod/generated/) must never be compiled into a shared build. grep: 0 found, 1 none, 2 failed.
status=0
included="$(grep -rlE --exclude-dir=generated '#[[:space:]]*include[[:space:]]*["<][^">]*generated/' src)" ||
    status=$?
if [ "${status}" -eq 0 ]; then
    echo "these sources include game data from src/randomizer/mod/generated/, which must never be shared:" \
         "${included//$'\n'/ }" >&2
    exit 1
fi
if [ "${status}" -ne 1 ]; then
    echo "checking src/ for included game data failed (grep exit ${status})" >&2
    exit 1
fi
# Each DLL must be built from its own sources as they are now (CMakeLists.txt): both compile the shared
# folders, only Freelancer Randomizer compiles src/randomizer (never its generated/, as checked above), and
# each has its own file in src/editions.
# A build after an edit to one edition's files leaves the other's DLL as it was.
for stem in "${stems[@]}"; do
    case "${stem}" in
        FreelancerRandomizer) not_compiled=(-path src/randomizer/mod/generated -o -path src/editions/Essentials.cpp) ;;
        FreelancerEssentials) not_compiled=(-path src/randomizer -o -path src/editions/Randomizer.cpp) ;;
        *)
            echo "no source list for ${stem}" >&2
            exit 1
            ;;
    esac
    newer="$(find src CMakeLists.txt \( "${not_compiled[@]}" \) -prune -o \
        -type f -newer "build/${stem}.dll" -print -quit)"
    if [ -n "${newer}" ]; then
        echo "${newer} is newer than build/${stem}.dll -- run scripts/build.sh first" >&2
        exit 1
    fi
done

version="$(scripts/version.sh)"

sdk_header=third_party/devpkg/include/ModSDKVersion.h
min_sdk=""
if [ -f "${sdk_header}" ]; then
    min_sdk="$(sed -n 's/^#define ZHMMODSDK_VER "\([^"]*\)".*/\1/p' "${sdk_header}")"
fi
if ! [[ "${min_sdk}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "could not read the SDK version as X.Y.Z from ${sdk_header} (got '${min_sdk}')" >&2
    exit 1
fi

stage="$(mktemp -d)"
trap 'rm -rf "${stage}"' EXIT

# Packs build/<stem>.dll with install steps <install> into build/<stem>-<version>.zip and writes
# its manifest to build/<manifest>.
pack() {
    local stem="$1" install="$2" manifest="$3"
    local dir="${stage}/${stem}" dll="build/${stem}.dll" guide="How to install ${stem}.txt"
    mkdir -p "${dir}/Retail/mods"
    cp "${dll}" "${dir}/Retail/mods/"
    # CRLF, so Notepad on older Windows shows the lines.
    sed -e "s/@VERSION@/${version}/" -e 's/$/\r/' "${install}" > "${dir}/${guide}"

    local zip_path="build/${stem}-${version}.zip"
    rm -f "${zip_path}"
    (cd "${dir}" && zip -q -X -r - "${guide}" Retail) > "${zip_path}"
    echo "Packed ${zip_path}"

    local sha size
    if command -v sha256sum > /dev/null; then
        sha="$(sha256sum "${dll}" | cut -d' ' -f1)"
    else
        sha="$(shasum -a 256 "${dll}" | cut -d' ' -f1)"
    fi
    size="$(wc -c < "${dll}" | tr -d ' ')"
    if ! [[ "${sha}" =~ ^[0-9a-f]{64}$ ]]; then
        echo "the SHA-256 of ${dll} is not 64 hex digits: '${sha}'" >&2
        exit 1
    fi
    if ! [[ "${size}" =~ ^[0-9]+$ ]] || [ "${size}" -le 0 ]; then
        echo "${dll} has no usable size: '${size}'" >&2
        exit 1
    fi
    printf '{"version":"%s","min_sdk":"%s","sha256":"%s","size":%s}\n' \
        "${version}" "${min_sdk}" "${sha}" "${size}" > "build/${manifest}"
    echo "Wrote build/${manifest}"
}

for i in "${!stems[@]}"; do
    pack "${stems[$i]}" "${installs[$i]}" "${manifests[$i]}"
done

# Prints <file>'s section under the heading line <heading>, up to the next heading of the same or a
# higher level. Only for reading: a missing file or heading is reported, never an error.
print_section() {
    local file="$1" heading="$2"
    echo
    echo "==== ${file}: ${heading} ===="
    if [ ! -f "${file}" ]; then
        echo "(${file} not found)"
        return
    fi
    awk -v heading="${heading}" '
        function level(line) { match(line, /^#+/); return RLENGTH }
        found && /^#+ / && level($0) <= depth { exit }
        found { print }
        !found && $0 == heading { found = 1; depth = level($0) }
        END { if (!found) print "(heading not found)" }
    ' "${file}"
}

# The two lists should name the same quality-of-life features; compare them by eye.
print_section README.md "### Quality-of-life features"
print_section ESSENTIALS.md "## Features"
