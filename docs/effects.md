# Look and screen effects

A scene's look comes from its **envs** (environments): the light, the sky, the
fog, the bloom and the color grading. On top of that, the game can put a
**screen effect** over the picture: the built-in grayscale or one of its own.

| Effect | Where it is set | Wii | 3DS | PC |
|---|---|---|---|---|
| Light (ambient, key, fill) | env | yes | yes | yes |
| Sky (top and horizon) | env | yes | yes | yes |
| Fog | env | GX fog | fog unit | shader |
| Bloom | env, or code | yes | yes | yes |
| Color grading | env, or code | yes | yes | yes |
| Grayscale | code, cutscenes | yes | yes | yes |
| Your own effect | code (`PostFx_Set`) | yes | yes | yes |

Everything here works the same on all three platforms. The Wii and the 3DS have
no programmable shaders, so every effect is made of TEV stages, the same steps
that materials use (see [Materials and TEV](materials.md)).

## Envs

Each scene header has 16 envs. Env 0 is meant for day and env 1 for night; the
rest are free, for example a cave, a storm or a boss room. Set them in the
editor: **Scene Header > env**. Each env has:

| Section | What it does |
|---|---|
| **Ambient, Key, Fill** | The light. The key light is the main one, the fill light a softer second one for the dark side. Each has a color, a direction (pitch and yaw in degrees) and a strength. |
| **Sky** | The sky dome: one color at the top, one at the horizon and below. |
| **Fog** | Fog over distance: a color, where it starts and where everything is fog (units from the camera). **= Horizon** copies the horizon color, so the fog melts into the sky. |
| **Bloom** | Bright areas glow (below). |
| **Color Grading** | A look for the whole picture (below). |

**Editor view** has switches to hide the sky, the fog, the bloom and the
grading while you work. They only change the editor view, not the game.

The engine never changes the env by itself: there is no clock and no day and
night. The game decides, from any actor or cutscene function:

```c
#include "environment.h"

Env_Set(play, 1);              // env 1 at once
Env_FadeTo(play, 2, 3.0f);     // to env 2 over three seconds
Env_Lerp(play, 0, 1, 0.25f);   // a quarter of the way from env 0 to env 1
Env_Get(play, 0)->fogFar = 3000.0f; // change an env while playing
```

A fade or a mix blends everything: colors, light directions, fog, bloom and
grading. When the bloom or the grading is off on one side, it fades in from
nothing (or out to nothing).

## Bloom

What is brighter than the **threshold** glows. The engine cuts out the bright
part at half size, makes it smaller and softer three times (1/4, 1/8 and 1/16
of the screen) and adds it back over the picture.

| Setting | Range | Meaning |
|---|---|---|
| Bloom Threshold | 0 to 1 | How bright a pixel must be to glow: 0 = everything, 1 = nothing. 0.6 is a good start. |
| Bloom Intensity | 0 to 2 | How strong the glow is: 1 = normal. |

Code can take over for a while (a flash, a magic spell) and then give the bloom
back to the env:

```c
#include "postfx.h"

PostFx_Bloom(0.3f, 2.0f); // this, whatever the env says
PostFx_BloomOff();        // none, whatever the env says
PostFx_BloomRelease();    // the env's again
```

Bloom costs a few small passes a frame on Wii and 3DS. Leave it off in scenes
that do not need it.

## Color grading

Color grading gives the whole picture a look: warmer, colder, harder, faded.

| Setting | Range | Meaning |
|---|---|---|
| Tint | a color | Multiplies every color. White = as it is. Light orange = warm, light blue = cold. |
| Contrast | 0 to 2 | 1 = as it is. Below 1 is flatter (towards mid gray), above 1 is harder. |
| Saturation | 0 to 2 | 1 = as it is. 0 = gray, 2 = twice the color. |
| Brightness | 0 to 2 | 1 = as it is. |

Some looks to start from:

| Look | Tint | Contrast | Saturation | Brightness |
|---|---|---|---|---|
| Warm sunset | 255, 225, 190 | 1.1 | 1.1 | 1.0 |
| Cold night | 190, 205, 255 | 1.05 | 0.7 | 0.9 |
| Old film | 255, 235, 205 | 0.85 | 0.5 | 1.05 |
| Strong colors | white | 1.15 | 1.4 | 1.0 |
| Underwater | 170, 225, 240 | 0.9 | 0.8 | 0.95 |

Code can take over in the same way as with bloom:

```c
PostFx_ColorGrade((nColor){ 255, 235, 205, 255 }, 0.85f, 0.5f, 1.05f); // old film
PostFx_ColorGradeOff();     // none, whatever the env says
PostFx_ColorGradeRelease(); // the env's again
```

The grading costs no extra pass: it is drawn as the picture goes to the screen,
in six TEV stages. Contrast, saturation and brightness together can multiply a
color by up to 4. Past that, all three colors are turned down alike, so the
tint keeps its hue.

The grayscale and your own effects (below) are drawn in the same pass, so the
grading is not drawn while one of them is on.

## Grayscale

```c
PostFx_Grayscale(1.0f); // all gray
PostFx_Grayscale(0.5f); // half the color gone
PostFx_Grayscale(0.0f); // off
```

Cutscenes have a **Grayscale** command that does the same over a number of
frames. It goes back to no grayscale when the cutscene ends.

## Your own effect

Any material can be a screen effect. Its TEV stages read the picture as
**texture 0**:

```c
PostFx_Set(&myMaterial); // the effect: texture 0 = the screen
PostFx_Off();            // back to nothing
```

On 3DS and PC the material's `stages` are used (up to 6). The Wii uses its
`wii` stages if the material has them, or else it translates the 3DS stages.
`src/code/postfx.c` builds the grayscale and the color grading this way. Read
it as an example of a full-screen material written in code.

An effect costs one copy of the screen and one full-screen quad a frame while
it is on, and nothing while it is off. Bloom works with or without your effect;
your effect is drawn first.

## Trails and other quads made by code

`effect_quads.h` draws colored, see-through quads in the world: a sword's trail,
a beam, a flash. Add them in an actor's Draw, every frame they show:

```c
#include "effect_quads.h"

Vec3f corners[4] = { tip, lastTip, lastBase, base }; // around the quad, in the world
nColor colors[4] = { white, faded, faded, white };   // one a corner, alpha too
EffectQuad_Add(corners, colors);
```

They are drawn after everything else in the world, from both sides, without light
or texture, at most 256 a frame.

## What the engine does not have

| Effect | Why not |
|---|---|
| SSAO (shadows in corners) | Needs a shader that reads the depth buffer many times per pixel. The Wii and the 3DS have fixed TEV stages, not shaders. |
| Depth of field (blur by distance) | Needs the depth buffer per pixel in the effect, which TEV stages cannot read. |
| Tonemapping (HDR) | The Wii and the 3DS draw in 8 bits per color, not HDR, so there is nothing to tone down. Color grading covers what it is used for in practice. |
| Anti-aliasing | There is no setting. The Wii smooths the picture a little when it copies it to the TV; the 3DS and PC do not. |

Fog, bloom and color grading give most of the "mood" these effects are used for
in bigger engines.
