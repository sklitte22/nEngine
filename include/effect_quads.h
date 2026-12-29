#ifndef EFFECT_QUADS_H
#define EFFECT_QUADS_H

/*
 * Quads in the world that the code makes every frame: a sword's trail, a beam,
 * a flash. Colored by corner, see-through by alpha, seen from both sides, not
 * lit, no texture. Drawn after everything else in the world, behind what is in
 * front of them.
 *
 *   EffectQuad_Add(corners, colors); // in an actor's Draw, every frame it shows
 *
 * The corners go around the quad.
 */
#include "gfx.h"
#include "types.h"

#define EFFECT_QUADS_MAX 256 // a frame; more are left out

void EffectQuad_Add(const Vec3f corners[4], const nColor colors[4]);

/* the engine's render queue (engine.c) */
void EffectQuads_Reset(void);
void EffectQuads_Render(void);

#endif
