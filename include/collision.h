#ifndef COLLISION_H
#define COLLISION_H

#include "types.h"
#include "n_math.h"

typedef struct PlayState PlayState;

typedef struct
{
    u8 type;
    u8 flags;
    u8 surface;
} CollisionSurface;

typedef struct
{
    u16 surfaceIndex;
    Vec3s a;
    Vec3s b;
    Vec3s c;
    Vec3s normal;
} CollisionTriangleOld;

#pragma pack(push, 1)
typedef struct
{
    uint16_t mat_idx;
    int32_t p0[3];
    int32_t p1[3];
    int32_t p2[3];
    int32_t normal[3];
} CollisionTriangleFile;
#pragma pack(pop)

typedef struct
{
    uint16_t mat_idx;
    int32_t p0[3];
    int32_t p1[3];
    int32_t p2[3];
    int32_t normal[3];
} CollisionTriangle;

typedef struct
{
    int triangleCount;
    int surfaceCount;
    CollisionTriangle* triangles;
    CollisionSurface* surfaces;
    Vec3s maxBounds;
    Vec3s minBounds;
} CollisionHeader;

typedef struct CollisionCell
{
    u16 floorHead;
    u16 wallHead;
    u16 ceilingHead;
} CollisionCell;

typedef struct CollisionNode
{
    u16 polyId;
    u16 next;
} CollisionNode;

typedef struct CollisionDebugRay
{
    Vec3f start;
    Vec3f end;
    Vec3f hit;
    u8 hitValid;
} CollisionDebugRay;

/* A collision triangle ready for queries: unit normal times 0x7FFF and the plane distance (normal . p + dist = 0, world units). */
typedef struct CollisionPoly
{
    Vec3s normal;
    f32 dist;
    f32 nx, ny, nz; // unit normal
    Vec3f v[3];     // corners, world units
    u8 type;        // CollisionSurfaceType: floor ny > 0.5, ceiling ny < -0.8, else wall
} CollisionPoly;

typedef struct CollisionContext
{
    const CollisionHeader* colHeader;
    CollisionPoly* polys; // one per triangle, same index
    Vec3f minBounds;
    Vec3f maxBounds;
    Vec3s subdivAmount;
    Vec3f subdivLength;
    Vec3f subdivLengthInv;
    CollisionCell* lookupTbl;
    CollisionNode* nodes;
    u16 nodeCount;
    u16 nodeMax;
    u8 debugGroundTests;
    CollisionDebugRay debug[32];
    u8 activeDebugCount;
} CollisionContext;

typedef enum CollisionSurfaceType
{
    COLLISION_SURFACE_FLOOR,
    COLLISION_SURFACE_WALL,
    COLLISION_SURFACE_CEILING
} CollisionSurfaceType;

#define COL_TRI(x, y, z) { x, y, z }
#define COL_NML(x, y, z) { x, y, z }

#define COLLISION_CHECK_RADIUS 500.0f

#define COLLISION_NORMAL_SCALE (1.0f / 1000.0f)

#define COLPOLY_GET_NORMAL(n) \
    ((f32)(n) * COLLISION_NORMAL_SCALE)

/* frees what Collision_Init made (cells, nodes, polys) and clears the context */
void Collision_Destroy(CollisionContext* ctx);
u8 Collision_FindGround(CollisionContext* ctx, Vec3f pos, f32 radius, f32 length, f32* outGroundY);
/* Walls lower than this (above the feet) are stepped over, not pushed against.
 * Keep it below the ground snap of Collision_FindGround (60 for the player). */
#define COLLISION_STEP_HEIGHT 26.8f // world units (a door is 100 high)

CollisionTriangle* Collision_ResolveWalls(CollisionContext* ctx, Vec3f* pos, f32 radius, f32 height);
/* The same, and keeps the body on the side of a wall it was on at prevPos (the
 * position before this frame's move), so a fast move cannot pass through. */
CollisionTriangle* Collision_ResolveWallsFrom(CollisionContext* ctx, Vec3f* pos, const Vec3f* prevPos, f32 radius, f32 height);
f32 Collision_DistanceToWall(CollisionContext* ctx, CollisionTriangle* tri, Vec3f pos, Vec3f* outPoint);
void Collision_Init(struct PlayState* play);

/* Queries: floors, walls, ceilings, lines of sight (collision.c). */
#define BGCHECK_Y_MIN -32000.0f
CollisionPoly* Collision_GetPoly(CollisionContext* ctx, const CollisionTriangle* tri);
/* Highest floor at or below pos->y under (x, z); BGCHECK_Y_MIN if none. */
f32 Collision_RaycastFloor(CollisionContext* ctx, CollisionPoly** outPoly, const Vec3f* pos);
/* Ceiling within checkHeight above pos: true, *outY = ceiling - checkHeight. */
u8 Collision_CheckCeiling(CollisionContext* ctx, f32* outY, const Vec3f* pos, f32 checkHeight, CollisionPoly** outPoly);
/* First triangle the segment a -> b passes through. */
u8 Collision_LineTest(CollisionContext* ctx, const Vec3f* a, const Vec3f* b, Vec3f* result, CollisionPoly** outPoly,
                      u8 checkWall, u8 checkFloor, u8 checkCeil, u8 checkOneFace);
/* A circle of `radius` at pos.y + checkHeight against the walls; true if one was hit. */
u8 Collision_SphVsWall(CollisionContext* ctx, Vec3f* result, const Vec3f* pos, const Vec3f* prevPos, f32 radius,
                       CollisionPoly** outPoly, f32 checkHeight);
#ifdef __PC__
void Debug_DrawRaycasts(PlayState* play);
#endif
void DrawCollisionTriangle3D(const CollisionHeader* header, u8 selected);

#endif