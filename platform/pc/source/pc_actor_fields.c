/*
 * C-side layout checks for the PC dev tools (F1). Only the PC build compiles this
 * file. The actors' field lists live in src/code/actor_debug.c.
 */
#include "pc_devtools.h"

#include <stddef.h>
#include <stdio.h>

#include "play.h"

/* The C layout of PlayState, so the C++ tools can check they see the same one. */
u32 DevTools_CPlayStateSize(void) { return (u32)sizeof(PlayState); }
u32 DevTools_CPlayStateLastOffset(void) { return (u32)offsetof(PlayState, hudCtx); }
u32 DevTools_CActorSize(void) { return (u32)sizeof(Actor); }
