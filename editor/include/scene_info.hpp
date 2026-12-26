#pragma once

#define this _this
extern "C"
{
    #include "scene.h"
}
#undef this

#include "editor_draw.hpp"

struct Inspector;

nMesh* LoadMesh(const char* filepath);
void Engine_DrawModel(nMesh* mesh);
void Engine_UploadModel(nMesh* mesh);