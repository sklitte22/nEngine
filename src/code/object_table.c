#include "object.h"

#define DEFINE_OBJECT(enumValue, name) \
    { enumValue, #name, "objects/" #name "/" #name ".nobj", 0 },
#define DEFINE_OBJECT_KEEP(enumValue, name) \
    { enumValue, #name, "objects/" #name "/" #name ".nobj", 1 },
#define DEFINE_OBJECT_UNSET(enumValue) \
    { enumValue, "", "" },
#define DEFINE_OBJECT_EMPTY(enumValue) \
    { enumValue, name, "" },

ObjectInfo gObjectTable[] = {
#include "tables/object_table.h"
};

#undef DEFINE_OBJECT
#undef DEFINE_OBJECT_KEEP
#undef DEFINE_OBJECT_UNSET
#undef DEFINE_OBJECT_EMPTY