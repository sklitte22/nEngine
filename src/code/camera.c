#include "camera.h"
#include "global.h"
#include "play.h"

/* The game's camera modes (tables/camera_table.h, see camera.h); none = the
 * camera stays where the scene put it. */
#if __has_include("tables/camera_table.h")
#define DEFINE_CAMERA(name, func) void func(PlayState* play, nCamera* cam);
#include "tables/camera_table.h"
#undef DEFINE_CAMERA
#endif

typedef struct CameraEntry
{
    const char* name;
    CameraFunc func;
} CameraEntry;

static const CameraEntry sCameraModes[] = {
#if __has_include("tables/camera_table.h")
#define DEFINE_CAMERA(name, func) { #func, func },
#include "tables/camera_table.h"
#undef DEFINE_CAMERA
#endif
    { NULL, NULL },
};

int Camera_ModeCount(void)
{
    return CAMERA_MODE_COUNT;
}

const char* Camera_ModeName(int mode)
{
    return (mode >= 0 && mode < CAMERA_MODE_COUNT) ? sCameraModes[mode].name : NULL;
}

void Camera_SetMode(PlayState* play, u8 mode)
{
    play->mainCam.mode = mode;
}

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
static nCamera sDefaultCam = { .mode = 0, .at = { 0.0f, 0.0f, 1.0f } }; // the table's first mode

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

    if (cam->mode >= CAMERA_MODE_COUNT)
    {
        return; // not in the game's table (removed, or a scene from before): it stays where it is
    }
    sCameraModes[cam->mode].func(play, cam);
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
