#!/usr/bin/env bash
# Packs build/FreelancerRandomizer.dll into build/FreelancerRandomizer-<version>.zip for players:
# a Retail/mods folder to copy into the game's folder, and install steps (packaging/INSTALL.txt).
# Also writes build/manifest.json, which the mod's updater reads from its channel's release: the
# version, the oldest ZHMModSDK it runs on (the DevPkg it was built against), and the DLL's size
# and SHA-256. The version is the one CMakeLists.txt sets (scripts/version.sh). Run after
# scripts/build.sh; needs zip.
set -euo pipefail
cd "$(dirname "$0")/.."

if [ $# -gt 0 ]; then
    echo "usage: $0 (takes no arguments; packs build/FreelancerRandomizer.dll)" >&2
    exit 1
fi
# A failed run must not leave an older manifest behind to be published.
rm -f build/manifest.json
if [ ! -f build/FreelancerRandomizer.dll ]; then
    echo "build/FreelancerRandomizer.dll not found -- run scripts/build.sh first" >&2
    exit 1
fi
# The DLL carries only recipes (src/randomizer/mod/VariantRecipes.inc); game data generated locally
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
# The DLL must be built from the sources as they are now.
newer="$(find src CMakeLists.txt -newer build/FreelancerRandomizer.dll -type f -print -quit)"
if [ -n "${newer}" ]; then
    echo "${newer} is newer than build/FreelancerRandomizer.dll -- run scripts/build.sh first" >&2
    exit 1
fi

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
mkdir -p "${stage}/Retail/mods"
cp build/FreelancerRandomizer.dll "${stage}/Retail/mods/"
# CRLF, so Notepad on older Windows shows the lines.
sed -e "s/@VERSION@/${version}/" -e 's/$/\r/' packaging/INSTALL.txt \
    > "${stage}/How to install FreelancerRandomizer.txt"

zip_path="build/FreelancerRandomizer-${version}.zip"
rm -f "${zip_path}"
(cd "${stage}" && zip -q -X -r - "How to install FreelancerRandomizer.txt" Retail) > "${zip_path}"
echo "Packed ${zip_path}"

if command -v sha256sum > /dev/null; then
    sha="$(sha256sum build/FreelancerRandomizer.dll | cut -d' ' -f1)"
else
    sha="$(shasum -a 256 build/FreelancerRandomizer.dll | cut -d' ' -f1)"
fi
size="$(wc -c < build/FreelancerRandomizer.dll | tr -d ' ')"
if ! [[ "${sha}" =~ ^[0-9a-f]{64}$ ]]; then
    echo "the SHA-256 of build/FreelancerRandomizer.dll is not 64 hex digits: '${sha}'" >&2
    exit 1
fi
if ! [[ "${size}" =~ ^[0-9]+$ ]] || [ "${size}" -le 0 ]; then
    echo "build/FreelancerRandomizer.dll has no usable size: '${size}'" >&2
    exit 1
fi
printf '{"version":"%s","min_sdk":"%s","sha256":"%s","size":%s}\n' \
    "${version}" "${min_sdk}" "${sha}" "${size}" > build/manifest.json
echo "Wrote build/manifest.json"
