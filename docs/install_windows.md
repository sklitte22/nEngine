# Install on Windows (being tested)

nengine builds on Windows with **MSYS2**, a free set of Unix tools for
Windows: `make`, `sh`, gcc and the `pacman` package manager. You type the same
commands as on a Mac (`make e`, `make p`).

The Windows build is new. The PC game and the editor build; Wii and 3DS from
Windows come next.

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
