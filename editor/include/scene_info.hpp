#pragma once

// the C library first, outside the 'this' rename: in C++ (libstdc++) <math.h> and
// the like bring templates that use 'this'
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <climits>
#include <utility>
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