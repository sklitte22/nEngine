#include "collision.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "play.h"

#define COLLISION_SCALE 10.0f
#define COLLISION_NULL 0xFFFF

static u8 Collision_PointInTriangle3D(Vec3f p, const CollisionTriangle* tri);
static void Collision_BuildPolys(CollisionContext* ctx);

static f32 Collision_ToWorld(s32 value)
{
    return (f32)value / COLLISION_SCALE;
}

static s32 Collision_GetCellIndex(
    CollisionContext* ctx,
    s32 x,
    s32 y,
    s32 z)
{
    if (x < 0 || x >= ctx->subdivAmount.x ||
        y < 0 || y >= ctx->subdivAmount.y ||
        z < 0 || z >= ctx->subdivAmount.z)
    {
        return -1;
    }

    return x +
           y * ctx->subdivAmount.x +
           z * ctx->subdivAmount.x * ctx->subdivAmount.y;
}

static s32 Collision_WorldToCellX(
    CollisionContext* ctx,
    f32 x)
{
    return (s32)((x - ctx->minBounds.x) *
                 ctx->subdivLengthInv.x);
}

static s32 Collision_WorldToCellY(
    CollisionContext* ctx,
    f32 y)
{
    return (s32)((y - ctx->minBounds.y) *
                 ctx->subdivLengthInv.y);
}

static s32 Collision_WorldToCellZ(
    CollisionContext* ctx,
    f32 z)
{
    return (s32)((z - ctx->minBounds.z) *
                 ctx->subdivLengthInv.z);
}

static s32 Collision_ClampCellX(
    CollisionContext* ctx,
    s32 x)
{
    if (x < 0)
    {
        return 0;
    }

    if (x >= ctx->subdivAmount.x)
    {
        return ctx->subdivAmount.x - 1;
    }

    return x;
}

static s32 Collision_ClampCellY(
    CollisionContext* ctx,
    s32 y)
{
    if (y < 0)
    {
        return 0;
    }

    if (y >= ctx->subdivAmount.y)
    {
        return ctx->subdivAmount.y - 1;
    }

    return y;
}

static s32 Collision_ClampCellZ(
    CollisionContext* ctx,
    s32 z)
{
    if (z < 0)
    {
        return 0;
    }

    if (z >= ctx->subdivAmount.z)
    {
        return ctx->subdivAmount.z - 1;
    }

    return z;
}

static s32 Collision_GetCellCount(
    CollisionContext* ctx)
{
    return ctx->subdivAmount.x *
           ctx->subdivAmount.y *
           ctx->subdivAmount.z;
}

static Vec3f Collision_GetVertex(const int32_t p[3])
{
    Vec3f result;
    result.x = Collision_ToWorld(p[0]);
    result.y = Collision_ToWorld(p[1]);
    result.z = Collision_ToWorld(p[2]);
    return result;
}

static CollisionSurfaceType Collision_GetSurfaceType(
    const CollisionTriangle* tri)
{
    f32 ny = fabsf((f32)tri->normal[1]);
    if (ny > 500.0f)
    {
        if (tri->normal[1] > 0)
        {
            return COLLISION_SURFACE_FLOOR;
        }
        return COLLISION_SURFACE_CEILING;
    }
    return COLLISION_SURFACE_WALL;
}

static void Collision_GetTriangleBounds(
    const CollisionTriangle* tri,
    Vec3f* min,
    Vec3f* max)
{
    Vec3f a = Collision_GetVertex(tri->p0);
    Vec3f b = Collision_GetVertex(tri->p1);
    Vec3f c = Collision_GetVertex(tri->p2);

    min->x = fminf(a.x, fminf(b.x, c.x));
    min->y = fminf(a.y, fminf(b.y, c.y));
    min->z = fminf(a.z, fminf(b.z, c.z));

    max->x = fmaxf(a.x, fmaxf(b.x, c.x));
    max->y = fmaxf(a.y, fmaxf(b.y, c.y));
    max->z = fmaxf(a.z, fmaxf(b.z, c.z));
}

static u16 Collision_AllocNode(
    CollisionContext* ctx,
    u16 polyId)
{
    if (ctx->nodeCount >= ctx->nodeMax)
    {
        Debug_Log("ADVARSEL: NodeMax reached! increase multiply in Collision_Init.");
        return COLLISION_NULL;
    }

    u16 index = ctx->nodeCount++;

    ctx->nodes[index].polyId = polyId;
    ctx->nodes[index].next = COLLISION_NULL;

    return index;
}

static void Collision_AddTriangleToCell(
    CollisionContext* ctx,
    s32 cellIndex,
    u16 polyId,
    CollisionSurfaceType type)
{
    CollisionCell* cell =
        &ctx->lookupTbl[cellIndex];

    u16* head;

    switch (type)
    {
        case COLLISION_SURFACE_FLOOR:
            head = &cell->floorHead;
            break;

        case COLLISION_SURFACE_WALL:
            head = &cell->wallHead;
            break;

        case COLLISION_SURFACE_CEILING:
            head = &cell->ceilingHead;
            break;

        default:
            return;
    }

    u16 nodeIndex =
        Collision_AllocNode(ctx, polyId);

    if (nodeIndex == COLLISION_NULL)
    {
        return;
    }

    ctx->nodes[nodeIndex].next = *head;

    *head = nodeIndex;
}

static void Collision_BuildLookup(CollisionContext* ctx)
{
    const CollisionHeader* col = ctx->colHeader;

    // pass 1: count the nodes needed
    s32 requiredNodes = 0;

    for (s32 i = 0; i < col->triangleCount; i++)
    {
        Vec3f min, max;
        Collision_GetTriangleBounds(&col->triangles[i], &min, &max);

        s32 minX = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, min.x));
        s32 maxX = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, max.x));
        s32 minY = Collision_ClampCellY(ctx, Collision_WorldToCellY(ctx, min.y));
        s32 maxY = Collision_ClampCellY(ctx, Collision_WorldToCellY(ctx, max.y));
        s32 minZ = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, min.z));
        s32 maxZ = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, max.z));

        for (s32 z = minZ; z <= maxZ; z++)
        {
            for (s32 y = minY; y <= maxY; y++)
            {
                for (s32 x = minX; x <= maxX; x++)
                {
                    if (Collision_GetCellIndex(ctx, x, y, z) >= 0)
                    {
                        requiredNodes++;
                    }
                }
            }
        }
    }

    // allocate exactly that many
    ctx->nodeMax = requiredNodes > 0 ? requiredNodes : 1;
    ctx->nodes = malloc(sizeof(CollisionNode) * ctx->nodeMax);
    ctx->nodeCount = 0;

    // pass 2: fill the cells with triangles
    for (s32 i = 0; i < col->triangleCount; i++)
    {
        const CollisionTriangle* tri = &col->triangles[i];

        Vec3f min;
        Vec3f max;

        Collision_GetTriangleBounds(
            tri,
            &min,
            &max);

        s32 minX =
            Collision_ClampCellX(
                ctx,
                Collision_WorldToCellX(
                    ctx,
                    min.x));

        s32 maxX =
            Collision_ClampCellX(
                ctx,
                Collision_WorldToCellX(
                    ctx,
                    max.x));

        s32 minY =
            Collision_ClampCellY(
                ctx,
                Collision_WorldToCellY(
                    ctx,
                    min.y));

        s32 maxY =
            Collision_ClampCellY(
                ctx,
                Collision_WorldToCellY(
                    ctx,
                    max.y));

        s32 minZ =
            Collision_ClampCellZ(
                ctx,
                Collision_WorldToCellZ(
                    ctx,
                    min.z));

        s32 maxZ =
            Collision_ClampCellZ(
                ctx,
                Collision_WorldToCellZ(
                    ctx,
                    max.z));

        CollisionSurfaceType type =
            Collision_GetSurfaceType(tri);

        for (s32 z = minZ; z <= maxZ; z++)
        {
            for (s32 y = minY; y <= maxY; y++)
            {
                for (s32 x = minX; x <= maxX; x++)
                {
                    s32 cellIndex =
                        Collision_GetCellIndex(
                            ctx,
                            x,
                            y,
                            z);

                    if (cellIndex >= 0)
                    {
                        Collision_AddTriangleToCell(
                            ctx,
                            cellIndex,
                            (u16)i,
                            type);
                    }
                }
            }
        }
    }
}


/* ---- queries: floors, walls, ceilings, lines of sight ---------------------- */

static void Collision_BuildPolys(CollisionContext* ctx)
{
    const CollisionHeader* col = ctx->colHeader;
    ctx->polys = malloc(sizeof(CollisionPoly) * col->triangleCount);

    for (s32 i = 0; i < col->triangleCount; i++)
    {
        const CollisionTriangle* tri = &col->triangles[i];
        CollisionPoly* poly = &ctx->polys[i];
        Vec3f a = Collision_GetVertex(tri->p0);
        Vec3f b = Collision_GetVertex(tri->p1);
        Vec3f c = Collision_GetVertex(tri->p2);
        f32 ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
        f32 vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
        f32 nx = uy * vz - uz * vy;
        f32 ny = uz * vx - ux * vz;
        f32 nz = ux * vy - uy * vx;
        f32 len = sqrtf(nx * nx + ny * ny + nz * nz);

        if (len < 0.000001f)
        {
            // Broken triangle: use the stored normal.
            nx = (f32)tri->normal[0];
            ny = (f32)tri->normal[1];
            nz = (f32)tri->normal[2];
            len = sqrtf(nx * nx + ny * ny + nz * nz);
            if (len < 0.000001f)
            {
                nx = 0.0f;
                ny = 1.0f;
                nz = 0.0f;
                len = 1.0f;
            }
        }
        else if (nx * tri->normal[0] + ny * tri->normal[1] + nz * tri->normal[2] < 0.0f)
        {
            // Face the way the exported normal does.
            nx = -nx;
            ny = -ny;
            nz = -nz;
        }
        nx /= len;
        ny /= len;
        nz /= len;

        poly->nx = nx;
        poly->ny = ny;
        poly->nz = nz;
        poly->normal.x = (s16)(nx * 32767.0f);
        poly->normal.y = (s16)(ny * 32767.0f);
        poly->normal.z = (s16)(nz * 32767.0f);
        poly->dist = -(nx * a.x + ny * a.y + nz * a.z);
        poly->v[0] = a;
        poly->v[1] = b;
        poly->v[2] = c;
        poly->type = (ny > 0.5f) ? COLLISION_SURFACE_FLOOR
                     : (ny < -0.8f) ? COLLISION_SURFACE_CEILING
                                    : COLLISION_SURFACE_WALL;
    }
}

CollisionPoly* Collision_GetPoly(CollisionContext* ctx, const CollisionTriangle* tri)
{
    if (tri == NULL || ctx->polys == NULL)
    {
        return NULL;
    }
    return &ctx->polys[tri - ctx->colHeader->triangles];
}

/* Calls func for every triangle in the cells the box touches (a triangle in
 * several cells comes more than once). Stops when func returns true. */
typedef u8 (*CollisionPolyFunc)(CollisionContext* ctx, CollisionPoly* poly, void* arg);

static void Collision_ForEachInBox(CollisionContext* ctx, Vec3f min, Vec3f max, CollisionPolyFunc func, void* arg)
{
    if (ctx->colHeader == NULL || ctx->lookupTbl == NULL || ctx->polys == NULL)
    {
        return;
    }

    s32 x0 = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, min.x));
    s32 x1 = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, max.x));
    s32 y0 = Collision_ClampCellY(ctx, Collision_WorldToCellY(ctx, min.y));
    s32 y1 = Collision_ClampCellY(ctx, Collision_WorldToCellY(ctx, max.y));
    s32 z0 = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, min.z));
    s32 z1 = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, max.z));

    for (s32 z = z0; z <= z1; z++)
    {
        for (s32 y = y0; y <= y1; y++)
        {
            for (s32 x = x0; x <= x1; x++)
            {
                s32 cellIndex = Collision_GetCellIndex(ctx, x, y, z);
                if (cellIndex < 0)
                {
                    continue;
                }
                CollisionCell* cell = &ctx->lookupTbl[cellIndex];
                u16 heads[3] = { cell->floorHead, cell->wallHead, cell->ceilingHead };

                for (s32 h = 0; h < 3; h++)
                {
                    for (u16 n = heads[h]; n != COLLISION_NULL; n = ctx->nodes[n].next)
                    {
                        if (func(ctx, &ctx->polys[ctx->nodes[n].polyId], arg))
                        {
                            return;
                        }
                    }
                }
            }
        }
    }
}

/* (x, z) inside the triangle seen from above, with a small margin. */
static u8 Collision_PolyContainsXZ(const CollisionPoly* poly, f32 x, f32 z)
{
    const Vec3f* a = &poly->v[0];
    const Vec3f* b = &poly->v[1];
    const Vec3f* c = &poly->v[2];
    f32 ab = (b->x - a->x) * (z - a->z) - (b->z - a->z) * (x - a->x);
    f32 bc = (c->x - b->x) * (z - b->z) - (c->z - b->z) * (x - b->x);
    f32 ca = (a->x - c->x) * (z - c->z) - (a->z - c->z) * (x - c->x);
    const f32 e = 0.01f;
    return (ab >= -e && bc >= -e && ca >= -e) || (ab <= e && bc <= e && ca <= e);
}

typedef struct
{
    Vec3f pos;
    f32 bestY;
    CollisionPoly* best;
    u8 wantType;
} CollisionVertQuery;

static u8 Collision_FloorFunc(CollisionContext* ctx, CollisionPoly* poly, void* arg)
{
    CollisionVertQuery* q = arg;
    if (poly->type != COLLISION_SURFACE_FLOOR || !Collision_PolyContainsXZ(poly, q->pos.x, q->pos.z))
    {
        return false;
    }
    f32 y = -(poly->nx * q->pos.x + poly->nz * q->pos.z + poly->dist) / poly->ny;
    if (y <= q->pos.y + 0.01f && y > q->bestY)
    {
        q->bestY = y;
        q->best = poly;
    }
    return false;
}

f32 Collision_RaycastFloor(CollisionContext* ctx, CollisionPoly** outPoly, const Vec3f* pos)
{
    CollisionVertQuery q = { *pos, BGCHECK_Y_MIN, NULL, 0 };
    Vec3f min = { pos->x, ctx->minBounds.y, pos->z };
    Vec3f max = { pos->x, pos->y, pos->z };

    Collision_ForEachInBox(ctx, min, max, Collision_FloorFunc, &q);
    if (outPoly != NULL)
    {
        *outPoly = q.best;
    }
    return q.bestY;
}

static u8 Collision_CeilingFunc(CollisionContext* ctx, CollisionPoly* poly, void* arg)
{
    CollisionVertQuery* q = arg;
    if (poly->type != COLLISION_SURFACE_CEILING || !Collision_PolyContainsXZ(poly, q->pos.x, q->pos.z))
    {
        return false;
    }
    f32 y = -(poly->nx * q->pos.x + poly->nz * q->pos.z + poly->dist) / poly->ny;
    if (y >= q->pos.y && y < q->bestY)
    {
        q->bestY = y;
        q->best = poly;
    }
    return false;
}

u8 Collision_CheckCeiling(CollisionContext* ctx, f32* outY, const Vec3f* pos, f32 checkHeight, CollisionPoly** outPoly)
{
    CollisionVertQuery q = { *pos, pos->y + checkHeight, NULL, 0 };
    Vec3f max = { pos->x, pos->y + checkHeight, pos->z };

    *outY = pos->y;
    if (outPoly != NULL)
    {
        *outPoly = NULL;
    }
    Collision_ForEachInBox(ctx, *pos, max, Collision_CeilingFunc, &q);
    if (q.best == NULL)
    {
        return false;
    }
    *outY = q.bestY - checkHeight;
    if (outPoly != NULL)
    {
        *outPoly = q.best;
    }
    return true;
}

typedef struct
{
    Vec3f a, b;
    f32 bestT;
    CollisionPoly* best;
    u8 types; // bit per CollisionSurfaceType
    u8 oneFace;
} CollisionLineQuery;

static u8 Collision_LineFunc(CollisionContext* ctx, CollisionPoly* poly, void* arg)
{
    CollisionLineQuery* q = arg;
    if (!(q->types & (1 << poly->type)))
    {
        return false;
    }
    f32 da = poly->nx * q->a.x + poly->ny * q->a.y + poly->nz * q->a.z + poly->dist;
    f32 db = poly->nx * q->b.x + poly->ny * q->b.y + poly->nz * q->b.z + poly->dist;
    if ((da > 0.0f) == (db > 0.0f) || da == db)
    {
        return false;
    }
    if (q->oneFace && da < 0.0f)
    {
        return false; // only hit from the front
    }
    f32 t = da / (da - db);
    if (t >= q->bestT)
    {
        return false;
    }
    Vec3f p = { q->a.x + (q->b.x - q->a.x) * t, q->a.y + (q->b.y - q->a.y) * t, q->a.z + (q->b.z - q->a.z) * t };

    // Inside the triangle: same side of all three edges, measured along the normal.
    for (s32 i = 0; i < 3; i++)
    {
        const Vec3f* e0 = &poly->v[i];
        const Vec3f* e1 = &poly->v[(i + 1) % 3];
        f32 ex = e1->x - e0->x, ey = e1->y - e0->y, ez = e1->z - e0->z;
        f32 px = p.x - e0->x, py = p.y - e0->y, pz = p.z - e0->z;
        f32 cx = ey * pz - ez * py;
        f32 cy = ez * px - ex * pz;
        f32 cz = ex * py - ey * px;
        if (cx * poly->nx + cy * poly->ny + cz * poly->nz < -0.01f)
        {
            return false;
        }
    }
    q->bestT = t;
    q->best = poly;
    return false;
}

u8 Collision_LineTest(CollisionContext* ctx, const Vec3f* a, const Vec3f* b, Vec3f* result, CollisionPoly** outPoly,
                      u8 checkWall, u8 checkFloor, u8 checkCeil, u8 checkOneFace)
{
    CollisionLineQuery q;
    q.a = *a;
    q.b = *b;
    q.bestT = 2.0f;
    q.best = NULL;
    q.types = (checkFloor ? (1 << COLLISION_SURFACE_FLOOR) : 0) | (checkWall ? (1 << COLLISION_SURFACE_WALL) : 0) |
              (checkCeil ? (1 << COLLISION_SURFACE_CEILING) : 0);
    q.oneFace = checkOneFace;

    Vec3f min = { fminf(a->x, b->x), fminf(a->y, b->y), fminf(a->z, b->z) };
    Vec3f max = { fmaxf(a->x, b->x), fmaxf(a->y, b->y), fmaxf(a->z, b->z) };
    Collision_ForEachInBox(ctx, min, max, Collision_LineFunc, &q);

    if (q.best == NULL)
    {
        if (result != NULL)
        {
            *result = *b;
        }
        return false;
    }
    if (result != NULL)
    {
        result->x = a->x + (b->x - a->x) * q.bestT;
        result->y = a->y + (b->y - a->y) * q.bestT;
        result->z = a->z + (b->z - a->z) * q.bestT;
    }
    if (outPoly != NULL)
    {
        *outPoly = q.best;
    }
    return true;
}

u8 Collision_SphVsWall(CollisionContext* ctx, Vec3f* result, const Vec3f* pos, const Vec3f* prevPos, f32 radius,
                       CollisionPoly** outPoly, f32 checkHeight)
{
    // Collision_ResolveWallsFrom tests the body from COLLISION_STEP_HEIGHT
    // above the feet: shift it so that one height is checkHeight.
    f32 shift = checkHeight - COLLISION_STEP_HEIGHT;
    Vec3f p = { pos->x, pos->y + shift, pos->z };
    Vec3f pp = { prevPos->x, prevPos->y + shift, prevPos->z };
    CollisionTriangle* tri = Collision_ResolveWallsFrom(ctx, &p, &pp, radius, COLLISION_STEP_HEIGHT + 0.01f);

    result->x = p.x;
    result->y = pos->y;
    result->z = p.z;
    if (tri == NULL)
    {
        return false;
    }
    if (outPoly != NULL)
    {
        *outPoly = Collision_GetPoly(ctx, tri);
    }
    return true;
}

void Collision_Destroy(CollisionContext* ctx)
{
    if (ctx == NULL)
    {
        return;
    }
    free(ctx->lookupTbl);
    free(ctx->nodes);
    free(ctx->polys);
    memset(ctx, 0, sizeof(*ctx)); // the header points into the scene's map: gone with it
}

void Collision_Init(struct PlayState* play)
{
    if (play == NULL)
    {
        return;
    }

    CollisionContext* ctx = &play->colCtx;
    const CollisionHeader* col = ctx->colHeader;

    if (col == NULL ||
        col->triangles == NULL ||
        col->triangleCount <= 0)
    {
        return;
    }

    // the bounds from the triangles
    Vec3f minB = { 1000000.0f, 1000000.0f, 1000000.0f };
    Vec3f maxB = { -1000000.0f, -1000000.0f, -1000000.0f };

    for (s32 i = 0; i < col->triangleCount; i++)
    {
        Vec3f tMin, tMax;
        Collision_GetTriangleBounds(&col->triangles[i], &tMin, &tMax);

        minB.x = fminf(minB.x, tMin.x);
        minB.y = fminf(minB.y, tMin.y);
        minB.z = fminf(minB.z, tMin.z);

        maxB.x = fmaxf(maxB.x, tMax.x);
        maxB.y = fmaxf(maxB.y, tMax.y);
        maxB.z = fmaxf(maxB.z, tMax.z);
    }

    // Litt padding
    minB.x -= 10.0f;
    minB.y -= 10.0f;
    minB.z -= 10.0f;
    maxB.x += 10.0f;
    maxB.y += 10.0f;
    maxB.z += 10.0f;

    ctx->minBounds = minB;
    ctx->maxBounds = maxB;

    ctx->subdivAmount.x = 16;
    ctx->subdivAmount.y = 4;
    ctx->subdivAmount.z = 16;

    f32 sizeX = fmaxf(1.0f, ctx->maxBounds.x - ctx->minBounds.x);
    f32 sizeY = fmaxf(1.0f, ctx->maxBounds.y - ctx->minBounds.y);
    f32 sizeZ = fmaxf(1.0f, ctx->maxBounds.z - ctx->minBounds.z);

    ctx->subdivLength.x = sizeX / (f32)ctx->subdivAmount.x;
    ctx->subdivLength.y = sizeY / (f32)ctx->subdivAmount.y;
    ctx->subdivLength.z = sizeZ / (f32)ctx->subdivAmount.z;

    ctx->subdivLengthInv.x = 1.0f / ctx->subdivLength.x;
    ctx->subdivLengthInv.y = 1.0f / ctx->subdivLength.y;
    ctx->subdivLengthInv.z = 1.0f / ctx->subdivLength.z;

    s32 cellCount = Collision_GetCellCount(ctx);

    ctx->lookupTbl = malloc(sizeof(CollisionCell) * cellCount);
    memset(ctx->lookupTbl, 0xFF, sizeof(CollisionCell) * cellCount);

    Collision_BuildLookup(ctx);
    Collision_BuildPolys(ctx);
}

static u8 Collision_PointInTriangleXZ(f32 x, f32 z, const CollisionTriangle* tri)
{
    f32 ax = Collision_ToWorld(tri->p0[0]);
    f32 az = Collision_ToWorld(tri->p0[2]);

    f32 bx = Collision_ToWorld(tri->p1[0]);
    f32 bz = Collision_ToWorld(tri->p1[2]);

    f32 cx = Collision_ToWorld(tri->p2[0]);
    f32 cz = Collision_ToWorld(tri->p2[2]);

    f32 ab =
        (bx - ax) * (z - az) -
        (bz - az) * (x - ax);

    f32 bc =
        (cx - bx) * (z - bz) -
        (cz - bz) * (x - bx);

    f32 ca =
        (ax - cx) * (z - cz) -
        (az - cz) * (x - cx);

    return (ab >= 0.0f &&
            bc >= 0.0f &&
            ca >= 0.0f) ||
           (ab <= 0.0f &&
            bc <= 0.0f &&
            ca <= 0.0f);
}

static f32 Collision_GetTriangleY(const CollisionTriangle* tri, f32 x, f32 z)
{
    Vec3f a = {
        Collision_ToWorld(tri->p0[0]),
        Collision_ToWorld(tri->p0[1]),
        Collision_ToWorld(tri->p0[2])
    };

    f32 nx = (f32)tri->normal[0];
    f32 ny = (f32)tri->normal[1];
    f32 nz = (f32)tri->normal[2];

    if (fabsf(ny) < 0.0001f)
    {
        return a.y;
    }

    /*
     * Normal does not need to be normalized here.
     * We only use the ratio nx/ny/nz.
     */
    return a.y -
           (nx * (x - a.x) +
            nz * (z - a.z)) /
               ny;
}

u8 tmptmptmp(CollisionContext* ctx, Vec3f pos, f32 radius, f32 length, f32* outGroundY)
{
    ctx->debugGroundTests++;
    const CollisionHeader* col = ctx->colHeader;

    if (col == NULL || col->triangles == NULL)
    {
        return false;
    }
    f32 bestY = -999999.0f;
    u8 found = false;
    // Test ALLE trekanter direkte (ignorer celler midlertidig for testing)
    for (s32 i = 0; i < col->triangleCount; i++)
    {
        const CollisionTriangle* tri = &col->triangles[i];
        if (Collision_PointInTriangleXZ(pos.x, pos.z, tri))
        {
            f32 yPos = Collision_GetTriangleY(tri, pos.x, pos.z);
            // below the position and within reach?
            if (yPos <= pos.y + radius && yPos >= pos.y - length)
            {
                if (!found || yPos > bestY)
                {
                    bestY = yPos;
                    found = true;
                }
            }
        }
    }
    if (found)
    {
        *outGroundY = bestY;
        return true;
    }
    return false;
}

u8 Collision_FindGround(CollisionContext* ctx, Vec3f pos, f32 radius, f32 length, f32* outGroundY)
{
    ctx->debugGroundTests++;
    const CollisionHeader* col = ctx->colHeader;

    if (col == NULL || col->triangles == NULL || ctx->lookupTbl == NULL)
    {
        return false;
    }

    f32 bestY = -999999.0f;
    u8 found = false;

    s32 centerX = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, pos.x));
    s32 centerZ = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, pos.z));

    for (s32 z = centerZ - 1; z <= centerZ + 1; z++)
    {
        if (z < 0 || z >= ctx->subdivAmount.z)
        {
            continue;
        }

        for (s32 x = centerX - 1; x <= centerX + 1; x++)
        {
            if (x < 0 || x >= ctx->subdivAmount.x)
            {
                continue;
            }

            for (s32 y = 0; y < ctx->subdivAmount.y; y++)
            {
                s32 cellIndex = Collision_GetCellIndex(ctx, x, y, z);
                if (cellIndex < 0)
                {
                    continue;
                }

                CollisionCell* cell = &ctx->lookupTbl[cellIndex];

                // floors and walls both (slopes often count as walls)
                u16 headTypes[2] = { cell->floorHead, cell->wallHead };

                for (int h = 0; h < 2; h++)
                {
                    u16 nodeIndex = headTypes[h];

                    while (nodeIndex != COLLISION_NULL)
                    {
                        CollisionNode* node = &ctx->nodes[nodeIndex];
                        CollisionTriangle* tri = &col->triangles[node->polyId];

                        if (Collision_PointInTriangleXZ(pos.x, pos.z, tri))
                        {
                            f32 yPos = Collision_GetTriangleY(tri, pos.x, pos.z);

                            if (yPos <= pos.y + radius && yPos >= pos.y - length)
                            {
                                if (!found || yPos > bestY)
                                {
                                    bestY = yPos;
                                    found = true;
                                }
                            }
                        }

                        nodeIndex = node->next;
                    }
                }
            }
        }
    }

    if (found)
    {
        *outGroundY = bestY;
        return true;
    }

    return false;
}

static u8 Collision_PointInTriangle3D(Vec3f p, const CollisionTriangle* tri)
{
    Vec3f a = {
        Collision_ToWorld(tri->p0[0]),
        Collision_ToWorld(tri->p0[1]),
        Collision_ToWorld(tri->p0[2])
    };

    Vec3f b = {
        Collision_ToWorld(tri->p1[0]),
        Collision_ToWorld(tri->p1[1]),
        Collision_ToWorld(tri->p1[2])
    };

    Vec3f c = {
        Collision_ToWorld(tri->p2[0]),
        Collision_ToWorld(tri->p2[1]),
        Collision_ToWorld(tri->p2[2])
    };

    Vec3f v0 = {
        b.x - a.x,
        b.y - a.y,
        b.z - a.z
    };

    Vec3f v1 = {
        c.x - a.x,
        c.y - a.y,
        c.z - a.z
    };

    Vec3f v2 = {
        p.x - a.x,
        p.y - a.y,
        p.z - a.z
    };

    f32 d00 =
        v0.x * v0.x +
        v0.y * v0.y +
        v0.z * v0.z;

    f32 d01 =
        v0.x * v1.x +
        v0.y * v1.y +
        v0.z * v1.z;

    f32 d11 =
        v1.x * v1.x +
        v1.y * v1.y +
        v1.z * v1.z;

    f32 d20 =
        v2.x * v0.x +
        v2.y * v0.y +
        v2.z * v0.z;

    f32 d21 =
        v2.x * v1.x +
        v2.y * v1.y +
        v2.z * v1.z;

    f32 denom =
        d00 * d11 -
        d01 * d01;

    if (fabsf(denom) < 0.000001f)
    {
        return false;
    }

    f32 v =
        (d11 * d20 -
         d01 * d21) /
        denom;

    f32 w =
        (d00 * d21 -
         d01 * d20) /
        denom;

    f32 u =
        1.0f - v - w;

    return u >= -0.001f &&
           v >= -0.001f &&
           w >= -0.001f;
}

/* Closest point on triangle abc to p (Ericson, Real-Time Collision Detection 5.1.5). */
static Vec3f Collision_ClosestPointOnTriangle(Vec3f p, Vec3f a, Vec3f b, Vec3f c)
{
    Vec3f ab = { b.x - a.x, b.y - a.y, b.z - a.z };
    Vec3f ac = { c.x - a.x, c.y - a.y, c.z - a.z };
    Vec3f ap = { p.x - a.x, p.y - a.y, p.z - a.z };
    f32 d1 = ab.x * ap.x + ab.y * ap.y + ab.z * ap.z;
    f32 d2 = ac.x * ap.x + ac.y * ap.y + ac.z * ap.z;
    if (d1 <= 0.0f && d2 <= 0.0f)
        return a;

    Vec3f bp = { p.x - b.x, p.y - b.y, p.z - b.z };
    f32 d3 = ab.x * bp.x + ab.y * bp.y + ab.z * bp.z;
    f32 d4 = ac.x * bp.x + ac.y * bp.y + ac.z * bp.z;
    if (d3 >= 0.0f && d4 <= d3)
        return b;

    f32 vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
    {
        f32 v = d1 / (d1 - d3);
        return (Vec3f){ a.x + ab.x * v, a.y + ab.y * v, a.z + ab.z * v };
    }

    Vec3f cp = { p.x - c.x, p.y - c.y, p.z - c.z };
    f32 d5 = ab.x * cp.x + ab.y * cp.y + ab.z * cp.z;
    f32 d6 = ac.x * cp.x + ac.y * cp.y + ac.z * cp.z;
    if (d6 >= 0.0f && d5 <= d6)
        return c;

    f32 vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
    {
        f32 w = d2 / (d2 - d6);
        return (Vec3f){ a.x + ac.x * w, a.y + ac.y * w, a.z + ac.z * w };
    }

    f32 va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f)
    {
        f32 w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return (Vec3f){ b.x + (c.x - b.x) * w, b.y + (c.y - b.y) * w, b.z + (c.z - b.z) * w };
    }

    f32 denom = 1.0f / (va + vb + vc);
    f32 v = vb * denom;
    f32 w = vc * denom;
    return (Vec3f){ a.x + ab.x * v + ac.x * w, a.y + ab.y * v + ac.y * w, a.z + ab.z * v + ac.z * w };
}

/* Wall triangle's unit normal; false for floors, ceilings and broken triangles. */
static u8 Collision_GetWallNormal(const CollisionTriangle* tri, f32* nx, f32* ny, f32* nz)
{
    f32 x = (f32)tri->normal[0];
    f32 y = (f32)tri->normal[1];
    f32 z = (f32)tri->normal[2];
    f32 len = sqrtf(x * x + y * y + z * z);
    if (len < 0.0001f)
        return false;
    x /= len;
    y /= len;
    z /= len;
    if (fabsf(y) > 0.5f || (x * x + z * z) < 0.0001f)
        return false;
    *nx = x;
    *ny = y;
    *nz = z;
    return true;
}

/* Heights (lo, mid, hi) of the part of the body beside the triangle; false if none. */
static u8 Collision_BodySamples(const Vec3f* a, const Vec3f* b, const Vec3f* c, f32 feetY, f32 height, f32 samples[3])
{
    f32 lo = fmaxf(feetY + COLLISION_STEP_HEIGHT, fminf(a->y, fminf(b->y, c->y)));
    f32 hi = fminf(feetY + height, fmaxf(a->y, fmaxf(b->y, c->y)));
    if (lo > hi)
        return false;
    samples[0] = lo;
    samples[1] = (lo + hi) * 0.5f;
    samples[2] = hi;
    return true;
}

/*
 * Swept part: if this frame's move (prevPos -> pos) went through a wall
 * triangle, stop the move just before the first one. Done once, on the real
 * move only, never on the pushes below (a push along one wall may cross the
 * plane of a neighbouring triangle without going through anything).
 */
static void Collision_StopAtFirstWall(CollisionContext* ctx, Vec3f* pos, const Vec3f* prevPos, f32 height)
{
    f32 moveX = pos->x - prevPos->x;
    f32 moveZ = pos->z - prevPos->z;
    if (moveX * moveX + moveZ * moveZ < 0.000001f)
        return;

    f32 bestT = 2.0f;
    f32 bestNx = 0.0f;
    f32 bestNz = 0.0f;
    f32 bestSide = 0.0f;

    s32 centerX = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, pos->x));
    s32 centerY = Collision_ClampCellY(ctx, Collision_WorldToCellY(ctx, pos->y + height * 0.5f));
    s32 centerZ = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, pos->z));

    for (s32 z = centerZ - 1; z <= centerZ + 1; z++)
    {
        if (z < 0 || z >= ctx->subdivAmount.z)
            continue;
        for (s32 y = centerY - 1; y <= centerY + 1; y++)
        {
            if (y < 0 || y >= ctx->subdivAmount.y)
                continue;
            for (s32 x = centerX - 1; x <= centerX + 1; x++)
            {
                if (x < 0 || x >= ctx->subdivAmount.x)
                    continue;
                s32 cellIndex = Collision_GetCellIndex(ctx, x, y, z);
                if (cellIndex < 0)
                    continue;

                for (u16 nodeIndex = ctx->lookupTbl[cellIndex].wallHead; nodeIndex != COLLISION_NULL;
                     nodeIndex = ctx->nodes[nodeIndex].next)
                {
                    CollisionTriangle* tri = &ctx->colHeader->triangles[ctx->nodes[nodeIndex].polyId];
                    f32 nx, ny, nz;
                    if (!Collision_GetWallNormal(tri, &nx, &ny, &nz))
                        continue;

                    Vec3f a = Collision_GetVertex(tri->p0);
                    Vec3f b = Collision_GetVertex(tri->p1);
                    Vec3f c = Collision_GetVertex(tri->p2);
                    f32 samples[3];
                    if (!Collision_BodySamples(&a, &b, &c, pos->y, height, samples))
                        continue;

                    for (s32 si = 0; si < 3; si++)
                    {
                        Vec3f p = { pos->x, samples[si], pos->z };
                        Vec3f q = { prevPos->x, samples[si] + (prevPos->y - pos->y), prevPos->z };
                        f32 dCur = (p.x - a.x) * nx + (p.y - a.y) * ny + (p.z - a.z) * nz;
                        f32 dPrev = (q.x - a.x) * nx + (q.y - a.y) * ny + (q.z - a.z) * nz;
                        if (fabsf(dPrev) < 0.001f || (dPrev > 0.0f) == (dCur > 0.0f))
                            continue;

                        f32 t = dPrev / (dPrev - dCur);
                        if (t >= bestT)
                            continue;
                        Vec3f hit = { q.x + (p.x - q.x) * t, q.y + (p.y - q.y) * t, q.z + (p.z - q.z) * t };
                        if (!Collision_PointInTriangle3D(hit, tri))
                            continue;

                        bestT = t;
                        bestNx = nx;
                        bestNz = nz;
                        bestSide = (dPrev > 0.0f) ? 1.0f : -1.0f;
                    }
                }
            }
        }
    }

    if (bestT <= 1.0f)
    {
        // Up to the wall, then a hair back to the side the body came from.
        // The overlap push afterwards moves it out to `radius`.
        pos->x = prevPos->x + moveX * bestT + bestNx * bestSide * 0.05f;
        pos->z = prevPos->z + moveZ * bestT + bestNz * bestSide * 0.05f;
    }
}

/*
 * Pushes a standing body (feet at pos, `height` tall, `radius` wide) out of the
 * walls. Only X/Z change; floors and ceilings are not walls here.
 *
 *  - The whole body is tested (from COLLISION_STEP_HEIGHT above the feet to the
 *    head), not one point, so low walls, crates and rails block too. Walls lower
 *    than the step height are stepped over (Collision_FindGround lifts the body).
 *  - The closest point on the triangle is used, so edges and outer corners block.
 *  - prevPos (where the body was before this frame's move, may be NULL): the body
 *    does not go through a wall, even when one frame's move is longer than
 *    the radius: the move stops at the first wall it would pass through.
 */
CollisionTriangle* Collision_ResolveWallsFrom(CollisionContext* ctx, Vec3f* pos, const Vec3f* prevPos, f32 radius, f32 height)
{
    CollisionTriangle* wallPoly = NULL;
    f32 bestPenetration = 0.0f;

    if (ctx == NULL || ctx->colHeader == NULL || ctx->lookupTbl == NULL)
    {
        return NULL;
    }

    if (prevPos != NULL)
    {
        Collision_StopAtFirstWall(ctx, pos, prevPos, height);
    }

    for (s32 pass = 0; pass < 4; pass++)
    {
        u8 hitSomething = false;

        // Faces first, then edges and corners. Two triangles side by side in
        // one plane share an inner edge; touching it must not push the body
        // sideways along the wall when the face next to it is what it hit.
        for (s32 edgeMode = 0; edgeMode < 2; edgeMode++)
        {
            s32 centerX = Collision_ClampCellX(ctx, Collision_WorldToCellX(ctx, pos->x));
            s32 centerY = Collision_ClampCellY(ctx, Collision_WorldToCellY(ctx, pos->y + height * 0.5f));
            s32 centerZ = Collision_ClampCellZ(ctx, Collision_WorldToCellZ(ctx, pos->z));

            for (s32 z = centerZ - 1; z <= centerZ + 1; z++)
            {
                if (z < 0 || z >= ctx->subdivAmount.z)
                    continue;

                for (s32 y = centerY - 1; y <= centerY + 1; y++)
                {
                    if (y < 0 || y >= ctx->subdivAmount.y)
                        continue;

                    for (s32 x = centerX - 1; x <= centerX + 1; x++)
                    {
                        if (x < 0 || x >= ctx->subdivAmount.x)
                            continue;

                        s32 cellIndex = Collision_GetCellIndex(ctx, x, y, z);
                        if (cellIndex < 0)
                            continue;

                        for (u16 nodeIndex = ctx->lookupTbl[cellIndex].wallHead; nodeIndex != COLLISION_NULL;
                             nodeIndex = ctx->nodes[nodeIndex].next)
                        {
                            CollisionTriangle* tri = &ctx->colHeader->triangles[ctx->nodes[nodeIndex].polyId];
                            f32 nx, ny, nz;
                            if (!Collision_GetWallNormal(tri, &nx, &ny, &nz))
                                continue;
                            f32 h2 = nx * nx + nz * nz; // how much a sideways move changes the plane distance

                            Vec3f a = Collision_GetVertex(tri->p0);
                            Vec3f b = Collision_GetVertex(tri->p1);
                            Vec3f c = Collision_GetVertex(tri->p2);

                            /* The part of the body that is beside this triangle. */
                            f32 samples[3];
                            if (!Collision_BodySamples(&a, &b, &c, pos->y, height, samples))
                                continue;

                            f32 bestPush = 0.0f; // deepest of the samples
                            f32 pushX = 0.0f;
                            f32 pushZ = 0.0f;

                            for (s32 si = 0; si < 3; si++)
                            {
                                Vec3f p = { pos->x, samples[si], pos->z };
                                f32 dCur = (p.x - a.x) * nx + (p.y - a.y) * ny + (p.z - a.z) * nz;
                                f32 side = (dCur >= 0.0f) ? 1.0f : -1.0f;
                                if (prevPos != NULL && fabsf(dCur) < 1.0f)
                                {
                                    // Right on the plane, where the sign means nothing:
                                    // keep to the side it came from.
                                    f32 qy = samples[si] + (prevPos->y - pos->y);
                                    f32 dPrev = (prevPos->x - a.x) * nx + (qy - a.y) * ny + (prevPos->z - a.z) * nz;
                                    if (fabsf(dPrev) > 0.001f)
                                        side = (dPrev > 0.0f) ? 1.0f : -1.0f;
                                }

                                Vec3f cp = Collision_ClosestPointOnTriangle(p, a, b, c);
                                f32 dx = p.x - cp.x;
                                f32 dy = p.y - cp.y;
                                f32 dz = p.z - cp.z;
                                f32 dist = sqrtf(dx * dx + dy * dy + dz * dz);
                                if (dist >= radius)
                                    continue;

                                f32 moveX, moveZ, amount;
                                u8 onFace = (dist - fabsf(dCur)) < 0.01f; // closest point inside the triangle
                                if (onFace == edgeMode)
                                    continue;
                                if (onFace)
                                {
                                    // Closest point inside the triangle: along the wall's normal.
                                    f32 k = (side * radius - dCur) / h2;
                                    moveX = nx * k;
                                    moveZ = nz * k;
                                    amount = fabsf(k);
                                }
                                else
                                {
                                    // Edge or corner: straight away from it, sideways.
                                    f32 hx = dx;
                                    f32 hz = dz;
                                    f32 hl = sqrtf(hx * hx + hz * hz);
                                    if (hl < 0.0001f)
                                    {
                                        hx = nx * side;
                                        hz = nz * side;
                                        hl = sqrtf(h2);
                                    }
                                    // Enough sideways move to get `radius` away (dy stays).
                                    f32 need = sqrtf(fmaxf(radius * radius - dy * dy, 0.0f)) - hl;
                                    if (need <= 0.0f)
                                        continue;
                                    moveX = hx / hl * need;
                                    moveZ = hz / hl * need;
                                    amount = need;
                                }

                                if (amount > bestPush)
                                {
                                    bestPush = amount;
                                    pushX = moveX;
                                    pushZ = moveZ;
                                }
                            }

                            if (bestPush > 0.001f)
                            {
                                pos->x += pushX;
                                pos->z += pushZ;
                                hitSomething = true;

                                if (bestPush > bestPenetration)
                                {
                                    bestPenetration = bestPush;
                                    wallPoly = tri;
                                }
                            }
                        }
                    }
                }
            }

        }

        // One push can move the body into another wall: check again.
        if (!hitSomething)
        {
            break;
        }
    }

    return wallPoly;
}

CollisionTriangle* Collision_ResolveWalls(CollisionContext* ctx, Vec3f* pos, f32 radius, f32 height)
{
    return Collision_ResolveWallsFrom(ctx, pos, NULL, radius, height);
}

f32 Collision_DistanceToWall(CollisionContext* ctx, CollisionTriangle* tri, Vec3f pos, Vec3f* outPoint)
{
    f32 nx = (f32)tri->normal[0];
    f32 ny = (f32)tri->normal[1];
    f32 nz = (f32)tri->normal[2];

    f32 length = sqrtf(
        nx * nx +
        ny * ny +
        nz * nz);

    if (length < 0.0001f)
    {
        return 0.0f;
    }

    nx /= length;
    ny /= length;
    nz /= length;

    Vec3f a = Collision_GetVertex(tri->p0);

    f32 dx = pos.x - a.x;
    f32 dy = pos.y - a.y;
    f32 dz = pos.z - a.z;

    f32 distance =
        dx * nx +
        dy * ny +
        dz * nz;

    /*
     * Closest point on the wall plane.
     */
    if (outPoint != NULL)
    {
        outPoint->x = pos.x - nx * distance;
        outPoint->y = pos.y - ny * distance;
        outPoint->z = pos.z - nz * distance;
    }

    return fabsf(distance);
}

#ifdef __PC__

void Debug_DrawRaycasts(PlayState* play)
{
    CollisionContext* ctx = &play->colCtx;

    for (u8 i = 0; i < ctx->activeDebugCount; i++)
    {
        CollisionDebugRay* debug = &ctx->debug[i];

        Vector3 start = {
            debug->start.x,
            debug->start.y,
            debug->start.z
        };

        Vector3 end = {
            debug->end.x,
            debug->end.y,
            debug->end.z
        };

        DrawLine3D(start, end, RED);

        if (debug->hitValid)
        {
            Vector3 hit = {
                debug->hit.x,
                debug->hit.y,
                debug->hit.z
            };

            DrawSphere(hit, 5.0f, GREEN);
        }
    }
}

#endif