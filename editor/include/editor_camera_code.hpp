#pragma once

/* A scene camera's mode: the game's camera modes (tables/camera_table.h, see
 * camera.h) as a list, "Open Camera Code" and "New Camera..." (adds the table
 * line and cameras/<name>.c; the auto reload builds it in). */

#include "types.h"

void CameraEditor_DrawMode(u8* mode);
