/*
 * The actors' field lists (include/actor_debug.h), for the PC game's F1 tools.
 * The lists are generated from the actors' structs (platform/pc/gen_actor_fields.py)
 * and register themselves here at startup.
 * Wii and 3DS have no such tools: there this file is empty.
 */
#include "global.h"

#ifdef __PC__

#define MAX_GENERATED_FIELDS 512
static const DevActorFields* sGenerated[MAX_GENERATED_FIELDS];
static u32 sGeneratedCount;

void DevTools_RegisterGeneratedFields(const DevActorFields* fields)
{
    if (sGeneratedCount < MAX_GENERATED_FIELDS)
    {
        sGenerated[sGeneratedCount++] = fields;
    }
}

const DevActorFields* DevTools_FieldsFor(s16 actorId)
{
    if (actorId < 0 || actorId >= ACTOR_ID_MAX)
    {
        return NULL;
    }
    // by profile, not by id: an actor's profile may name another id by mistake
    const void* profile = gActorTable[actorId].profile;
    for (u32 i = 0; i < sGeneratedCount; i++)
    {
        if (profile != NULL && sGenerated[i]->profile == profile && sGenerated[i]->count > 0)
        {
            return sGenerated[i];
        }
    }
    return NULL;
}

#endif
