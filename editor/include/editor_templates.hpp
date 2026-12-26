#pragma once
#include "editor_selection.hpp"

struct Inspector;

/* Templates: an actor or camera saved as a file (assets/templates/<name>.ntemplate)
 * and placed again from the Templates panel: drag it into the viewport (it lands
 * where the mouse meets the ground) or double-click it (the middle of the view).
 * A placed template is a copy: changing the template later changes nothing placed.
 *
 *   actor:  type (by enum name), params, rotation, scale, headers it shows in
 *   camera: mode, fov, rotation, height above the ground */

void Templates_DrawPanel(Inspector* inspector); // the list (the bottom panel's Templates tab)
void Templates_Draw(Inspector* inspector);      // popups and dropping into the viewport, once a frame

/* "Save as Template..." (and "Open Actor Code" for actors) for a right-click
 * menu that is open now. */
void Templates_MenuItems(Inspector* inspector, SelectionType type, int index);
/* asks for a name, then saves */
void Templates_BeginSave(Inspector* inspector, SelectionType type, int index);

/* Opens the actor's source in VS Code at its _Init function (like Unity's
 * "Open C# Script"); without VS Code the file opens in its default app. */
bool ActorCode_Open(int actorId);
/* the source file of an actor type ("" if not found) */
const char* ActorCode_Path(int actorId, int* line);
