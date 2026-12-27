#include "actor.h"
#include "fault.h"
#include "play.h"
#include <stdlib.h> // For malloc
#include <math.h>
#include "matrix.h"
#include "audio.h"
#include "collider.h"

Actor* Actor_Spawn(PlayState* play, s16 actorId, Vec3f* pos, s16 rotX, s16 rotY, s16 rotZ, u32 param1, u32 param2)
{
    ActorEntry* entry = &gActorTable[actorId];
    ActorProfile* profile = entry->profile;

    if (profile == NULL)
    {
        Debug_Log("Actor_Spawn: actor %d has no profile (tables/actor_table.h)", actorId);
        return NULL;
    }

    if (profile->objectId != OBJECT_NONE)
    {
        if (profile->objectId < 0 || profile->objectId >= OBJECT_ID_MAX)
        {
            Fault_Show("Bad object",
                       "Actor %s (id %d) names object %d, which is not in tables/object_table.h.\n\n"
                       "Use one of its OBJECT_* names, or OBJECT_NONE for an actor without a model.",
                       entry->name,
                       actorId,
                       profile->objectId);
            return NULL;
        }
        if (Object_set(profile->objectId) == NULL)
        {
            Object_Load(profile->objectId);
        }
        if (Object_set(profile->objectId) == NULL)
        {
            const ObjectInfo* obj = &gObjectTable[profile->objectId];
            Debug_Log("Actor %s: its object %s could not be loaded (assets/%s). Not spawned.", entry->name, obj->name, obj->filepath);
#ifndef __EDITOR__
            Fault_Show("Actor model missing",
                       "Actor %s could not be spawned: its object %s\n"
                       "could not be loaded (assets/%s).\n\n"
                       "Export the model into that folder, or set .objectId = OBJECT_NONE\n"
                       "in the actor's profile for an actor without a model.",
                       entry->name,
                       obj->name,
                       obj->filepath);
#endif
            return NULL;
        }
    }

    if (play->actorList.count >= MAX_ACTOR_COUNT)
    {
        Debug_Log("[Actor_Spawn] Actor list is full!");
        return NULL;
    }

    Actor* this = (Actor*)calloc(1, profile->instanceSize);

    if (this == NULL)
    {
        Debug_Log("Actor_Spawn: could not allocate %u bytes for actor %d", profile->instanceSize, actorId);
        return NULL;
    }

#ifdef __PC__
    if (profile->id != actorId)
    {
        // a copy-pasted profile: its .id names another actor in tables/actor_table.h
        Debug_Log("[Actor_Spawn] Actor %s: its profile says .id = %d, but it is %d in tables/actor_table.h",
                  actorNames[actorId], profile->id, actorId);
    }
#endif
    this->id = actorId;
    this->world.pos = *pos;
    this->init = profile->init;
    this->update = profile->update;
    this->draw = profile->draw;
    this->destroy = profile->destroy;

    this->param[0] = param1;
    this->param[1] = param2;

    this->world.rot.x = this->shape.rot.x = rotX;
    this->world.rot.y = this->shape.rot.y = rotY;
    this->world.rot.z = this->shape.rot.z = rotZ;

    this->scale = (Vec3f){ 1.0f, 1.0f, 1.0f };
    this->home = this->world;
    this->prevPos = this->world.pos; // the Actor_Collision_ wall check moves from here
    this->flags = profile->flags;
    this->category = profile->type; // the profile's .type: ACTOR_CATEGORY_*
    this->cullDistance = ACTOR_CULL_DISTANCE;
    this->cullRadius = ACTOR_CULL_RADIUS;

    u16 count = play->actorList.count;

    if (count < MAX_ACTOR_COUNT)
    {
        play->actorList.actors[count] = this;
        play->actorList.count++;
    }

    // the first player-category actor is play->player (before its Init, so Init can use it)
    if (this->category == ACTOR_CATEGORY_PLAYER && (play->player == NULL || play->player->killed))
    {
        play->player = this;
    }

    if (this->init != NULL)
    {
        this->deltaTime = play->deltaTime / 20.0f;
        this->init(this, play);
    }

    return this;
}

void Actor_Draw(PlayState* play, Actor* this)
{
    if (this == NULL || this->draw == NULL || this->killed)
    {
        return;
    }

    // the object the actor's profile needs
    ActorEntry* entry = &gActorTable[this->id];
    ActorProfile* profile = entry->profile;

    if (profile == NULL)
    {
        return;
    }

    if (Object_set(profile->objectId) == NULL)
    {
        Object_Load(profile->objectId);
    }

    if (Object_set(profile->objectId) == NULL)
    {
        return;
    }

    Platform_SetMtx(this->world.pos, this->shape.rot, this->scale);

    this->draw(this, play);

    // An actor's Object_ReplaceTevStageColor() colors and Gfx_SetSegment()
    // textures are its own.
    Object_ClearTevStageColors();
    Gfx_ClearSegments();
}

static f32 CameraDistSq(PlayState* play, Actor* actor)
{
    Vec3f d = Vec3f_Sub(actor->world.pos, play->mainCam.eye);
    return Vec3f_Dot(d, d);
}

// Whether a sphere around the actor can be on screen: a cone around the camera's
// view as wide as the screen's corners (for a screen up to twice as wide as tall).
static bool InView(PlayState* play, Actor* actor)
{
    nCamera* cam = &play->mainCam;
    Vec3f d = Vec3f_Sub(actor->world.pos, cam->eye);
    f32 dist = Vec3f_Length(d);
    if (dist <= actor->cullRadius)
    {
        return true;
    }

    Vec3f forward = Vec3f_Normalize(Vec3f_Sub(cam->at, cam->eye));
    f32 fov = (cam->fov > 1.0f && cam->fov < 179.0f) ? cam->fov : 60.0f;
    f32 halfTan = tanf(fov * (PI / 360.0f));
    f32 halfCone = atanf(halfTan * sqrtf(1.0f + 2.0f * 2.0f));
    f32 sphere = asinf(actor->cullRadius / dist);
    f32 angle = acosf(CLAMP(Vec3f_Dot(d, forward) / dist, -1.0f, 1.0f));

    return angle <= halfCone + sphere;
}

void Actor_DrawAllActors(PlayState* play)
{
    for (int i = 0; i < play->actorList.count; i++)
    {
        Actor* actor = play->actorList.actors[i];
        if (actor == NULL)
        {
            continue;
        }
        if (!(actor->flags & ACTOR_FLAG_DRAW_ALWAYS) &&
            (actor->culled || CameraDistSq(play, actor) > SQ(actor->cullDistance) || !InView(play, actor)))
        {
            continue;
        }
        Actor_Draw(play, actor);
    }
}

void Actor_Destroy(PlayState* play, Actor* actor)
{
    if (actor == NULL)
    {
        return;
    }

    if (actor->destroy != NULL)
    {
        actor->destroy(actor, play);
    }

    // its colliders leave the check, and no one remembers touching it
    Collider_ForgetActor(play, actor);

    // sounds follow the actor's position: stop them before it is freed
    Audio_SourceGone(&actor->world.pos); // its sounds stop (the engine's and a pack's)

    // play->player goes to the next living player-category actor, or NULL
    if (play->player == actor)
    {
        play->player = NULL;
        for (int i = 0; i < play->actorList.count; i++)
        {
            Actor* other = play->actorList.actors[i];
            if (other && other != actor && !other->killed && other->category == ACTOR_CATEGORY_PLAYER)
            {
                play->player = other;
                break;
            }
        }
    }

    for (int i = 0; i < play->actorList.count; i++)
    {
        if (play->actorList.actors[i] == actor)
        {
            for (int j = i; j < play->actorList.count - 1; j++)
            {
                play->actorList.actors[j] =
                    play->actorList.actors[j + 1];
            }

            play->actorList.count--;
            play->actorList.actors[play->actorList.count] = NULL;
            break;
        }
    }

    free(actor);
}

bool Actor_IsKept(s16 actorId)
{
    ActorProfile* profile = gActorTable[actorId].profile;
    return profile != NULL && (profile->flags & ACTOR_FLAG_KEEP);
}

Actor* Actor_Find(PlayState* play, s16 actorId)
{
    for (int i = 0; i < play->actorList.count; i++)
    {
        if (play->actorList.actors[i] && play->actorList.actors[i]->id == actorId && !play->actorList.actors[i]->killed)
        {
            return play->actorList.actors[i];
        }
    }
    return NULL;
}

void Actor_DestroyAll(PlayState* play, bool keepFlagged)
{
    Collider_Clear(play);
    for (int i = play->actorList.count - 1; i >= 0; i--) // from the end: Actor_Destroy moves the rest down
    {
        Actor* actor = play->actorList.actors[i];
        if (actor == NULL)
        {
            continue;
        }
        if (keepFlagged && Actor_IsKept(actor->id))
        {
            // it stays, but what it stood on and touched was the old scene's
            actor->floorPoly = NULL;
            actor->wallPoly = NULL;
            actor->parent = NULL;
            actor->child = NULL;
            actor->collisionFlags = 0;
            continue;
        }
        Actor_Destroy(play, actor);
    }
}

void Actor_Kill(Actor* actor)
{
    if (actor != NULL)
    {
        actor->killed = true;
    }
}

void Actor_Update(PlayState* play, Actor* this)
{
#ifndef __EDITOR__
    if (this->update != NULL && !this->killed)
    {
        this->deltaTime = play->deltaTime / 20.0f;
        this->update(this, play);
    }
#endif
}

void Actor_SetScale(Actor* actor, f32 scale)
{
    actor->scale = (Vec3f){ scale, scale, scale };
}

void Actor_UpdateAllActors(PlayState* play)
{
    Collider_BeginFrame(play);

    for (int i = 0; i < play->actorList.count; i++)
    {
        Actor* actor = play->actorList.actors[i];
        if (actor != NULL)
        {
            actor->culled = !(actor->flags & ACTOR_FLAG_UPDATE_ALWAYS) &&
                            CameraDistSq(play, actor) > SQ(actor->cullDistance);
            if (!actor->culled)
            {
                Actor_Update(play, actor);
            }
        }
        else
        {
            Debug_Text(10, 10, 255, 0, 0, "ACTOR_NULL");
        }
    }

    // the colliders the actors put in this frame: pushes and hit events (collider.h)
    Collider_CheckAll(play);

    // Actor_Kill: from the end, Actor_Destroy moves the rest down
    for (int i = play->actorList.count - 1; i >= 0; i--)
    {
        Actor* actor = play->actorList.actors[i];
        if (actor != NULL && actor->killed)
        {
            Actor_Destroy(play, actor);
        }
    }

    // Debug_Text(2, 2, 255, 255, 255, "%d", play->actorList.count);
}

void Actor_MoveForward(Actor* actor, f32 amount)
{
    actor->world.pos.x += amount * Math_SinAngle(actor->world.rot.y);
    actor->world.pos.z += amount * Math_CosAngle(actor->world.rot.y);
}

void Actor_UpdateGravity(Actor* actor, PlayState* play)
{
    actor->velocity.y += actor->gravity * play->deltaTime;
    if (actor->velocity.y < actor->terminalVelocity)
    {
        actor->velocity.y = actor->terminalVelocity;
    }
}

void Actor_UpdateVelocityWithGravity(Actor* actor, PlayState* play)
{
    actor->velocity.x = actor->speed * Math_SinAngle(actor->world.rot.y);
    actor->velocity.z = actor->speed * Math_CosAngle(actor->world.rot.y);

    Actor_UpdateGravity(actor, play);
}

void Actor_UpdatePos(Actor* actor, PlayState* play)
{
    f32 movementScale = 1.5f * play->deltaTime;
    actor->world.pos.x += actor->velocity.x * movementScale;
    actor->world.pos.y += actor->velocity.y * movementScale;
    actor->world.pos.z += actor->velocity.z * movementScale;
}

f32 Actor_Collision_RaycastFloor(Actor* actor, PlayState* play)
{
    Vec3f from = actor->world.pos;
    from.y += COLLISION_STEP_HEIGHT;

    actor->floorPoly = NULL;
    actor->floorHeight = COLLISION_NO_FLOOR;
    if (play->collision.polys == NULL)
    {
        return COLLISION_NO_FLOOR; // a scene without collision
    }
    actor->floorHeight = Collision_RaycastFloor(&play->collision, &actor->floorPoly, &from);
    return actor->floorHeight;
}

bool Actor_Collision_ResolveWalls(Actor* actor, PlayState* play, f32 radius, f32 height)
{
    CollisionTriangle* tri = Collision_ResolveWallsFrom(&play->collision, &actor->world.pos, &actor->prevPos, radius, height);

    if (tri == NULL)
    {
        actor->collisionFlags &= ~ACTOR_HIT_WALL;
        actor->wallPoly = NULL;
        return false;
    }
    actor->collisionFlags |= ACTOR_HIT_WALL;
    actor->wallPoly = Collision_GetPoly(&play->collision, tri);
    if (actor->wallPoly != NULL)
    {
        // the yaw the wall faces: Math_SinAngle(wallYaw) is x, Math_CosAngle(wallYaw) z
        actor->wallYaw = Math_AngleFromXY(actor->wallPoly->nx, actor->wallPoly->nz);
    }
    return true;
}

bool Actor_Collision_CheckCeiling(Actor* actor, PlayState* play, f32 height)
{
    f32 y;

    actor->collisionFlags &= ~ACTOR_HIT_CEILING;
    if (play->collision.polys == NULL)
    {
        return false;
    }
    // from where the feet were, so a fast rise cannot pass the ceiling
    Vec3f from = { actor->world.pos.x, actor->prevPos.y, actor->world.pos.z };
    f32 rise = actor->world.pos.y - actor->prevPos.y;
    if (rise < 0.0f)
    {
        rise = 0.0f;
    }
    if (!Collision_CheckCeiling(&play->collision, &y, &from, height + rise, NULL))
    {
        return false;
    }
    // y: the feet's height with the head at the ceiling
    if (actor->world.pos.y > y)
    {
        actor->world.pos.y = y;
    }
    if (actor->velocity.y > 0.0f)
    {
        actor->velocity.y = 0.0f;
    }
    actor->collisionFlags |= ACTOR_HIT_CEILING;
    return true;
}

bool Actor_Collision_ResolveFloor(Actor* actor, PlayState* play)
{
    bool wasOnGround = (actor->collisionFlags & ACTOR_ON_GROUND) != 0;

    actor->collisionFlags &= ~(ACTOR_LANDED | ACTOR_LEFT_GROUND);

    f32 floorY = Actor_Collision_RaycastFloor(actor, play);
    f32 distToFloor = floorY - actor->world.pos.y; // > 0: the feet are below the floor

    // on it, under it (landed, or a step up), or just above it while walking down a slope
    bool onFloor = floorY > COLLISION_NO_FLOOR &&
                   (distToFloor >= 0.0f || (wasOnGround && distToFloor >= -11.0f && actor->velocity.y <= 0.0f));

    if (onFloor && actor->velocity.y <= 0.0f)
    {
        actor->world.pos.y = floorY;
        actor->velocity.y = 0.0f;
        actor->collisionFlags |= ACTOR_ON_GROUND;
        if (!wasOnGround)
        {
            actor->collisionFlags |= ACTOR_LANDED;
        }
        return true;
    }

    if (onFloor) // going up through the floor (a jump from below a step): keep the feet on top
    {
        actor->world.pos.y = floorY;
    }
    actor->collisionFlags &= ~ACTOR_ON_GROUND;
    if (wasOnGround)
    {
        actor->collisionFlags |= ACTOR_LEFT_GROUND;
    }
    return false;
}

void Actor_Collision_Resolve(Actor* actor, PlayState* play, f32 radius, f32 height)
{
    Actor_Collision_ResolveWalls(actor, play, radius, height);
    Actor_Collision_CheckCeiling(actor, play, height);
    Actor_Collision_ResolveFloor(actor, play);
}

bool Actor_Collision_LineOfSight(PlayState* play, const Vec3f* a, const Vec3f* b)
{
    Vec3f hit;

    if (play->collision.polys == NULL)
    {
        return true;
    }
    return !Collision_LineTest(&play->collision, a, b, &hit, NULL, true, true, true, false);
}
