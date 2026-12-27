#include "camera.h"
#include "global.h"
#include "play.h"

CameraFunc camFunc;
void Camera_State_Normal0(PlayState* play, nCamera* this);
void Camera_State_Fixed(PlayState* play, nCamera* this);
void Camera_State_Fixed_Follow(PlayState* play, nCamera* this);
void Camera_State_Fixed_Follow_Custom(PlayState* play, nCamera* this);

CameraFunc sCameraFunctionsList[CAMERA_MODE_MAX] = {
    Camera_State_Normal0,             // CAMERA_MODE_NORMAL0
    Camera_State_Fixed,               // CAMERA_MODE_FIXED
    Camera_State_Fixed_Follow,        // CAMERA_MODE_FIXED_FOLLOW
    Camera_State_Fixed_Follow_Custom, // CAMERA_MODE_FIXED_FOLLOW_CUSTOM
};

#define DIST 1.5f
void Camera_First_Init(nCamera* this)
{
    this->up = (Vec3f){ 0.0f, 1.0f, 0.0f };

    this->near = 1.0f;
    this->far = 10000.0f;

    this->fov = 60.0f;
}

/* A scene with no cameras (or a camera id past its list) gets this: the normal
 * follow camera, from the origin. Never a read past the scene's camera list. */
nCamera* Camera_Get_SceneCam(PlayState* play, u8 camId);
static nCamera sDefaultCam = { .mode = CAMERA_MODE_NORMAL0, .at = { 0.0f, 0.0f, 1.0f } };

void Camera_Init(PlayState* play)
{
    play->mainCam = *Camera_Get_SceneCam(play, 0);

    Camera_First_Init(&play->mainCam);
}

nCamera* Camera_Get_SceneCam(PlayState* play, u8 camId)
{
    u8 header = play->sceneCtx.curHeader;
    if (loadedScene == NULL || header >= loadedScene->headerCount ||
        camId >= loadedScene->header[header].cameraCount)
    {
        return &sDefaultCam;
    }
    return &loadedScene->header[header].cameras[camId];
}

void Camera_Update(PlayState* play, nCamera* this)
{
    nCamera* cam = Camera_GetActive(play);

    cam->near = 1.0f;
    cam->far = 10000.0f;

    if (play->cutsceneCtx.state != CUTSCENE_STATE_NONE)
    {
        return;
    }

    if (cam->mode >= CAMERA_MODE_MAX)
    {
        cam->mode = CAMERA_MODE_NORMAL0; // a bad mode from the scene file: never call past the list
    }
    sCameraFunctionsList[cam->mode](play, cam);
}

s16 Camera_GetInputDirYaw(nCamera* camera)
{
    f32 dx = camera->at.x - camera->eye.x;
    f32 dz = camera->at.z - camera->eye.z;
    return Math_Atan2S_XY(dx, dz);
}

s16 Camera_GetYaw(PlayState* play)
{
    return Camera_GetInputDirYaw(&play->mainCam);
}

Vec3f Camera_GetForwardDegreeOffsetPos(Vec3f position, Vec3f rotation, f32 distance)
{
    f32 pitch = DEG2RAD * rotation.x;
    f32 yaw = DEG2RAD * rotation.y;

    Vec3f forward;

    forward.x = sinf(yaw) * cosf(pitch);
    forward.y = -sinf(pitch);
    forward.z = cosf(yaw) * cosf(pitch);

    Vec3f result = {
        position.x + forward.x * distance,
        position.y + forward.y * distance,
        position.z + forward.z * distance
    };

    return result;
}

Vec3f Camera_GetForwardDegreeAngle(Vec3f rotation)
{
    f32 pitch = DEG2RAD * rotation.x;
    f32 yaw = DEG2RAD * rotation.y;

    Vec3f forward;

    forward.x = sinf(yaw) * cosf(pitch);
    forward.y = -sinf(pitch);
    forward.z = cosf(yaw) * cosf(pitch);

    return forward;
}

Vec3f Camera_GetRotationDegFromEyeAt(Vec3f eye, Vec3f at)
{
    Vec3f dir = {
        at.x - eye.x,
        at.y - eye.y,
        at.z - eye.z
    };

    Vec3f rotation;

    rotation.x = atan2f(-dir.y, sqrtf(dir.x * dir.x + dir.z * dir.z)) * RAD2DEG;
    rotation.y = atan2f(dir.x, dir.z) * RAD2DEG;
    rotation.z = 0.0f;

    return rotation;
}

nCamera* Camera_GetActive(PlayState* play)
{
    return &play->mainCam;
}

//=============================================================================
// Camera Functions
//=============================================================================

void Camera_Function_UseCamPos(PlayState* play, nCamera* cam)
{
    cam->eye = Camera_Get_SceneCam(play, 0)->eye;
    cam->at = Camera_Get_SceneCam(play, 0)->at;
}

//=============================================================================
// Camera States
//=============================================================================

void Camera_State_Normal0(PlayState* play, nCamera* this)
{
    if (this->target == NULL)
    {
        return; // nothing to follow: the camera stays where the scene put it
    }

    this->fov = 60.0f;

    // World units (a door is 100 high), for a character 40 high: about 3x its
    // height away, looking at a point a bit below its head.
    f32 targetHeight = 35.0f;
    f32 cameraHeight = 60.0f;
    f32 idealXZDist = 130.0f;

    Vec3f targetPos = this->target->world.pos;
    // Vec3f targetPos = (Vec3f){0, 0, 0};

    Vec3f desiredAt = targetPos;
    desiredAt.y += targetHeight;
    this->at = Vec3f_Lerp(this->at, desiredAt, 0.8f);

    f32 dx = this->eye.x - targetPos.x;
    f32 dz = this->eye.z - targetPos.z;
    f32 xzDist = sqrtf(dx * dx + dz * dz);

    Vec3f xzDir;
    if (xzDist > 0.001f)
    {
        xzDir.x = dx / xzDist;
        xzDir.z = dz / xzDist;
    }
    else
    {
        xzDir.x = 0.0f;
        xzDir.z = -1.0f;
    }

    Vec3f desiredEye;
    desiredEye.x = targetPos.x + (xzDir.x * idealXZDist);
    desiredEye.z = targetPos.z + (xzDir.z * idealXZDist);
    desiredEye.y = targetPos.y + cameraHeight;

    this->eye = Vec3f_Lerp(this->eye, desiredEye, 0.1f);

    f32 dist = Math_Vec3_Distance(this->eye, targetPos);
}

void Camera_State_Fixed(PlayState* play, nCamera* this)
{
}
void Camera_State_Fixed_Follow(PlayState* play, nCamera* this)
{
    if (this->target == NULL)
    {
        return; // nothing to follow: the camera stays where the scene put it
    }

    this->fov = 60.0f;

    f32 targetHeight = 30.0f;
    f32 cameraHeight = 60.0f;
    f32 idealXZDist = 153.0f;

    Vec3f targetPos = this->target->world.pos;

    Vec3f desiredAt = targetPos;
    desiredAt.y += targetHeight;
    this->at = Vec3f_Lerp(this->at, desiredAt, 0.8f);
}
void Camera_State_Fixed_Follow_Custom(PlayState* play, nCamera* this)
{
}