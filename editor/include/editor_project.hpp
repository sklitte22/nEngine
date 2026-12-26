#pragma once

/* The game project and its scenes, without file dialogs.
 *
 * A project is a game folder (project.json, tables/, actors/, config/, assets/).
 * A scene lives in assets/scenes/<name>/ as <name>.nmap (from Blender),
 * <name>.nproj (the editor's save) and <name>.nscene (what the game loads), and
 * is listed in tables/scene_table.h. Save writes the .nproj and the .nscene.
 *
 * The editor is built for one project (its actors are compiled in), so opening
 * another project rebuilds the editor for it and starts it again. */

typedef struct Inspector Inspector;
typedef struct EditorCamera EditorCamera;

void Project_DrawMenus(Inspector* inspector); // inside the main menu bar
void Project_DrawFileMenuItems(Inspector* inspector); // New Scene, Open Scene: at the top of the File menu
void Project_Draw(Inspector* inspector);      // windows and popups, every frame
void Project_SaveScene(Inspector* inspector); // Ctrl+S: .nproj + .nscene
/* Once, before the main loop: back in the scene an auto reload left (and its view),
 * else the start screen (recent projects; each opens as it was left). */
void Project_Startup(Inspector* inspector, EditorCamera* viewCam);
/* Once, after the main loop: the project's state (scene, header, view, unsaved
 * changes) for the next time it is opened. */
void Project_Shutdown(Inspector* inspector);

/* Destroys the editor's running actors; they are spawned again from the
 * scene's actor list on the next frame. */
void Editor_ClearActors(Inspector* inspector);
extern bool gEditorActorsSpawned;

/* Play in game (the Cutscenes tab): save, build and start the PC game in the open
 * scene and header, playing this cutscene, as if by this spawn (-1: none). */
void Project_PlayCutscene(Inspector* inspector, int cutscene, int spawn);

#include <string>
/* The game's two HUDs (config/game.h GAME_HUD_TOP / GAME_HUD_BOTTOM): their
 * names now. Set rewrites config/game.h (the game takes it at its next build). */
std::string Project_HudName(bool bottom);
bool Project_SetHudName(bool bottom, const std::string& name);
