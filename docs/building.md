# Building

Run these in Terminal, in the nengine folder. Each builds the project that is
open in the editor (kept in `.nengine_game`). Add `GAME=~/other_game` to build
another one once.

## The commands

| Command | What it does |
|---|---|
| `make e` | Build and start the editor |
| `make p` | Build the PC game: `platform/pc/build/game` |
| `make rp` | Build and start the PC game |
| `make 3` | Build the 3DS game: `platform/3ds/3ds.3dsx` (the assets are inside it) |
| `make r3` | Build and start it in Azahar |
| `make 3d` | Build and copy it to the SD card: `sd:/3ds/<game name>/<game name>.3dsx` |
| `make 3c` | The same as `3d`, from a clean build |
| `make w` | Build the Wii game: `platform/wii/boot.dol` |
| `make rw` | Build and start it in Dolphin |
| `make wd` | Build and copy it to the SD card: `sd:/apps/<game name>/` (boot.dol and the assets) |
| `make wc` | The same as `wd`, from a clean build |
| `make game GAME=~/my_game` | Pick the project for every build after this one |
| `make clean` | Remove the PC build (`make clean PLATFORM=3ds` and `PLATFORM=wii` for the others) |
| `make clean-all` | Remove the builds of all three platforms |
| `make build-all` | Build all three platforms |

The editor's top bar does the same: pick **PC**, **3DS** or **Wii** and click
**Build & Run**. **Play** builds the PC game and starts it in the scene that is
open.

## Debug and release

Builds are debug builds by default. They have the F1 tools (PC), the stats
overlay, debug text and drawing, and debug buttons. For the version you give
to others:

```sh
make p RELEASE=1
make 3 RELEASE=1
make w RELEASE=1
```

## SD cards

`make 3d` and `make wd` copy to the SD card. It is found when it is called
`NO NAME` (the usual name of a new card). Otherwise, give its folder:

```sh
make wd SD_ROOT=/Volumes/MYCARD
```

`<game name>` is `name` in the game's `project.json` (letters, digits, `_` and
`-`; anything else becomes `_`). The saves go in the same folder.

- **3DS:** the whole game is the one `.3dsx` file, also shown under that name in
  the Homebrew Launcher.
- **Wii:** `boot.dol` and the game's assets go to `sd:/apps/<game name>/`. Start it from
  the Homebrew Channel. `make wd` only copies what changed, and removes files
  you deleted from `assets/`.

## Emulators

- **Azahar (3DS):** `make r3` opens the `.3dsx` in it.
- **Dolphin (Wii):** `make rw` starts the game, and the game reads its files
  from Dolphin's virtual SD card. That card is filled from a *copy* of your
  assets in `platform/wii/build/dolphin_sd`, never from `assets/` itself, so
  Dolphin cannot change your project. Close Dolphin before you run it again.

## When it goes wrong

- **Read the first error, not the last.** In Terminal, scroll up to the first
  line with `error:`.
- **After pulling a new engine version:** `make clean-all`, then build again.
- **A missing tool:** **Tools > Setup Check...** in the editor, or see [install.md](install.md).
