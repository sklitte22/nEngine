# Install on Windows (being tested)

nengine builds on Windows with **MSYS2**, a free set of Unix tools for
Windows: `make`, `sh`, gcc and the `pacman` package manager. You type the same
commands as on a Mac (`make e`, `make p`).

The Windows build is new and being tested: the editor starts; the rest is
being tried out.

**All of it in one line:** install MSYS2 (step 1.1 and 1.2) and, for Wii and
3DS, devkitPro (step 1b.1); then, in the MSYS2 UCRT64 window:

```sh
curl -L https://raw.githubusercontent.com/sklitte22/nEngine/windows/tools/windows_setup.sh | sh
```

It does steps 1.3, 1b.3 and 2 (and can run again: it brings nengine up to date).

## 1. MSYS2

1. Download and run the installer from [msys2.org](https://www.msys2.org/)
   (keep the folder it suggests, `C:\msys64`).
2. Open **MSYS2 UCRT64** from the Start menu. All commands below go in that
   window: not in the plain "MSYS2 MSYS" one, and not in PowerShell.
3. Install the tools:
   ```sh
   pacman -S --needed git make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
       mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow
   ```
   Press Enter when it asks which ones, and `Y` to go on.

## 1b. devkitPro (only for Wii and 3DS)

1. Run the devkitPro installer for Windows from
   [devkitpro.org/wiki/Getting_Started](https://devkitpro.org/wiki/Getting_Started)
   and pick the 3DS and Wii parts. It installs to `C:\devkitPro`, with an MSYS2
   of its own.
2. Close every MSYS2 window and open **MSYS2 UCRT64** again. Check:
   ```sh
   echo $DEVKITPRO $DEVKITARM $DEVKITPPC
   ```
   It prints `/opt/devkitpro /opt/devkitpro/devkitARM /opt/devkitpro/devkitPPC`.
3. That `/opt/devkitpro` is in devkitPro's own MSYS2. Show `C:\devkitPro` there
   in yours too (one line, once):
   ```sh
   echo 'C:/devkitPro /opt/devkitpro ntfs binary,posix=0,noacl 0 0' >> /etc/fstab
   ```
   Open the window again; `ls /opt/devkitpro` lists `devkitARM`, `devkitPPC`,
   `libctru`, `libogc`, ...

## 2. Get nengine

```sh
git clone --recursive -b windows https://github.com/sklitte22/nEngine.git nengine
cd nengine
```

(`-b windows`: the branch with the Windows work, until it is part of a release.)

## 3. Start the editor

```sh
make e
```

The first build takes a few minutes: it builds raylib, SDL and the editor.
Then **New Project...**, pick **Starter**, and click **Play**.

The PC game alone, for a project:

```sh
make p GAME=~/MyGame
make rp
```

## Problems

| You see | Do this |
|---|---|
| `make: command not found`, `gcc: command not found` | You are not in the **MSYS2 UCRT64** window, or step 1.3 was skipped. |
| `cannot start sh (is MSYS2's usr/bin in PATH?)` | Start the editor from the MSYS2 UCRT64 window (`make e`). |
| `No module named 'PIL'` | `pacman -S mingw-w64-ucrt-x86_64-python-pillow` |
