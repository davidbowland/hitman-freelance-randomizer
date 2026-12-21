#!/usr/bin/env bash
# Publishes the version CMakeLists.txt sets as a GitHub Release carrying both editions (Freelancer
# Randomizer and Freelancer Essentials), points the beta-channel release at the newest release, and
# commits the next patch version to main. Both release workflows run it.
# Usage: scripts/release.sh --prerelease|--stable <sha>
#   --prerelease  a patch version (X.Y.Z, Z >= 1): a pre-release, not marked Latest
#   --stable      an X.Y.0 version: a release marked Latest
# Runs in a full-history checkout of <sha>, with the build's files in release/ and GH_TOKEN set.
# Each step skips what's already done, so a re-run after a failure picks up where it stopped:
#   1. a version of the other kind publishes nothing and bumps nothing, except an X.Y.0 version
#      already released, which a push still syncs and bumps;
#   2. a tag at <sha> gets only the files it lacks; a tag at another commit is left alone;
#   3. a version older than the newest tag isn't published;
#   4. beta-channel's manifest.json and essentials-manifest.json are each synced to the newest
#      release (a release from before Freelancer Essentials has no essentials-manifest.json: a
#      warning, and beta-channel's copy is left as is);
#   5. if main still says this version, main gets the next patch version.
set -euo pipefail
cd "$(dirname "$0")/.."

# Fetches origin's tags, so the checks below see releases made since the checkout.
fetch_tags() {
    git fetch --quiet --force --tags origin
}

# The newest fetched v<version> tag, or nothing.
newest_tag() {
    git tag --list 'v[0-9]*' | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -n 1 || true
}

# The update manifests a release carries, one per edition.
manifest_names=(manifest.json essentials-manifest.json)
beta_title="Freelancer Randomizer & Essentials beta channel"

# Downloads release <tag>'s manifest <name> into directory <dir>; fails if it has none.
download_manifest() {
    gh release download "$1" --pattern "$2" --dir "$3" > /dev/null 2>&1
}

ensure_beta_channel() {
    local title
    if title="$(gh release view beta-channel --json name -q .name 2> /dev/null)"; then
        # A beta-channel made before Freelancer Essentials keeps the old title until renamed here.
        if [ "${title}" != "${beta_title}" ]; then
            gh release edit beta-channel --title "${beta_title}" > /dev/null ||
                echo "::warning::couldn't rename beta-channel to \"${beta_title}\""
        fi
        return
    fi
    # Another run may create it at the same time; either one's release will do.
    gh release create beta-channel --target "${sha}" --title "${beta_title}" \
        --prerelease --latest=false \
        --notes "The in-game updaters' pointer to the newest release, for players on the Beta update channel. Download Freelancer Randomizer or Freelancer Essentials from the numbered releases, not from this one." ||
        gh release view beta-channel > /dev/null
}

# Copies the newest release's manifest <name> to beta-channel unless beta-channel's is already the
# same file, then checks again, since a release made meanwhile may be newer. The whole file is
# compared, not only its version, so the SHA-256 always matches the newest release's DLL. If the
# newest release has no <name> (essentials-manifest.json before the first release with Freelancer
# Essentials), it warns and leaves beta-channel's copy as is. Uploads at most 3 times.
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

# Syncs each edition's manifest to beta-channel on its own, so one edition's missing manifest never
# holds back the other's.
sync_beta_channel() {
    ensure_beta_channel
    local name
    for name in "${manifest_names[@]}"; do
        sync_beta_manifest "${name}"
    done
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
                # Also on the run's summary page, since the run itself succeeds.
                if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
                    echo "${msg}" >> "${GITHUB_STEP_SUMMARY}"
                fi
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

    local tag="v${version}"
    local files=("release/FreelancerRandomizer-${version}.zip" release/FreelancerRandomizer.dll
        release/FreelancerRandomizer.pdb release/manifest.json
        "release/FreelancerEssentials-${version}.zip" release/FreelancerEssentials.dll
        release/FreelancerEssentials.pdb release/essentials-manifest.json)
    local file
    for file in "${files[@]}"; do
        if [ ! -f "${file}" ]; then
            echo "${file} not found -- download the build into release/ first" >&2
            exit 1
        fi
    done

    # 2. Already published. 3. Stale. Otherwise publish.
    local newest tag_sha
    fetch_tags
    newest="$(newest_tag)"
    if tag_sha="$(git rev-parse --verify --quiet "refs/tags/${tag}^{commit}")"; then
        if [ "${tag_sha}" = "${sha}" ]; then
            # A rebuild isn't byte-identical, so the published files are never replaced: their
            # manifests hold the published DLLs' SHA-256s. Only files the release lacks are added.
            local have missing=()
            have="$(gh release view "${tag}" --json assets -q '.assets[].name')"
            for file in "${files[@]}"; do
                if ! grep -qxF "$(basename "${file}")" <<< "${have}"; then
                    missing+=("${file}")
                fi
            done
            if [ ${#missing[@]} -gt 0 ]; then
                echo "${tag} already points to ${sha}; adding its missing files"
                gh release upload "${tag}" "${missing[@]}"
            else
                echo "${tag} already points to ${sha} and has all its files"
            fi
        else
            echo "::warning::${tag} was already released from ${tag_sha}; ${sha} isn't published"
        fi
    elif [ -n "${newest}" ] && [ "$(printf '%s\n%s\n' "${tag}" "${newest}" | sort -V | tail -n 1)" = "${newest}" ]; then
        echo "::warning::${tag} is older than ${newest}; it isn't published"
    else
        local prev args=()
        if [ "${kind}" = --stable ]; then
            prev="$(git tag --list 'v[0-9]*' | grep -E '^v[0-9]+\.[0-9]+\.0$' | grep -vxF "${tag}" | sort -V | tail -n 1 || true)"
        else
            prev="${newest}"
        fi
        if [ -n "${prev}" ]; then
            args+=(--notes-start-tag "${prev}")
        fi
        if [ "${kind}" = --stable ]; then
            args+=(--latest)
        else
            args+=(--prerelease --latest=false)
        fi
        gh release create "${tag}" --target "${sha}" --title "Freelancer Randomizer & Essentials ${version}" --generate-notes \
            --notes "Download FreelancerRandomizer-${version}.zip or FreelancerEssentials-${version}.zip." \
            "${args[@]}" "${files[@]}"
        echo "published ${tag}"
    fi

    # 4. Beta channel.
    sync_beta_channel

    # 5. Bump.
    bump_main
}

# The bump checks out main, which may change this file. Bash has read all of main() by then, and
# reads this whole line before running it, so it never reads past it.
main "$@"; exit
