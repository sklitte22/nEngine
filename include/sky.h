#ifndef SKY_H
#define SKY_H

#include "gfx.h"

/* The sky: a dome made in code, two colors (top and horizon; below the horizon
 * is the horizon color too). It is drawn after the opaque and cutout meshes,
 * only where nothing was drawn, and before the transparent ones: so it never
 * covers anything, and transparent clouds / stars blend over it.
 *
 * Each frame something (the environment) queues it with Sky_Queue; frames that
 * do not, show no sky (the clear color). Changing the colors costs nothing:
 * they are material constants, the dome's vertices only hold the blend. */
void Sky_Queue(Vec3f eye, f32 radius, nColor top, nColor horizon);
void Sky_Render(void); // Mesh_Rendering calls it between the cutout and transparent meshes

#endif
