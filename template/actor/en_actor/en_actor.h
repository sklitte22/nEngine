#ifndef EN_ACTOR_H
#define EN_ACTOR_H

#include "global.h"

struct EnActor;

/* What the actor does this frame: set this->actionFunc to change it. */
typedef void (*EnActorActionFunc)(struct EnActor* this, struct PlayState* play);

typedef struct EnActor
{
    Actor actor; // first: the engine's part (position, rotation, speed, ...)
    EnActorActionFunc actionFunc;
    // your actor's own fields go here
} EnActor;

#endif
