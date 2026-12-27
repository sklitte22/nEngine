/* A new actor, made by Tools > New Actor from template/actor/my_actor in the
 * engine (or from actors/my_actor in your game, if you put your own there).
 * See docs/actors.md. */
#include "my_actor.h"

#define FLAGS 0 // ACTOR_FLAG_UPDATE_ALWAYS, ACTOR_FLAG_DRAW_ALWAYS, ACTOR_FLAG_KEEP (actor.h)

void MyActor_Init(Actor* actor, PlayState* play);
void MyActor_Update(Actor* actor, PlayState* play);
void MyActor_Draw(Actor* actor, PlayState* play);
void MyActor_Destroy(Actor* actor, PlayState* play);

void MyActor_Idle(MyActor* this, PlayState* play);

ActorProfile MyActor_Profile = {
    .id = ACTOR_ACTOR,
    .type = ACTOR_CATEGORY_PROP,
    .flags = FLAGS,
    .objectId = OBJECT_NONE, // its model: an OBJECT_ from tables/object_table.h, or OBJECT_NONE
    .instanceSize = sizeof(MyActor),
    .init = MyActor_Init,
    .update = MyActor_Update,
    .draw = MyActor_Draw,
    .destroy = MyActor_Destroy,
};

// Once, when the actor is spawned.
void MyActor_Init(Actor* actor, PlayState* play)
{
    MyActor* this = (MyActor*)actor;
    this->actionFunc = MyActor_Idle;
}

// Every frame.
void MyActor_Update(Actor* actor, PlayState* play)
{
    MyActor* this = (MyActor*)actor;
    this->actionFunc(this, play);
}

// Every frame, after every actor's update: the model where the actor is.
void MyActor_Draw(Actor* actor, PlayState* play)
{
    if (MyActor_Profile.objectId != OBJECT_NONE)
        Object_DrawObjectFull(MyActor_Profile.objectId);
}

// When it is removed (Actor_Kill, or the scene ends).
void MyActor_Destroy(Actor* actor, PlayState* play)
{
}

void MyActor_Idle(MyActor* this, PlayState* play)
{
}
