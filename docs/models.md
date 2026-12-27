# Models and maps (Blender)

Models (objects) and maps (scenes) come from Blender 4.x, through the
**nengine add-on**. It writes straight into your project: the files go into
`assets/`, and the line into the table in `tables/`.

The add-on is in this repository, in `tools/blender/nengine`.

## Install the add-on

1. In Terminal, in the nengine folder:
   ```sh
   make blender
   ```
   This makes `build/nengine_blender.zip`.
2. Blender: **Edit > Preferences > Add-ons**, then the arrow (v) at the top right,
   then **Install from Disk...**, and pick `build/nengine_blender.zip`.
3. Tick **Nengine** in the list, if it is not ticked already.
4. In the 3D view, press **N**. The sidebar gets a **Nengine** tab.

After pulling a new engine version, run `make blender` and install the zip again.

## A model (object)

An *object* is one file (`.nobj`) that holds one or more models. Each model
is a child of one Empty:

```
Empty "coin"                <- the object: coin.nobj
  └─ Mesh "Body"            <- a model, and a part you can draw: COIN_Body
```

1. Add an **Empty** and name it after the object (`coin`).
2. Put your meshes under it (parent them to the Empty). A model can be a
   Mesh, an Empty with meshes, or an Armature with skinned meshes for animation.
3. In the **Nengine** tab, under **Object Contents**:
   - **Name:** `coin`
   - **Project:** your game's folder (the one with `tables/` and `assets/`)
   - **Object Empty:** the Empty (or select it and click the eyedropper)
4. **Scan** shows what will be exported: vertices, triangles, textures, size, and problems.
5. **Export .nobj** writes:
   - `assets/objects/coin/coin.nobj`
   - `assets/objects/coin/coin.h`, with an enum of its parts (`COIN_Body`)
   - `DEFINE_OBJECT(OBJECT_COIN, coin)` in `tables/object_table.h`

In an actor, set `.objectId = OBJECT_COIN` and draw it ([actors.md](actors.md#drawing)).

**Keep models small.** The 3DS and the Wii have little memory: keep to a few
thousand triangles per model and small textures (64x64 or 128x128).

## Animations

The **Animation** panel exports an Armature's actions (`Export Anim`) into
the object's folder. Play them with `AnimPlayer` (animation.h).

## A map (scene)

A map is the ground and walls of a scene: what is drawn and what the actors
stand on. Every mesh is both.

1. Add an **Empty** for the scene, with an Empty for each room under it, and
   the room's meshes under that.
2. In the **Scene** panel:
   - **Scene Name:** such as `scene_forest`
   - **Project:** your game's folder
   - **Target Empty:** the scene's Empty
3. **Export Scene** writes `assets/scenes/scene_forest/scene_forest.nmap` and adds
   the scene to `tables/scene_table.h`.

In the editor, **File > New Scene...** makes a scene, and **Scene > Import Map...**
copies a `.nmap` into it. After a new export, use **Scene > Reload Map**.
Then place the camera, actors and lights, and save.

**Surfaces:** each material on the map is a surface type. The engine's
collision tells your code which surface an actor stands on.

## Units

- **Objects:** one Blender unit is one nengine unit. The starter's player
  cylinder is 15 units in radius and 50 high, in Blender and in its actor code
  alike. A door is about 100 units high.
- **Maps:** one Blender unit is 100 nengine units. The starter's ground is a
  40x40 plane in Blender, and 4000x4000 in the game.
