# Projects

A game is a folder of its own, apart from the engine. The engine is built
*with* the project you have open: your actors and tables are compiled into the
editor and into the game.

## The folders

```
my_game/
  project.json        the project's name
  config/game.h       start scene, test start, frame rates (Project Settings), HUD names
  tables/             lists the engine reads (see below)
  actors/             your actors' C code, one folder each (Tools > New Actor)
  cameras/            camera modes: follow_target.c, fixed.c and your own (docs/cameras.md)
  assets/
    scenes/<scene>/   a scene: .nmap (the map from Blender), .nscene (what is placed), .nproj (the editor's file)
    objects/<name>/   models from Blender: .nobj and a .h with their parts
    textures/         PNG and JPG images, used by the HUD (and .atlas files: Atlas Editor)
    hud/              HUD layouts (.nhud): the HUD Editor
    font/             fonts
    text/             message_data.c: the text box messages
    audio/            sounds and music (Tools > Wavs, Tools > Music)
  save/               the PC game's save files
  build/              made by the build: never edit, safe to delete
```

## Tables

Each table is a C header with one line per entry. The editor and the Blender
add-on add lines for you, but you can also edit them by hand.

| File | One line per | Written by |
|---|---|---|
| `tables/actor_table.h` | actor: `DEFINE_ACTOR(EnCoin, ACTOR_COIN, 0, "Coin")` | Tools > New Actor |
| `tables/object_table.h` | model: `DEFINE_OBJECT(OBJECT_CYLINDER, cylinder)` | Blender: Export Object |
| `tables/scene_table.h` | scene: `DEFINE_SCENE(SCENE_MAIN, scene_main)` | File > New Scene..., Blender: Export Scene |
| `tables/input_table.h` | input action, with a button per platform | Tools > Input |
| `tables/wav_table.h` | sound | Tools > Wavs |
| `tables/camera_table.h` | camera mode: `DEFINE_CAMERA(CAMERA_FIXED, Camera_Fixed)` | a camera's New Camera... |

`DEFINE_OBJECT_KEEP` instead of `DEFINE_OBJECT` keeps a model loaded through
scene changes. Use it for things that are everywhere, such as the player.

## Project Settings

**Project > Project Settings...** writes `config/game.h`:

- **Start:** the scene and header (setup) the game begins in.
- **Test Start (debug):** while **Active** is on, the game starts in another scene
  instead, which is handy while you work on one. **Scene > Set as Test Start** sets
  it to the open scene. Turn it off before you share the game.
- **Frame Rate:** 60 or 30 per platform. The game runs on delta time, so it plays
  at the same speed either way.

The file also holds the names of the two HUDs (`GAME_HUD_TOP`, `GAME_HUD_BOTTOM`). Rename
them in the HUD Editor, not here ([hud.md](hud.md)).

## Several projects

- **Project > Start Screen...** lists your recent projects.
- **Project > New Project...** and **Open Project...** switch projects. The editor
  rebuilds itself for the other project and restarts, which takes a few seconds.
- In Terminal, `make game GAME=~/my_game` picks the project for every build after
  it. `make p GAME=~/other_game` builds another one just once.

The chosen project is kept in the file `.nengine_game` in the engine folder.

## Starter and Empty

**New Project** copies `template/common` and either:

- **Starter** (`template/starter`): a ground plane, a cylinder model and a player
  actor that walks and jumps. The first time you open the project, the editor
  places a camera and the player in the scene.
- **Empty:** no actors and no map. Export a map from Blender first ([models.md](models.md)).
