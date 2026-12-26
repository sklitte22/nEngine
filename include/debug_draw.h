#ifndef DEBUG_DRAW_H
#define DEBUG_DRAW_H

#include "types.h"

/* Debug drawing in the world, from any code (an actor's Update or Draw):
 * lines, arrows, spheres, boxes, cylinders and text at a point in 3D.
 *
 *   DebugDraw_Sphere(this->actor.world.pos, 20.0f, DD_YELLOW);
 *   DebugDraw_Arrow(from, to, DD_RED);
 *   DebugDraw_Text(this->actor.world.pos, DD_WHITE, "hp %d", this->hp);
 *
 * What is asked for this frame is drawn once, on PC, Wii and 3DS alike, over
 * the world (also through walls) and under the HUD, then forgotten: ask again
 * every frame to keep it there. Debug builds only (in a release build every
 * call does nothing), and off together with the debug text (L+R+Down / F5).
 *
 * Colours: 0xRRGGBBAA, or one of the DD_ names below. */

#define DD_WHITE 0xFFFFFFFF
#define DD_BLACK 0x000000FF
#define DD_RED 0xFF4040FF
#define DD_GREEN 0x40FF60FF
#define DD_BLUE 0x4080FFFF
#define DD_YELLOW 0xFFE040FF
#define DD_ORANGE 0xFF9020FF
#define DD_CYAN 0x40F0F0FF
#define DD_MAGENTA 0xFF40FFFF
#define DD_GRAY 0xA0A0A0FF

void DebugDraw_Line(Vec3f a, Vec3f b, u32 color);
/* a line with a head at `to` */
void DebugDraw_Arrow(Vec3f from, Vec3f to, u32 color);
/* a small cross: a point you can see */
void DebugDraw_Point(Vec3f pos, f32 size, u32 color);
/* three circles (the sphere's outline seen from any side) */
void DebugDraw_Sphere(Vec3f center, f32 radius, u32 color);
void DebugDraw_Circle(Vec3f center, f32 radius, u32 color); // flat, on the ground (XZ)
/* the box between two corners (axis aligned) */
void DebugDraw_Box(Vec3f min, Vec3f max, u32 color);
/* standing on `base`, like an actor's collider (collider.h) */
void DebugDraw_Cylinder(Vec3f base, f32 radius, f32 height, u32 color);
/* the way a yaw (actor's shape.rot.y, 0x10000 = a full turn) points */
void DebugDraw_Facing(Vec3f pos, s16 yaw, f32 length, u32 color);
/* the world's X (red), Y (green) and Z (blue) at pos */
void DebugDraw_Axes(Vec3f pos, f32 length);
/* text centred on a point in the world */
void DebugDraw_Text(Vec3f pos, u32 color, const char* format, ...) __attribute__((format(printf, 3, 4)));

/* ---- engine side ---- */
struct nCamera;
/* Hud_Draw: this frame's lines and text, through the camera, then cleared */
void DebugDraw_Render(const struct nCamera* cam);
/* each platform: one line on the screen (pixels, like the HUD's), in 2D */
void Platform_DebugLine2D(f32 x0, f32 y0, f32 x1, f32 y1, f32 thick, u8 r, u8 g, u8 b, u8 a);

#endif
