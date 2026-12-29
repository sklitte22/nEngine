#include "collider.h"
#include "play.h"

#include <math.h>
#include <string.h>

void Actor_Collider_Init(ActorCollider* col, Actor* actor, f32 radius, f32 height, u8 flags)
{
    memset(col, 0, sizeof(*col));
    col->actor = actor;
    col->radius = radius;
    col->height = height;
    col->flags = flags;
    col->mass = 50;
    col->damage = 1;
}

void Actor_Collider_Update(PlayState* play, ActorCollider* col)
{
    ColliderContext* ctx = &play->colliders;
    Actor* a = col->actor;

    col->hurtBy = NULL;
    col->hurtDamage = 0;
    col->hitActor = NULL;
    col->pushed = (Vec3f){ 0.0f, 0.0f, 0.0f };

    if (a == NULL || a->killed || ctx->count >= MAX_COLLIDERS)
    {
        return;
    }
    // off last frame: what it touched then is forgotten (no EXIT for it)
    if (col->lastFrame + 1 != ctx->frame)
    {
        col->contactCount = 0;
    }
    for (int i = 0; i < ctx->count; i++)
    {
        if (ctx->list[i] == col)
        {
            return; // twice in one frame
        }
    }
    col->lastFrame = ctx->frame;

    f32 s = Math_SinAngle(a->shape.rot.y);
    f32 c = Math_CosAngle(a->shape.rot.y);
    col->pos.x = a->world.pos.x + col->offset.x * c + col->offset.z * s;
    col->pos.y = a->world.pos.y + col->offset.y;
    col->pos.z = a->world.pos.z - col->offset.x * s + col->offset.z * c;

    ctx->list[ctx->count++] = col;
}

void Collider_BeginFrame(PlayState* play)
{
    play->colliders.count = 0;
    play->colliders.frame++;
}

void Collider_Clear(PlayState* play)
{
    play->colliders.count = 0;
}

void Collider_ForgetActor(PlayState* play, Actor* actor)
{
    ColliderContext* ctx = &play->colliders;
    for (int i = 0; i < ctx->count;)
    {
        if (ctx->list[i]->actor == actor)
        {
            ctx->list[i] = ctx->list[--ctx->count];
            continue;
        }
        // others forget it too, so no event ever names a freed actor
        ActorCollider* c = ctx->list[i];
        for (int k = 0; k < c->contactCount;)
        {
            if (c->contacts[k].otherActor == actor)
            {
                c->contacts[k] = c->contacts[--c->contactCount];
                continue;
            }
            k++;
        }
        i++;
    }
}

/* ---- the check ------------------------------------------------------------ */

typedef struct
{
    ColliderContact items[COLLIDER_MAX_CONTACTS];
    u8 count;
    u8 damage[COLLIDER_MAX_CONTACTS]; // COLLISION_HURT
} ContactSet;

static ContactSet sNow[MAX_COLLIDERS];

static void AddContact(ContactSet* set, ActorCollider* other, u8 kind, u8 damage)
{
    if (set->count >= COLLIDER_MAX_CONTACTS)
    {
        return;
    }
    set->items[set->count] = (ColliderContact){ other, other->actor, kind };
    set->damage[set->count] = damage;
    set->count++;
}

/* Does a triangle touch an upright cylinder: the part of it between the
 * cylinder's bottom and top, seen from above, against the circle. */
static bool TriangleHitsCylinder(const Vec3f* t0, const Vec3f* t1, const Vec3f* t2, const ActorCollider* cyl)
{
    Vec3f poly[2][5]; // a triangle cut by two planes: at most 5 corners
    int n = 3, cur = 0;
    poly[0][0] = *t0;
    poly[0][1] = *t1;
    poly[0][2] = *t2;

    for (int side = 0; side < 2; side++)
    {
        const Vec3f* in = poly[cur];
        Vec3f* out = poly[cur ^ 1];
        f32 y = side == 0 ? cyl->pos.y : cyl->pos.y + cyl->height;
        f32 sign = side == 0 ? 1.0f : -1.0f;
        int m = 0;
        for (int i = 0; i < n; i++)
        {
            const Vec3f* p = &in[i];
            const Vec3f* q = &in[(i + 1) % n];
            f32 dp = (p->y - y) * sign;
            f32 dq = (q->y - y) * sign;
            if (dp >= 0.0f)
            {
                out[m++] = *p;
            }
            if ((dp >= 0.0f) != (dq >= 0.0f))
            {
                f32 k = dp / (dp - dq);
                out[m++] = (Vec3f){ p->x + (q->x - p->x) * k, y, p->z + (q->z - p->z) * k };
            }
        }
        n = m;
        cur ^= 1;
        if (n == 0)
        {
            return false;
        }
    }

    const Vec3f* c = poly[cur];
    bool left = false, right = false;
    f32 area = 0.0f;
    for (int i = 0; i < n; i++)
    {
        const Vec3f* p = &c[i];
        const Vec3f* q = &c[(i + 1) % n];
        f32 ex = q->x - p->x, ez = q->z - p->z;
        f32 px = cyl->pos.x - p->x, pz = cyl->pos.z - p->z;
        f32 len2 = ex * ex + ez * ez;
        f32 k = len2 > 0.0f ? (px * ex + pz * ez) / len2 : 0.0f;
        k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
        f32 dx = px - ex * k, dz = pz - ez * k;
        if (dx * dx + dz * dz < cyl->radius * cyl->radius)
        {
            return true;
        }
        f32 cross = ex * pz - ez * px;
        left |= cross > 0.0f;
        right |= cross < 0.0f;
        area += p->x * q->z - q->x * p->z;
    }
    return fabsf(area) > 0.001f && !(left && right); // the circle's middle is inside
}

static bool QuadsHitCylinder(const ActorCollider* at, const ActorCollider* cyl)
{
    for (int i = 0; i < at->quadCount; i++)
    {
        const Vec3f* q = at->quads[i];
        if (TriangleHitsCylinder(&q[0], &q[1], &q[2], cyl) || TriangleHitsCylinder(&q[0], &q[2], &q[3], cyl))
        {
            return true;
        }
    }
    return false;
}

static bool Overlap(const ActorCollider* a, const ActorCollider* b, f32* outDist, f32* outDx, f32* outDz)
{
    if (a->quadCount != 0 || b->quadCount != 0)
    {
        *outDist = *outDx = *outDz = 0.0f; // quads only hit, they do not push
        if (a->quadCount != 0 && b->quadCount != 0)
        {
            return false;
        }
        return a->quadCount != 0 ? QuadsHitCylinder(a, b) : QuadsHitCylinder(b, a);
    }
    if (a->pos.y >= b->pos.y + b->height || b->pos.y >= a->pos.y + a->height)
    {
        return false;
    }
    f32 dx = a->pos.x - b->pos.x;
    f32 dz = a->pos.z - b->pos.z;
    f32 dist = sqrtf(dx * dx + dz * dz);
    if (dist >= a->radius + b->radius)
    {
        return false;
    }
    *outDist = dist;
    *outDx = dx;
    *outDz = dz;
    return true;
}

/* Two solid colliders apart: the overlap is shared by mass; an immovable one does not move. */
static void Push(ActorCollider* a, ActorCollider* b, f32 dist, f32 dx, f32 dz)
{
    f32 overlap = a->radius + b->radius - dist;
    f32 nx = 0.0f, nz = 1.0f; // on top of each other: any way out
    if (dist > 0.001f)
    {
        nx = dx / dist;
        nz = dz / dist;
    }
    bool aFixed = a->mass == COLLIDER_MASS_IMMOVABLE;
    bool bFixed = b->mass == COLLIDER_MASS_IMMOVABLE;
    if (aFixed && bFixed)
    {
        return;
    }
    f32 ma = a->mass ? a->mass : 1;
    f32 mb = b->mass ? b->mass : 1;
    f32 shareA = aFixed ? 0.0f : bFixed ? 1.0f : mb / (ma + mb);
    f32 shareB = 1.0f - shareA;

    a->actor->world.pos.x += nx * overlap * shareA;
    a->actor->world.pos.z += nz * overlap * shareA;
    b->actor->world.pos.x -= nx * overlap * shareB;
    b->actor->world.pos.z -= nz * overlap * shareB;
    a->pushed.x += nx * overlap * shareA;
    a->pushed.z += nz * overlap * shareA;
    b->pushed.x -= nx * overlap * shareB;
    b->pushed.z -= nz * overlap * shareB;
    a->pos.x += nx * overlap * shareA;
    a->pos.z += nz * overlap * shareA;
    b->pos.x -= nx * overlap * shareB;
    b->pos.z -= nz * overlap * shareB;
}

static bool Hits(const ActorCollider* at, const ActorCollider* ac)
{
    return (at->flags & COLLIDER_HITBOX) && (ac->flags & COLLIDER_HURTBOX) &&
           (at->team == 0 || at->team != ac->team);
}

static bool ActorAlive(PlayState* play, Actor* a)
{
    for (int i = 0; i < play->actorList.count; i++)
    {
        if (play->actorList.actors[i] == a)
        {
            return !a->killed;
        }
    }
    return false;
}

static void Send(PlayState* play, ActorCollider* col, ActorCollider* other, Actor* otherActor, u8 kind, u8 phase,
                 u8 damage)
{
    if (phase == COLLISION_ENTER)
    {
        if (kind == COLLISION_HURT && col->hurtBy == NULL)
        {
            col->hurtBy = otherActor;
            col->hurtDamage = damage;
        }
        else if (kind == COLLISION_HIT && col->hitActor == NULL)
        {
            col->hitActor = otherActor;
        }
    }
    if (col->onCollision != NULL && !col->actor->killed)
    {
        CollisionEvent e = { otherActor, other, kind, phase, damage };
        col->onCollision(col->actor, play, &e);
    }
}

void Collider_CheckAll(PlayState* play)
{
    ColliderContext* ctx = &play->colliders;
    int n = ctx->count;

    for (int i = 0; i < n; i++)
    {
        sNow[i].count = 0;
    }

    for (int i = 0; i < n; i++)
    {
        ActorCollider* a = ctx->list[i];
        for (int j = i + 1; j < n; j++)
        {
            ActorCollider* b = ctx->list[j];
            if (a->actor == b->actor)
            {
                continue; // an actor's own colliders never meet
            }
            f32 dist, dx, dz;
            if (!Overlap(a, b, &dist, &dx, &dz))
            {
                continue;
            }
            if ((a->flags & COLLIDER_SOLID) && (b->flags & COLLIDER_SOLID) && a->quadCount == 0 && b->quadCount == 0)
            {
                Push(a, b, dist, dx, dz);
                AddContact(&sNow[i], b, COLLISION_TOUCH, 0);
                AddContact(&sNow[j], a, COLLISION_TOUCH, 0);
            }
            if (Hits(a, b))
            {
                AddContact(&sNow[i], b, COLLISION_HIT, 0);
                AddContact(&sNow[j], a, COLLISION_HURT, a->damage);
            }
            if (Hits(b, a))
            {
                AddContact(&sNow[j], a, COLLISION_HIT, 0);
                AddContact(&sNow[i], b, COLLISION_HURT, b->damage);
            }
        }
    }

    // ENTER / STAY / EXIT against last frame's contacts. A callback may kill
    // actors (Actor_Kill), but must not destroy them or add colliders.
    for (int i = 0; i < n; i++)
    {
        ActorCollider* col = ctx->list[i];
        ContactSet* now = &sNow[i];

        for (int k = 0; k < now->count; k++)
        {
            bool before = false;
            for (int p = 0; p < col->contactCount; p++)
            {
                if (col->contacts[p].other == now->items[k].other && col->contacts[p].kind == now->items[k].kind)
                {
                    before = true;
                    break;
                }
            }
            Send(play, col, now->items[k].other, now->items[k].otherActor, now->items[k].kind,
                 before ? COLLISION_STAY : COLLISION_ENTER, now->damage[k]);
        }
        for (int p = 0; p < col->contactCount; p++)
        {
            bool still = false;
            for (int k = 0; k < now->count; k++)
            {
                if (col->contacts[p].other == now->items[k].other && col->contacts[p].kind == now->items[k].kind)
                {
                    still = true;
                    break;
                }
            }
            if (!still && ActorAlive(play, col->contacts[p].otherActor))
            {
                Send(play, col, col->contacts[p].other, col->contacts[p].otherActor, col->contacts[p].kind,
                     COLLISION_EXIT, 0);
            }
        }

        memcpy(col->contacts, now->items, sizeof(ColliderContact) * now->count);
        col->contactCount = now->count;
    }
}
