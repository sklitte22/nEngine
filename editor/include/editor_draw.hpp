#pragma once
#include <raylib.h>

#define this _this
extern "C"
{
#include "gfx.h"
}
#undef this





void Engine_UploadModel(nMesh* mesh);
void Engine_DrawModel(nMesh* mesh);




