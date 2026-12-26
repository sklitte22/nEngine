#pragma once

struct Inspector;

/* What the viewport shows in the Collision tab (or always, if asked). */
typedef enum
{
    COLVIEW_COLOR_SURFACE, // one color per surface (Blender material)
    COLVIEW_COLOR_TYPE,    // floor / wall / ceiling, by the engine's rule
    COLVIEW_COLOR_PLAIN,
} CollisionViewColor;

typedef struct CollisionView
{
    bool showScene;    // the map's meshes
    bool showActors;
    bool fill;         // the collision's faces
    bool wire;         // and edges
    bool xray;         // collision through walls
    bool showExits;    // surfaces with an exit in orange
    bool always;       // in every tab, not only Collision
    int colorMode;     // CollisionViewColor
    float opacity;     // the faces that aren't selected
} CollisionView;

extern CollisionView gCollisionView;

bool CollisionView_Active(const Inspector* inspector); // the overlay is on now
void CollisionView_Draw(Inspector* inspector);          // after Mesh_Rendering, inside BeginMode3D
void CollisionView_DrawSettings(Inspector* inspector);  // the Collision tab's View section
