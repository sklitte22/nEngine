#ifndef COLLIDER_H
#define COLLIDER_H

/*
 * Collision between actors.
 * A collider is an upright cylinder on an actor. What it does is its flags:
 *
 *   COLLIDER_SOLID    pushes other solid colliders away and is pushed
 *   COLLIDER_HITBOX   hits: a sword, a fireball, a bomb's blast
 *   COLLIDER_HURTBOX  can be hit by a hitbox
 *
 * A hitbox can instead be flat four-sided pieces, such as what a blade swept
 * over since last time (quads, quadCount): they hit upright cylinders exactly.
 *
 * One actor may have several (a solid body and a sword hitbox). Use:
 *
 *     typedef struct { Actor actor; ActorCollider body; } EnThing;
 *
 *     init:    Actor_Collider_Init(&this->body, &this->actor, 15.0f, 30.0f, COLLIDER_SOLID | COLLIDER_HURTBOX);
 *              this->body.onCollision = EnThing_OnCollision;          // optional
 *     update:  ... move ...
 *              Actor_Collider_Update(play, &this->body);               // every frame it should collide
 *
 *     void EnThing_OnCollision(Actor* actor, PlayState* play, const CollisionEvent* e)
 *     {
 *         if (e->kind == COLLISION_HURT && e->phase == COLLISION_ENTER)
 *             ... hit by e->other, e->damage ...
 *     }
 *
 * The colliders of all actors are checked after every actor has updated: pushes
 * move the actors right away, and the events are called then. The polling fields
 * (hurtBy, hitActor) are for the actor's next update; read them before
 * Actor_Collider_Update, which clears them.
 */

#include "actor.h"

#define MAX_COLLIDERS 128          // registered per frame, all actors together
#define COLLIDER_MAX_CONTACTS 8    // others one collider can be touching at once

/* ActorCollider.flags */
#define COLLIDER_SOLID (1 << 0)
#define COLLIDER_HITBOX (1 << 1)
#define COLLIDER_HURTBOX (1 << 2)

#define COLLIDER_MASS_IMMOVABLE 255 // ActorCollider.mass: is never pushed (a wall-like NPC, a sign)

typedef enum CollisionKind
{
    COLLISION_TOUCH, // two solid colliders touch (and push each other)
    COLLISION_HIT,   // my hitbox hit their hurtbox
    COLLISION_HURT,  // their hitbox hit my hurtbox
} CollisionKind;

typedef enum CollisionPhase
{
    COLLISION_ENTER, // the first frame they overlap
    COLLISION_STAY,  // every frame after that while they overlap
    COLLISION_EXIT,  // the first frame they do not (not when the other actor is gone)
} CollisionPhase;

struct ActorCollider;

typedef struct CollisionEvent
{
    Actor* other;                       // the other actor
    struct ActorCollider* otherCollider;
    u8 kind;   // CollisionKind
    u8 phase;  // CollisionPhase
    u8 damage; // COLLISION_HURT: the hitbox's damage
} CollisionEvent;

typedef void (*CollisionFunc)(Actor* actor, PlayState* play, const CollisionEvent* e);

typedef struct ColliderContact
{
    struct ActorCollider* other;
    Actor* otherActor;
    u8 kind; // CollisionKind
} ColliderContact;

typedef struct ActorCollider
{
    Actor* actor;
    u8 flags;     // COLLIDER_*
    f32 radius;
    f32 height;   // from the bottom up
    Vec3f offset; // from the actor's position to the bottom center, turned with the
                  // actor (shape.rot.y): (0, 0, 30) is 30 in front of it
    u8 mass;      // solid: how hard it is to push, 1..254, or COLLIDER_MASS_IMMOVABLE (default 50)
    u8 damage;    // hitbox: what it gives
    u8 team;      // a hitbox does not hit hurtboxes of its own team (0: no team, hits all)
    const Vec3f (*quads)[4]; // hitbox: these instead of the cylinder, in world units, each one's
    u8 quadCount;            // corners in order around it (0: the cylinder). Must stay valid.
    CollisionFunc onCollision; // optional: ENTER / STAY / EXIT of every kind

    // Polling (set by the check after the actor's update; cleared by Actor_Collider_Update)
    Actor* hurtBy;   // a hitbox hit this hurtbox (the first frame): who
    u8 hurtDamage;   // and its damage
    Actor* hitActor; // this hitbox hit a hurtbox (the first frame): whose
    Vec3f pushed;    // how far solid colliders pushed it (already added to world.pos;
                     // an actor that keeps its own position, like the player, adds it there)

    // internal
    Vec3f pos;       // bottom center this frame (Actor_Collider_Update)
    u32 lastFrame;
    u8 contactCount;
    ColliderContact contacts[COLLIDER_MAX_CONTACTS];
} ActorCollider;

typedef struct ColliderContext
{
    ActorCollider* list[MAX_COLLIDERS]; // this frame's (drawn by F1 > View > Colliders)
    u16 count;
    u32 frame;
} ColliderContext;

/* radius and height in world units; flags: COLLIDER_* */
void Actor_Collider_Init(ActorCollider* collider, Actor* actor, f32 radius, f32 height, u8 flags);
/* Takes part in this frame's check, where its actor is now. Call it every frame
 * the collider should collide (not calling it = switched off). */
void Actor_Collider_Update(PlayState* play, ActorCollider* collider);

/* engine: actor.c */
void Collider_BeginFrame(PlayState* play);
void Collider_CheckAll(PlayState* play);
void Collider_ForgetActor(PlayState* play, Actor* actor); // the actor is destroyed
void Collider_Clear(PlayState* play);                     // a scene change

#endif
