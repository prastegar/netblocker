#!/usr/bin/env bash
# Only the explicit draft command uploads files.
set -euo pipefail
cd "$(dirname "$0")/.."
repo=prastegar/netblocker
origin=$(git remote get-url origin 2>/dev/null || true)
case "$origin" in
    https://github.com/*|git@github.com:*|ssh://git@github.com/*)
        detected=${origin#*github.com?}
        detected=${detected%/}
        detected=${detected%.git}
        if [[ $(printf '%s' "$detected" | tr '[:upper:]' '[:lower:]') != "$repo" ]]; then
            echo "Git origin differs from $repo. Check your checkout before preparing a release." >&2
            exit 1
        fi
        ;;
esac
version=$(cat VERSION)
tag=v"$version"
python=.venv/bin/python3
git_id() { git rev-parse --verify HEAD 2>/dev/null || echo untracked; }

marker() {
    printf '%s ' "$(git_id)"
    shasum -a 256 release/netBlocker.elf
}

if [[ -L release ]]; then
    echo "Expected a local release directory." >&2
    exit 1
fi

case "${1:-}" in
    build)
        [[ -x "$python" ]] || make setup
        # Invalidate any previous draft marker before invoking the packager.
        rm -f release/.built-from
        commit=$(git_id)
        clean=no
        if [[ "$commit" != untracked && -z "$(git status --porcelain --untracked-files=normal)" ]]; then
            clean=yes
        fi
        make release NB_REPOSITORY="$repo"
        "$python" prepare_store.py "$repo"
        if [[ "$clean" == yes && "$commit" == "$(git_id)" ]]; then
            marker > release/.built-from
        else
            echo 'For the optional CLI draft, rebuild from a clean Git checkout. Manual release files are ready.'
        fi
        ;;
    prepare)
        "$python" prepare_store.py "$repo"
        ;;
    check)
        "$python" prepare_store.py "$repo" --check
        ;;
    verify)
        "$python" prepare_store.py "$repo" --check
        tmp=$(mktemp -d)
        trap 'rm -rf "$tmp"' EXIT
        for asset in netBlocker.elf netBlocker.elf.sha256 netBlocker.update payloads.json icons.json; do
            curl --fail --silent --show-error --location --proto '=https' --proto-redir '=https' \
                --max-time 180 --max-filesize 67108864 --output "$tmp/$asset" \
                "https://github.com/$repo/releases/download/$tag/$asset"
            cmp "$tmp/$asset" "release/$asset"
            echo "Verified public $asset"
        done
        ;;
    draft)
        export GH_HOST=github.com
        "$python" prepare_store.py "$repo" --check
        commit=$(git_id)
        if [[ "$commit" == untracked || ! -f release/.built-from || "$(cat release/.built-from)" != "$(marker)" ]]; then
            echo "Draft requires a build from this commit. Use build in your Git checkout or create the draft manually." >&2
            exit 1
        fi
        if [[ -n "$(git status --porcelain --untracked-files=normal)" ]]; then
            echo "Review local changes and build from a clean checkout before drafting." >&2
            exit 1
        fi
        command -v gh >/dev/null || { echo "Install GitHub CLI and run gh auth login." >&2; exit 1; }
        gh auth status --hostname github.com >/dev/null
        remote_sha=$(gh api "repos/$repo/commits/$commit" --jq .sha)
        [[ "$remote_sha" == "$commit" ]] || { echo "Push the tested commit first." >&2; exit 1; }
        refs=$(gh api "repos/$repo/git/matching-refs/tags/$tag" --jq '.[].ref')
        if grep -Fxq "refs/tags/$tag" <<<"$refs"; then
            echo "Tag $tag already exists. Review the existing tag before creating a release." >&2
            exit 1
        fi
        gh release create "$tag" --repo "$repo" --target "$commit" --draft --prerelease --latest=false \
            --title "netBlocker $tag" --notes-file release/release-notes.md \
            release/netBlocker.elf release/netBlocker.elf.sha256 release/netBlocker.update \
            release/payloads.json release/icons.json
        ;;
    *) echo "Usage: bash tools/release.sh {build|prepare|check|draft|verify}" >&2; exit 2 ;;
esac
