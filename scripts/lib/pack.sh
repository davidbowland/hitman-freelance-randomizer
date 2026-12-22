# shellcheck shell=bash
# How a player package and an update manifest are made. Sourced by package.sh, and by release.sh, which
# makes them again from a DLL that is already published. Works with macOS's Bash 3.2.

# Zips <folder>'s contents (the install steps and Retail) into <zip>, a new file.
zip_package() {
    local zip_path="$2"
    rm -f "${zip_path}"
    (cd "$1" && zip -q -X -r - .) > "${zip_path}"
}

# Writes <dll>'s update manifest to <manifest>, with <version> and the oldest ZHMModSDK it runs on.
write_manifest() {
    local dll="$1" version="$2" min_sdk="$3" manifest="$4" sha size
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
        "${version}" "${min_sdk}" "${sha}" "${size}" > "${manifest}"
}
