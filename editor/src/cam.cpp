#include <cstring>
#include "editor_selection.hpp"
#include "editor_inspector.hpp"
#include <cstdio>
#include "gfx.h"
#include "math.h"
#include "raymath.h"
#include "editor_cam.hpp"

#define this _this
extern "C"
{
#include "matrix.h"
#include "object.h"
#include "actor.h"
#include "play.h"
}
#undef this

Vector3 GetCameraRotation(Camera3D camera)
{
    Vector3 forward = Vector3Normalize(
        Vector3Subtract(camera.target, camera.position));

    float yaw = atan2f(forward.x, forward.z);
    float pitch = atan2f(
        forward.y,
        sqrtf(forward.x * forward.x + forward.z * forward.z));

    return (Vector3){
        -pitch * RAD2DEG,
        yaw * RAD2DEG,
        0.0f
    };
}
void Engine_CameraSpawn(Inspector* inspector)
{
    Vector3 pos = inspector->camera.position;
    Vector3 rot = inspector->viewSettings->camera.rot;

    int i = inspector->camCtx.camCount;
    Cam* cam = &inspector->camCtx.camera[i];

    cam->pos = pos;
    cam->rot = (Vector3){-rot.x, -rot.y, rot.z};

    inspector->camCtx.camCount++;

    Select_Register(inspector,
                    SELECTION_CAMERA,
                    i,
                    (Vector3*)&cam->pos,
                    (Vector3*)&cam->rot,
                    NULL,
                    10.0f,
                    &cam->selectedMode);
}
/* Removes camera `index` and shifts the ones after it down. Actors whose CamId
 * pointed past it follow; one that pointed at it gets -1. */
void Engine_CameraDelete(Inspector* inspector, int index)
{
    CameraCtx* ctx = &inspector->camCtx;
    if (index < 0 || index >= ctx->camCount)
        return;

    int after = ctx->camCount - index - 1;
    if (after > 0)
        memmove(&ctx->camera[index], &ctx->camera[index + 1], sizeof(ctx->camera[0]) * (size_t)after);
    ctx->camCount--;
    memset(&ctx->camera[ctx->camCount], 0, sizeof(ctx->camera[0]));

    for (int a = 0; a < inspector->actorInfo.count; a++)
    {
        int* camId = &inspector->actorInfo.actorSpawn[a].camId;
        if (*camId == index)
            *camId = -1;
        else if (*camId > index)
            (*camId)--;
    }
}
