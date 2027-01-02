#!/usr/bin/env bash
# Publishes the version CMakeLists.txt sets as a GitHub Release, points the beta-channel release at each
# mod's newest build, and commits the next patch version to main. Both release workflows run it.
# Usage: scripts/release.sh --prerelease <sha>
#        scripts/release.sh --stable <sha> <edition>...
#   --prerelease  a patch version (X.Y.Z, Z >= 1): a pre-release, not marked Latest
#   --stable      an X.Y.0 version: a release marked Latest, carrying the mods named (mod_editions in
#                 scripts/lib/mods.sh)
# Runs in a full-history checkout of <sha>, with the build's files in release/ and GH_TOKEN set.
#
# The mods (scripts/lib/mods.sh) share one version number, but a release carries only some of them. A
# stable release carries the mods named, whether or not they changed. A pre-release carries the mods that
# changed since the previous release, of either kind: what the mod's DLL is built from, the build and
# packaging scripts, the build workflow or its own install notes changed (mod_changed); docs, tests, tools
# and dev-only scripts don't count. If the previous release's files can't be listed, the run fails before
# publishing anything.
#
# A mod the release carries gets its zip, DLL, PDB and manifest. Every other mod gets the previous
# release's manifest (the last X.Y.0's for a stable release), copied as is: it names the version whose
# release has that mod's DLL, and the updater downloads it from there. So a mod left out of a stable release
# offers its Stable players nothing new. A mod the last X.Y.0 has no manifest for has no stable release yet:
# left out of a stable release, it gets no file there.
#
# Each step skips what's already done, so a re-run after a failure picks up where it stopped:
#   1. a version of the other kind publishes nothing and bumps nothing, except an X.Y.0 version
#      already released, which a push still syncs and bumps;
#   2. a tag at <sha> gets only the files it lacks, for the mods it was published with (whichever ones
#      this run names), and never ones that don't fit its published DLLs; a tag at another commit is left
#      alone;
#   3. a version older than the newest tag isn't published;
#   4. when no mod changed, --prerelease publishes nothing and bumps nothing;
#   5. each manifest on beta-channel is synced to the newest release's, but never to an older version than
#      it names (one the newest release lacks: a warning, and beta-channel's copy is left as is);
#   6. if main still says this version, main gets the next patch version.
set -euo pipefail
cd "$(dirname "$0")/.."

# shellcheck source=scripts/lib/mods.sh
. scripts/lib/mods.sh
# shellcheck source=scripts/lib/pack.sh
. scripts/lib/pack.sh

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

# The newest X.Y.0 (<kind> --stable) or the newest version of any kind (--prerelease) below <tag>, or
# nothing: what a release of that kind is compared with. Later tags don't count, so a re-run finds the
# same one.
previous_tag() {
    local tag="$1" pattern='^v[0-9]+\.[0-9]+\.[0-9]+$'
    if [ "$2" = --stable ]; then
        pattern='^v[0-9]+\.[0-9]+\.0$'
    fi
    { git tag --list 'v[0-9]*' | grep -E "${pattern}" | grep -vxF "${tag}" || true; echo "${tag}"; } |
        sort -V | awk -v tag="${tag}" '$0 == tag { past = 1 } !past { found = $0 } END { print found }'
}

# Whether version <a> is newer than version <b>.
is_newer() {
    [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -n 1)" = "$1" ]
}

beta_title="Beta channel"
beta_notes="The in-game updaters' pointer to each mod's newest build, for players on the Beta update channel. Download the mods from the numbered releases, not from this one."

# Runs a gh command up to 4 times, 5 seconds apart, until it works.
retry() {
    local attempt
    for attempt in 1 2 3; do
        if "$@"; then
            return 0
        fi
        echo "failed (try ${attempt} of 4): ${*:1:4}" >&2
        sleep 5
    done
    "$@"
}

# Prints the names of the files the release <tag> has.
file_names() {
    retry gh release view "$1" --json assets -q '.assets[].name'
}

# Sets listed to the names of the files the release <tag> has, or stops the run: without them, an
# unlisted mod looks the same as a new one.
list_files() {
    if ! listed="$(file_names "$1")"; then
        echo "::error::couldn't list the files of release $1, so this run stops here; run it again (a $1 tag without a release fails every time)" >&2
        exit 1
    fi
}

# Whether listed names the file <name>.
has_file() {
    grep -qxF "$1" <<< "${listed}"
}

# Sets prev_listed to the names of the files the release <prev> has: none if <prev> is empty.
list_prev_files() {
    local listed=""
    if [ -n "$1" ]; then
        list_files "$1"
    fi
    prev_listed="${listed}"
}

# Whether prev_listed names mod <index>'s manifest.
prev_has_manifest() {
    local listed="${prev_listed}"
    has_file "${mod_manifests[$1]}"
}

# Shows <message> on the run's summary page too, where it's noticed even though the run succeeds.
summarize() {
    if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
        echo "$1" >> "${GITHUB_STEP_SUMMARY}"
    fi
}

# Downloads release <tag>'s manifest <name> into directory <dir>; fails if it has none.
download_manifest() {
    gh release download "$1" --pattern "$2" --dir "$3" > /dev/null 2>&1
}

# Prints the version the manifest <file> names; fails if it names none of the form X.Y.Z.
manifest_version() {
    local named
    named="$(sed -n 's/.*"version" *: *"\([0-9.]*\)".*/\1/p' "$1")" || return 1
    [[ "${named}" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || return 1
    echo "${named}"
}

# Creates the beta-channel release if there is none, and corrects its title and notes if they differ from
# the ones above.
ensure_beta_channel() {
    local current
    if current="$(gh release view beta-channel --json name,body -q '.name + "\n" + .body' 2> /dev/null)"; then
        # GitHub may return the notes with CRLF line ends; $(...) drops the line ends after the last line.
        current="$(tr -d '\r' <<< "${current}")"
        if [ "${current}" != "${beta_title}"$'\n'"${beta_notes}" ]; then
            gh release edit beta-channel --title "${beta_title}" --notes "${beta_notes}" > /dev/null ||
                echo "::warning::couldn't update beta-channel's title and notes"
        fi
        return
    fi
    # Another run may create it at the same time; either one's release will do.
    gh release create beta-channel --target "${sha}" --title "${beta_title}" \
        --prerelease --latest=false --notes "${beta_notes}" ||
        gh release view beta-channel > /dev/null
}

# Copies the newest release's manifest <name> to beta-channel unless beta-channel's is already the
# same file or names a newer version, then checks again, since a release made meanwhile may be newer. The
# newest release's can name an older version because a stable release copies the manifests of the mods it
# leaves out from the last X.Y.0. A newer version whose tag is gone was withdrawn, so it is replaced. The
# whole file is compared, not only its version, so the SHA-256 always matches the DLL it names. If the
# newest release has no <name>, or beta-channel's can't be read, it warns and leaves beta-channel's copy
# as is. Uploads at most 3 times. If they all fail for a pre-release's build, and the next release is a
# stable one that leaves the mod out, Beta players get that build only with the mod's next release.
sync_beta_manifest() {
    local name="$1" attempt newest dir listed newest_version beta_version
    for attempt in 0 1 2 3; do
        fetch_tags
        newest="$(newest_tag)"
        if [ -z "${newest}" ]; then
            echo "::notice::No v<version> release yet; beta-channel left as is"
            return
        fi
        dir="$(mktemp -d "${work}/sync.XXXXXX")"
        mkdir "${dir}/newest" "${dir}/beta"
        if ! download_manifest "${newest}" "${name}" "${dir}/newest"; then
            echo "::warning::${newest} has no ${name}; beta-channel's ${name} left as is"
            return
        fi
        if ! listed="$(file_names beta-channel)"; then
            echo "::warning::couldn't list beta-channel's files; its ${name} left as is"
            return
        fi
        if has_file "${name}"; then
            if ! retry gh release download beta-channel --pattern "${name}" --dir "${dir}/beta" --clobber > /dev/null; then
                echo "::warning::couldn't download beta-channel's ${name}; it is left as is"
                return
            fi
            if cmp -s "${dir}/newest/${name}" "${dir}/beta/${name}"; then
                echo "beta-channel's ${name} points to the same build as ${newest}'s"
                return
            fi
            newest_version="$(manifest_version "${dir}/newest/${name}")" || newest_version=""
            if beta_version="$(manifest_version "${dir}/beta/${name}")" &&
                is_newer "${beta_version}" "${newest_version}" &&
                git rev-parse --verify --quiet "refs/tags/v${beta_version}" > /dev/null; then
                echo "beta-channel's ${name} names ${beta_version}, newer than ${newest}'s (${newest_version:-no version}); left as is"
                return
            fi
        fi
        if [ "${attempt}" -eq 3 ]; then
            break
        fi
        # Another run uploading at the same moment can make this fail; the next pass checks again.
        if gh release upload beta-channel "${dir}/newest/${name}" --clobber; then
            echo "beta-channel: uploaded ${newest}'s ${name}"
        else
            echo "::warning::uploading ${newest}'s ${name} to beta-channel failed; checking again"
        fi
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

# Files outside src/ and the build setup that change what players download, for every mod: the scripts
# the build and packaging run, and the workflow that sets their build options (FR_DWARF). Each mod's
# install notes (mod_installs) also count, for that mod only. Other scripts (deploy, tests, tools, this
# one) and the other workflows don't count.
build_files=(scripts/build.sh scripts/package.sh scripts/version.sh scripts/lib/mods.sh
    scripts/lib/docker.sh scripts/lib/pack.sh .github/workflows/build.yaml)

# Whether <pathspec>... differs between the release <prev> and this commit. Fails the run when git
# can't compare them.
paths_differ() {
    local prev="$1" status=0
    shift
    git diff --quiet "refs/tags/${prev}" "${sha}" -- "$@" || status=$?
    case "${status}" in
        0) return 1 ;;
        1) return 0 ;;
        *)
            echo "::error::couldn't compare ${sha} with ${prev} (git diff exit ${status})" >&2
            exit 1
            ;;
    esac
}

# Whether what players download of mod <index> differs between <prev> and this commit: what its DLL is
# built from (CMakeLists.txt without the version, the DevPkg pin, cmake/, docker/ and every folder
# under src/ unless it is listed as not compiled, here for every mod or in scripts/lib/mods.sh for this
# one), build_files, or its own install notes.
mod_changed() {
    local mod="$1" prev="$2" before after path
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
    # An exclude beats every other match in the same call, so the files taken back in from the excluded
    # folders get a call of their own.
    paths_differ "${prev}" "${paths[@]}" ||
        paths_differ "${prev}" "${build_files[@]}" "${mod_installs[$mod]}"
}

# Sets carried[<index>] to 1 for every mod: the release carries them all.
carry_all_mods() {
    local i
    carried=()
    for i in "${!mod_stems[@]}"; do
        carried+=(1)
    done
}

# For a pre-release: sets carried[<index>] to 1 for each mod that changed since the release <prev> (empty:
# none), else to 0. A mod <prev> has no manifest for counts as changed.
choose_mods() {
    local prev="$1" i
    carry_all_mods
    if [ -z "${prev}" ]; then
        echo "no earlier release; every mod counts as changed"
        return
    fi
    for i in "${!mod_stems[@]}"; do
        if ! prev_has_manifest "${i}"; then
            echo "${mod_names[$i]}: ${prev} has no ${mod_manifests[$i]}, so it counts as changed"
        elif mod_changed "${i}" "${prev}"; then
            echo "${mod_names[$i]}: changed since ${prev}"
        else
            echo "${mod_names[$i]}: not changed since ${prev}"
            carried[i]=0
        fi
    done
}

# For a stable release: says which of the mods left out changed since the last X.Y.0, <prev>, or have no
# stable release yet, in the log and on the run's summary page. Sets changes_may_cover_left_out to 1 if
# it names any, since GitHub's list of changes may then cover them, else to 0.
report_left_out() {
    local prev="$1" i msg
    changes_may_cover_left_out=0
    for i in "${!mod_stems[@]}"; do
        if [ "${carried[$i]}" -eq 1 ]; then
            continue
        fi
        if ! prev_has_manifest "${i}"; then
            msg="${mod_names[$i]} is left out of ${version}, and has no stable release yet."
        elif mod_changed "${i}" "${prev}"; then
            msg="${mod_names[$i]} is left out of ${version}, though its files changed since ${prev}."
        else
            continue
        fi
        changes_may_cover_left_out=1
        echo "::notice::${msg}"
        summarize "- ${msg}"
    done
}

# Downloads <prev>'s manifest for mod <index> to ${work}/carry, and sets carry_version and carry_url to
# the version it names and that version's release page. Fails if any of that can't be had.
fetch_carried_manifest() {
    local name="${mod_manifests[$1]}" prev="$2"
    mkdir -p "${work}/carry"
    retry gh release download "${prev}" --pattern "${name}" --dir "${work}/carry" --clobber > /dev/null || return 1
    carry_version="$(manifest_version "${work}/carry/${name}")" || return 1
    carry_url="$(retry gh release view "v${carry_version}" --json url -q .url)" || return 1
    [ -n "${carry_url}" ]
}

# Sets files to what the release holds: every file of the mods it carries, and the manifests of the
# others from ${work}/carry. A mod with no manifest there has no file in the release.
set_release_files() {
    local i stem
    files=()
    for i in "${!mod_stems[@]}"; do
        stem="${mod_stems[$i]}"
        if [ "${carried[$i]}" -eq 1 ]; then
            files+=("release/${stem}-${version}.zip" "release/${stem}.dll" "release/${stem}.pdb"
                "release/${mod_manifests[$i]}")
        elif [ -f "${work}/carry/${mod_manifests[$i]}" ]; then
            files+=("${work}/carry/${mod_manifests[$i]}")
        fi
    done
}

# Creates the release <tag> with the mods in carried, and <prev>'s manifests for the others. When one of
# those can't be copied, a stable release isn't published, and a pre-release carries that mod too. The
# notes link each mod's zip, and end with a line players don't see, naming the mods it carries:
# complete_release reads it.
publish_release() {
    local tag="$1" prev="$2" i zip repo title="" zips="" others="" stems="" left=0 args=()
    repo="$(retry gh repo view --json url -q .url)"
    for i in "${!mod_stems[@]}"; do
        if [ "${carried[$i]}" -eq 0 ]; then
            if ! prev_has_manifest "${i}"; then
                continue
            fi
            if fetch_carried_manifest "${i}" "${prev}"; then
                others+="- [${mod_names[$i]} ${carry_version}](${carry_url})"$'\n'
                continue
            fi
            if [ "${kind}" = --stable ]; then
                echo "::error::couldn't copy ${prev}'s ${mod_manifests[$i]} or find the release it names, so nothing is published; run this again. If it keeps failing, check ${mod_names[$i]} too in a new run." >&2
                exit 1
            fi
            echo "::warning::couldn't copy ${prev}'s ${mod_manifests[$i]}; ${mod_names[$i]} counts as changed"
            carried[i]=1
        fi
        left=$((left + 1))
        zip="${mod_stems[$i]}-${version}.zip"
        zips+="- ${mod_names[$i]}: [${zip}](${repo}/releases/download/${tag}/${zip})"$'\n'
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
    local notes="Download the zip of the mod you want:"$'\n\n'"${zips}"
    if [ -n "${others}" ]; then
        notes+=$'\n'"These mods aren't in this release. Download them from their own releases:"$'\n\n'"${others}"
    fi
    # GitHub's list of changes, which follows these notes, covers every mod.
    if [ "${kind}" = --stable ] && [ "${changes_may_cover_left_out}" -eq 1 ]; then
        notes+=$'\n'"The list of changes below may include changes to mods that aren't in this release."$'\n'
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
# than decided again: a pre-release's first run may have counted a mod as changed because a download
# failed, and a stable release's may have named other mods, which gets a warning. A mod it doesn't carry
# gets <prev>'s manifest, if <prev> has one.
complete_release() {
    local tag="$1" prev="$2" stems i name differs=0 published="" unpublished="" msg
    list_files "${tag}"
    stems="$(retry gh release view "${tag}" --json body -q .body)"
    stems="$(tr -d '\r' <<< "${stems}" | sed -n 's/^<!-- release\.sh carries:\(.*\) -->$/\1/p')"
    if [ -z "${stems}" ]; then
        echo "::warning::${tag}'s notes don't say which mods it carries, so no file is added; check that it has them all"
        return
    fi
    if [ "${kind}" = --stable ]; then
        for i in "${!mod_stems[@]}"; do
            case "${stems} " in
                *" ${mod_stems[$i]} "*)
                    published+="${published:+, }${mod_names[$i]}"
                    if [ "${carried[$i]}" -eq 0 ]; then
                        differs=1
                    fi
                    ;;
                *)
                    if [ "${carried[$i]}" -eq 1 ]; then
                        unpublished+="${unpublished:+, }${mod_names[$i]}"
                        differs=1
                    fi
                    ;;
            esac
        done
        if [ "${differs}" -eq 1 ]; then
            msg="${version} is already published, and its mods can't be changed: ${published}."
            if [ -n "${unpublished}" ]; then
                msg+=" To release ${unpublished}, run \"Release minor\" again once main says $(scripts/version.sh --next-patch)."
            fi
            echo "::warning::${msg}"
            summarize "${msg}"
        fi
    fi
    missing=()
    for i in "${!mod_stems[@]}"; do
        name="${mod_manifests[$i]}"
        case "${stems} " in
            *" ${mod_stems[$i]} "*) find_missing_files "${i}" "${tag}" ;;
            *)
                if ! has_file "${name}" && prev_has_manifest "${i}"; then
                    if ! fetch_carried_manifest "${i}" "${prev}"; then
                        echo "::error::couldn't copy ${prev}'s ${name} to ${tag} or find the release it names; run this again. If it keeps failing, the next push to main finishes the rest without it." >&2
                        exit 1
                    fi
                    missing+=("${work}/carry/${name}")
                fi
                ;;
        esac
    done
    if [ ${#missing[@]} -eq 0 ]; then
        echo "${tag} already points to ${sha}; no files to add"
        return
    fi
    echo "${tag} already points to ${sha}; adding its missing files"
    # --clobber: find_missing_files says when a published file is replaced.
    gh release upload "${tag}" "${missing[@]}" --clobber
}

# Adds to missing the files the release <tag> (its files in listed) lacks for mod <index>, which it
# carries. This run's build may not be the published one, and a rebuild isn't byte-identical. So when a
# player can already have the published DLL (alone or in the zip), it stays, and the DLL, zip and
# manifest are made from it. Its PDB can't be made again, so a missing one is left out. With neither
# the DLL nor the zip published, every file comes from this build, replacing a lone PDB or manifest.
find_missing_files() {
    local stem="${mod_stems[$1]}" manifest="${mod_manifests[$1]}" tag="$2" min_sdk
    local zip="${stem}-${version}.zip" dir="${work}/published/${stem}" from=release file
    if has_file "${zip}" && has_file "${stem}.dll" && has_file "${stem}.pdb" && has_file "${manifest}"; then
        return
    fi
    if ! has_file "${zip}" && ! has_file "${stem}.dll"; then
        missing+=("release/${zip}" "release/${stem}.dll" "release/${stem}.pdb" "release/${manifest}")
        return
    fi

    mkdir -p "${dir}/package" "${dir}/zip"
    unzip -q "release/${zip}" -d "${dir}/package"
    if has_file "${stem}.dll"; then
        fetch_published "${tag}" "${stem}.dll" "${dir}"
    else
        fetch_published "${tag}" "${zip}" "${dir}/zip"
        unzip -q -p "${dir}/zip/${zip}" "Retail/mods/${stem}.dll" > "${dir}/${stem}.dll"
    fi
    if ! cmp -s "${dir}/${stem}.dll" "release/${stem}.dll"; then
        echo "${tag}'s ${stem}.dll is from another build; its missing files are made from it"
        from="${dir}"
        cp "${dir}/${stem}.dll" "${dir}/package/Retail/mods/${stem}.dll"
        zip_package "${dir}/package" "${dir}/${zip}"
        min_sdk="$(sed -n 's/.*"min_sdk":"\([0-9.]*\)".*/\1/p' "release/${manifest}")"
        if [ -z "${min_sdk}" ]; then
            echo "::error::release/${manifest} names no min_sdk" >&2
            exit 1
        fi
        write_manifest "${dir}/${stem}.dll" "${version}" "${min_sdk}" "${dir}/${manifest}"
    fi
    for file in "${zip}" "${stem}.dll" "${stem}.pdb" "${manifest}"; do
        if has_file "${file}"; then
            continue
        fi
        if [ "${file}" = "${stem}.pdb" ] && [ "${from}" != release ]; then
            echo "::warning::${tag} has no ${file}, and this build's doesn't fit its DLL, so it's left out"
        else
            missing+=("${from}/${file}")
        fi
    done
}

# Downloads the release <tag>'s file <name> into <dir>, or stops the run.
fetch_published() {
    if ! retry gh release download "$1" --pattern "$2" --dir "$3" --clobber > /dev/null; then
        echo "::error::couldn't download $1's $2; run this again" >&2
        exit 1
    fi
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

usage() {
    echo "usage: $0 --prerelease <sha> | --stable <sha> <edition>... (editions: ${mod_editions[*]})" >&2
    exit 1
}

main() {
    # The mods named, as 1 or 0 for each <index>. Only --stable names any.
    local chosen=() edition
    for edition in "${mod_editions[@]}"; do
        chosen+=(0)
    done
    case "${1-}" in
        --prerelease) [ $# -eq 2 ] || usage ;;
        --stable)
            [ $# -ge 3 ] || usage
            for edition in "${@:3}"; do
                if ! pick_mod "--${edition}"; then
                    echo "::error::no mod is called '${edition}'" >&2
                    usage
                fi
                chosen[mod_index]=1
            done
            ;;
        *) usage ;;
    esac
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
    prev="$(previous_tag "${tag}" "${kind}")"
    carried=("${chosen[@]}")
    if tag_sha="$(git rev-parse --verify --quiet "refs/tags/${tag}^{commit}")"; then
        if [ "${tag_sha}" = "${sha}" ]; then
            list_prev_files "${prev}"
            complete_release "${tag}" "${prev}"
        else
            echo "::warning::${tag} was already released from ${tag_sha}; ${sha} isn't published"
        fi
    elif [ -n "${newest}" ] && [ "$(printf '%s\n%s\n' "${tag}" "${newest}" | sort -V | tail -n 1)" = "${newest}" ]; then
        echo "::warning::${tag} is older than ${newest}; it isn't published"
    else
        list_prev_files "${prev}"
        if [ "${kind}" = --stable ]; then
            report_left_out "${prev}"
        else
            choose_mods "${prev}"
            if [[ "${carried[*]}" != *1* ]]; then
                msg="No mod changed since ${prev}, so nothing is published and the version stays ${version}."
                echo "::notice::${msg}"
                summarize "${msg}"
                sync_beta_channel
                exit 0
            fi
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
