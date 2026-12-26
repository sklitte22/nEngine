#!/bin/sh
# Copies what the game reads from the game's assets/ to SRC -> DST (the 3DS
# romfs folder, the Wii SD card). Editor and source files stay home, and so do
# the loose .nanm files of a folder that make packed into a .nanp (anim_pack.py).
# Prints one line per file copied or deleted (nothing: DST was up to date).
#
#   sync_assets.sh SRC DST [more rsync options]
set -e
SRC="${1%/}"
DST="${2%/}"
shift 2

mkdir -p "$DST"

# objects/x/anim.nanp -> leave out objects/x/anim/*.nanm
PACKED=""
for pack in $(cd "$SRC" && find . -name '*.nanp' | sed 's#^\./##'); do
    PACKED="$PACKED --exclude=/${pack%.nanp}/*.nanm"
done

# shellcheck disable=SC2086
rsync -rt --delete --delete-excluded --out-format='%n' "$@" \
    --exclude '.DS_Store' --exclude '._*' --exclude '*.nproj' --exclude '*.h' --exclude '*.c' \
    --exclude '*.hexproj' --exclude '*.hexpat' --exclude '*.blend' --exclude '*.blend1' \
    --exclude '*.seq' --exclude 'audio/fonts/*.xml' --exclude 'audio/seq/*.txt' \
    $PACKED \
    "$SRC/" "$DST/"
