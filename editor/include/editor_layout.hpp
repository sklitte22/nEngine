#pragma once

struct Inspector;

/* The editor's fixed panels share the screen without overlapping:
 *
 *   +------+------------------------+-----------+
 *   | Left |        viewport        | Inspector |
 *   |      +------------------------+           |
 *   |      | Bottom: Timeline | ... |           |
 *   +------+------------------------+-----------+
 *   | [Clear] status bar                         |
 *   +--------------------------------------------+
 *
 * Drag a panel's inner edge to resize it; imgui.ini keeps the sizes.
 * Floating windows (Material Editor, Sound...) still go on top. */
typedef struct EditorLayout
{
    float top;    // under the menu bar
    float left;   // widths/height of the panels
    float right;
    float bottom;
    float status; // the status bar under it all (editor_status.hpp)
    bool shown;   // the panels are up (a scene is open): the scene view is between them
} EditorLayout;

extern EditorLayout gLayout;
extern int gBottomTab;        // the bottom panel's open tab (0 Timeline, 1 Templates)
extern int gBottomTabRequest; // >= 0: open that tab on the next frame

void Layout_Begin(); // at the start of the ImGui frame: screen size, menu bar
/* the docked panels (inside the ImGui frame) */
void Layout_LeftPanel(Inspector* inspector);
void Layout_RightPanel(Inspector* inspector);
void Layout_BottomPanel(Inspector* inspector);
