# Install on Windows (being tested)

nengine builds on Windows with **MSYS2**, a free set of Unix tools for
Windows: `make`, `sh`, gcc and the `pacman` package manager. You type the same
commands as on a Mac (`make e`, `make p`).

The Windows build is new and being tested: the editor starts; the rest is
being tried out.

**All of it in one line:** install MSYS2 (step 1.1 and 1.2) and, for Wii and
3DS, devkitPro (step 2, "Install it"); then, in the MSYS2 UCRT64 window:

```sh
curl -L https://raw.githubusercontent.com/sklitte22/nEngine/windows/tools/windows_setup.sh | sh
```

It does step 1.3, "Show it to your MSYS2" and step 3 (and can run again: it
brings nengine up to date).

## 1. MSYS2

1. Download and run the installer from [msys2.org](https://www.msys2.org/)
   (keep the folder it suggests, `C:\msys64`).
2. Open **MSYS2 UCRT64** from the Start menu. All commands below go in that
   window: not in the plain "MSYS2 MSYS" one, and not in PowerShell.
3. Install the tools:
   ```sh
   pacman -S --needed git make rsync zip mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
       mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-python-pillow
   ```
   Press Enter when it asks which ones, and `Y` to go on.

## 2. devkitPro (only for Wii and 3DS)

devkitPro is the free toolchain that builds games for the Wii and the 3DS. Skip
this step if you only want the PC build for now.

### Install it

1. Download the newest **devkitProUpdater-....exe** from
   [github.com/devkitPro/installer/releases](https://github.com/devkitPro/installer/releases)
   (under **Assets**). It is the installer that
   [devkitpro.org/wiki/Getting_Started](https://devkitpro.org/wiki/Getting_Started)
   points to.
2. Run it. If Windows says "Windows protected your PC": **More info**, then
   **Run anyway**.
3. Pick **Download and install** (it fetches the parts it needs) and click
   **Next**. Keep the downloaded files or not, as you like.
4. Choose the parts. nengine needs two:
   - **Wii Development** (devkitPPC and libogc)
   - **3DS Development** (devkitARM, libctru and citro3d)

   The others (GameCube, Switch, GBA, DS) are not needed; leave them on or off.
5. Keep the folder it suggests: **C:\devkitPro**. Click through to the end and
   wait for the download (a few minutes).

The installer brings an MSYS2 of its own (in `C:\devkitPro\msys2`) and sets
three Windows variables: `DEVKITPRO`, `DEVKITARM` and `DEVKITPPC`. nengine
does not use that second MSYS2: the next step shows the toolchain to yours.

### Show it to your MSYS2

1. Close every MSYS2 window and open **MSYS2 UCRT64** again (only new windows
   see the variables). Check:
   ```sh
   echo $DEVKITPRO $DEVKITARM $DEVKITPPC
   ```
   It prints `/opt/devkitpro /opt/devkitpro/devkitARM /opt/devkitpro/devkitPPC`.
   If the line is empty, add these to the file `~/.bashrc`:
   ```sh
   export DEVKITPRO=/opt/devkitpro
   export DEVKITARM=/opt/devkitpro/devkitARM
   export DEVKITPPC=/opt/devkitpro/devkitPPC
   ```
2. Those paths say `/opt/devkitpro`, a folder in devkitPro's own MSYS2. Make
   `C:\devkitPro` that folder in yours too (one line, once):
   ```sh
   echo 'C:/devkitPro /opt/devkitpro ntfs binary,posix=0,noacl 0 0' >> /etc/fstab
   ```
3. Close the window and open MSYS2 UCRT64 again. Check:
   ```sh
   ls /opt/devkitpro
   ```
   It lists `devkitARM`, `devkitPPC`, `libctru`, `libogc` and more.

(`tools/windows_setup.sh`, the one-line setup above, does steps 1 and 2 of
this part for you; the installer itself you run by hand.)

## 3. Get nengine

```sh
git clone --recursive -b windows https://github.com/sklitte22/nEngine.git nengine
cd nengine
```

(`-b windows`: the branch with the Windows work, until it is part of a release.)

## 4. Start the editor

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
| `rsync: command not found` | `pacman -S rsync` (it copies the assets for Wii and 3DS) |
| `Please set DEVKITARM in your environment` | Step 2, "Show it to your MSYS2": open a new window, or add the exports. |
| `/opt/devkitpro/...: No such file or directory` | Step 2.2 (the `/etc/fstab` line), then a new window. |
