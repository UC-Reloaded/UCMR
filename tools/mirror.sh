#!/usr/bin/env bash
# Keeps a copy of this repository (SOURCE) in another one (MIRROR). Run by .github/workflows/mirror.yml.
#   tools/mirror.sh code       every branch and tag
#   tools/mirror.sh releases   every published release with its files, the newest first
# Needs GH_TOKEN (may write MIRROR's contents and workflows), SOURCE and MIRROR (owner/name each).
# Only what is missing is sent, so a run that was cut off is finished by the next one. A file that a release of the copy
# already has is never replaced (its v0.10 releases are its own builds of the same versions).

set -euo pipefail

mirror_code() {
    gh auth setup-git
    local work; work=$(mktemp -d)
    git clone --quiet --bare "https://github.com/$SOURCE" "$work"
    cd "$work"
    # main first and without force: a commit that was made in the copy itself stops the run instead of being lost
    git push "https://github.com/$MIRROR" refs/heads/main:refs/heads/main
    git push "https://github.com/$MIRROR" --prune '+refs/heads/*:refs/heads/*'
    git push "https://github.com/$MIRROR" 'refs/tags/*:refs/tags/*'
}

# One JSON object per line and published release: tag, name, text and the names of its files
releases_of() {
    gh api --paginate "repos/$1/releases?per_page=100" --jq '.[] | {tag: .tag_name, draft, name,
        body: ((.body // "") | gsub("\r"; "") | sub("\\s+$"; "")),
        files: [.assets[] | select(.state == "uploaded") | .name]}'
}

mirror_releases() {
    local work latest; work=$(mktemp -d)
    latest=$(gh api "repos/$SOURCE/releases/latest" --jq .tag_name)
    releases_of "$SOURCE" | jq -c 'select(.draft | not)' > "$work/source"
    releases_of "$MIRROR" > "$work/mirror"
    local release tag there
    while read -r release <&3; do
        tag=$(jq -r .tag <<< "$release")
        there=$(jq -c --arg tag "$tag" 'select(.tag == $tag)' "$work/mirror" | head -n 1)
        # the same text and at least the same files: done
        if [[ -n $there ]] && jq -e -n --argjson a "$release" --argjson b "$there" \
            '($b.draft | not) and $a.name == $b.name and $a.body == $b.body and $a.files - $b.files == []' > /dev/null
        then continue; fi

        echo "$tag"
        jq -r .name <<< "$release" > "$work/name"
        jq -r .body <<< "$release" > "$work/notes"
        # a draft until all its files are there: players never see half a release
        [[ -n $there ]] || gh release create "$tag" --repo "$MIRROR" --draft --verify-tag \
            --title "$(cat "$work/name")" --notes-file "$work/notes"
        local file
        while read -r file <&4; do
            rm -rf "$work/files"
            gh release download "$tag" --repo "$SOURCE" --pattern "$file" --dir "$work/files"
            gh release upload "$tag" "$work/files/$file" --repo "$MIRROR" --clobber
        done 4< <(jq -r -n --argjson a "$release" --argjson b "${there:-null}" \
            '$a.files - ($b.files // []) | .[]')
        gh release edit "$tag" --repo "$MIRROR" --draft=false --latest="$([[ $tag == "$latest" ]] && echo true || echo false)" \
            --title "$(cat "$work/name")" --notes-file "$work/notes"
    done 3< "$work/source"
}

case ${1:-} in
    code) mirror_code ;;
    releases) mirror_releases ;;
    *) echo "usage: tools/mirror.sh code|releases" >&2; exit 2 ;;
esac
