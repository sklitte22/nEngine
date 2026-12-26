#ifndef FOG_H
#define FOG_H

#include "types.h"
#include "gfx.h"

/* Distance fog on the world: linear from nearDist (no fog) to farDist (all fog
 * color), measured along the view direction. Set once a frame from the scene's
 * environment (environment.c); Mesh_Rendering turns it on for the world and
 * off for the sky and for everything drawn after (HUD, text).
 *   PC: the material shader. Wii: GX fog. 3DS: the fog unit and its table. */
void Fog_Set(u8 on, nColor color, f32 nearDist, f32 farDist);
/* the camera the fog is measured from: call each frame before Mesh_Rendering */
void Fog_SetCamera(Vec3f eye, Vec3f at, f32 camNear, f32 camFar);
/* on (as Fog_Set left it) or off, for the draws that follow */
void Fog_Enable(u8 on);

#endif
