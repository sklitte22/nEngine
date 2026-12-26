#include "cs_func.h"

#include <stddef.h>

/* The game's tables/cs_func_table.h (see cs_func.h); none = no functions. */
#if __has_include("tables/cs_func_table.h")
#define NE_HAS_CS_FUNCS 1
#endif

#ifdef NE_HAS_CS_FUNCS
#define DEFINE_CS_FUNC(name, owner) void CsFunc_##name(PlayState* play, const CsFuncArgs* args);
#include "tables/cs_func_table.h"
#undef DEFINE_CS_FUNC
#endif

typedef struct CsFuncEntry
{
    const char* name;
    CsFunc func;
} CsFuncEntry;

static const CsFuncEntry sCsFuncs[] = {
#ifdef NE_HAS_CS_FUNCS
#define DEFINE_CS_FUNC(name, owner) { #name, CsFunc_##name },
#include "tables/cs_func_table.h"
#undef DEFINE_CS_FUNC
#endif
    { NULL, NULL },
};

#define CS_FUNC_COUNT ((int)(sizeof(sCsFuncs) / sizeof(sCsFuncs[0])) - 1)

static const CsFuncEntry* Find(s16 hash)
{
    if (hash == 0)
    {
        return NULL;
    }
    for (int i = 0; i < CS_FUNC_COUNT; i++)
    {
        if (CsFunc_Hash(sCsFuncs[i].name) == hash)
        {
            return &sCsFuncs[i];
        }
    }
    return NULL;
}

CsFunc CsFunc_Find(s16 hash)
{
    const CsFuncEntry* e = Find(hash);
    return e ? e->func : NULL;
}

const char* CsFunc_Name(s16 hash)
{
    const CsFuncEntry* e = Find(hash);
    return e ? e->name : NULL;
}

int CsFunc_Count(void)
{
    return CS_FUNC_COUNT;
}

const char* CsFunc_NameAt(int index)
{
    return (index >= 0 && index < CS_FUNC_COUNT) ? sCsFuncs[index].name : NULL;
}
