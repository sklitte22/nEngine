#include "actor.h"
#include <math.h>

#define DEG_PER_UNIT (180.0f / 32768.0f) // a binary angle (s16) in degrees
#define TICKS(actor) ((actor)->deltaTime * 20.0f) // velocity, gravity and speed are per 1/20 s

static s16 ToBinAngle(f32 degrees)
{
    return (s16)(s32)(degrees / DEG_PER_UNIT);
}

/* local -> world rotation, the order the actor is drawn in: z, then x, then y */
static Vec3f Rotate(const Vec3s* rot, Vec3f v)
{
    f32 sx = Math_SinAngle(rot->x), cx = Math_CosAngle(rot->x);
    f32 sy = Math_SinAngle(rot->y), cy = Math_CosAngle(rot->y);
    f32 sz = Math_SinAngle(rot->z), cz = Math_CosAngle(rot->z);
    Vec3f a = { v.x * cz - v.y * sz, v.x * sz + v.y * cz, v.z };
    Vec3f b = { a.x, a.y * cx - a.z * sx, a.y * sx + a.z * cx };
    return (Vec3f){ b.x * cy + b.z * sy, b.y, -b.x * sy + b.z * cy };
}

static Vec3f Add(Vec3f a, Vec3f b, f32 s)
{
    return (Vec3f){ a.x + b.x * s, a.y + b.y * s, a.z + b.z * s };
}

static f32 Dot(Vec3f a, Vec3f b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static void SetRot(Actor* actor, Vec3s rot)
{
    actor->world.rot = rot;
    actor->shape.rot = rot;
}

/* ---- Transform ----------------------------------------------------------- */

Vec3f Actor_Transform_Forward(Actor* actor) { return Rotate(&actor->world.rot, (Vec3f){ 0, 0, 1 }); }
Vec3f Actor_Transform_Back(Actor* actor) { return Rotate(&actor->world.rot, (Vec3f){ 0, 0, -1 }); }
Vec3f Actor_Transform_Right(Actor* actor) { return Rotate(&actor->world.rot, (Vec3f){ -1, 0, 0 }); }
Vec3f Actor_Transform_Left(Actor* actor) { return Rotate(&actor->world.rot, (Vec3f){ 1, 0, 0 }); }
Vec3f Actor_Transform_Up(Actor* actor) { return Rotate(&actor->world.rot, (Vec3f){ 0, 1, 0 }); }
Vec3f Actor_Transform_Down(Actor* actor) { return Rotate(&actor->world.rot, (Vec3f){ 0, -1, 0 }); }

/* local: x right, y up, z forward */
Vec3f Actor_Transform_Direction(Actor* actor, Vec3f local)
{
    return Rotate(&actor->world.rot, (Vec3f){ -local.x, local.y, local.z });
}

Vec3f Actor_Transform_Point(Actor* actor, Vec3f local)
{
    return Add(actor->world.pos, Actor_Transform_Direction(actor, local), 1.0f);
}

Vec3f Actor_Transform_InversePoint(Actor* actor, Vec3f world)
{
    Vec3f d = { world.x - actor->world.pos.x, world.y - actor->world.pos.y, world.z - actor->world.pos.z };
    return (Vec3f){ Dot(d, Actor_Transform_Right(actor)), Dot(d, Actor_Transform_Up(actor)),
                    Dot(d, Actor_Transform_Forward(actor)) };
}

f32 Actor_Transform_DistanceTo(Actor* actor, const Vec3f* pos)
{
    return Math_Vec3_Distance(actor->world.pos, *pos);
}

f32 Actor_Transform_DistanceToFlat(Actor* actor, const Vec3f* pos)
{
    Vec3f p = *pos;
    return Math_Vec3_DistanceXZ(&actor->world.pos, &p);
}

s16 Actor_Transform_YawTo(Actor* actor, const Vec3f* pos)
{
    return Math_AngleFromXY(pos->x - actor->world.pos.x, pos->z - actor->world.pos.z);
}

f32 Actor_Transform_AngleTo(Actor* actor, const Vec3f* pos)
{
    return (s16)(Actor_Transform_YawTo(actor, pos) - actor->world.rot.y) * DEG_PER_UNIT;
}

/* ---- Rotate -------------------------------------------------------------- */

void Actor_Rotate_By(Actor* actor, f32 x, f32 y, f32 z)
{
    Vec3s r = actor->world.rot;
    r.x += ToBinAngle(x);
    r.y += ToBinAngle(y);
    r.z += ToBinAngle(z);
    SetRot(actor, r);
}

void Actor_Rotate_Set(Actor* actor, f32 x, f32 y, f32 z)
{
    SetRot(actor, (Vec3s){ ToBinAngle(x), ToBinAngle(y), ToBinAngle(z) });
}

Vec3f Actor_Rotate_Get(Actor* actor)
{
    Vec3s r = actor->world.rot;
    return (Vec3f){ r.x * DEG_PER_UNIT, r.y * DEG_PER_UNIT, r.z * DEG_PER_UNIT };
}

void Actor_Rotate_LookAt(Actor* actor, const Vec3f* pos)
{
    f32 dy = pos->y - actor->world.pos.y;
    f32 flat = Actor_Transform_DistanceToFlat(actor, pos);
    Vec3s r = actor->world.rot;
    r.y = Actor_Transform_YawTo(actor, pos);
    r.x = Math_AngleFromXY(-dy, flat); // + x tips the front down
    SetRot(actor, r);
}

void Actor_Rotate_LookAtFlat(Actor* actor, const Vec3f* pos)
{
    Vec3s r = actor->world.rot;
    r.y = Actor_Transform_YawTo(actor, pos);
    SetRot(actor, r);
}

bool Actor_Rotate_Towards(Actor* actor, const Vec3f* pos, f32 speed)
{
    f32 step = speed * actor->deltaTime / DEG_PER_UNIT;
    step = step < 1.0f ? 1.0f : step > 32767.0f ? 32767.0f : step;
    Vec3s r = actor->world.rot;
    bool done = Math_ApproachAngle(&r.y, Actor_Transform_YawTo(actor, pos), (s16)step);
    SetRot(actor, r);
    return done;
}

/* ---- Move ---------------------------------------------------------------- */

void Actor_Move_TranslateWorld(Actor* actor, Vec3f offset)
{
    actor->world.pos = Add(actor->world.pos, offset, 1.0f);
}

void Actor_Move_Translate(Actor* actor, Vec3f offset)
{
    Actor_Move_TranslateWorld(actor, Actor_Transform_Direction(actor, offset));
}

void Actor_Move_Forward(Actor* actor, f32 speed)
{
    actor->world.pos = Add(actor->world.pos, Actor_Transform_Forward(actor), speed * actor->deltaTime);
}

void Actor_Move_InDirection(Actor* actor, Vec3f direction, f32 speed)
{
    f32 len = sqrtf(Dot(direction, direction));
    if (len > 0.0001f)
    {
        actor->world.pos = Add(actor->world.pos, direction, speed * actor->deltaTime / len);
    }
}

bool Actor_Move_Towards(Actor* actor, const Vec3f* pos, f32 speed)
{
    Vec3f d = { pos->x - actor->world.pos.x, pos->y - actor->world.pos.y, pos->z - actor->world.pos.z };
    f32 dist = sqrtf(Dot(d, d));
    f32 step = speed * actor->deltaTime;
    if (dist <= step || dist < 0.0001f)
    {
        actor->world.pos = *pos;
        return true;
    }
    actor->world.pos = Add(actor->world.pos, d, step / dist);
    return false;
}

void Actor_Move_ApplyGravity(Actor* actor)
{
    actor->velocity.y += actor->gravity * TICKS(actor);
    if (actor->velocity.y < actor->terminalVelocity)
    {
        actor->velocity.y = actor->terminalVelocity;
    }
}

void Actor_Move_ApplyVelocity(Actor* actor)
{
    actor->prevPos = actor->world.pos;
    actor->world.pos = Add(actor->world.pos, actor->velocity, 1.5f * TICKS(actor));
}

void Actor_Move_WithSpeed(Actor* actor)
{
    actor->velocity.x = actor->speed * Math_SinAngle(actor->world.rot.y);
    actor->velocity.z = actor->speed * Math_CosAngle(actor->world.rot.y);
    Actor_Move_ApplyGravity(actor);
    Actor_Move_ApplyVelocity(actor);
}

bool Actor_Move_StepSpeed(Actor* actor, f32 target, f32 step)
{
    return Math_Approach(&actor->speed, target, step * TICKS(actor));
}

void Actor_Move_Jump(Actor* actor, f32 velocityY)
{
    bool wasOnGround = (actor->collisionFlags & ACTOR_ON_GROUND) != 0;
    actor->velocity.y = velocityY;
    actor->collisionFlags &= ~ACTOR_ON_GROUND;
    if (wasOnGround)
    {
        actor->collisionFlags |= ACTOR_LEFT_GROUND;
    }
}
