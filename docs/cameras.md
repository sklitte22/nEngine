# Cameras

The camera modes are your game's code, not the engine's. Every new project
gets two in its `cameras/` folder, and you can change them or write your own:

| Mode | File | What it does |
|---|---|---|
| Follow Target | `cameras/follow_target.c` | Stays behind `cam->target` at a set distance and height, and looks at it |
| Fixed | `cameras/fixed.c` | Stays where the scene put it and looks where it was pointed |

The engine only calls the mode's function every frame. While a cutscene plays,
the cutscene moves the camera and no mode is called.

## In the editor

Select a camera in the scene. Its **Camera Mode** list shows the modes in
`tables/camera_table.h`.

- **Open Camera Code** opens the mode's function in VS Code.
- **New Camera...** asks for a name, for example `Orbit`. It writes
  `cameras/orbit.c` with an empty `Camera_Orbit` function, adds
  `DEFINE_CAMERA(CAMERA_ORBIT, Camera_Orbit)` to the table, gives the camera
  that mode and opens the code. The editor builds it in after its auto reload.

## Writing a mode

A mode is a function that sets where the camera is (`eye`), what it looks at
(`at`) and its field of view (`fov`):

```c
#include "camera.h"
#include "play.h"

/* Side Scroll: beside the target, always looking at it from the same side */
void Camera_SideScroll(PlayState* play, nCamera* cam)
{
    (void)play;
    if (cam->target == NULL)
        return;

    Vec3f pos = cam->target->world.pos;
    cam->at = (Vec3f){ pos.x, pos.y + 40.0f, pos.z };
    cam->eye = Vec3f_Lerp(cam->eye, (Vec3f){ pos.x, pos.y + 60.0f, pos.z - 300.0f }, 0.1f);
    cam->fov = 50.0f;
}
```

`cam->target` is the actor the camera watches. The player sets it in its Init:
`play->mainCam.target = &this->actor;`. Everything else is up to you: read the
stick for an orbit camera, keep a timer in a `static` variable, check the
floor with collision.

The function's line in `tables/camera_table.h`:

```c
DEFINE_CAMERA(CAMERA_FOLLOW_TARGET, Camera_FollowTarget)
DEFINE_CAMERA(CAMERA_FIXED, Camera_Fixed)
DEFINE_CAMERA(CAMERA_SIDE_SCROLL, Camera_SideScroll)
```

A scene stores a camera's mode as its line's number (the first line is 0).
**Add new modes at the end.** If you move lines around, scenes you saved
before get another mode. A number that is not in the table makes the camera
stand still.

## From code

```c
Camera_SetMode(play, CAMERA_FIXED);        // switch the main camera's mode
play->mainCam.target = &this->actor;       // what it watches
s16 yaw = Camera_GetYaw(play);             // where it looks, as an actor's rot.y
```

`Input_StickYaw(play) + Camera_GetYaw(play)` makes "up on the stick" mean
"away from the camera" ([actors.md](actors.md)).
