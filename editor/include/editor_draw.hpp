#pragma once
#include <raylib.h>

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
#include "gfx.h"
}
#undef this





void Engine_UploadModel(nMesh* mesh);
void Engine_DrawModel(nMesh* mesh);




