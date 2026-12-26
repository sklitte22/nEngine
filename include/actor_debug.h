#ifndef ACTOR_DEBUG_H
#define ACTOR_DEBUG_H

/*
 * The field lists of the PC dev tools (F1 > Actors > select one > Fields).
 * You write nothing for them: platform/pc/gen_actor_fields.py reads every
 * actor's struct when the PC game is built and lists its fields
 * (numbers, bools, angles, Vec3f/Vec3s, pointers, action functions). Nested
 * structs it can find are listed by their fields (collider.radius).
 */

#include "types.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
    DF_U8,
    DF_S8,
    DF_U16,
    DF_S16,
    DF_U32,
    DF_S32,
    DF_F32,
    DF_ANGLE, // s16 binary angle (0x10000 = 360 degrees), shown in degrees
    DF_VEC3F,
    DF_VEC3S,
    DF_STR,   // const char*
    DF_PTR,   // any pointer, shown read-only (an actor, or a function by its name)
    DF_BOOL,
} DevFieldType;

typedef struct
{
    const char* name;
    u16 offset; // from the start of the actor's struct
    u8 type;    // DevFieldType
} DevField;

typedef struct
{
    s16 actorId;         // -1: found by profile
    const DevField* fields;
    u16 count;
    const void* profile; // the actor's ActorProfile
} DevActorFields;

/* src/code/actor_debug.c (PC only) */
void DevTools_RegisterGeneratedFields(const DevActorFields* fields); // the generated files, at startup
const DevActorFields* DevTools_FieldsFor(s16 actorId);              // an actor id's list, or NULL

#ifdef __cplusplus
}
#endif

#endif
