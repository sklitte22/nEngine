# API overview

The engine's headers are in `include/`. Your actors include `global.h`, which
brings in most of them. Four you include yourself when you use them:

```c
#include "wav.h"        // sounds
#include "music.h"      // music
#include "sequence.h"   // sequenced songs, track by track
#include "debug_draw.h" // debug lines and text
```

Each header starts with a comment that explains it, with examples. This page
shows where things are.

## Actors

| Header | What | Main functions |
|---|---|---|
| `actor.h` | The actor itself, the actor table, props, collision with the map | `Actor_Spawn`, `Actor_Find`, `Actor_Kill`, `Actor_Collision_Resolve`, `Actor_GetPropFloat/Int/Bool` |
| `actor_tools.h` | Easy moving, turning and directions | `Actor_Move_Forward`, `Actor_Move_Towards`, `Actor_Move_WithSpeed`, `Actor_Move_Jump`, `Actor_Rotate_LookAt`, `Actor_Rotate_Towards`, `Actor_Transform_Forward`, `Actor_Transform_DistanceTo` |
| `collider.h` | Actors hitting and pushing each other | `Actor_Collider_Init`, `Actor_Collider_Update`, `onCollision` |
| `object.h` | Drawing models, actor colours and materials ([materials.md](materials.md)) | `Object_DrawObjectFull`, `Object_Draw`, `Object_ReplaceTevStageColor`, `Object_FindMaterial` |
| `animation.h` | Skeletons and animations | `AnimPlayer_Init`, `AnimPlayer_Update`, `AnimPlayer_ChangeAnimation` |

See [actors.md](actors.md).

## Player input

| Header | What | Main functions |
|---|---|---|
| `input.h` | Actions from `tables/input_table.h` (Tools > Input) | `Input_Pressed`, `Input_Held`, `Input_Released` |
| `camera.h` | The main camera; its modes are the game's own code in `cameras/` ([cameras.md](cameras.md)) | `Camera_SetMode(play, CAMERA_FIXED)`, `Camera_GetYaw(play)`, `play->mainCam.target` |

## Screen

| Header | What | Main functions |
|---|---|---|
| `hud_tools.h` | Change the HUD by name | `HUD_Text_Set`, `HUD_Image_Set`, `HUD_Item_Show`, `HUD_Show`, `HUD_Open` |
| `message.h` | The text box (`assets/text/message_data.c`) | `Message_Open`, `Message_IsOpen` |
| `debug_draw.h` | Lines, shapes and text in the world (debug builds only) | `DebugDraw_Text`, `DebugDraw_Line`, `DebugDraw_Sphere`, `DebugDraw_Cylinder` |

See [hud.md](hud.md).

## Sound

| Header | What | Main functions |
|---|---|---|
| `wav.h` | Sounds by name from `tables/wav_table.h` (Tools > Wavs) | `Wav_Play(&pos, reverb, WAV_JUMP)`, `Wav_Stop`, `Wav_IsPlaying` |
| `music.h` | The game's music, recorded or sequenced (Tools > Music) | `Music_Play("file", fadeInMs)`, `Music_Stop(fadeOutMs)` |
| `sequence.h` | Sequenced songs on four players (Tools > Sound Editor) | `Audio_PlaySequence(player, "name")`, `Audio_SetChannelVolume`, `Audio_SetSequenceTempo`, `Seq_NoteOn` |

See [sound.md](sound.md).

## Scenes and the world

| Header | What | Main functions |
|---|---|---|
| `play.h` | The running game (`PlayState* play`), scene changes | `Play_SetTransition(play, SCENE_FOREST, entrance, TRANS_FADE_BLACK)`, `Play_CheckExit` |
| `environment.h` | Light, sky, fog, bloom and color grading per scene (envs) | `Env_Set`, `Env_FadeTo(play, env, seconds)`, `Env_Lerp` |
| `postfx.h` | Screen effects: bloom, color grading, grayscale, your own | `PostFx_Bloom`, `PostFx_ColorGrade(tint, contrast, saturation, brightness)`, `PostFx_Grayscale`, `PostFx_Set` |
| `cutscene.h` | Cutscenes made in the editor | `Cutscene_Play`, `Cutscene_IsPlaying`, `Cutscene_Skip` |
| `cs_func.h` | Your own functions that a cutscene can call | `CS_FUNC(name)` |

See [effects.md](effects.md) for envs and screen effects.

## Saving

| Header | What | Main functions |
|---|---|---|
| `save.h` | Save slots and event flags ("got the key") | `Save_Write(play, slot)`, `Save_Read(slot)`, `Save_Exists`, `Flags_GetEvent`, `Flags_SetEvent`, `Save_SetGameData` |

PC saves go into the project's `save/` folder, the Wii's into `sd:/apps/<game name>/save/` and the 3DS's into `sd:/3ds/<game name>/` (the name is `name` in the game's `project.json`).

## Maths

| Header | What |
|---|---|
| `n_math.h` | Vectors and steps: `Vec3f_Lerp`, `Math_Approach`, `Math_AngleFromXY` |
| `random.h` | `Random_Next`, `Random_ZeroOne` (0 to 1) |
| `types.h` | `u8 s16 f32 ...`, `Vec3f`, `Vec3s` |

## Angles

Rotations in the actor fields (`world.rot`, `shape.rot`) are `s16` binary
angles: `0x4000` is a quarter turn and `0x8000` a half turn. The `actor_tools.h`
functions take and give **degrees** instead. Facing yaw 0 is +Z, so forward is
`(sin y, 0, cos y)`.
