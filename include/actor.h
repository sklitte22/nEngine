#ifndef ACTOR_H
#define ACTOR_H

#include "n_math.h"
#include <stddef.h>
#include <stdbool.h>

typedef struct PlayState PlayState;
struct Actor;

typedef void (*ActorFunc)(struct Actor* this, PlayState* play);

/*
 * Actor flags: the profile's .flags are the actor's flags from the start
 * (actor->flags, which Init and Update may change).
 *
 * Culling: an actor farther than cullDistance from the camera is not updated
 * or drawn, and one outside the camera's view (a sphere of cullRadius around
 * world.pos) is not drawn. The flags below turn that off:
 *
 *     ActorProfile EnThing_Profile = { ..., .flags = ACTOR_FLAG_UPDATE_ALWAYS, ... };
 *     this->actor.cullDistance = 6000.0f; // in Init: seen from farther (default 800)
 */
#define ACTOR_FLAG_UPDATE_ALWAYS (1 << 0) // updates however far from the camera
#define ACTOR_FLAG_DRAW_ALWAYS (1 << 1)   // draws however far away, and out of view
#define ACTOR_FLAG_KEEP (1 << 2)          // lives on through scene changes (its object should be a KEEP one too)
#define ACTOR_CULL_DISTANCE 800.0f        // the default cullDistance
#define ACTOR_CULL_RADIUS 150.0f          // the default cullRadius

/*
 * Named params: settings you give each placed actor in the editor (Properties),
 * saved with the scene. Every actor has two small boxes for them, PARAM_1 and
 * PARAM_2 (32 bits each: the same 8 bytes per actor as always). Say what goes
 * in a box and how big it can get; the engine works out where it lies.
 *
 *     static const ActorProp sProps[] = {
 *         ACTOR_PROP_FLOAT(PARAM_1, "jumpSpeed", 0, 100, 0.5f, 10), // from, to, step, default
 *         ACTOR_PROP_INT  (PARAM_1, "maxJumps", 0, 63, 10),         // from, to, default
 *         ACTOR_PROP_BOOL (PARAM_1, "spin", true),                  // default
 *         ACTOR_PROP_ENUM (PARAM_2, "color", "Red|Green|Blue", 0),  // choices, default
 *     };
 *     ActorProfile EnThing_Profile = { ..., ACTOR_PROPS(sProps) };
 *
 *     this->jumpSpeed = Actor_GetPropFloat(thisx, "jumpSpeed"); // in Init
 *
 * The smaller the range, the less room it takes (on/off hardly any), so a box
 * holds a few of them; the editor says so in red when one is full.
 * Add new ones at the end of a box: they lie in the box in the order you write
 * them, so moving or removing one shifts the ones after it in scenes already saved.
 */
#define PARAM_1 0 // param[0]
#define PARAM_2 1 // param[1]

typedef enum ActorPropType
{
    ACTOR_PROP_TYPE_INT,
    ACTOR_PROP_TYPE_FLOAT,
    ACTOR_PROP_TYPE_BOOL,
    ACTOR_PROP_TYPE_ENUM,
} ActorPropType;

typedef struct ActorProp
{
    const char* name;
    u8 type;             // ActorPropType
    u8 param;            // PARAM_1 or PARAM_2
    f32 min, max, step;  // INT, FLOAT: from, to, step (INT: 1)
    f32 def;             // what a newly placed actor gets
    const char* options; // ENUM: "Red|Green|Blue"
} ActorProp;

#define ACTOR_PROP_INT(box, name, from, to, def) \
    { name, ACTOR_PROP_TYPE_INT, box, (f32)(from), (f32)(to), 1.0f, (f32)(def), NULL }
#define ACTOR_PROP_FLOAT(box, name, from, to, step, def) \
    { name, ACTOR_PROP_TYPE_FLOAT, box, (f32)(from), (f32)(to), (f32)(step), (f32)(def), NULL }
#define ACTOR_PROP_BOOL(box, name, def) \
    { name, ACTOR_PROP_TYPE_BOOL, box, 0.0f, 1.0f, 1.0f, (def) ? 1.0f : 0.0f, NULL }
#define ACTOR_PROP_ENUM(box, name, options, def) \
    { name, ACTOR_PROP_TYPE_ENUM, box, 0.0f, 0.0f, 1.0f, (f32)(def), options }
/* in an ActorProfile: .props and .propCount from one array */
#define ACTOR_PROPS(array) .props = (array), .propCount = (u8)(sizeof(array) / sizeof((array)[0]))

typedef struct ActorProfile
{
    s16 id;
    u8 type;
    u32 flags;
    s16 objectId;
    u32 instanceSize;
    ActorFunc init;
    ActorFunc update;
    ActorFunc draw;
    ActorFunc destroy;
    const ActorProp* props; // named params (ACTOR_PROPS), or NULL: raw hex params in the editor
    u8 propCount;
} ActorProfile;

typedef struct
{
    Vec3s rot;
    s16 face;
    f32 yOffset;
    // ActorShadowFunc shadowDraw;
    f32 shadowScale;
    u8 shadowAlpha;
} ActorShape;

typedef struct Actor
{
    s16 id;
    PosRot home;
    PosRot world;
    Vec3f scale;
    Vec3f velocity;
    f32 gravity;
    f32 terminalVelocity;
    f32 speed;
    f32 deltaTime; // seconds since the last frame (Unity's Time.deltaTime)
    u32 param[2];
    ActorShape shape;
    ActorFunc init;
    ActorFunc update;
    ActorFunc draw;
    ActorFunc destroy;

    /* collision with the scene, kept by the Actor_Collision_ functions (actors
     * that do not use them leave it zero) */
    Vec3f prevPos;
    PosRot focus;
    struct CollisionPoly* wallPoly;
    struct CollisionPoly* floorPoly;
    u8 wallBgId;
    u8 floorBgId;
    s16 wallYaw;
    f32 floorHeight;
    f32 depthInWater;
    u16 bgCheckFlags;
    u32 flags;        // ACTOR_FLAG_
    f32 cullDistance; // farther than this from the camera: no update or draw
    f32 cullRadius;   // how big the actor is, for the view check
    bool culled;      // too far away this frame (not updated)
    u8 category;
    struct Actor* parent;
    struct Actor* child;
    Vec3f projectedPos;
    bool killed; // Actor_Kill: destroyed after this frame's updates
} Actor;

/* one line of the actor table (tables/actor_table.h), by ActorId */
typedef struct ActorEntry
{
    ActorProfile* profile; // NULL: an unset id
    char* name;
    u16 allocType;
} ActorEntry;

/* An actor's profile .type. ACTOR_CATEGORY_PLAYER makes it play->player (the
 * first one spawned), like a "Player" tag in Unity. */
typedef enum ActorCategory
{
    ACTOR_CATEGORY_NONE, // a profile without .type
    ACTOR_CATEGORY_PLAYER,
    ACTOR_CATEGORY_BG,
    ACTOR_CATEGORY_MAX
} ActorCategory;

// the ActorId enum, from the game's actor table
#define DEFINE_ACTOR(_name, enumValue, _allocType, _debugName) enumValue,
#define DEFINE_ACTOR_INTERNAL(_name, enumValue, _allocType, _debugName) enumValue,
#define DEFINE_ACTOR_UNSET(enumValue) enumValue,

typedef enum ActorId
{
#include "tables/actor_table.h"
    ACTOR_ID_MAX
} ActorId;

#undef DEFINE_ACTOR
#undef DEFINE_ACTOR_INTERNAL
#undef DEFINE_ACTOR_UNSET


//extract names
#define DEFINE_ACTOR(_name, enumValue, _allocType, _debugName) #_debugName,
#define DEFINE_ACTOR_INTERNAL(_name, enumValue, _allocType, _debugName) #enumValue,
#define DEFINE_ACTOR_UNSET(enumValue) #enumValue,

__attribute__((unused)) static const char* actorNames[] = {
#include "tables/actor_table.h"
};

#undef DEFINE_ACTOR
#undef DEFINE_ACTOR_INTERNAL
#undef DEFINE_ACTOR_UNSET

// 2. Deklarer tabellen eksternt
extern ActorEntry gActorTable[];

// Funksjons-prototyper
/* Named params (ActorProp above). By name: a name the actor does not have reads 0
 * (and says so on PC). */
s32 Actor_GetPropInt(struct Actor* actor, const char* name);   // INT, BOOL (0/1), ENUM (index)
f32 Actor_GetPropFloat(struct Actor* actor, const char* name); // any type, as a float
bool Actor_GetPropBool(struct Actor* actor, const char* name);
const ActorProp* ActorProp_Find(const ActorProfile* profile, const char* name);
/* where prop number i lies in its box (worked out from the ones before it);
 * false if the box is full */
bool ActorProp_Layout(const ActorProfile* profile, u32 i, u8* shift, u8* bits);
f32 ActorProp_Read(const ActorProfile* profile, u32 i, const u32 param[2]);       // its value
void ActorProp_Write(const ActorProfile* profile, u32 i, u32 param[2], f32 value); // packs it in (clamped, rounded)
u32 ActorProp_Steps(const ActorProp* prop); // how many values it can have
void ActorProp_SetDefaults(const ActorProfile* profile, u32 param[2]); // the defaults, the rest 0

Actor* Actor_Spawn(PlayState* play, s16 actorId, Vec3f* pos, s16 rotX, s16 rotY, s16 rotZ, u32 param1, u32 param2);
void Actor_UpdateAllActors(PlayState* play);
void Actor_DrawAllActors(PlayState* play);
void Actor_Draw(PlayState* play, Actor* actor);
void Actor_UpdatePos(Actor* actor, PlayState* play);
void Actor_Destroy(PlayState* play, Actor* actor);
/* every actor (keepFlagged: but the ACTOR_FLAG_KEEP ones) */
void Actor_DestroyAll(PlayState* play, bool keepFlagged);
/* Removes the actor safely, also from its own init or update (like Unity's
 * Destroy): it is no longer updated, drawn or found, and is destroyed after
 * this frame's updates. */
void Actor_Kill(Actor* actor);
/* a living actor of this id (the first), or NULL */
Actor* Actor_Find(PlayState* play, s16 actorId);
bool Actor_IsKept(s16 actorId);
void Actor_UpdateGravity(Actor* actor, PlayState* play);
void Actor_UpdateVelocityWithGravity(Actor* actor, PlayState* play);
void Actor_MoveForward(Actor* actor, f32 amount);
void Actor_SetScale(Actor* actor, f32 scale);

/* ---- Collision with the scene ----------------------------------------------
 * Moving, turning and directions: actor_tools.h. A walker's update:
 *
 *     Actor_Move_WithSpeed(&this->actor);                        // speed along rot.y, gravity
 *     Actor_Collision_Resolve(&this->actor, play, 15.0f, 40.0f); // walls, ceiling, floor
 *     if (Actor_Collision_IsOnGround(&this->actor)) { ... }
 *
 * Units are the world's (a door is 100 high).
 */

/* Actor.bgCheckFlags, set by the Actor_Collision_ functions */
#define ACTOR_BG_GROUND (1 << 0)       // standing on a floor
#define ACTOR_BG_GROUND_TOUCH (1 << 1) // landed this frame
#define ACTOR_BG_GROUND_LEAVE (1 << 2) // left the floor this frame (walked off or jumped)
#define ACTOR_BG_WALL (1 << 3)         // pushed by a wall this frame (wallPoly, wallYaw)
#define ACTOR_BG_CEILING (1 << 4)      // bumped a ceiling this frame

/* radius: half the width; height: feet to head */
/* Floor under the actor (up to COLLISION_STEP_HEIGHT above its feet, so steps count):
 * its y, or BGCHECK_Y_MIN over a hole. Sets floorHeight and floorPoly. */
f32 Actor_Collision_RaycastFloor(Actor* actor, PlayState* play);
/* Pushes the actor out of the walls (x/z only), and stops it at a wall it would pass
 * through since prevPos. Walls lower than COLLISION_STEP_HEIGHT are stepped over.
 * True if a wall was hit: sets ACTOR_BG_WALL, wallPoly and wallYaw (the way the wall faces). */
bool Actor_Collision_ResolveWalls(Actor* actor, PlayState* play, f32 radius, f32 height);
/* Keeps the head below a ceiling and stops the rise. True if it bumped one (ACTOR_BG_CEILING). */
bool Actor_Collision_CheckCeiling(Actor* actor, PlayState* play, f32 height);
/* Lands on, stands on, steps up onto and follows down the floor (velocity.y = 0 on it).
 * True if the actor is on the ground (ACTOR_BG_GROUND, _TOUCH, _LEAVE). */
bool Actor_Collision_ResolveFloor(Actor* actor, PlayState* play);
/* walls, then ceiling, then floor: all an actor that walks needs, after it moved */
void Actor_Collision_Resolve(Actor* actor, PlayState* play, f32 radius, f32 height);
/* true if nothing of the scene is between a and b */
bool Actor_Collision_LineOfSight(PlayState* play, const Vec3f* a, const Vec3f* b);
static inline bool Actor_Collision_IsOnGround(Actor* actor) { return (actor->bgCheckFlags & ACTOR_BG_GROUND) != 0; }
static inline bool Actor_Collision_JustLanded(Actor* actor) { return (actor->bgCheckFlags & ACTOR_BG_GROUND_TOUCH) != 0; }
static inline bool Actor_Collision_HitWall(Actor* actor) { return (actor->bgCheckFlags & ACTOR_BG_WALL) != 0; }
static inline bool Actor_Collision_HitCeiling(Actor* actor) { return (actor->bgCheckFlags & ACTOR_BG_CEILING) != 0; }


#include "actor_tools.h"

#endif
