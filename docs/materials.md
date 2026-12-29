# Materials and TEV stages

A material decides how a surface is coloured: which textures, the vertex
colours, the light, transparency. On the Wii and the 3DS this is done by a
small chain of steps called **TEV stages** (TEV: "texture environment"). This
page explains them from the start.

## Where materials come from

1. **Blender:** each material gets a **recipe**, such as *Texture × Vertex color*.
   At export, the add-on turns the recipe into 3DS TEV stages.
2. **The engine editor:** the **Material Editor** (**Tools > Material Editor**,
   and the **Material** tab of the right panel) changes any part of a material,
   per platform. The changes are saved in an `.nmat` file next to the model
   (`coin.nobj` → `coin.nmat`, `scene.nmap` → `scene.nmat`).

The `.nmat` holds only what you changed, so you can export from Blender again
without losing your edits.

## The recipes (Blender)

| Recipe | What it does | Stages |
|---|---|---|
| Texture × Vertex color | the usual one for models | TEX0 × vertex color |
| Texture | the texture as it is | TEX0 |
| Texture × Color | the texture tinted by one colour the game can change | TEX0 × constant |
| Texture × Vertex color × Color | both | TEX0 × vertex color, then × constant |
| Two textures (vertex alpha blends) | terrain: grass where vertex alpha is 0, rock where it is 1 | mix of TEX0 and TEX1 by vertex alpha, then × vertex color |
| Texture + Texture 1 (glow) | a glow added on top | TEX0 × vertex color, then + TEX1 |
| Vertex color | only the painted colours | vertex color |
| Color | one colour the game can change | constant |
| Advanced (TEV stages) | you set every stage yourself | up to 6 |

With **Lit** on (the default), one more stage multiplies the result
by the scene's light. Turn it off for things that glow or for a sky.

Start with a recipe. Change stages only when a recipe cannot do what you want.

## TEV in one picture

A stage takes up to three inputs, **A**, **B** and **C**, does one sum with
them, and passes the result on. The next stage can use that result as
**PREVIOUS**. The last stage's result is the pixel.

```
 TEX0 ─┐
       ├─ stage 0: A × B ──► PREVIOUS ─┐
 VTX  ─┘                               ├─ stage 1: A × B ──► the pixel
                               LIGHT ──┘
```

That is *Texture × Vertex color, shaded*: stage 0 multiplies the texture by
the vertex colour, and stage 1 multiplies that by the light.

Colour (RGB) and alpha (transparency) each have their own sum in every
stage, and they can differ. For example, the colour can come from a texture
while the alpha comes from the vertex colour.

## Why each platform has its own stages

The 3DS and the Wii have different graphics chips, and their TEV works
differently:

| | 3DS | Wii | PC |
|---|---|---|---|
| Chip | PICA200 (citro3d) | Hollywood / GX | OpenGL |
| Stages | up to 6 | up to 16 | as the 3DS |
| A stage computes | a function of A, B, C (MODULATE, ADD, INTERPOLATE, ...) | `d ± lerp(a, b, c)`, with bias and scale | as the 3DS |
| Saved in | `stages` | `wii` | uses the 3DS stages |

So a material has:

- **3DS / PC stages:** always there (from the recipe). **The PC draws exactly
  these**, with a shader that copies the 3DS combiner, so what you see on PC is
  what the 3DS shows.
- **Wii stages:** optional. Without them, the Wii translates the 3DS stages to
  its own TEV as it draws, which works for every recipe. With them, the
  Wii draws your own GX setup instead.

In the Material Editor, these are the tabs **3DS / PC** and **Wii**. The section
**Common (all platforms)** holds what is shared.

## Common (all platforms)

- **Textures:** three slots (Texture 0, 1, 2). A slot's **Source** is the Blender
  texture, empty, the texture of another material in the same file, or a
  **segment** (see below).
- **Coordinates:** where the texture sits on the surface.
  - **UV:** the model's own UVs.
  - **Sphere (follows the camera):** no UVs. The middle of the texture is where the
    surface faces the camera, the top where it faces up. The model can turn and the
    texture stays put, as shine does (see [Shine](#shine-a-sphere-texture)).
- **Scale / Offset / Scroll** for each texture's coordinates. Scroll moves the
  texture every frame, for water, lava or conveyor belts.
- **Blend mode:**
  - **Opaque:** solid.
  - **Transparent:** see-through by alpha (glass, smoke). Drawn after the solid things.
  - **Cutout:** pixels are either fully there or fully gone, by alpha (leaves, fences). Cheaper than Transparent.
- **Hide side:** the back (the default), none (both sides drawn: leaves, cloth),
  or the front (a sky dome seen from inside).
- **Code name:** the name your code finds the material by (see the last section).

## Shine: a sphere texture

Bombs, metal, glass and gems in games often have a second texture that follows
the camera. The N64 calls it *texture gen*, others *sphere map* or *matcap*. The
texture is a picture of a shaded ball that fills the whole square: black where
nothing should be added, white where it shines.

1. In Blender, give the material the recipe **Texture + Texture 1 (glow)**, with
   the ball picture as Texture 1. Export.
2. In the Material Editor, set **Coordinates** of Texture 1 to **Sphere
   (follows the camera)**.

The glow recipe **adds** the ball picture, so black changes nothing. To shade the
whole model by the picture instead, change that stage from ADD to MODULATE.

- **Scale** works around the middle: under 1 shows less of the picture, larger.
- It goes by vertex normals, so shade the model smooth. A flat surface gets
  almost one single color: this is for round things.
- It costs no extra stage and works the same on the Wii, the 3DS and the PC.

## The 3DS / PC stages

Each stage has an RGB part and an alpha part, each with:

**Sources A, B, C:**

| Source | What it is |
|---|---|
| PRIMARY_COLOR (VTX) | the vertex colour from Blender |
| FRAGMENT_PRIMARY_COLOR (LIGHT) | the scene's light on this pixel |
| FRAGMENT_SECONDARY_COLOR (SPEC) | specular light (shine) |
| TEXTURE0, 1, 2 | the texture slots |
| CONSTANT | the stage's own colour (**Constant**) |
| PREVIOUS | the result of the stage before |
| PREVIOUS_BUFFER | the combiner buffer (see below) |

**Operands** (Op A, B, C) pick what of the source is used: its colour, `1 -`
its colour, its alpha, or one channel (R, G or B), also inverted.

**Function:**

| Function | Result | Used for |
|---|---|---|
| REPLACE | A | one input as it is |
| MODULATE | A × B | tinting, light, texture × colour |
| ADD | A + B | glow, adding light |
| ADD_SIGNED | A + B − 0.5 | detail textures |
| INTERPOLATE | A × C + B × (1 − C) | mixing two inputs by a third (terrain) |
| SUBTRACT | A − B | darkening |
| DOT3_RGB / RGBA | dot(A, B) | bump mapping |
| MULTIPLY_ADD | A × B + C | tint and add in one stage |
| ADD_MULTIPLY | (A + B) × C | |

**Scale** multiplies the result by 1, 2 or 4. Use 2 to brighten after
multiplying by the light.

**Constant** is the stage's own colour. With **Actor can override the
constant** ticked, code can change it for one actor (below).

**The combiner buffer:** tick **Write RGB/alpha to buffer** on a stage, and a
later stage can read that result as PREVIOUS_BUFFER, even after other stages
came in between. **Buffer color** is its value before any stage writes. On 3DS
hardware, only stages 0 to 3 can write to it.

The editor writes each stage as a formula, such as `TEX0 * VTX`, and warns
about setups that cannot work.

## The Wii stages

**Wii materials are optional.** Every material already works on the Wii
through the automatic translation. Make a Wii material only to fix something
the translation does not get right, or to use what only the Wii can do.

- **Create Wii material from 3DS setup:** a copy of the translation that you
  can edit. What GX cannot do directly is listed as warnings.
- **Create empty Wii material:** starts from *texture × vertex color*.
- **Convert from 3DS again** and **Remove Wii material** go back.
- **Preview as Wii in the viewport:** the editor draws with a copy of the Wii's
  TEV, so you can see the Wii's result on PC.

Each Wii stage computes:

```
result = d ± lerp(a, b, c)  + bias,  then × scale
       = d ± (a × (1 − c) + b × c)
```

| Field | What |
|---|---|
| a, b, c, d (colour) | CPREV and APREV (the stage before), C0/A0 to C2/A2 (registers), TEXC and TEXA (texture), RASC and RASA (vertex colour or light), KONST, ONE, HALF, ZERO |
| a, b, c, d (alpha) | APREV, A0 to A2, TEXA, RASA, KONST, ZERO |
| Op | ADD or SUB, or a comparison (COMP_...) that picks by comparing a and b |
| Bias | 0, +0.5 or −0.5 |
| Scale | ×1, ×2, ×4 or ÷2 |
| Clamp | keep the result between 0 and 1 |
| Dest | where the result goes: PREV (to the next stage), or a register (REG0 to REG2) for later |
| TexCoord / TexMap | which coordinates and which texture slot this stage reads (or none) |
| Channel | what RASC is: the vertex colour (COLOR0A0) or the light (COLOR1A1) |
| KColorSel / KAlphaSel | what KONST is: one of the colours K0 to K3, one of their channels, or a fixed fraction (1, 7/8, ... 1/8) |
| Tex swap | what TEXA reads: the alpha, or the red, green or blue channel (a texture with a black background can be transparent where it is black) |

**Constants and registers:**
- **K0 to K3:** four constant colours, read through KONST.
- **C0 to C2:** three registers, with a start value, which stages can also write to.

**Actor colours on the Wii:** a 3DS stage's constant can be changed by an actor
(below). To make that work on the Wii too, link a Wii K colour or register to
that 3DS stage. The link fields sit next to each colour.

The last stage must write to **PREV**, because that is what the Wii draws. The
editor warns when it does not.

## From code

**One colour per actor.** For a material with a constant the actor can
override (the *Color* recipes do this):

```c
void Slime_Draw(Actor* actor, PlayState* play)
{
    Slime* this = (Slime*)actor;
    Object_ReplaceTevStageColor(0, (nColor){ 80, 200, 80, 255 }); // stage 0's constant: green
    Object_DrawObjectFull(OBJECT_SLIME);
}
```

The colour holds for this actor's draw only. The engine clears it after each
actor, so two slimes can have different colours.

**Swapping textures: segments.** Set a texture slot's **Source** to a segment
(8 to 15) in the Material Editor, and the code decides what is drawn there:

```c
Gfx_SetSegment(8, sEyeTextures[this->blink]); // this actor's draw only
Object_DrawObjectFull(OBJECT_HERO);
```

**Finding a material by name.** Give it a **Code name** in the Material Editor,
such as `eyes`:

```c
// Init: look it up once
this->eyes = Object_FindMaterial(OBJECT_HERO, "eyes");
// Draw: one of the material's extra textures (Material Editor > Extra textures)
Gfx_SetSegment(8, Material_GetExtra(this->eyes, this->blink));
```

## Tips

- **Fewer stages are faster**, especially on the 3DS. Most surfaces need one
  or two.
- **Check on both platforms.** Use **Preview as Wii** in the editor, and test
  on the console when you can.
- **Transparent** surfaces cost more than Cutout or Opaque. Use them only where
  you need soft see-through.
