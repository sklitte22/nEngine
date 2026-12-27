#ifndef CAMERA_H
#define CAMERA_H

#include "types.h"
#include "n_math.h"
#include "actor.h"

struct PlayState;



/* Camera modes are the game's code, not the engine's. The game lists them in
 * tables/camera_table.h, one line each, and writes each in cameras/:
 *
 *   DEFINE_CAMERA(CAMERA_FOLLOW_TARGET, Camera_FollowTarget) // cameras/follow_target.c
 *   DEFINE_CAMERA(CAMERA_FIXED,         Camera_Fixed)        // cameras/fixed.c
 *
 *   void Camera_FollowTarget(PlayState* play, nCamera* cam)
 *   {
 *       // every frame: set cam->eye, cam->at (and cam->fov) from cam->target
 *   }
 *
 * A scene's camera stores its mode as the line's number (the first line is 0),
 * so add new modes at the end. The editor's camera has the list, "Open Camera
 * Code" and "New Camera...". Code switches with Camera_SetMode(play, CAMERA_FIXED).
 * While a cutscene plays, it moves the camera and no mode is called. */
typedef enum nCameraMode
{
#define DEFINE_CAMERA(name, func) name,
#if __has_include("tables/camera_table.h")
#include "tables/camera_table.h"
#endif
#undef DEFINE_CAMERA
    CAMERA_MODE_COUNT
} nCameraMode;

typedef struct nCamera
{
    u8 id;
    Vec3f at;
    Vec3f up;
    Vec3f eye;
    struct PlayState* play;
    f32 near;
    f32 far;
    Actor* target;
    f32 fov;
    u8 mode;
} nCamera;

typedef void (*CameraFunc)(PlayState* play, nCamera* this);

void Camera_First_Init(nCamera* this);
void Camera_Update(PlayState* play, nCamera* this);
/* the main camera's mode (a CAMERA_* from tables/camera_table.h) */
void Camera_SetMode(PlayState* play, u8 mode);
int Camera_ModeCount(void);
const char* Camera_ModeName(int mode); // its function's name ("Camera_Fixed"), or NULL
s16 Camera_GetInputDirYaw(nCamera* camera);
/* the way play->mainCam looks, as an actor's rot.y: add it to Input_StickYaw so
 * that up on the stick is away from the camera */
s16 Camera_GetYaw(PlayState* play);
Vec3f Camera_GetForwardDegreeOffsetPos(Vec3f position, Vec3f rotation, f32 distance);
Vec3f Camera_GetForwardDegreeAngle(Vec3f rotation);
Vec3f Camera_GetRotationDegFromEyeAt(Vec3f eye, Vec3f at);
void Camera_Init(PlayState* play);
nCamera* Camera_GetActive(PlayState* play);

#endif