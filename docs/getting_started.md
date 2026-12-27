# Getting started

From nothing to your own actor running on a 3DS. Install the tools first
([install.md](install.md)).

## 1. Make a project

1. Open the editor: double-click **nengine.app** in the nengine folder (Mac), or run `make e`.
2. On the start screen, click **New Project...**:
   - **Starter**: a ground plane and a cylinder you can steer. Pick this one.
   - **Name**: for example `my_game`.
   - **Folder**: where the project folder goes (your home folder by default).
   - **First scene**: leave it as it is.
3. Click **Create and Open**. The editor builds itself for the new project
   (Terminal shows the build) and opens the first scene: a plane, a camera and
   the player.

Your game is now a folder of its own (for example `~/my_game`), apart from
the engine. [projects.md](projects.md) explains what is in it.

## 2. Play it

Click **Play** in the top bar. The editor saves the scene, builds the PC game
and starts it in this scene.

- **Arrow keys:** walk (seen from the camera).
- **Space:** jump.
- **F1:** the debug tools (actors, stats, a free camera). **F2:** pause.
  **F3:** one frame forward while paused.

Close the game window to get back to the editor.

## 3. Change the player

Open `actors/player/player.c` in your project, in any text editor. Near the
top:

```c
#define WALK_SPEED 8.0f
#define JUMP_SPEED 14.0f
```

Change `JUMP_SPEED` to `25.0f`, save, and click **Play** again: the player
jumps higher. Every build compiles your changed code.

## 4. Make your own actor

An **actor** is anything that does something: an enemy, a door, a coin.

1. **Tools > New Actor...**
2. **Name**: `Coin`. **Object**: `OBJECT_CYLINDER`, so it has a model to draw.
3. Click **Create actor**. This makes `actors/en_coin/en_coin.c` and `en_coin.h`
   and adds the line `DEFINE_ACTOR(EnCoin, ACTOR_COIN, 0, "Coin")` to
   `tables/actor_table.h`.
4. The editor builds itself again with the new actor and restarts (with
   **Project > Auto Reload Game Code** on, the default). Otherwise, close it
   and run `make e`.

Put it in the scene:

1. Right-click in the **left panel** (the list of things in the scene) and
   choose **New Actor**.
2. In the **right panel**, set **Actor Type** to **Coin**.
3. Move it with the position fields or by dragging in the view.
4. **Scene > Save** (Cmd+S).

Make it spin. In `en_coin.c`, find `EnCoin_Idle` and fill it in:

```c
void EnCoin_Idle(EnCoin* this, PlayState* play)
{
    Actor_Rotate_By(&this->actor, 0.0f, 3.0f, 0.0f); // degrees per frame, around Y
}
```

Save the file, click **Play**, and the coin turns. [actors.md](actors.md)
covers the rest: moving, settings you set per actor in the editor, and
collision.

## 5. Build for the 3DS

In Terminal, in the nengine folder:

```sh
make 3
```

The result is `platform/3ds/3ds.3dsx`. Your project's assets are packed into it.

- **In an emulator:** pick **3DS** in the top bar and click **Build & Run**
  (this needs Azahar), or run `make r3`.
- **On a 3DS with the Homebrew Launcher:** put the SD card in your Mac and run
  ```sh
  make 3d
  ```
  This builds and copies the game to `sd:/3ds/<game name>/<game name>.3dsx`. Eject the
  card, put it in the 3DS, and start **nengine** from the Homebrew Launcher.
  The SD card is found when it is called `NO NAME`. Otherwise, name it:
  `make 3d SD_ROOT=/Volumes/MYCARD`.

## 6. Build for the Wii

```sh
make w      # builds platform/wii/boot.dol
make rw     # builds and starts it in Dolphin
make wd     # builds and copies it to sd:/apps/<game name> on the SD card
```

On the Wii, start **nengine** from the Homebrew Channel. The Wii reads the
game's files (models, scenes, sounds) from the SD card, and `make wd` copies
them there next to `boot.dol`. Run it again after every change.

## Where next

- [actors.md](actors.md): everything about actors.
- [hud.md](hud.md): hearts, counters and text on screen, and the 3DS bottom screen.
- [models.md](models.md): your own models and maps from Blender.
- [building.md](building.md): all `make` commands.
- [api.md](api.md): the engine's functions, header by header.
