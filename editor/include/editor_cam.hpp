#ifndef EDITOR_CAM_H
#define EDITOR_CAM_H

#include "raylib.h"

#include "rlImGui.h"

#include "editor_inspector.hpp"

typedef struct EditorCamera
{
    Vector3 pos;
    Vector3 rot;
    float fov;
    float speedMultiply;
    float nearPlane; // like the game's camera (camera.c): 1 .. 10000
    float farPlane;
    bool orthographic;
    Vector3 prevPos;
    Vector3 prevRot;
} EditorCamera;

typedef struct Grid
{
    bool show;
    int slices;    // lines out from the middle each way
    float spacing; // world units between lines (a door is 100)
} Grid;

typedef struct ViewportSettings
{
    Grid grid;
    bool showOriginGizmo;
    bool customBackgroundColor;
    bool disableSkyBox;
    bool showSky; // the scene env's sky dome in the editor view
    bool showFog; // and its fog (the Camera Preview always shows both)
    bool showBloom; // and its bloom
    bool showGrade; // and its color grading
    int lineThickness; // the helpers' lines (grid, gizmos, collision), 1..4 pixels
    EditorCamera camera;
    Vector3 backgroundColor;
    RenderTexture2D cameraPreview;
    int previewPlatform; // PREVIEW_PLATFORM_*: the Camera Preview uses that console's projection
    bool showCameraPreview; // Window > Camera Preview: in the viewport's corner while a camera is selected
} ViewportSettings;

enum
{
    PREVIEW_PLATFORM_WII = 0, // 640x480, 4:3
    PREVIEW_PLATFORM_WII_WIDE, // 16:9
    PREVIEW_PLATFORM_3DS,      // 400x240, 5:3
    PREVIEW_PLATFORM_PC,       // 1280x960, 4:3 (all: fovy = the camera's fov)
    PREVIEW_PLATFORM_COUNT
};

/* Near/far for the 3D views: call right before BeginMode3D (raylib's own default is 0.01 .. 1000). */
void Viewport_SetClipPlanes(float nearPlane, float farPlane);
void Viewport_ResetClipPlanes();

/* The scene view is the part of the window between the panels (screen pixels;
 * the whole window while no scene is open). The 3D scene is drawn there with
 * that part's own aspect, so straight ahead is the middle of what you see.
 * Use these instead of BeginMode3D / GetMouseRay / GetWorldToScreen for the
 * main view, so clicks and the picture agree. */
Rectangle Viewport_Rect();
/* the grid's light lines (light = true) or its two middle lines */
void Viewport_DrawGrid(const ViewportSettings* viewPort, bool light);
void Viewport_Begin3D(Camera camera);
void Viewport_End3D();
Ray Viewport_MouseRay(Vector2 screen, Camera camera);
Vector2 Viewport_WorldToScreen(Vector3 pos, Camera camera);
Vector2 Viewport_Center(); // the middle of the scene view (screen pixels)

ViewportSettings GetDefaultViewportSettings();
void DrawViewPortSettings(ViewportSettings* viewPort, Inspector* inspector);
// The selected object's RGB move axes: last, always in front, the same size on screen.
void Viewport_DrawSelectionGizmo(Inspector* inspector);
/* The Camera Preview: the selected camera's view, fixed in the viewport's
 * bottom-right corner (drag its edge to scale it, X to close). Nothing shows
 * while no camera is selected. */
void RenderViewportSettingsWindow(ViewportSettings& viewport, Inspector* inspector);
/* The main menu bar's Window menu: Camera Preview on/off, its platform, the editor camera. */
void Viewport_DrawWindowMenu(ViewportSettings* viewport);
void RenderCameraPreview(Inspector* inspector, Camera3D camRef);

#endif