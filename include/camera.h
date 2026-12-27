#ifndef CAMERA_H
#define CAMERA_H

#include "types.h"
#include "n_math.h"
#include "actor.h"

struct PlayState;



typedef enum nCameraMode
{
    CAMERA_MODE_NORMAL0,
    CAMERA_MODE_FIXED,
    CAMERA_MODE_FIXED_FOLLOW,
    CAMERA_MODE_FIXED_FOLLOW_CUSTOM,
    CAMERA_MODE_MAX
} nCameraMode;

static const char* const CameraModeString[] = {
    "Normal0",
    "Fixed",
    "Fixed Follow",
    "Fixed Follow Custom",
};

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

extern CameraFunc camFunc;

void Camera_First_Init(nCamera* this);
void Camera_Update(PlayState* play, nCamera* this);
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