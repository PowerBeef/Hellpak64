#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Collect what a release needs in release/out, after build.sh:
#   files/      the game, the licenses and credits
#   notes.md    the text of the release, from notes.md and CHANGELOG.md
#   version     the version number
# With --strict, stop unless this is the tested game and its changes are listed.
# Usage: bash release/pack.sh [--strict]
set -euo pipefail
cd "$(dirname "$0")/.."
strict=0
case "${1:-}" in
  "") ;;
  --strict) strict=1 ;;
  *) echo 'Usage: bash release/pack.sh [--strict]' >&2; exit 2 ;;
esac
missing() { # a reason not to release this
    if [ "$strict" = 1 ]; then echo "::error::$1" >&2; exit 1; fi
    echo "::warning::$1"
}

version="$(sed -n 's/^#define FD_VERSION "\(.*\)"$/\1/p' engine/src/fdversion.h)"
game="Hellpak64-$version.z64"
[ -f "$game" ] || { echo "Missing $game, run bash build.sh first" >&2; exit 1; }
out=release/out
rm -rf "$out"
mkdir -p "$out/files"
cp "$game" "$out/files/"
printf '%s\n' "$version" > "$out/version"

# The licenses ask to be passed on together with the game.
{
    echo "Hellpak 64 $version"
    echo "Source code: https://github.com/PowerBeef/Hellpak64/tree/v$version"
    for f in NOTICE.md licenses/{COPYING,CREDITS,CREDITS-MUSIC,OFL,DM-OFL,RDK,GPL2}.txt; do
        printf '\n\n==================== %s ====================\n\n' "${f##*/}"
        cat "$f"
    done
} > "$out/files/Licenses-and-credits.txt"

digest="$(sha256sum "$game" | cut -d' ' -f1)"
if grep -qxF "$digest  $game" release/tested.sha256; then
    tested='✅ Exactly the game that passed the tests in ares and Gopher64'
else
    tested='⚠️ Not the game in `release/tested.sha256`, so it cannot be released yet'
    missing "This is not the tested game. Test it in both emulators, then put its SHA-256 in release/tested.sha256."
fi
changes="$(awk -v h="## $version" '$0==h{on=1;next} /^## /{on=0} on' CHANGELOG.md | sed '/./,$!d')"
[ -n "$changes" ] || missing "CHANGELOG.md has no section for $version."

text="$(cat release/notes.md)"
text="${text//'{VERSION}'/"$version"}"
text="${text//'{GAME}'/"$game"}"
text="${text//'{SHA256}'/"$digest"}"
text="${text//'{COMMIT}'/"${GITHUB_SHA:-v$version}"}"
text="${text//'{CHANGES}'/"$changes"}"
printf '%s\n' "$text" > "$out/notes.md"

# The page of the run on GitHub shows this.
if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
    {
        echo "# Hellpak 64 $version"
        echo
        echo "- ✅ Built from the source code, SHA-256 \`$digest\`"
        echo "- $tested"
        echo
        echo '<details><summary><b>The text of the release</b></summary>'
        echo
        cat "$out/notes.md"
        echo
        echo '</details>'
    } >> "$GITHUB_STEP_SUMMARY"
fi
echo "$tested"
ls -l "$out/files"
