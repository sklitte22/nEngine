#pragma once

struct Inspector;

/* Material Editor: edit the materials per submesh, with separate setups for
 * 3DS/PC (citro3d combiner, 6 stages) and Wii (GX TEV, 16 stages). Saved to
 * an .nmat next to the .nobj / .nmap. It is the Material tab of the right
 * panel; while it edits an object, the object is shown in the middle of the
 * editor in place of the scene. */

void MaterialEditor_Init(void);   // after InitWindow (loads the Wii preview shader)
void MaterialEditor_Toggle(void);  // to the Material tab and back
bool MaterialEditor_IsOpen(void);  // the Material tab is showing
void MaterialEditor_DrawPanel(Inspector* inspector); // the tab's contents (Scene_DrawUI)
bool MaterialEditor_ShowsObject(void); // the object is shown in place of the scene
void MaterialEditor_OpenObject(int objectId);
void MaterialEditor_Draw(Inspector* inspector);

/* Sets the light uniforms on the Wii preview shader (call next to Engine_DrawLights). */
void MaterialEditor_SetLights(Inspector* inspector);

/* The object view: draws the selected object alone into its own render texture.
 * Call after the 3D scene and before rlImGuiBegin(). */
void MaterialEditor_RenderObjectView(Inspector* inspector);

/* Scene viewport: while the Material tab edits the scene's rooms, a left click on the map
 * (not on an actor/light) selects that room material. Call after
 * Select_UpdateAll(). The highlight is drawn inside BeginMode3D. */
void MaterialEditor_ScenePick(Inspector* inspector);
void MaterialEditor_DrawSceneHighlight(Inspector* inspector);
