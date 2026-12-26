#ifndef GAME_CONFIG_H
#define GAME_CONFIG_H

/* This game's settings for the engine (included by the engine's game.c).
 * Written by the editor's Project Settings. */

/* Start: where the game begins. */
#define GAME_START_SCENE SCENE_NONE // the game starts in this scene (tables/scene_table.h)
#define GAME_START_HEADER 0 // its header (setup), from 0

/* Test start: a debug start for trying out a scene. While GAME_TEST_START is 1
 * the game starts here instead. Turn it off for the real game. */
#define GAME_TEST_START 1
#define GAME_TEST_SCENE SCENE_NONE // the test start's scene (tables/scene_table.h)
#define GAME_TEST_HEADER 0 // its header (setup), from 0

/* Frame rate cap per platform (60 or 30). The game runs on delta time:
 * the same speed at both, 30 only draws half as often. */
#define GAME_FPS_PC 60
#define GAME_FPS_WII 60
#define GAME_FPS_3DS 30

#endif
