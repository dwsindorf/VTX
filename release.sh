#!/usr/bin/env bash
#=============================================================================
# release.sh - package VTX and publish it to GitHub (run from Git Bash)
#
# Usage:
#   ./release.sh replace [TAG] [options]   overwrite the files of an existing
#                                          release (default: the latest one)
#   ./release.sh new TAG [options]         tag HEAD and create a new release,
#                                          e.g. ./release.sh new v1.1
#
# Options:
#   -n         dry run: run the checks and show the plan, change nothing
#   -y         don't ask for confirmation
#   -e FILE    compiled executable         (default: Release/vtx.exe)
#   -t TITLE   title for a new release     (default: "VTX TAG")
#   -m NOTES   notes for a new release     (default: generated from commits)
#   -h         help
#
# This doesn't compile VTX. Build first, in a Cygwin terminal:
#   cd Release && make build_wx
#
# 'replace' with commits after the tag moves the tag to HEAD (it asks first).
#=============================================================================
set -euo pipefail

APPNAME=VTX
BRANCH=master
EXE=Release/vtx.exe
PREFS=Resources/UI/prefs.spx    # rewritten by VTX whenever it runs
DRYRUN=0
ASSUME_YES=0
TITLE=
NOTES=
TAG=

usage() { sed -n '3,22p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
say()   { echo "### $*"; }
die()   { echo "ERROR: $*" >&2; exit 1; }

MODE=${1:-}
case $MODE in
    replace) shift; if [ -n "${1:-}" ] && [ "${1#-}" = "$1" ]; then TAG=$1; shift; fi ;;
    new)     shift; [ -n "${1:-}" ] && [ "${1#-}" = "$1" ] || die "'new' needs a tag, e.g. ./release.sh new v1.1"
             TAG=$1; shift ;;
    -h|--help) usage 0 ;;
    *) usage 1 ;;
esac
while getopts "nye:t:m:h" opt; do
    case $opt in
        n) DRYRUN=1 ;;
        y) ASSUME_YES=1 ;;
        e) EXE=$OPTARG ;;
        t) TITLE=$OPTARG ;;
        m) NOTES=$OPTARG ;;
        h) usage 0 ;;
        *) usage 1 ;;
    esac
done

cd "$(dirname "$0")"
for tool in git gh sha256sum unzip; do
    command -v "$tool" >/dev/null || die "$tool not found"
done

#-----------------------------------------------------------------------------
# checks: nothing below changes anything until the confirmation
#-----------------------------------------------------------------------------
[ "$(git rev-parse --abbrev-ref HEAD)" = "$BRANCH" ] || die "not on $BRANCH"
gh auth status >/dev/null 2>&1 || die "gh is not signed in (run: gh auth login)"

# Only VTX's own prefs file may be modified; it's restored before packaging
RESTORE_PREFS=0
DIRTY=$(git status --porcelain --untracked-files=no | cut -c4-)
if [ -n "$DIRTY" ]; then
    if [ "$DIRTY" = "$PREFS" ]; then
        RESTORE_PREFS=1
    else
        echo "$DIRTY" >&2
        die "these tracked files have uncommitted changes: commit or restore them first"
    fi
fi

# Stale executable: any tracked source newer than the build?
# (Shaders are loaded at runtime, so their .h files aren't compiled in)
[ -f "$EXE" ] || die "$EXE not found: build it first (Cygwin: cd Release && make build_wx)"
STALE=$(git ls-files -- '*.cpp' '*.c' '*.h' '*.hpp' '*.y' '*.l' ':!Shaders/*' | while read -r f; do
    if [ "$f" -nt "$EXE" ]; then echo "$f"; fi
done)
if [ -n "$STALE" ]; then
    echo "$STALE" | head -20 >&2
    die "$EXE is older than these sources: rebuild first (Cygwin: cd Release && make build_wx)"
fi

git fetch --quiet origin "$BRANCH"
if git merge-base --is-ancestor HEAD "origin/$BRANCH"; then
    PUSH_BRANCH=0
elif git merge-base --is-ancestor "origin/$BRANCH" HEAD; then
    PUSH_BRANCH=1
else
    die "$BRANCH and origin/$BRANCH have diverged: sort that out first"
fi

HEAD_SHA=$(git rev-parse HEAD)
OLD_TAG_SHA=
MOVE_TAG=0
if [ "$MODE" = replace ]; then
    [ -n "$TAG" ] || TAG=$(gh release view --json tagName --jq .tagName) || die "no latest release found"
    gh release view "$TAG" >/dev/null 2>&1 || die "no release named $TAG (use: ./release.sh new $TAG)"
    OLD_TAG_SHA=$(git rev-parse -q --verify "refs/tags/$TAG^{commit}") || die "tag $TAG doesn't exist locally (try: git fetch --tags)"
    [ "$OLD_TAG_SHA" = "$HEAD_SHA" ] || MOVE_TAG=1
else
    [[ $TAG =~ ^v[0-9]+(\.[0-9]+)*$ ]] || die "tag should look like v1.1, not '$TAG'"
    if git rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then die "tag $TAG already exists"; fi
    if git ls-remote --exit-code --tags origin "refs/tags/$TAG" >/dev/null; then die "tag $TAG already exists on GitHub"; fi
    if gh release view "$TAG" >/dev/null 2>&1; then die "release $TAG already exists"; fi
    [ -n "$TITLE" ] || TITLE="$APPNAME $TAG"
fi

# mkdist.sh names packages with git describe, which can't tell two tags apart
OTHER_TAGS=$(git tag --points-at HEAD | grep -vFx -- "$TAG" || true)
[ -z "$OTHER_TAGS" ] || die "HEAD is already tagged $OTHER_TAGS: use ./release.sh replace $OTHER_TAGS, or commit something first"

ZIP=dist/$APPNAME-win64-$TAG.zip
SETUP=dist/$APPNAME-win64-$TAG-setup.exe

#-----------------------------------------------------------------------------
# plan
#-----------------------------------------------------------------------------
echo
if [ "$MODE" = replace ]; then say "Replace the files of release $TAG"; else say "Create new release $TAG (\"$TITLE\")"; fi
echo "  commit:      $(git log --no-color -1 --format='%h %s')"
echo "  executable:  $EXE ($(date -r "$EXE" '+%Y-%m-%d %H:%M'))"
if [ "$RESTORE_PREFS" = 1 ]; then
    echo "  restore:     $PREFS, discarding this change made by VTX:"
    git diff --no-color -U0 -- "$PREFS" 2>/dev/null | grep -E '^[-+][^-+]' | sed 's/^/                 /'
fi
if [ "$PUSH_BRANCH" = 1 ]; then
    echo "  push:        $(git rev-list --count "origin/$BRANCH..HEAD") commit(s) to origin/$BRANCH"
fi
if [ "$MOVE_TAG" = 1 ]; then
    echo "  move tag:    $TAG from $(git rev-parse --short "$OLD_TAG_SHA") to HEAD ($(git rev-list --count "$OLD_TAG_SHA..HEAD") newer commit(s), force-pushed)"
fi
echo "  package:     $ZIP"
echo "               $SETUP"
echo

if [ "$DRYRUN" = 1 ]; then say "dry run: nothing changed"; exit 0; fi
if [ "$ASSUME_YES" != 1 ]; then
    read -r -p "Go ahead? [y/N] " answer
    case $answer in [yY]*) ;; *) echo "Cancelled, nothing changed."; exit 1 ;; esac
fi

#-----------------------------------------------------------------------------
# local steps: if any fail, the tag goes back to where it was
#-----------------------------------------------------------------------------
TAG_CHANGED=0
TAG_PUSHED=0
undo_tag() {
    if [ "$TAG_CHANGED" = 1 ] && [ "$TAG_PUSHED" = 0 ]; then
        if [ -n "$OLD_TAG_SHA" ]; then
            git tag -f "$TAG" "$OLD_TAG_SHA" >/dev/null
            echo "Tag $TAG restored to $(git rev-parse --short "$OLD_TAG_SHA")." >&2
        else
            git tag -d "$TAG" >/dev/null
            echo "Local tag $TAG removed." >&2
        fi
    fi
}
trap undo_tag EXIT

if [ "$RESTORE_PREFS" = 1 ]; then git checkout -- "$PREFS"; fi

if [ "$MODE" = new ]; then
    git tag "$TAG"; TAG_CHANGED=1
elif [ "$MOVE_TAG" = 1 ]; then
    git tag -f "$TAG" HEAD >/dev/null; TAG_CHANGED=1
fi

# Old packages are removed so a stale file can never be uploaded by mistake
rm -f "$ZIP" "$SETUP" "dist/$APPNAME-win64-$TAG-dirty.zip" "dist/$APPNAME-win64-$TAG-dirty-setup.exe"

say "packaging (this takes a few minutes; don't launch VTX until it finishes)"
./mkdist.sh -e "$EXE" -i

[ -f "$ZIP" ] && [ -f "$SETUP" ] || die "packaging didn't produce $ZIP and $SETUP (see the file names in dist/)"
unzip -p "$ZIP" "$APPNAME/bin/vtx.exe" | cmp -s - "$EXE" || die "the vtx.exe in $ZIP isn't $EXE"

#-----------------------------------------------------------------------------
# publish
#-----------------------------------------------------------------------------
if [ "$PUSH_BRANCH" = 1 ]; then
    say "pushing $BRANCH"
    git push origin "$BRANCH"
fi
if [ "$TAG_CHANGED" = 1 ]; then
    say "pushing tag $TAG"
    if [ "$MOVE_TAG" = 1 ]; then git push --force origin "refs/tags/$TAG"; else git push origin "refs/tags/$TAG"; fi
    TAG_PUSHED=1
fi

say "uploading"
if [ "$MODE" = replace ]; then
    gh release upload "$TAG" "$ZIP" "$SETUP" --clobber \
        || die "upload failed: run ./release.sh replace $TAG again"
elif [ -n "$NOTES" ]; then
    gh release create "$TAG" "$ZIP" "$SETUP" --title "$TITLE" --notes "$NOTES" \
        || die "the tag is pushed but the release failed: finish with gh release create $TAG $ZIP $SETUP --title \"$TITLE\""
else
    gh release create "$TAG" "$ZIP" "$SETUP" --title "$TITLE" --generate-notes \
        || die "the tag is pushed but the release failed: finish with gh release create $TAG $ZIP $SETUP --title \"$TITLE\""
fi

#-----------------------------------------------------------------------------
# verify: what's on GitHub must be byte-for-byte what was just built
#-----------------------------------------------------------------------------
say "verifying checksums"
for f in "$ZIP" "$SETUP"; do
    name=$(basename "$f")
    want=sha256:$(sha256sum "$f" | cut -d' ' -f1)
    got=$(gh api "repos/{owner}/{repo}/releases/tags/$TAG" --jq ".assets[] | select(.name==\"$name\") | .digest")
    [ "$got" = "$want" ] || die "$name on GitHub doesn't match the local file (GitHub: $got, local: $want)"
    echo "  OK  $name"
done
say "done: $(gh release view "$TAG" --json url --jq .url)"
