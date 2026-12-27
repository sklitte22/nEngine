/* The actor table: one entry per line of the game's tables/actor_table.h
 * (ActorId is the line's place), each with the actor's profile. */
#include "actor.h"

// every profile the table names, declared before the table uses it
#define DEFINE_ACTOR(name, id, debugName) extern struct ActorProfile name##_Profile;
#define DEFINE_ACTOR_UNSET(id)
#include "tables/actor_table.h"
#undef DEFINE_ACTOR
#undef DEFINE_ACTOR_UNSET

#define DEFINE_ACTOR(name, id, debugName) { &name##_Profile, debugName },
#define DEFINE_ACTOR_UNSET(id) { NULL, "Unset" },

ActorEntry gActorTable[] = {
#include "tables/actor_table.h"
};

#undef DEFINE_ACTOR
#undef DEFINE_ACTOR_UNSET
