#ifndef ACTOR_TOOLS_H
#define ACTOR_TOOLS_H

/*
 * Easy actor functions, named like Unity's so tutorials carry over:
 *
 *   Unity                                   nengine
 *   transform.position                      actor->world.pos
 *   transform.forward / right / up          Actor_Transform_Forward / Right / Up(actor)
 *   transform.Translate(v)                  Actor_Move_Translate(actor, v)
 *   Vector3.MoveTowards                     Actor_Move_Towards(actor, &pos, speed)
 *   transform.Rotate(x, y, z)               Actor_Rotate_By(actor, x, y, z)
 *   transform.LookAt(target)                Actor_Rotate_LookAt(actor, &pos)
 *   Quaternion.RotateTowards                Actor_Rotate_Towards(actor, &pos, speed)
 *   transform.TransformPoint(p)             Actor_Transform_Point(actor, p)
 *   Vector3.Distance(a, b)                  Actor_Transform_DistanceTo(actor, &pos)
 *   Time.deltaTime                          actor->deltaTime
 *   a + b, a - b, v * s                     Vec3f_Add(a, b), Vec3f_Sub(a, b), Vec3f_Scale(v, s)
 *   Vector3.Dot / Cross / Normalize         Vec3f_Dot / Cross / Normalize (n_math.h)
 *
 * Angles are in degrees. Speeds are per second (they use actor->deltaTime).
 * Translate and Rotate_By move at once: multiply by actor->deltaTime yourself,
 * as in Unity. Directions come from world.rot; turning sets shape.rot too.
 *
 *   Actor_Move_Forward(&this->actor, 120.0f);                    // walk
 *   Actor_Rotate_Towards(&this->actor, &player->world.pos, 180.0f); // turn to the player
 */

#include "n_math.h"
#include <stdbool.h>

struct Actor;

/* ---- Move ---------------------------------------------------------------- */

void Actor_Move_Translate(struct Actor* actor, Vec3f offset);      // along the actor's own axes
void Actor_Move_TranslateWorld(struct Actor* actor, Vec3f offset); // along the world's axes
void Actor_Move_Forward(struct Actor* actor, f32 speed);           // speed: units per second
void Actor_Move_InDirection(struct Actor* actor, Vec3f direction, f32 speed);
bool Actor_Move_Towards(struct Actor* actor, const Vec3f* pos, f32 speed); // true once there

/* With velocity and gravity (the actor's fields, units per 1/20 s): */
void Actor_Move_ApplyGravity(struct Actor* actor);  // velocity.y += gravity, down to terminalVelocity
void Actor_Move_ApplyVelocity(struct Actor* actor); // prevPos = pos, pos += velocity
void Actor_Move_WithSpeed(struct Actor* actor);     // speed along world.rot.y, gravity, move: a walker
bool Actor_Move_StepSpeed(struct Actor* actor, f32 target, f32 step); // speed toward target; true there
void Actor_Move_Jump(struct Actor* actor, f32 velocityY); // up at velocityY, off the ground (also in the air: you decide when)

/* ---- Rotate -------------------------------------------------------------- */

void Actor_Rotate_By(struct Actor* actor, f32 x, f32 y, f32 z);  // degrees
void Actor_Rotate_Set(struct Actor* actor, f32 x, f32 y, f32 z); // degrees
Vec3f Actor_Rotate_Get(struct Actor* actor);                    // degrees
void Actor_Rotate_LookAt(struct Actor* actor, const Vec3f* pos);     // yaw and pitch
void Actor_Rotate_LookAtFlat(struct Actor* actor, const Vec3f* pos); // yaw only
bool Actor_Rotate_Towards(struct Actor* actor, const Vec3f* pos, f32 speed); // yaw, degrees per second; true when facing

/* ---- Transform ----------------------------------------------------------- */

Vec3f Actor_Transform_Forward(struct Actor* actor);
Vec3f Actor_Transform_Back(struct Actor* actor);
Vec3f Actor_Transform_Right(struct Actor* actor);
Vec3f Actor_Transform_Left(struct Actor* actor);
Vec3f Actor_Transform_Up(struct Actor* actor);
Vec3f Actor_Transform_Down(struct Actor* actor);

Vec3f Actor_Transform_Point(struct Actor* actor, Vec3f local);        // local -> world (not scaled)
Vec3f Actor_Transform_InversePoint(struct Actor* actor, Vec3f world); // world -> local
Vec3f Actor_Transform_Direction(struct Actor* actor, Vec3f local);    // rotated only

f32 Actor_Transform_DistanceTo(struct Actor* actor, const Vec3f* pos);
f32 Actor_Transform_DistanceToFlat(struct Actor* actor, const Vec3f* pos); // along the ground
f32 Actor_Transform_AngleTo(struct Actor* actor, const Vec3f* pos);        // -180..180: + to the left
s16 Actor_Transform_YawTo(struct Actor* actor, const Vec3f* pos);          // as world.rot.y

#endif
