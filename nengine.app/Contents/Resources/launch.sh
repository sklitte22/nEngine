#!/bin/bash
# nengine.app: builds the editor if needed, then opens it (made by tools/make_mac_app.py).
# started under Rosetta (Get Info > Open using Rosetta) on an Apple silicon
# Mac: run natively, or the tools mix Intel and Apple code (Pillow fails)
if [ "$(sysctl -n sysctl.proc_translated 2>/dev/null)" = "1" ]; then
    exec arch -arm64 /bin/bash "$0" "$@"
fi
CONTENTS="$(cd "$(dirname "$0")/.." && pwd)"
TOP="$(cd "$CONTENTS/../.." && pwd)"
LOG="$HOME/Library/Logs/nengine.log"

if [ ! -f "$TOP/makefile" ] || [ ! -d "$TOP/editor" ]; then
    mkdir -p "$(dirname "$LOG")"
    echo "nengine.app must stay in the engine's folder (it was started in $TOP)." > "$LOG"
    open -e "$LOG"
    exit 1
fi

# a downloaded app keeps the download mark, and macOS then starts it from a
# hidden copy each time: drop the mark, so it runs from its own place
xattr -dr com.apple.quarantine "$CONTENTS/.." 2>/dev/null

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITPPC="${DEVKITPPC:-$DEVKITPRO/devkitPPC}"
export DEVKITARM="${DEVKITARM:-$DEVKITPRO/devkitARM}"
LOGIN_PATH="$(/bin/zsh -lc 'printf %s "$PATH"' 2>/dev/null)"
# the login shell's places first (as in Terminal), then the usual ones
export PATH="${LOGIN_PATH:+$LOGIN_PATH:}/opt/homebrew/bin:/usr/local/bin:$DEVKITPRO/tools/bin:/usr/bin:/bin:/usr/sbin:/sbin"

# the textures need Python with Pillow: the first python3 that has it goes first
for PY in $(which -a python3 2>/dev/null); do
    if "$PY" -c "import PIL" 2>/dev/null; then
        export PATH="$(dirname "$PY"):$PATH"
        break
    fi
done

mkdir -p "$(dirname "$LOG")"
echo "nengine: building the editor ($(date))" > "$LOG"

# the project picked last: macOS asks before an app may read Desktop, Documents
# or Downloads, and says no to make if the answer was no
GAME_DIR="$(cat "$TOP/.nengine_game" 2>/dev/null)"
GAME_DIR="${GAME_DIR/#\~/$HOME}"
if [ -n "$GAME_DIR" ] && [ -d "$GAME_DIR" ] && ! ls "$GAME_DIR" > /dev/null 2>> "$LOG"; then
    {
        echo ""
        echo "macOS does not let nengine read $GAME_DIR."
        echo "Allow it: System Settings > Privacy & Security > Files and Folders > nengine"
        echo "(turn on the folder: Desktop, Documents or Downloads), then open nengine again."
    } >> "$LOG"
    open "x-apple.systempreferences:com.apple.preference.security?Privacy_FilesAndFolders"
    open -e "$LOG"
    exit 1
fi
# the first time it takes a while: show the build as it goes
if [ ! -x "$TOP/editor/build/editor" ]; then
    open -a Console "$LOG"
fi

cd "$TOP" || exit 1
if ! make editor-build >> "$LOG" 2>&1; then
    echo "" >> "$LOG"
    echo "The editor did not build: see above. docs/install.md lists what it needs." >> "$LOG"
    open -e "$LOG"
    exit 1
fi

# the editor in this process: one icon in the Dock
cd "$TOP/editor" && exec ./build/editor
