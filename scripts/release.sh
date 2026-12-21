#!/usr/bin/env bash
# Publishes the version CMakeLists.txt sets as a GitHub Release, points the beta-channel release at the
# newest release, and commits the next patch version to main. Both release workflows run it.
# Usage: scripts/release.sh --prerelease|--stable <sha>
#   --prerelease  a patch version (X.Y.Z, Z >= 1): a pre-release, not marked Latest
#   --stable      an X.Y.0 version: a release marked Latest
# Runs in a full-history checkout of <sha>, with the build's files in release/ and GH_TOKEN set.
#
# The mods (scripts/lib/mods.sh) share one version number, but a release carries only the mods that
# changed since the previous release: the last X.Y.0 for a stable release, the newest tag otherwise. A
# mod it carries gets its zip, DLL, PDB and manifest. Every other mod gets the previous release's
# manifest, copied as is: it names the version whose release has that mod's DLL, and the updater
# downloads it from there. So every release has every mod's manifest.
#
# Each step skips what's already done, so a re-run after a failure picks up where it stopped:
#   1. a version of the other kind publishes nothing and bumps nothing, except an X.Y.0 version
#      already released, which a push still syncs and bumps;
#   2. a tag at <sha> gets only the files it lacks, for the mods it was published with; a tag at
#      another commit is left alone;
#   3. a version older than the newest tag isn't published;
#   4. when no mod changed, --prerelease publishes nothing and bumps nothing; --stable carries them all;
#   5. each manifest on beta-channel is synced to the newest release's (one the newest release lacks: a
#      warning, and beta-channel's copy is left as is);
#   6. if main still says this version, main gets the next patch version.
set -euo pipefail
cd "$(dirname "$0")/.."

# shellcheck source=scripts/lib/mods.sh
. scripts/lib/mods.sh

work="$(mktemp -d)"
trap 'rm -rf "${work}"' EXIT

# Fetches origin's tags, so the checks below see releases made since the checkout.
fetch_tags() {
    git fetch --quiet --force --tags origin
}

# The newest fetched v<version> tag, or nothing.
newest_tag() {
    git tag --list 'v[0-9]*' | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -n 1 || true
}

# The release <tag> is compared with: the newest X.Y.0 (--stable) or the newest version of any kind
# (--prerelease) below <tag>, or nothing. Later tags don't count, so a re-run finds the same one.
previous_tag() {
    local tag="$1" pattern='^v[0-9]+\.[0-9]+\.[0-9]+$'
    if [ "${kind}" = --stable ]; then
        pattern='^v[0-9]+\.[0-9]+\.0$'
    fi
    { git tag --list 'v[0-9]*' | grep -E "${pattern}" | grep -vxF "${tag}" || true; echo "${tag}"; } |
        sort -V | awk -v tag="${tag}" '$0 == tag { past = 1 } !past { found = $0 } END { print found }'
}

beta_title="Beta channel"
beta_notes="The in-game updaters' pointer to the newest release, for players on the Beta update channel. Download the mods from the numbered releases, not from this one."

# Shows <message> on the run's summary page too: a run that publishes nothing still succeeds.
summarize() {
    if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
        echo "$1" >> "${GITHUB_STEP_SUMMARY}"
    fi
}

# Downloads release <tag>'s manifest <name> into directory <dir>; fails if it has none.
download_manifest() {
    gh release download "$1" --pattern "$2" --dir "$3" > /dev/null 2>&1
}

ensure_beta_channel() {
    local title
    if title="$(gh release view beta-channel --json name -q .name 2> /dev/null)"; then
        # A beta-channel with an older title also has older notes, naming fewer mods.
        if [ "${title}" != "${beta_title}" ]; then
            gh release edit beta-channel --title "${beta_title}" --notes "${beta_notes}" > /dev/null ||
                echo "::warning::couldn't rename beta-channel to \"${beta_title}\""
        fi
        return
    fi
    # Another run may create it at the same time; either one's release will do.
    gh release create beta-channel --target "${sha}" --title "${beta_title}" \
        --prerelease --latest=false --notes "${beta_notes}" ||
        gh release view beta-channel > /dev/null
}

# Copies the newest release's manifest <name> to beta-channel unless beta-channel's is already the
# same file, then checks again, since a release made meanwhile may be newer. The whole file is
# compared, not only its version, so the SHA-256 always matches the DLL it names. If the newest
# release has no <name> (it predates that mod), it warns and leaves beta-channel's copy as is. Uploads
# at most 3 times.
sync_beta_manifest() {
    local name="$1" attempt newest dir
    for attempt in 0 1 2 3; do
        fetch_tags
        newest="$(newest_tag)"
        if [ -z "${newest}" ]; then
            echo "::notice::No v<version> release yet; beta-channel left as is"
            return
        fi
        dir="$(mktemp -d)"
        mkdir "${dir}/newest" "${dir}/beta"
        if ! download_manifest "${newest}" "${name}" "${dir}/newest"; then
            rm -rf "${dir}"
            echo "::warning::${newest} has no ${name}; beta-channel's ${name} left as is"
            return
        fi
        if download_manifest beta-channel "${name}" "${dir}/beta" &&
            cmp -s "${dir}/newest/${name}" "${dir}/beta/${name}"; then
            rm -rf "${dir}"
            echo "beta-channel's ${name} points to ${newest}"
            return
        fi
        if [ "${attempt}" -eq 3 ]; then
            rm -rf "${dir}"
            break
        fi
        # Another run uploading at the same moment can make this fail; the next pass checks again.
        if gh release upload beta-channel "${dir}/newest/${name}" --clobber; then
            echo "beta-channel: uploaded ${newest}'s ${name}"
        else
            echo "::warning::uploading ${newest}'s ${name} to beta-channel failed; checking again"
        fi
        rm -rf "${dir}"
    done
    echo "::warning::beta-channel still doesn't match ${newest}'s ${name} after 3 uploads"
}

# Syncs each mod's manifest to beta-channel on its own, so one mod's missing manifest never holds back
# the others'.
sync_beta_channel() {
    ensure_beta_channel
    local name
    for name in "${mod_manifests[@]}"; do
        sync_beta_manifest "${name}"
    done
}

# Prints what CMakeLists.txt (without the version it sets) and the DevPkg pin say at commit <ref>.
build_setup() {
    git show "$1:CMakeLists.txt" | sed 's/^\(project(FreelancerRandomizer VERSION \)[0-9.]*/\1/' &&
        git show "$1:scripts/fetch-devpkg.sh" | grep -E '^(VERSION|SHA256)='
}

# Whether what mod <index>'s DLL is built from differs between <prev> and this commit. A folder counts
# unless it is listed as not compiled, here for every mod or in scripts/lib/mods.sh for this one.
mod_changed() {
    local mod="$1" prev="$2" before after path status=0
    if ! before="$(build_setup "${prev}")" || ! after="$(build_setup "${sha}")" ||
        [ "${before}" != "${after}" ]; then
        return 0
    fi
    # CMakeLists.txt and the DevPkg pin (in scripts/) are compared above.
    local paths=(. ':(exclude,glob)CMakeLists.txt' ':(exclude,glob)*.md' ':(exclude,glob)LICENSE'
        ':(exclude,glob).clang-format' ':(exclude,glob).gitignore' ':(exclude,glob).github'
        ':(exclude,glob)banner' ':(exclude,glob)docs' ':(exclude,glob)packaging' ':(exclude,glob)scripts'
        ':(exclude,glob)tests' ':(exclude,glob)tools')
    set_not_compiled "${mod}"
    for path in "${not_compiled[@]}"; do
        paths+=(":(exclude,glob)${path}")
    done
    git diff --quiet "refs/tags/${prev}" "${sha}" -- "${paths[@]}" || status=$?
    case "${status}" in
        0) return 1 ;;
        1) return 0 ;;
        *)
            echo "::error::couldn't compare ${sha} with ${prev} (git diff exit ${status})" >&2
            exit 1
            ;;
    esac
}

# Sets carried[<index>] to 1 for every mod: the release carries them all.
carry_all_mods() {
    local i
    carried=()
    for i in "${!mod_stems[@]}"; do
        carried+=(1)
    done
}

# Sets carried[<index>] to 1 for each mod that changed since the release <prev> (empty: none), else to 0.
choose_mods() {
    local prev="$1" i assets
    carry_all_mods
    if [ -z "${prev}" ]; then
        echo "no earlier release; every mod counts as changed"
        return
    fi
    if ! assets="$(gh release view "${prev}" --json assets -q '.assets[].name')"; then
        echo "::warning::couldn't list ${prev}'s files; every mod counts as changed"
        return
    fi
    for i in "${!mod_stems[@]}"; do
        if ! grep -qxF "${mod_manifests[$i]}" <<< "${assets}"; then
            echo "${mod_names[$i]}: ${prev} has no ${mod_manifests[$i]}, so it counts as changed"
        elif mod_changed "${i}" "${prev}"; then
            echo "${mod_names[$i]}: changed since ${prev}"
        else
            echo "${mod_names[$i]}: not changed since ${prev}"
            carried[i]=0
        fi
    done
}

# Downloads <prev>'s manifest for mod <index> to ${work}/carry, and sets carry_version and carry_url to
# the version it names and that version's release page. Fails if any of that can't be had.
fetch_carried_manifest() {
    local name="${mod_manifests[$1]}" prev="$2"
    mkdir -p "${work}/carry"
    gh release download "${prev}" --pattern "${name}" --dir "${work}/carry" --clobber > /dev/null || return 1
    carry_version="$(sed -n 's/.*"version" *: *"\([0-9.]*\)".*/\1/p' "${work}/carry/${name}")" || return 1
    [[ "${carry_version}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || return 1
    carry_url="$(gh release view "v${carry_version}" --json url -q .url)" || return 1
    [ -n "${carry_url}" ]
}

# Sets files to what the release holds: every file of the mods it carries, and the manifests of the
# others from ${work}/carry.
set_release_files() {
    local i stem
    files=()
    for i in "${!mod_stems[@]}"; do
        stem="${mod_stems[$i]}"
        if [ "${carried[$i]}" -eq 1 ]; then
            files+=("release/${stem}-${version}.zip" "release/${stem}.dll" "release/${stem}.pdb"
                "release/${mod_manifests[$i]}")
        else
            files+=("${work}/carry/${mod_manifests[$i]}")
        fi
    done
}

# Creates the release <tag> with the mods in carried. Its notes end with a line players don't
# see, naming the mods it carries: complete_release reads it.
publish_release() {
    local tag="$1" prev="$2" i title="" zips="" others="" stems="" left=0 args=()
    for i in "${!mod_stems[@]}"; do
        if [ "${carried[$i]}" -eq 0 ]; then
            if fetch_carried_manifest "${i}" "${prev}"; then
                others+="- [${mod_names[$i]} ${carry_version}](${carry_url})"$'\n'
                continue
            fi
            echo "::warning::couldn't copy ${prev}'s ${mod_manifests[$i]}; ${mod_names[$i]} counts as changed"
            carried[i]=1
        fi
        left=$((left + 1))
        zips+="- ${mod_names[$i]}: ${mod_stems[$i]}-${version}.zip"$'\n'
        stems+=" ${mod_stems[$i]}"
    done
    # "A", "A & B", "A, B & C".
    for i in "${!mod_stems[@]}"; do
        if [ "${carried[$i]}" -eq 1 ]; then
            left=$((left - 1))
            if [ -z "${title}" ]; then
                title="${mod_names[$i]}"
            elif [ "${left}" -eq 0 ]; then
                title+=" & ${mod_names[$i]}"
            else
                title+=", ${mod_names[$i]}"
            fi
        fi
    done
    local notes="Download the zip of the mod you want, under Assets:"$'\n\n'"${zips}"
    if [ -n "${others}" ]; then
        notes+=$'\n'"These mods didn't change. Download their current version from its own release:"$'\n\n'"${others}"
    fi
    notes+=$'\n'"<!-- release.sh carries:${stems} -->"$'\n'

    if [ -n "${prev}" ]; then
        args+=(--notes-start-tag "${prev}")
    fi
    if [ "${kind}" = --stable ]; then
        args+=(--latest)
    else
        args+=(--prerelease --latest=false)
    fi
    set_release_files
    gh release create "${tag}" --target "${sha}" --title "${title} ${version}" --generate-notes \
        --notes "${notes}" "${args[@]}" "${files[@]}"
    echo "published ${tag}: ${title}"
}

# Adds the files the published release <tag> lacks. Which mods it carries is read from its notes rather
# than decided again: the first run may have counted a mod as changed because a download failed. A
# rebuild isn't byte-identical, so the published files are never replaced: their manifests hold the
# published DLLs' SHA-256s.
complete_release() {
    local tag="$1" prev="$2" have stems i file missing=()
    have="$(gh release view "${tag}" --json assets -q '.assets[].name')"
    stems="$(gh release view "${tag}" --json body -q .body)"
    stems="$(tr -d '\r' <<< "${stems}" | sed -n 's/^<!-- release\.sh carries:\(.*\) -->$/\1/p')"
    if [ -z "${stems}" ]; then
        echo "::warning::${tag}'s notes don't say which mods it carries, so no file is added; check that it has them all"
        return
    fi
    carried=()
    for i in "${!mod_stems[@]}"; do
        case "${stems} " in
            *" ${mod_stems[$i]} "*) carried+=(1) ;;
            *) carried+=(0) ;;
        esac
    done
    set_release_files
    for file in "${files[@]}"; do
        if ! grep -qxF "$(basename "${file}")" <<< "${have}"; then
            missing+=("${file}")
        fi
    done
    if [ ${#missing[@]} -eq 0 ]; then
        echo "${tag} already points to ${sha} and has all its files"
        return
    fi
    for i in "${!mod_stems[@]}"; do
        if [ "${carried[$i]}" -eq 0 ] && ! grep -qxF "${mod_manifests[$i]}" <<< "${have}" &&
            ! fetch_carried_manifest "${i}" "${prev}"; then
            echo "::error::couldn't copy ${prev}'s ${mod_manifests[$i]} to ${tag}; run this again" >&2
            exit 1
        fi
    done
    echo "${tag} already points to ${sha}; adding its missing files"
    gh release upload "${tag}" "${missing[@]}"
}

# Commits the next patch version on top of main, if main still says ${version}. A push rejected
# because main moved fetches and checks again, up to 3 times.
bump_main() {
    local attempt next
    for attempt in 1 2 3; do
        git fetch --quiet origin main
        git checkout --quiet --detach origin/main
        if [ "$(scripts/version.sh)" != "${version}" ]; then
            echo "::notice::main says $(scripts/version.sh), not ${version}; no bump needed"
            return
        fi
        next="$(scripts/version.sh --next-patch)"
        scripts/version.sh --set "${next}"
        git commit --quiet -am "${next}"
        if git push origin HEAD:main; then
            echo "main bumped to ${next}"
            return
        fi
        echo "push of ${next} rejected (try ${attempt} of 3)"
    done
    echo "::error::couldn't push the bump to ${next}; the next release run bumps it" >&2
    exit 1
}

main() {
    if [ $# -ne 2 ] || { [ "$1" != --prerelease ] && [ "$1" != --stable ]; }; then
        echo "usage: $0 --prerelease|--stable <sha>" >&2
        exit 1
    fi
    kind="$1"
    sha="$(git rev-parse --verify --quiet "$2^{commit}")" || {
        echo "$2 is not a commit" >&2
        exit 1
    }
    if [ "$(git rev-parse HEAD)" != "${sha}" ]; then
        echo "the checkout is at $(git rev-parse HEAD), not ${sha}" >&2
        exit 1
    fi

    # 1. Kind check. "Release minor" owns X.Y.0 versions and their bump; pushes own the rest.
    version="$(scripts/version.sh)"
    case "${kind}:${version}" in
        --prerelease:*.*.0)
            fetch_tags
            if ! git rev-parse --verify --quiet "refs/tags/v${version}" > /dev/null; then
                msg="main says ${version}, which isn't released yet. Run \"Release minor\" to publish it; until then pushes publish nothing."
                echo "::warning::${msg}"
                summarize "${msg}"
                exit 0
            fi
            # "Release minor" published it but didn't finish; finish its beta sync and bump.
            echo "::warning::${version} is already released; finishing its beta-channel sync and bump"
            sync_beta_channel
            bump_main
            exit 0
            ;;
        --stable:*.*.0) ;;
        --stable:*)
            echo "::warning::${version} is a patch version; a push to main publishes it. Nothing to do."
            exit 0
            ;;
    esac

    # The build makes every mod's files, whichever ones this release carries.
    local tag="v${version}" file
    carry_all_mods
    set_release_files
    for file in "${files[@]}"; do
        if [ ! -f "${file}" ]; then
            echo "${file} not found -- download the build into release/ first" >&2
            exit 1
        fi
    done

    # 2. Already published. 3. Stale. 4. Nothing to publish. Otherwise publish.
    local newest tag_sha prev
    fetch_tags
    newest="$(newest_tag)"
    prev="$(previous_tag "${tag}")"
    if tag_sha="$(git rev-parse --verify --quiet "refs/tags/${tag}^{commit}")"; then
        if [ "${tag_sha}" = "${sha}" ]; then
            complete_release "${tag}" "${prev}"
        else
            echo "::warning::${tag} was already released from ${tag_sha}; ${sha} isn't published"
        fi
    elif [ -n "${newest}" ] && [ "$(printf '%s\n%s\n' "${tag}" "${newest}" | sort -V | tail -n 1)" = "${newest}" ]; then
        echo "::warning::${tag} is older than ${newest}; it isn't published"
    else
        choose_mods "${prev}"
        if [[ "${carried[*]}" != *1* ]]; then
            if [ "${kind}" = --prerelease ]; then
                msg="No mod changed since ${prev}, so nothing is published and the version stays ${version}."
                echo "::notice::${msg}"
                summarize "${msg}"
                sync_beta_channel
                exit 0
            fi
            echo "no mod changed since ${prev}; a stable release then carries every mod"
            carry_all_mods
        fi
        publish_release "${tag}" "${prev}"
    fi

    # 5. Beta channel.
    sync_beta_channel

    # 6. Bump.
    bump_main
}

# The bump checks out main, which may change this file. Bash has read all of main() by then, and
# reads this whole line before running it, so it never reads past it.
main "$@"; exit
