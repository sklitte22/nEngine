#ifndef MY_ACTOR_H
#define MY_ACTOR_H

#include "global.h"

struct MyActor;

/* What the actor does this frame: set this->actionFunc to change it. */
typedef void (*MyActorActionFunc)(struct MyActor* this, struct PlayState* play);

typedef struct MyActor
{
    Actor actor; // first: the engine's part (position, rotation, speed, ...)
    MyActorActionFunc actionFunc;
    // your actor's own fields go here
} MyActor;

#endif
