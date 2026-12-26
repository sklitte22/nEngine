#include "debug_draw.h"
#include "camera.h"
#include "gfx.h"
#include "hud.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* debug_draw.h. Everything is kept as lines in the world; at the HUD's turn
 * each is put through the camera (clipped at its near plane) and drawn as a
 * line on the screen. The same on every platform: no 3D line drawing needed. */

#define DD_MAX_LINES 2048
#define DD_MAX_TEXT 48
#define DD_TEXT_LEN 48
#define DD_CIRCLE_SEGMENTS 16

typedef struct
{
    Vec3f a, b;
    u32 color;
} DDLine;

typedef struct
{
    Vec3f pos;
    u32 color;
    char text[DD_TEXT_LEN];
} DDText;

#ifdef NE_DEBUG
static DDLine sLines[DD_MAX_LINES];
static int sLineCount;
static DDText sTexts[DD_MAX_TEXT];
static int sTextCount;
#endif

void DebugDraw_Line(Vec3f a, Vec3f b, u32 color)
{
#ifdef NE_DEBUG
    if (sLineCount < DD_MAX_LINES)
    {
        sLines[sLineCount++] = (DDLine){ a, b, color };
    }
#else
    (void)a;
    (void)b;
    (void)color;
#endif
}

static Vec3f V(f32 x, f32 y, f32 z)
{
    return (Vec3f){ x, y, z };
}

void DebugDraw_Arrow(Vec3f from, Vec3f to, u32 color)
{
    DebugDraw_Line(from, to, color);

    f32 dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
    f32 len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 0.001f)
    {
        return;
    }
    dx /= len;
    dy /= len;
    dz /= len;

    // a side at right angles to the arrow: from the up axis, or X if it points up
    f32 sx = dz, sy = 0.0f, sz = -dx;
    f32 sl = sqrtf(sx * sx + sz * sz);
    if (sl < 0.001f)
    {
        sx = 1.0f;
        sz = 0.0f;
        sl = 1.0f;
    }
    sx /= sl;
    sz /= sl;

    f32 head = len * 0.2f;
    if (head > 20.0f)
    {
        head = 20.0f;
    }
    Vec3f back = V(to.x - dx * head, to.y - dy * head, to.z - dz * head);
    f32 w = head * 0.5f;
    DebugDraw_Line(to, V(back.x + sx * w, back.y + sy * w, back.z + sz * w), color);
    DebugDraw_Line(to, V(back.x - sx * w, back.y - sy * w, back.z - sz * w), color);
}

void DebugDraw_Point(Vec3f p, f32 size, u32 color)
{
    f32 h = size * 0.5f;
    DebugDraw_Line(V(p.x - h, p.y, p.z), V(p.x + h, p.y, p.z), color);
    DebugDraw_Line(V(p.x, p.y - h, p.z), V(p.x, p.y + h, p.z), color);
    DebugDraw_Line(V(p.x, p.y, p.z - h), V(p.x, p.y, p.z + h), color);
}

/* a circle in the plane of two axes (0 = X, 1 = Y, 2 = Z) */
static void DD_CircleAxes(Vec3f c, f32 r, int axisA, int axisB, u32 color)
{
    Vec3f prev = c;
    for (int i = 0; i <= DD_CIRCLE_SEGMENTS; i++)
    {
        f32 t = (f32)i / DD_CIRCLE_SEGMENTS * 6.2831853f;
        f32 o[3] = { 0.0f, 0.0f, 0.0f };
        o[axisA] = cosf(t) * r;
        o[axisB] = sinf(t) * r;
        Vec3f p = V(c.x + o[0], c.y + o[1], c.z + o[2]);
        if (i > 0)
        {
            DebugDraw_Line(prev, p, color);
        }
        prev = p;
    }
}

void DebugDraw_Sphere(Vec3f center, f32 radius, u32 color)
{
    DD_CircleAxes(center, radius, 0, 2, color);
    DD_CircleAxes(center, radius, 0, 1, color);
    DD_CircleAxes(center, radius, 1, 2, color);
}

void DebugDraw_Circle(Vec3f center, f32 radius, u32 color)
{
    DD_CircleAxes(center, radius, 0, 2, color);
}

void DebugDraw_Box(Vec3f mn, Vec3f mx, u32 color)
{
    Vec3f c[8];
    for (int i = 0; i < 8; i++)
    {
        c[i] = V((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z);
    }
    // the 12 edges: corners that differ in one bit
    for (int i = 0; i < 8; i++)
    {
        for (int bit = 1; bit < 8; bit <<= 1)
        {
            if (!(i & bit))
            {
                DebugDraw_Line(c[i], c[i | bit], color);
            }
        }
    }
}

void DebugDraw_Cylinder(Vec3f base, f32 radius, f32 height, u32 color)
{
    Vec3f top = V(base.x, base.y + height, base.z);
    DD_CircleAxes(base, radius, 0, 2, color);
    DD_CircleAxes(top, radius, 0, 2, color);
    for (int i = 0; i < 4; i++)
    {
        f32 t = (f32)i * 1.5707963f;
        f32 x = cosf(t) * radius, z = sinf(t) * radius;
        DebugDraw_Line(V(base.x + x, base.y, base.z + z), V(top.x + x, top.y, top.z + z), color);
    }
}

void DebugDraw_Facing(Vec3f pos, s16 yaw, f32 length, u32 color)
{
    f32 a = (f32)yaw * (6.2831853f / 65536.0f);
    DebugDraw_Arrow(pos, V(pos.x + sinf(a) * length, pos.y, pos.z + cosf(a) * length), color);
}

void DebugDraw_Axes(Vec3f p, f32 length)
{
    DebugDraw_Arrow(p, V(p.x + length, p.y, p.z), DD_RED);
    DebugDraw_Arrow(p, V(p.x, p.y + length, p.z), DD_GREEN);
    DebugDraw_Arrow(p, V(p.x, p.y, p.z + length), DD_BLUE);
}

void DebugDraw_Text(Vec3f pos, u32 color, const char* format, ...)
{
#ifdef NE_DEBUG
    if (sTextCount >= DD_MAX_TEXT)
    {
        return;
    }
    DDText* t = &sTexts[sTextCount++];
    t->pos = pos;
    t->color = color;
    va_list args;
    va_start(args, format);
    vsnprintf(t->text, sizeof(t->text), format, args);
    va_end(args);
#else
    (void)pos;
    (void)color;
    (void)format;
#endif
}

#ifdef NE_DEBUG
/* The camera as three axes, for putting points through it. */
typedef struct
{
    Vec3f eye, right, up, fwd;
    f32 near;
    f32 sx, sy; // 1 / (tan(fov/2) * aspect), 1 / tan(fov/2)
} DDView;

static Vec3f Sub(Vec3f a, Vec3f b)
{
    return V(a.x - b.x, a.y - b.y, a.z - b.z);
}

static f32 Dot(Vec3f a, Vec3f b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static Vec3f Cross(Vec3f a, Vec3f b)
{
    return V(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

static Vec3f Norm(Vec3f a)
{
    f32 l = sqrtf(Dot(a, a));
    return l > 0.00001f ? V(a.x / l, a.y / l, a.z / l) : V(0, 0, 0);
}

static bool DD_ViewFrom(const nCamera* cam, DDView* v)
{
    v->eye = cam->eye;
    v->fwd = Norm(Sub(cam->at, cam->eye));
    Vec3f up = Dot(cam->up, cam->up) > 0.0001f ? cam->up : V(0, 1, 0);
    v->right = Norm(Cross(v->fwd, up));
    if (Dot(v->fwd, v->fwd) < 0.5f || Dot(v->right, v->right) < 0.5f)
    {
        return false; // eye on at, or looking along up
    }
    v->up = Cross(v->right, v->fwd);
    // the same projection every platform makes from the camera (vertical fov)
    f32 fov = (cam->fov > 1.0f && cam->fov < 179.0f) ? cam->fov : 60.0f;
    f32 t = tanf(fov * 0.5f * (3.14159265f / 180.0f));
    f32 aspect = (f32)screenWidth / (f32)(screenHeight ? screenHeight : 1);
    v->sx = 1.0f / (t * aspect);
    v->sy = 1.0f / t;
    v->near = cam->near > 1.0f ? cam->near : 1.0f;
    return true;
}

/* camera space: x right, y up, z ahead */
static Vec3f DD_ToCamera(const DDView* v, Vec3f p)
{
    Vec3f d = Sub(p, v->eye);
    return V(Dot(d, v->right), Dot(d, v->up), Dot(d, v->fwd));
}

/* camera space -> screen pixels (the HUD's) */
static void DD_ToScreen(const DDView* v, Vec3f c, f32* x, f32* y)
{
    f32 nx = c.x * v->sx / c.z;
    f32 ny = c.y * v->sy / c.z;
    *x = (nx + 1.0f) * 0.5f * (f32)screenWidth;
    *y = (1.0f - ny) * 0.5f * (f32)screenHeight;
}
#endif

void DebugDraw_Render(const nCamera* cam)
{
#ifdef NE_DEBUG
    DDView v;
    if (cam != NULL && gDebugTextOn && DD_ViewFrom(cam, &v))
    {
        f32 thick = 1.5f * Hud_SizeScale();
        if (thick < 1.0f)
        {
            thick = 1.0f;
        }
        for (int i = 0; i < sLineCount; i++)
        {
            Vec3f a = DD_ToCamera(&v, sLines[i].a);
            Vec3f b = DD_ToCamera(&v, sLines[i].b);
            if (a.z < v.near && b.z < v.near)
            {
                continue; // all of it behind the camera
            }
            // cut off the part behind the near plane
            if (a.z < v.near || b.z < v.near)
            {
                f32 t = (v.near - a.z) / (b.z - a.z);
                Vec3f c = V(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, v.near);
                if (a.z < v.near)
                {
                    a = c;
                }
                else
                {
                    b = c;
                }
            }
            f32 x0, y0, x1, y1;
            DD_ToScreen(&v, a, &x0, &y0);
            DD_ToScreen(&v, b, &x1, &y1);
            u32 col = sLines[i].color;
            Platform_DebugLine2D(x0, y0, x1, y1, thick, (u8)(col >> 24), (u8)(col >> 16), (u8)(col >> 8), (u8)col);
        }

        for (int i = 0; i < sTextCount; i++)
        {
            Vec3f c = DD_ToCamera(&v, sTexts[i].pos);
            if (c.z < v.near)
            {
                continue;
            }
            f32 x, y;
            DD_ToScreen(&v, c, &x, &y);
            // Debug_Text's cells are 10 HUD units, a letter 1.6 cells wide
            f32 cx = x * HUD_VIRTUAL_W / (f32)screenWidth / 10.0f;
            f32 cy = y * HUD_VIRTUAL_H / (f32)screenHeight / 10.0f;
            cx -= (f32)strlen(sTexts[i].text) * 0.8f;
            cy -= 0.8f;
            u32 col = sTexts[i].color;
            Debug_Text(cx, cy, (u8)(col >> 24), (u8)(col >> 16), (u8)(col >> 8), "%s", sTexts[i].text);
        }
    }
    sLineCount = 0;
    sTextCount = 0;
#else
    (void)cam;
#endif
}
