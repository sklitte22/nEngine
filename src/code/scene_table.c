#include "scene.h"


#define DEFINE_SCENE(enumValue, name) \
    { enumValue, #name, "scenes/" #name "/" #name },
#define DEFINE_SCENE_UNSET(enumValue) \
    { enumValue, "", "" },
#define DEFINE_SCENE_EMPTY(enumValue) \
    { enumValue, name, "" },

SceneInfo gSceneTable[] = {
#include "tables/scene_table.h"
};

#undef DEFINE_SCENE
#undef DEFINE_SCENE_UNSET
#undef DEFINE_SCENE_EMPTY