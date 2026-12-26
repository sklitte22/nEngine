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
    ColliderContext* ctx = &play->colliderCtx;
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

    f32 s = Math_SinS(a->shape.rot.y);
    f32 c = Math_CosS(a->shape.rot.y);
    col->pos.x = a->world.pos.x + col->offset.x * c + col->offset.z * s;
    col->pos.y = a->world.pos.y + col->offset.y;
    col->pos.z = a->world.pos.z - col->offset.x * s + col->offset.z * c;

    ctx->list[ctx->count++] = col;
}

void Collider_BeginFrame(PlayState* play)
{
    play->colliderCtx.count = 0;
    play->colliderCtx.frame++;
}

void Collider_Clear(PlayState* play)
{
    play->colliderCtx.count = 0;
}

void Collider_ForgetActor(PlayState* play, Actor* actor)
{
    ColliderContext* ctx = &play->colliderCtx;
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

static bool Overlap(const ActorCollider* a, const ActorCollider* b, f32* outDist, f32* outDx, f32* outDz)
{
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
    ColliderContext* ctx = &play->colliderCtx;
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
            if ((a->flags & COLLIDER_SOLID) && (b->flags & COLLIDER_SOLID))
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
