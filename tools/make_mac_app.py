#!/usr/bin/env python3
"""
Makes nengine.app in the engine's folder: double-click it to open the editor,
no Terminal. The first start builds the editor (a few minutes); later starts
build only what changed.

    python3 tools/make_mac_app.py        (or: make app)

The app finds the engine next to itself, so it works where the engine was
cloned or unzipped: keep it in the engine's folder (drag it to the Dock to keep
it there). Its icon is editor/logo/nengine_logo.png (1024x1024): replace that
file and run this again for another one. If the file is not there, a simple
logo is drawn first.

Needs macOS (sips and iconutil come with it); the logo drawing needs Pillow.
"""
import os
import plistlib
import shutil
import stat
import subprocess
import sys
import tempfile

TOP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOGO = os.path.join(TOP, "editor", "logo", "nengine_logo.png")
APP = os.path.join(TOP, "nengine.app")

# What the app does, as a script in Contents/Resources (the app's program,
# tools/mac_launcher.c, runs it). Started from Finder it gets a short PATH, so
# it adds the usual tool places and the login shell's PATH before make.
LAUNCHER = r'''#!/bin/bash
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
'''


def draw_logo(path):
    """A simple first logo: a rounded square, dark blue to teal, a white 'n'."""
    from PIL import Image, ImageDraw

    S = 4  # drawn 4x bigger, then made smaller: smooth edges
    W = 1024 * S
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))

    # the background: a vertical blend, in macOS's icon shape (824 of 1024, rounded)
    bg = Image.new("RGBA", (W, W))
    top, bottom = (28, 36, 74), (22, 150, 160)
    bd = ImageDraw.Draw(bg)
    for y in range(W):
        t = y / (W - 1)
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,)
        bd.line((0, y, W, y), fill=c)
    mask = Image.new("L", (W, W), 0)
    m = 100 * S
    ImageDraw.Draw(mask).rounded_rectangle((m, m, W - m, W - m), radius=185 * S, fill=255)
    img.paste(bg, (0, 0), mask)

    # the 'n': one shape, an arch on two legs with round feet
    d = ImageDraw.Draw(img)
    shape = Image.new("L", (W, W), 0)
    sd = ImageDraw.Draw(shape)
    left, right, stroke = 330 * S, 694 * S, 120 * S
    R = (right - left) // 2          # the arch's outer radius
    cx, cy = (left + right) // 2, 380 * S + R
    foot = 640 * S                   # where the round feet start
    sd.pieslice((cx - R, cy - R, cx + R, cy + R), 180, 360, fill=255)
    sd.rectangle((left, cy, right, foot), fill=255)
    r = R - stroke                   # the inside
    sd.pieslice((cx - r, cy - r, cx + r, cy + r), 180, 360, fill=0)
    sd.rectangle((left + stroke, cy, right - stroke, W), fill=0)
    h = stroke // 2
    for x in (left + h, right - h):
        sd.ellipse((x - h, foot - h, x + h, foot + h), fill=255)
    img.paste((255, 255, 255, 255), (0, 0), shape)
    # a small accent: a dot of light up to the right
    r = 34 * S
    cx, cy = 742 * S, 300 * S
    d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(120, 240, 220, 255))

    img = img.resize((1024, 1024), Image.LANCZOS)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)


def make_icns(logo, out):
    with tempfile.TemporaryDirectory() as tmp:
        iconset = os.path.join(tmp, "nengine.iconset")
        os.makedirs(iconset)
        for size in (16, 32, 128, 256, 512):
            for scale in (1, 2):
                px = size * scale
                name = "icon_%dx%d%s.png" % (size, size, "@2x" if scale == 2 else "")
                subprocess.run(["sips", "-z", str(px), str(px), logo, "--out", os.path.join(iconset, name)],
                               check=True, stdout=subprocess.DEVNULL)
        subprocess.run(["iconutil", "-c", "icns", iconset, "-o", out], check=True)


def main():
    if sys.platform != "darwin":
        sys.exit("nengine.app is for macOS")
    if not os.path.isfile(LOGO):
        draw_logo(LOGO)
        print("logo drawn:", LOGO)

    if os.path.isdir(APP):
        shutil.rmtree(APP)
    macos = os.path.join(APP, "Contents", "MacOS")
    res = os.path.join(APP, "Contents", "Resources")
    os.makedirs(macos)
    os.makedirs(res)

    script = os.path.join(res, "launch.sh")
    with open(script, "w") as f:
        f.write(LAUNCHER)
    os.chmod(script, os.stat(script).st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)

    # the program: for Apple silicon and Intel Macs
    subprocess.run(["clang", "-O2", "-arch", "arm64", "-arch", "x86_64", "-mmacosx-version-min=11.0",
                    "-framework", "CoreFoundation",
                    os.path.join(TOP, "tools", "mac_launcher.c"), "-o", os.path.join(macos, "nengine")],
                   check=True)

    make_icns(LOGO, os.path.join(res, "nengine.icns"))

    info = {
        "CFBundleName": "nengine",
        "CFBundleDisplayName": "nengine",
        "CFBundleIdentifier": "org.nengine.editor",
        "CFBundleExecutable": "nengine",
        "CFBundleIconFile": "nengine",
        "CFBundlePackageType": "APPL",
        "CFBundleVersion": "1",
        "CFBundleShortVersionString": "0.1",
        "LSMinimumSystemVersion": "11.0",
        "NSHighResolutionCapable": True,
        # Apple silicon first on a Mac that has both
        "LSArchitecturePriority": ["arm64", "x86_64"],
        # no Dock icon of its own: the editor it starts has one (with the logo)
        "LSUIElement": True,
        # what macOS says when it asks to let nengine read these folders
        "NSDesktopFolderUsageDescription": "nengine opens and builds your game projects there.",
        "NSDocumentsFolderUsageDescription": "nengine opens and builds your game projects there.",
        "NSDownloadsFolderUsageDescription": "nengine opens and builds your game projects there.",
    }
    with open(os.path.join(APP, "Contents", "Info.plist"), "wb") as f:
        plistlib.dump(info, f)

    # signed on this Mac ("ad hoc"): macOS remembers its answer for a signed app
    subprocess.run(["codesign", "--force", "--sign", "-", APP], check=True)
    print("made", APP)


if __name__ == "__main__":
    main()
