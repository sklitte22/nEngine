# Install

What nengine needs, and how to check it. Today the editor runs on **macOS**.
Windows and Linux are being worked on.

## 1. A compiler and make

Open **Terminal** and run:

```sh
xcode-select --install
```

A window asks to install the Command Line Tools. Click **Install** (not "Get
Xcode") and wait. This is a small package of a few GB: you do **not** need the
Xcode app itself (about 20 GB). Check:

```sh
cc --version
make --version
```

## 2. Python 3, Pillow and CMake

The build turns your PNG and JPG images into game data with a Python script,
which needs the Pillow library. CMake builds SDL, the part of the PC build
that reads gamepads, once: the first `make` does it by itself.

1. Install Python 3 from [python.org](https://www.python.org/downloads/) (or `brew install python`).
2. Then, in a **new** Terminal window:
   ```sh
   python3 -m pip install pillow
   python3 -m pip install cmake
   ```
   (Or `brew install cmake`, if you use Homebrew.)
3. Check:
   ```sh
   python3 -c "import PIL; print(PIL.__version__)"
   ```
   It prints a version number such as `12.3.0`.

## 3. devkitPro (only for Wii and 3DS)

Skip this step if you only want the PC build for now. On **Windows**, see
[install_windows.md](install_windows.md#2-devkitpro-only-for-wii-and-3ds)
instead: there devkitPro has a program with windows to click through.

1. Install devkitPro with the installer for macOS from
   [devkitpro.org/wiki/Getting_Started](https://devkitpro.org/wiki/Getting_Started).
2. Install the 3DS and Wii packages:
   ```sh
   sudo dkp-pacman -S 3ds-dev wii-dev
   ```
3. **Close Terminal and open a new window.** The installer sets the variables
   `DEVKITPRO`, `DEVKITARM` and `DEVKITPPC`, and only new windows see them.
4. Check:
   ```sh
   echo $DEVKITPRO $DEVKITARM $DEVKITPPC
   ```
   This prints three folders, such as `/opt/devkitpro /opt/devkitpro/devkitARM /opt/devkitpro/devkitPPC`.
   If the line is empty, add this to the file `~/.zshrc` and open a new window:
   ```sh
   export DEVKITPRO=/opt/devkitpro
   export DEVKITARM=/opt/devkitpro/devkitARM
   export DEVKITPPC=/opt/devkitpro/devkitPPC
   ```

## 4. Optional

| Tool | For |
|---|---|
| [Azahar](https://azahar-emu.org) | **Run** on 3DS from the editor (a 3DS emulator) |
| [Dolphin](https://dolphin-emu.org) | **Run** on Wii from the editor (a Wii emulator) |
| [Blender](https://www.blender.org) 4.x | Your own models, animations and maps ([docs/models.md](models.md)) |

Put the emulators in your Applications folder.

## 5. Get nengine

```sh
git clone --recursive https://github.com/sklitte22/nEngine.git nengine
cd nengine
```

`--recursive` also fetches raylib, Dear ImGui, rlImGui and the file dialog
library, which the editor is built from. If you cloned without it:

```sh
git submodule update --init
```

## 6. Start the editor

On a Mac, double-click **nengine.app** in the nengine folder. Keep it there
(it finds the engine next to itself); drag it to the Dock to start it from
there. Or in Terminal:

```sh
make e
```

The first time, this builds raylib and the editor, which takes a minute or two
(nengine.app shows the build in Console as it goes). The editor opens on its
start screen.

nengine.app writes what it does to `~/Library/Logs/nengine.log`, and opens it
if the build fails. Projects on the Desktop or in Documents or Downloads: macOS
asks once if nengine may read them. If you said no, allow it in System
Settings > Privacy & Security > Files and Folders > nengine.

Downloaded as a zip, macOS may say the app is from an unknown developer: right-
click it, **Open**, and **Open** again (only the first time). Its icon is
`editor/logo/nengine_logo.png`; `make app` makes the app again from it.

**Setup Check:** click **Setup Check...** on the start screen (or
**Tools > Setup Check...** later). It lists every tool above as **[ok]** or
**[missing]**, with how to get the missing ones. It also opens by itself when
something the editor needs is missing.

The editor runs the builds itself. Started with `make e` they get Terminal's
settings; nengine.app adds the usual places itself (Homebrew, devkitPro in
`/opt/devkitpro`, and your login shell's PATH).

## Problems

| You see | Do this |
|---|---|
| "Can't install the software because there is not enough disk space" (it asks for about 20 GB) | The macOS installer wants far more free room than the tools take. Download the package yourself instead: [developer.apple.com/download/all](https://developer.apple.com/download/all/) (a free Apple ID), search **Command Line Tools**, pick the version for your macOS, open the `.dmg` and run the `.pkg`. |
| `raylib is missing: run git submodule update --init` | Run that command in the nengine folder. |
| `No module named 'PIL'` | `python3 -m pip install pillow` |
| `SDL needs CMake once` | `python3 -m pip install cmake`, then open a new Terminal window |
| `SDL is missing: run git submodule update --init` | Run that command in the nengine folder. |
| `Please set DEVKITARM in your environment` | Step 3: open a new Terminal window, or add the exports. |
| The editor closes right after a project switch | Run `make e` again and read the last lines in Terminal. |
