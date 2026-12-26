/* A new actor, made by Tools > New Actor from template/actor/en_actor in the
 * engine (or from actors/en_actor in your game, if you put your own there).
 * See docs/actors.md. */
#include "en_actor.h"

#define FLAGS 0 // ACTOR_FLAG_UPDATE_ALWAYS, ACTOR_FLAG_DRAW_ALWAYS, ACTOR_FLAG_KEEP (actor.h)

void EnActor_Init(Actor* thisx, PlayState* play);
void EnActor_Update(Actor* thisx, PlayState* play);
void EnActor_Draw(Actor* thisx, PlayState* play);
void EnActor_Destroy(Actor* thisx, PlayState* play);

void EnActor_Idle(EnActor* this, PlayState* play);

ActorProfile EnActor_Profile = {
    .id = ACTOR_ACTOR,
    .type = ACTOR_CATEGORY_BG,
    .flags = FLAGS,
    .objectId = OBJECT_NONE, // its model: an OBJECT_ from tables/object_table.h, or OBJECT_NONE
    .instanceSize = sizeof(EnActor),
    .init = EnActor_Init,
    .update = EnActor_Update,
    .draw = EnActor_Draw,
    .destroy = EnActor_Destroy,
};

// Once, when the actor is spawned.
void EnActor_Init(Actor* thisx, PlayState* play)
{
    EnActor* this = (EnActor*)thisx;
    this->actionFunc = EnActor_Idle;
}

// Every frame.
void EnActor_Update(Actor* thisx, PlayState* play)
{
    EnActor* this = (EnActor*)thisx;
    this->actionFunc(this, play);
}

// Every frame, after every actor's update: the model where the actor is.
void EnActor_Draw(Actor* thisx, PlayState* play)
{
    if (EnActor_Profile.objectId != OBJECT_NONE)
        Object_DrawObjectFull(EnActor_Profile.objectId);
}

// When it is removed (Actor_Kill, or the scene ends).
void EnActor_Destroy(Actor* thisx, PlayState* play)
{
}

void EnActor_Idle(EnActor* this, PlayState* play)
{
}
