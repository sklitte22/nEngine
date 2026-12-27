/* Follow Target: stays behind cam->target (the player sets itself as the
 * target in its Init: play->mainCam.target = &this->actor) at a set distance
 * and height, and looks at it. Change it as you like: it is your game's code. */
#include "camera.h"
#include "play.h"

// World units (a door is 100 high), for a character about 40 high
#define LOOK_HEIGHT 35.0f  // looks at this far above the target's feet
#define EYE_HEIGHT 60.0f   // the camera's height over the target's feet
#define DISTANCE 130.0f    // how far behind, along the ground
#define AT_SPEED 0.8f      // 0..1 a frame: how fast the look point follows
#define EYE_SPEED 0.1f     // 0..1 a frame: how fast the camera follows

void Camera_FollowTarget(PlayState* play, nCamera* cam)
{
    (void)play;
    if (cam->target == NULL)
    {
        return; // nothing to follow: it stays where the scene put it
    }

    cam->fov = 60.0f;

    Vec3f targetPos = cam->target->world.pos;
    Vec3f at = targetPos;
    at.y += LOOK_HEIGHT;
    cam->at = Vec3f_Lerp(cam->at, at, AT_SPEED);

    // keep the side the camera is on now, at DISTANCE from the target
    f32 dx = cam->eye.x - targetPos.x;
    f32 dz = cam->eye.z - targetPos.z;
    f32 dist = sqrtf(dx * dx + dz * dz);
    if (dist > 0.001f)
    {
        dx /= dist;
        dz /= dist;
    }
    else
    {
        dx = 0.0f;
        dz = -1.0f;
    }

    Vec3f eye = { targetPos.x + dx * DISTANCE, targetPos.y + EYE_HEIGHT, targetPos.z + dz * DISTANCE };
    cam->eye = Vec3f_Lerp(cam->eye, eye, EYE_SPEED);
}
