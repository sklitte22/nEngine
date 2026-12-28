# nengine

A small 3D game engine for **Wii**, **Nintendo 3DS** and **PC**, with its own editor.
You write your game in C, lay out scenes and HUDs in the editor, make models in
Blender, and build the same game for all three platforms.

nengine is free homebrew software. It contains no Nintendo code or content, and
it is not made by, or connected to, Nintendo. The Wii and 3DS builds use the
open devkitPro toolchains (libogc, libctru, citro3d).

> **Status: early.** The editor and the PC build run on **macOS** today.
> Windows and Linux support is being worked on. Wii and 3DS builds work from macOS.
>
> Tested on a real Wii, a real 3DS and on PC (macOS): animation, collision, input,
> camera, sound and music, HUD, text boxes, cutscenes, scene changes, saving and
> memory use all work on all three.

## What you get

- **Editor:** scenes, actors with named settings, cameras, lights, fog and
  environments, cutscenes, a HUD editor (top screen and the 3DS bottom screen),
  texture atlases, input mapping, sounds and music, and a material editor.
- **Engine:** actors and helper functions for movement and rotation, collision
  with the map and between actors, skeletal animation, HUD and text boxes, save
  files, cutscenes, sound and music.
- **One game, three builds:** `make p` (PC), `make w` (Wii) and `make 3` (3DS).
- **Projects:** your game lives in its own folder, apart from the engine.

## Quick start (macOS)

1. Install the tools (see [docs/install.md](docs/install.md) for details):
   ```sh
   xcode-select --install          # compiler and make (a few GB, not the 20 GB Xcode app)
   python3 -m pip install pillow   # Python 3 from python.org, then Pillow
   python3 -m pip install cmake    # CMake: builds SDL (gamepads) the first time
   ```
   For Wii and 3DS, also install [devkitPro](https://devkitpro.org/wiki/Getting_Started),
   then run `sudo dkp-pacman -S 3ds-dev wii-dev`.
2. Get the engine, **with its submodules**:
   ```sh
   git clone --recursive https://github.com/sklitte22/nEngine.git nengine
   cd nengine
   ```
3. Start the editor: on a Mac, double-click **nengine.app** in the nengine
   folder (drag it to the Dock to keep it there). Or in Terminal:
   ```sh
   make e
   ```
   The first build takes a minute or two (the app shows it as it goes). If a
   tool is missing, the editor's **Setup Check** window says which one and how
   to get it.
4. On the start screen, click **New Project...**, give it a name, and pick
   **Starter** (a ground plane and a player you can steer). The editor
   rebuilds itself for your project and opens it.
5. Click **Play** in the top bar. Arrow keys walk and Space jumps.

Then follow [docs/getting_started.md](docs/getting_started.md): your own actor,
then a build for the 3DS and the Wii.

## Documentation

| Guide | What it covers |
|---|---|
| [Install](docs/install.md) | The tools, step by step, and how to check them |
| [Getting started](docs/getting_started.md) | Your first project, actor and console build |
| [Projects](docs/projects.md) | A project's folders, tables and settings |
| [Actors](docs/actors.md) | Writing actors: moving, settings, collision, spawning |
| [HUD](docs/hud.md) | The HUD Editor, the 3DS bottom screen, atlases, HUD code |
| [Sound and music](docs/sound.md) | Sounds, streamed music, sequenced music (Sound Editor, MIDI, .sf2), reverb, audio packs |
| [Cameras](docs/cameras.md) | Camera modes as your own code: Follow Target, Fixed, New Camera... |
| [Look and effects](docs/effects.md) | Envs (light, sky, fog), bloom, color grading, grayscale, your own screen effects |
| [Materials and TEV](docs/materials.md) | Recipes, TEV stages per platform (3DS/PC and Wii), material code |
| [Models](docs/models.md) | Blender: the nengine add-on, objects and scenes |
| [Building](docs/building.md) | Every `make` command, SD cards, emulators, release builds |
| [API overview](docs/api.md) | The engine's headers and their main functions |

## Folders

```
nengine/
  editor/      the editor (C++, Dear ImGui)
  include/     the engine's headers: the API your game uses
  src/         the engine (C)
  platform/    pc/, wii/, 3ds/: the platform code and makefiles
  template/    what New Project and New Actor copy
  tools/blender/nengine/   the Blender add-on (make blender: a zip to install)
  external/    raylib (a submodule)
  docs/        these guides
```

## License

nengine is free software under the [MIT License](LICENSE): use it for any game,
free or sold, as long as the license text comes along with the engine's code.

Bundled libraries keep their own licenses: raylib (zlib), Dear ImGui (MIT),
rlImGui (zlib), nativefiledialog-extended (zlib), nlohmann/json (MIT) and the
Press Start 2P font (SIL Open Font License, its text is next to the font).
The Wii and 3DS builds link devkitPro's libogc, libctru and citro3d, under
their own licenses.

Games for the Wii and 3DS made with nengine are homebrew: they are not
licensed by Nintendo. How you release one is up to you.

The full texts of the bundled licenses are in
[THIRD_PARTY_LICENSES.txt](THIRD_PARTY_LICENSES.txt).

Your game is yours, and so is what is in it: use only characters, music, models
and names that you made or may use. Games built from other people's games or
brands (for example Nintendo's) are not allowed by their owners, whatever engine
they are made with.
