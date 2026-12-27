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
    int slices;
    float spacing;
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

ViewportSettings GetDefaultViewportSettings();
void DrawViewPortSettings(ViewportSettings* viewPort, Inspector* inspector);
/* The Camera Preview: the selected camera's view, fixed in the viewport's
 * bottom-right corner (drag its edge to scale it, X to close). Nothing shows
 * while no camera is selected. */
void RenderViewportSettingsWindow(ViewportSettings& viewport, Inspector* inspector);
/* The main menu bar's Window menu: Camera Preview on/off, its platform, the editor camera. */
void Viewport_DrawWindowMenu(ViewportSettings* viewport);
void RenderCameraPreview(Inspector* inspector, Camera3D camRef);

#endif