/*
 * Named params (ActorProp in actor.h): an actor's two u32 params, read and
 * written by name. Each prop takes as many bits as its range needs, after the
 * ones before it in the same box. Nothing is added to the scene: the editor packs
 * the values into the params, the actor reads them back here.
 */
#include "global.h"

#include <string.h>

u32 ActorProp_Steps(const ActorProp* prop)
{
    switch (prop->type)
    {
        case ACTOR_PROP_TYPE_BOOL:
            return 2;
        case ACTOR_PROP_TYPE_ENUM:
        {
            u32 n = 1;
            for (const char* c = prop->options ? prop->options : ""; *c; c++)
            {
                n += (*c == '|');
            }
            return n;
        }
        default:
        {
            f32 step = (prop->step > 0.0f) ? prop->step : 1.0f;
            f32 n = (prop->max - prop->min) / step;
            return (n <= 0.0f) ? 1 : (u32)(n + 0.5f) + 1;
        }
    }
}

static u8 ActorProp_Bits(const ActorProp* prop)
{
    u32 steps = ActorProp_Steps(prop);
    u8 bits = 0;
    while (bits < 32 && (1ull << bits) < steps)
    {
        bits++;
    }
    return bits;
}

bool ActorProp_Layout(const ActorProfile* profile, u32 i, u8* shift, u8* bits)
{
    const ActorProp* prop = &profile->props[i];
    u32 at = 0;
    for (u32 j = 0; j < i; j++)
    {
        if (profile->props[j].param == prop->param)
        {
            at += ActorProp_Bits(&profile->props[j]);
        }
    }
    u8 b = ActorProp_Bits(prop);
    *shift = (u8)(at > 32 ? 32 : at);
    *bits = b;
    return at + b <= 32;
}

static u32 Mask(u8 bits)
{
    return bits >= 32 ? 0xFFFFFFFFu : ((1u << bits) - 1u);
}

f32 ActorProp_Read(const ActorProfile* profile, u32 i, const u32 param[2])
{
    const ActorProp* prop = &profile->props[i];
    u8 shift, bits;
    if (!ActorProp_Layout(profile, i, &shift, &bits))
    {
        return prop->def; // no room in the box: always its default
    }
    u32 raw = (param[prop->param & 1] >> shift) & Mask(bits);
    if (raw >= ActorProp_Steps(prop))
    {
        raw = ActorProp_Steps(prop) - 1;
    }
    switch (prop->type)
    {
        case ACTOR_PROP_TYPE_FLOAT:
        case ACTOR_PROP_TYPE_INT:
            return prop->min + prop->step * (f32)raw;
        default: // BOOL, ENUM
            return (f32)raw;
    }
}

void ActorProp_Write(const ActorProfile* profile, u32 i, u32 param[2], f32 value)
{
    const ActorProp* prop = &profile->props[i];
    u8 shift, bits;
    if (!ActorProp_Layout(profile, i, &shift, &bits) || bits == 0)
    {
        return;
    }
    f32 r = value;
    if (prop->type == ACTOR_PROP_TYPE_FLOAT || prop->type == ACTOR_PROP_TYPE_INT)
    {
        r = (prop->step > 0.0f) ? (value - prop->min) / prop->step : 0.0f;
    }
    f32 last = (f32)(ActorProp_Steps(prop) - 1);
    r = (r < 0.0f) ? 0.0f : (r > last ? last : r);
    u32 raw = (u32)(r + 0.5f);
    u32* p = &param[prop->param & 1];
    *p = (*p & ~(Mask(bits) << shift)) | ((raw & Mask(bits)) << shift);
}

void ActorProp_SetDefaults(const ActorProfile* profile, u32 param[2])
{
    param[0] = 0;
    param[1] = 0;
    if (profile == NULL || profile->props == NULL)
    {
        return;
    }
    for (u32 i = 0; i < profile->propCount; i++)
    {
        ActorProp_Write(profile, i, param, profile->props[i].def);
    }
}

const ActorProp* ActorProp_Find(const ActorProfile* profile, const char* name)
{
    if (profile == NULL || profile->props == NULL || name == NULL)
    {
        return NULL;
    }
    for (u32 i = 0; i < profile->propCount; i++)
    {
        if (strcmp(profile->props[i].name, name) == 0)
        {
            return &profile->props[i];
        }
    }
    return NULL;
}

f32 Actor_GetPropFloat(Actor* actor, const char* name)
{
    if (actor == NULL || actor->id < 0 || actor->id >= ACTOR_ID_MAX)
    {
        return 0.0f;
    }
    const ActorProfile* profile = gActorTable[actor->id].profile;
    const ActorProp* prop = ActorProp_Find(profile, name);
    if (prop == NULL)
    {
#ifdef __PC__
        Debug_Log("Actor %d: no prop named \"%s\" in its profile (ACTOR_PROPS). Reads 0.", actor->id, name);
#endif
        return 0.0f;
    }
    return ActorProp_Read(profile, (u32)(prop - profile->props), actor->param);
}

s32 Actor_GetPropInt(Actor* actor, const char* name)
{
    f32 v = Actor_GetPropFloat(actor, name);
    return (s32)(v < 0.0f ? v - 0.5f : v + 0.5f);
}

bool Actor_GetPropBool(Actor* actor, const char* name)
{
    return Actor_GetPropInt(actor, name) != 0;
}
