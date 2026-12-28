#!/bin/sh
# nengine on Windows: everything docs/install_windows.md says, in one go.
# Run it in the MSYS2 UCRT64 window (msys2.org):
#
#   curl -L https://raw.githubusercontent.com/sklitte22/nEngine/windows/tools/windows_setup.sh | sh
#
# It can run again at any time: what is done already is left as it is.
#   1. the MSYS2 packages (gcc, make, git, rsync, zip, CMake, Python with Pillow)
#   2. devkitPro (if its installer put it in C:\devkitPro): seen as /opt/devkitpro
#   3. nengine in ~/nengine (cloned, or brought up to date)

BRANCH=windows
REPO=https://github.com/sklitte22/nEngine.git
DEST="$HOME/nengine"

say() { printf '\n== %s\n' "$1"; }
fail() { printf '\nSTOPPED: %s\n' "$1"; exit 1; }

if [ "$MSYSTEM" != "UCRT64" ]; then
    fail "open the MSYS2 UCRT64 window (Start menu) and run this there (this is: ${MSYSTEM:-not MSYS2})"
fi

say "1/3 MSYS2 packages"
pacman -S --needed --noconfirm git make rsync zip \
    mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow \
    || fail "pacman could not install the packages (see above)"

say "2/3 devkitPro (Wii and 3DS)"
REOPEN=0
if [ -d /c/devkitPro ]; then
    if ! grep -q '^C:/devkitPro /opt/devkitpro' /etc/fstab 2>/dev/null; then
        echo 'C:/devkitPro /opt/devkitpro ntfs binary,posix=0,noacl 0 0' >> /etc/fstab
        echo "C:\\devkitPro is now /opt/devkitpro (from the next window on)."
        REOPEN=1
    else
        echo "C:\\devkitPro is /opt/devkitpro already."
    fi
    # devkitPro's installer sets these for Windows; if it did not, set them here
    if [ -z "$DEVKITPRO" ] && ! grep -q 'DEVKITPRO=' "$HOME/.bashrc" 2>/dev/null; then
        {
            echo 'export DEVKITPRO=/opt/devkitpro'
            echo 'export DEVKITARM=/opt/devkitpro/devkitARM'
            echo 'export DEVKITPPC=/opt/devkitpro/devkitPPC'
        } >> "$HOME/.bashrc"
        echo "DEVKITPRO, DEVKITARM and DEVKITPPC are set in ~/.bashrc."
        REOPEN=1
    fi
else
    echo "No C:\\devkitPro: skipped (only needed for Wii and 3DS)."
    echo "Install it from devkitpro.org/wiki/Getting_Started and run this again."
fi

say "3/3 nengine in ~/nengine"
if [ -d "$DEST/.git" ]; then
    cd "$DEST" || fail "cannot open $DEST"
    git pull --ff-only || fail "git pull did not work (changed files in $DEST?)"
    git submodule update --init --recursive || fail "the submodules did not come"
else
    git clone --recursive -b "$BRANCH" "$REPO" "$DEST" || fail "git clone did not work"
fi

say "Done"
if [ "$REOPEN" = 1 ]; then
    echo "Close this window and open MSYS2 UCRT64 again (devkitPro shows up then)."
fi
echo "Then:"
echo "    cd ~/nengine"
echo "    make e        # the editor"
echo "    make 3        # 3DS, make w: Wii (needs devkitPro)"
