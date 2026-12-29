#include "editor_layout.hpp"
#include "editor_material.hpp"
#include "editor_cam.hpp"
#include "editor_cutscenes.hpp"
#include "imgui.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif
#include <cfloat>
#include <cstdio>

struct PreviewPlatform
{
    const char* name;
    int w, h;   // preview size (the console's aspect)
    float fovy; // 0 = the camera's own fov
};

static const PreviewPlatform kPreviewPlatforms[PREVIEW_PLATFORM_COUNT] = {
    { "Wii 4:3", 640, 480, 0.0f },
    { "Wii 16:9", 854, 480, 0.0f },
    { "3DS", 400, 240, 0.0f },
    { "PC", 640, 480, 0.0f },
};

void Viewport_SetClipPlanes(float nearPlane, float farPlane)
{
    if (!(nearPlane > 0.0f))
        nearPlane = 1.0f;
    if (!(farPlane > nearPlane))
        farPlane = nearPlane * 10.0f;
    rlSetClipPlanes(nearPlane, farPlane);
}

void Viewport_ResetClipPlanes()
{
    rlSetClipPlanes(RL_CULL_DISTANCE_NEAR, RL_CULL_DISTANCE_FAR);
}

/* ---------------------------------------------------------------- the scene view's rectangle */

Rectangle Viewport_Rect()
{
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    if (!gLayout.shown)
        return (Rectangle){ 0.0f, 0.0f, sw, sh };
    float x = gLayout.left;
    float y = gLayout.top;
    float w = sw - gLayout.left - gLayout.right;
    float h = sh - gLayout.top - gLayout.status - gLayout.bottom;
    if (w < 16.0f || h < 16.0f) // panels wider than the window: never an empty view
        return (Rectangle){ 0.0f, 0.0f, sw, sh };
    return (Rectangle){ x, y, w, h };
}

Vector2 Viewport_Center()
{
    Rectangle r = Viewport_Rect();
    return (Vector2){ r.x + r.width * 0.5f, r.y + r.height * 0.5f };
}

static GLint sOldViewport[4]; // the target's viewport before Viewport_Begin3D: put back after

/* BeginMode3D (raylib rcore.c), but into Viewport_Rect with its aspect */
void Viewport_Begin3D(Camera camera)
{
    rlDrawRenderBatchActive();

    Rectangle r = Viewport_Rect();
    // the real viewport: the window's pixels (2x on a Retina screen) or a texture's
    glGetIntegerv(GL_VIEWPORT, sOldViewport);
    int fbW = sOldViewport[2], fbH = sOldViewport[3];
    float sx = (float)fbW / (float)std::max(1, GetScreenWidth());
    float sy = (float)fbH / (float)std::max(1, GetScreenHeight());
    int vx = sOldViewport[0] + (int)(r.x * sx + 0.5f), vw = (int)(r.width * sx + 0.5f);
    int vh = (int)(r.height * sy + 0.5f);
    int vy = sOldViewport[1] + fbH - (int)((r.y + r.height) * sy + 0.5f); // GL counts from the bottom
    rlViewport(vx, vy, vw, vh);

    rlMatrixMode(RL_PROJECTION);
    rlPushMatrix();
    rlLoadIdentity();
    double aspect = (double)r.width / (double)std::max(1.0f, r.height);
    if (camera.projection == CAMERA_ORTHOGRAPHIC)
    {
        double top = camera.fovy / 2.0;
        double right = top * aspect;
        rlOrtho(-right, right, -top, top, rlGetCullDistanceNear(), rlGetCullDistanceFar());
    }
    else
    {
        double top = rlGetCullDistanceNear() * tan(camera.fovy * 0.5 * DEG2RAD);
        double right = top * aspect;
        rlFrustum(-right, right, -top, top, rlGetCullDistanceNear(), rlGetCullDistanceFar());
    }

    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    Matrix view = MatrixLookAt(camera.position, camera.target, camera.up);
    rlMultMatrixf(MatrixToFloat(view));
    rlEnableDepthTest();
}

void Viewport_End3D()
{
    EndMode3D(); // draws what is batched, still in the scene view
    rlViewport(sOldViewport[0], sOldViewport[1], sOldViewport[2], sOldViewport[3]);
}

Ray Viewport_MouseRay(Vector2 screen, Camera camera)
{
    Rectangle r = Viewport_Rect();
    Vector2 local = { screen.x - r.x, screen.y - r.y };
    return GetScreenToWorldRayEx(local, camera, (int)r.width, (int)r.height);
}

Vector2 Viewport_WorldToScreen(Vector3 pos, Camera camera)
{
    Rectangle r = Viewport_Rect();
    Vector2 p = GetWorldToScreenEx(pos, camera, (int)r.width, (int)r.height);
    return (Vector2){ p.x + r.x, p.y + r.y };
}

ViewportSettings GetDefaultViewportSettings()
{
    ViewportSettings settings;

    // Standard kameraverdier
    settings.camera.pos = { 0.0f, 10.0f, -10.0f };
    settings.camera.rot = { -45.0f, 0.0f, 0.0f };
    settings.camera.fov = 60.0f;
    settings.camera.speedMultiply = 10.0f;
    settings.camera.nearPlane = 1.0f;
    settings.camera.farPlane = 10000.0f;
    settings.previewPlatform = PREVIEW_PLATFORM_WII;
    settings.showCameraPreview = true;
    settings.camera.orthographic = false;

    settings.grid.slices = 20;     // 20 squares out each way:
    settings.grid.spacing = 50.0f; // half a door each, 2000 units across
    settings.lineThickness = 2;
    settings.grid.show = true;
    settings.showSky = true;
    settings.showFog = false;
    settings.showBloom = true;
    settings.showGrade = true;

    settings.showOriginGizmo = true;
    settings.customBackgroundColor = true;
    settings.backgroundColor = { 0.15f, 0.15f, 0.18f };

    return settings;
}

void OriginGizmoDraw()
{
    float axisLength = 2.0f;
    float axisThickness = 0.01f;

    DrawCylinderEx((Vector3){ 0, 0, 0 }, (Vector3){ axisLength, 0, 0 }, axisThickness, axisThickness, 3, RED);
    DrawCylinderEx((Vector3){ 0, 0, 0 }, (Vector3){ 0, axisLength, 0 }, axisThickness, axisThickness, 3, GREEN);
    DrawCylinderEx((Vector3){ 0, 0, 0 }, (Vector3){ 0, 0, axisLength }, axisThickness, axisThickness, 3, BLUE);
}

void OriginDraw3D(Vector3 position, Vector3 rotation, Inspector inspector)
{
    // The same size on screen at any distance, like Unity: in
    // perspective the length follows the distance to the camera, in
    // ortho the height of the view.
    float camDist = Vector3Distance(position, inspector.camera.position);
    if (inspector.camera.projection == CAMERA_ORTHOGRAPHIC)
    {
        camDist = inspector.camera.fovy * 0.9f;
    }
    float axisLength = 0.15f * camDist;
    float axisThickness = 0.0015f * camDist;
    float headLength = 0.025f * camDist;
    float headRadius = 0.007f * camDist;

    Quaternion q = QuaternionIdentity();

    Quaternion rotY = QuaternionFromAxisAngle(
        (Vector3){ 0, 1, 0 },
        -rotation.y * DEG2RAD);

    Quaternion rotX = QuaternionFromAxisAngle(
        (Vector3){ 1, 0, 0 },
        rotation.x * DEG2RAD);

    Quaternion rotZ = QuaternionFromAxisAngle(
        (Vector3){ 0, 0, 1 },
        rotation.z * DEG2RAD);

    // yaw first, then local pitch, then local roll
    q = QuaternionMultiply(rotY, rotX);
    q = QuaternionMultiply(q, rotZ);

    Matrix rotationMatrix = QuaternionToMatrix(q);

    Vector3 right = Vector3Transform((Vector3){ 1, 0, 0 }, rotationMatrix);
    Vector3 up = Vector3Transform((Vector3){ 0, 1, 0 }, rotationMatrix);
    Vector3 forward = Vector3Transform((Vector3){ 0, 0, 1 }, rotationMatrix);

    Vector3 endX = Vector3Add(position, Vector3Scale(right, axisLength));
    Vector3 endY = Vector3Add(position, Vector3Scale(up, axisLength));
    Vector3 endZ = Vector3Add(position, Vector3Scale(forward, axisLength));

    // Always in front: the gizmo is drawn with no depth test, so a
    // wall or the ground never hides it.
    rlDrawRenderBatchActive();
    rlDisableDepthTest();

    Vector3 ends[3] = { endX, endY, endZ };
    Vector3 dirs[3] = { right, up, forward };
    Color colors[3] = { RED, GREEN, BLUE };
    for (int i = 0; i < 3; i++)
    {
        Vector3 tip = Vector3Add(ends[i], Vector3Scale(dirs[i], headLength));
        DrawCylinderEx(position, ends[i], axisThickness, axisThickness, 4, colors[i]);
        DrawCylinderEx(ends[i], tip, headRadius, 0.0f, 8, colors[i]);
    }

    rlDrawRenderBatchActive();
    rlEnableDepthTest();
}

void DrawCameraGizmo(Vector3 pos, Vector3 rot, float size, u8 selected)
{
    float w = size * 15.0f;
    float d = size * 10.0f;

    Quaternion q = QuaternionIdentity();

    f32 rotYf = -rot.y;
    if (selected == 2)
    {
        rotYf = rot.y;
    }

    Quaternion rotY = QuaternionFromAxisAngle(
        (Vector3){ 0, 1, 0 },
        rotYf * DEG2RAD);

    Quaternion rotX = QuaternionFromAxisAngle(
        (Vector3){ 1, 0, 0 },
        rot.x * DEG2RAD);

    Quaternion rotZ = QuaternionFromAxisAngle(
        (Vector3){ 0, 0, 1 },
        rot.z * DEG2RAD);

    q = QuaternionMultiply(rotY, rotX);
    q = QuaternionMultiply(q, rotZ);

    Matrix rotationMatrix = QuaternionToMatrix(q);

    Vector3 right = Vector3Transform((Vector3){ 1, 0, 0 }, rotationMatrix);
    Vector3 up = Vector3Transform((Vector3){ 0, 1, 0 }, rotationMatrix);
    Vector3 forward = Vector3Transform((Vector3){ 0, 0, 1 }, rotationMatrix);

    // Front rectangle
    Vector3 p1 = Vector3Add(pos, Vector3Add(Vector3Scale(right, -w), Vector3Add(Vector3Scale(up, -w * 0.75f), Vector3Scale(forward, d))));

    Vector3 p2 = Vector3Add(pos, Vector3Add(Vector3Scale(right, w), Vector3Add(Vector3Scale(up, -w * 0.75f), Vector3Scale(forward, d))));

    Vector3 p3 = Vector3Add(pos, Vector3Add(Vector3Scale(right, w), Vector3Add(Vector3Scale(up, w * 0.75f), Vector3Scale(forward, d))));

    Vector3 p4 = Vector3Add(pos, Vector3Add(Vector3Scale(right, -w), Vector3Add(Vector3Scale(up, w * 0.75f), Vector3Scale(forward, d))));

    // Camera eye
    Vector3 eye = pos;

    // Orange cameras, yellow when selected, sky blue for cutscene points.
    Color color = (Color){ 255, 150, 60, 255 };
    if (selected)
    {
        color = YELLOW;
    }
    if (selected == 2)
    {
        color = SKYBLUE;
    }
    Color dark = (Color){ (u8)(color.r * 0.35f), (u8)(color.g * 0.35f), (u8)(color.b * 0.35f), 255 };
    Color glass = (Color){ color.r, color.g, color.b, 60 };

    // the body: a box behind the eye
    float bw = w * 0.45f;
    float bh = w * 0.55f;
    float bd = d * 1.6f;
    Vector3 b[8];
    for (int i = 0; i < 8; i++)
    {
        float sx = (i & 1) ? bw : -bw;
        float sy = (i & 2) ? bh : -bh;
        float sz = (i & 4) ? 0.0f : -bd;
        b[i] = Vector3Add(eye, Vector3Add(Vector3Scale(right, sx), Vector3Add(Vector3Scale(up, sy), Vector3Scale(forward, sz))));
    }
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    const int faces[6][4] = { { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 } };
    for (int f = 0; f < 6; f++)
    {
        DrawTriangle3D(b[faces[f][0]], b[faces[f][1]], b[faces[f][2]], dark);
        DrawTriangle3D(b[faces[f][0]], b[faces[f][2]], b[faces[f][3]], dark);
    }
    const int edges[12][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 }, { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    for (int e = 0; e < 12; e++)
    {
        DrawLine3D(b[edges[e][0]], b[edges[e][1]], color);
    }

    // the view: tinted glass in front, then the frame
    DrawTriangle3D(p1, p2, p3, glass);
    DrawTriangle3D(p1, p3, p4, glass);

    DrawLine3D(p1, p2, color);
    DrawLine3D(p2, p3, color);
    DrawLine3D(p3, p4, color);
    DrawLine3D(p4, p1, color);

    DrawLine3D(eye, p1, color);
    DrawLine3D(eye, p2, color);
    DrawLine3D(eye, p3, color);
    DrawLine3D(eye, p4, color);

    // which way is up: a filled triangle on top of the frame
    Vector3 topMid = Vector3Scale(Vector3Add(p3, p4), 0.5f);
    Vector3 t1 = Vector3Add(topMid, Vector3Scale(right, -w * 0.35f));
    Vector3 t2 = Vector3Add(topMid, Vector3Scale(right, w * 0.35f));
    Vector3 t3 = Vector3Add(topMid, Vector3Scale(up, w * 0.4f));
    DrawTriangle3D(t1, t2, t3, color);

    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
}

void RenderCameraPreview(Inspector* inspector, Camera3D camRef)
{
    ViewportSettings* vs = inspector->viewSettings;
    const PreviewPlatform& pf = kPreviewPlatforms[vs->previewPlatform];
    if (vs->cameraPreview.texture.width != pf.w || vs->cameraPreview.texture.height != pf.h)
    {
        UnloadRenderTexture(vs->cameraPreview);
        vs->cameraPreview = LoadRenderTexture(pf.w, pf.h);
    }
    if (pf.fovy > 0.0f)
    {
        camRef.fovy = pf.fovy;
    }

    BeginTextureMode(vs->cameraPreview);
    ClearBackground(BLACK);

    Viewport_SetClipPlanes(1.0f, 10000.0f); // the game camera's near/far (camera.c)
    BeginMode3D(camRef);

    Engine_DrawLights(shader0, inspector->lightInfo, inspector);
    MaterialEditor_SetLights(inspector);

    Mesh_ResetOrder();

    PC_Set_Matrix_Vec_ScaleSep(
        (Vector3){ 0, 0, 0 },
        (Vector3){ 0, 0, 0 },
        1.0f);

    nMap* map = inspector->currentMap;

    if (map)
    {
        for (u32 room = 0; room < map->roomCount; room++)
        {
            if (!inspector->drawAllRooms &&
                !inspector->showRooms[room])
            {
                continue;
            }

            Nmb* nmb = map->roomNmb[room];

            if (!nmb)
            {
                continue;
            }

            for (int m = 0; m < nmb->meshCount; m++)
            {
                nMesh* mesh = nmb->mesh[m];

                if (mesh)
                {
                    Mesh_Draw(mesh);
                }
            }
        }
    }

    ActorPreview_DrawAll(inspector);

    Mesh_SetSortCamera(camRef.position.x, camRef.position.y, camRef.position.z);
    Scene_QueueEnvPreview(inspector, camRef.position, camRef.target, 1.0f, 10000.0f, true, true); // as in the game
    Mesh_Rendering();
    Scene_EndEnvPreview();

    EndMode3D();
    Viewport_ResetClipPlanes();
    EndTextureMode();
}

/* raylib's DrawGrid in two parts: the light lines (thin, their own layer) or
 * the two darker middle lines through the origin (with the thick helpers) */
void Viewport_DrawGrid(const ViewportSettings* viewPort, bool light)
{
    if (!viewPort->grid.show)
        return;
    int n = viewPort->grid.slices;
    float s = viewPort->grid.spacing, half = n * s;
    rlBegin(RL_LINES);
    for (int i = -n; i <= n; i++)
    {
        if ((i == 0) == light)
            continue;
        if (light)
            rlColor3f(0.75f, 0.75f, 0.75f);
        else
            rlColor3f(0.5f, 0.5f, 0.5f);
        float p = (float)i * s;
        rlVertex3f(p, 0.0f, -half);
        rlVertex3f(p, 0.0f, half);
        rlVertex3f(-half, 0.0f, p);
        rlVertex3f(half, 0.0f, p);
    }
    rlEnd();
}

void DrawViewPortSettings(ViewportSettings* viewPort, Inspector* inspector)
{
    if (viewPort->grid.show)
    {
        Viewport_DrawGrid(viewPort, false); // the two middle lines (the light ones: Viewport_DrawGrid(.., true))
    }

    if (viewPort->showOriginGizmo)
    {
        OriginGizmoDraw();
    }

    for (int i = 0; i < inspector->camCtx.camCount; i++)
    {
        Cam* cam = &inspector->camCtx.camera[i];
        DrawCameraGizmo(cam->pos, cam->rot, 1.0f, false);
    }

    SelectableRef* curSelected = Select_GetSelectedRef(inspector);

    // The origin marks: seen through the actors and walls, always visible.
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    for (int i = 0; i < inspector->selectableCount; i++)
    {
        if (inspector->selectables[i].type != SELECTION_CAMERA)
        {
            DrawSphereWires(*inspector->selectables[i].posPtr, 1, 10, 10, WHITE);
        }
    }
    rlDrawRenderBatchActive();
    rlEnableDepthTest();
    if (inspector->cutscenes != NULL &&
        inspector->curCutscene >= 0 &&
        inspector->curCutscene < inspector->cutsceneCount)
    {
        CutsceneData* cutscene = &inspector->cutscenes[inspector->curCutscene];

        // not while the cutscene is shown (played, timeline held): the view is the game's picture then
        int shownPoints = Cutscene_IsShowing(inspector) ? 0 : cutscene->camPointsCount;
        for (int i = 0; i < shownPoints; i++)
        {
            CutsceneCamPoint* point = &cutscene->camPoints[i];

            Vector3 pos = Vec3f_To_Vector3(point->eye);

            Vector3 rot = Vec3f_To_Vector3(
                Camera_GetRotationDegFromEyeAt(point->eye, point->at));

            DrawCameraGizmo(pos, rot, 1.0f, 2);

            if (i > 0)
            {
                DrawLine3D(Vec3f_To_Vector3(cutscene->camPoints[i].eye), Vec3f_To_Vector3(cutscene->camPoints[i - 1].eye), WHITE);
            }
        }

        // cues (Cutscenes tab): each channel's path, and where it is at the timeline's frame
        if (inspector->tab == TAB_CUTSCENES && cutscene->cuePoints != NULL)
        {
            for (int i = 0; i < cutscene->cuePointsCount; i++)
            {
                const CutsceneCuePoint* p = &cutscene->cuePoints[i];
                unsigned int u = Cutscene_CueColor(p->channel); // ImU32: r in the low byte
                Color col = { (u8)(u & 0xFF), (u8)((u >> 8) & 0xFF), (u8)((u >> 16) & 0xFF), 255 };
                DrawCubeWires(Vec3f_To_Vector3(p->pos), 6, 6, 6, col);
                if (i > 0 && cutscene->cuePoints[i - 1].channel == p->channel)
                    DrawLine3D(Vec3f_To_Vector3(cutscene->cuePoints[i - 1].pos), Vec3f_To_Vector3(p->pos), col);
            }
            CutsceneCue cues[CS_CUE_CHANNELS] = {};
            Cutscene_CuesAt(cutscene, inspector->timeLine.curFrame, cues);
            for (int c = 0; c < CS_CUE_CHANNELS; c++)
            {
                if (cues[c].value == 0)
                    continue;
                unsigned int u = Cutscene_CueColor(c);
                Color col = { (u8)(u & 0xFF), (u8)((u >> 8) & 0xFF), (u8)((u >> 16) & 0xFF), 255 };
                Vector3 at = Vec3f_To_Vector3(cues[c].pos);
                DrawSphere(at, 8, col);
                // facing: rot.y as an actor's (0 = +z)
                float yaw = cues[c].rot.y * (PI / 32768.0f);
                DrawLine3D(at, (Vector3){ at.x + sinf(yaw) * 30.0f, at.y, at.z + cosf(yaw) * 30.0f }, col);
            }
        }
    }

    inspector->previewCameraActive = false;
    if (curSelected != NULL)
    {
        if (curSelected->type == SELECTION_CAMERA)
        {
            DrawCameraGizmo(*curSelected->posPtr, *curSelected->rotPtr, 1.0f, true);

            Vector3 rot = *curSelected->rotPtr;

            Quaternion q = QuaternionIdentity();

            Quaternion rotY = QuaternionFromAxisAngle(
                (Vector3){ 0, 1, 0 },
                -rot.y * DEG2RAD);

            Quaternion rotX = QuaternionFromAxisAngle(
                (Vector3){ 1, 0, 0 },
                rot.x * DEG2RAD);

            Quaternion rotZ = QuaternionFromAxisAngle(
                (Vector3){ 0, 0, 1 },
                rot.z * DEG2RAD);

            q = QuaternionMultiply(rotY, rotX);
            q = QuaternionMultiply(q, rotZ);

            Matrix rotationMatrix = QuaternionToMatrix(q);

            Vector3 forward = Vector3Transform(
                (Vector3){ 0, 0, 1 },
                rotationMatrix);

            Vector3 up = Vector3Transform(
                (Vector3){ 0, 1, 0 },
                rotationMatrix);

            Camera3D camRef = { 0 };

            camRef.position = *curSelected->posPtr;
            camRef.target = Vector3Add(camRef.position, forward);
            camRef.up = up;
            camRef.fovy = 60.0f;
            camRef.projection = CAMERA_PERSPECTIVE;

            inspector->previewCamera = camRef;
            inspector->previewCameraActive = true;
        }

        // the move gizmo comes last, in Viewport_DrawSelectionGizmo
    }
}

void Viewport_DrawSelectionGizmo(Inspector* inspector)
{
    SelectableRef* curSelected = Select_GetSelectedRef(inspector);
    if (curSelected == NULL || curSelected->posPtr == NULL || curSelected->rotPtr == NULL)
    {
        return;
    }
    OriginDraw3D(*curSelected->posPtr, *curSelected->rotPtr, *inspector);
}

struct PreviewSizeData
{
    float aspect; // h / w
    float extra;  // the title bar
};

static void KeepPreviewAspect(ImGuiSizeCallbackData* data)
{
    const PreviewSizeData* d = (const PreviewSizeData*)data->UserData;
    data->DesiredSize.y = data->DesiredSize.x * d->aspect + d->extra;
}

void RenderViewportSettingsWindow(ViewportSettings& viewport, Inspector* inspector)
{
    if (!viewport.showCameraPreview || !inspector->previewCameraActive || MaterialEditor_ShowsObject())
    {
        return;
    }

    ImVec2 screen = ImGui::GetIO().DisplaySize;
    float viewW = screen.x - gLayout.left - gLayout.right;
    float viewH = screen.y - gLayout.top - gLayout.bottom - gLayout.status;
    if (viewW < 120.0f || viewH < 90.0f)
    {
        return;
    }

    const PreviewPlatform& pf = kPreviewPlatforms[viewport.previewPlatform];
    const float margin = 8.0f;
    PreviewSizeData size = { (float)pf.h / (float)pf.w, ImGui::GetFrameHeight() };
    float maxW = std::min(viewW - margin * 2.0f, (viewH - margin * 2.0f - size.extra) / size.aspect);

    ImGui::SetNextWindowPos(ImVec2(screen.x - gLayout.right - margin, screen.y - gLayout.bottom - gLayout.status - margin),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowSize(ImVec2(320.0f, 320.0f * size.aspect + size.extra), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(120.0f, maxW), 0.0f), ImVec2(std::max(120.0f, maxW), FLT_MAX),
                                        KeepPreviewAspect, &size);

    char title[64];
    snprintf(title, sizeof(title), "Camera Preview (%s)###CameraPreview", pf.name);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing;
    bool open = true;
    if (ImGui::Begin(title, &open, flags))
    {
        ImVec2 avail = ImGui::GetContentRegionAvail();
        ImGui::Image((ImTextureID)(uintptr_t)viewport.cameraPreview.texture.id, ImVec2(avail.x, avail.x * size.aspect),
                     ImVec2(0, 1), ImVec2(1, 0));
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (!open)
    {
        viewport.showCameraPreview = false;
    }
}

void Viewport_DrawWindowMenu(ViewportSettings* viewport)
{
    if (!viewport || !ImGui::BeginMenu("Window"))
    {
        return;
    }
    ImGui::MenuItem("Camera Preview", nullptr, &viewport->showCameraPreview);
    ImGui::SetItemTooltip("Shows the selected camera's view in the viewport's corner");

    if (ImGui::BeginMenu("Camera Preview Platform"))
    {
        for (int i = 0; i < PREVIEW_PLATFORM_COUNT; i++)
        {
            if (ImGui::MenuItem(kPreviewPlatforms[i].name, nullptr, viewport->previewPlatform == i))
            {
                viewport->previewPlatform = i;
            }
        }
        const PreviewPlatform& pf = kPreviewPlatforms[viewport->previewPlatform];
        if (pf.fovy > 0.0f)
            ImGui::TextDisabled("fovy %.0f, near 1, far 10000", pf.fovy);
        else
            ImGui::TextDisabled("fovy = camera fov, near 1, far 10000");
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Grid and Lines"))
    {
        ImGui::Checkbox("Show grid", &viewport->grid.show);
        ImGui::SetNextItemWidth(140);
        ImGui::DragFloat("Square size", &viewport->grid.spacing, 1.0f, 1.0f, 1000.0f, "%.0f");
        ImGui::SetItemTooltip("World units between the lines (a door is 100)");
        ImGui::SetNextItemWidth(140);
        ImGui::DragInt("Squares out", &viewport->grid.slices, 0.2f, 1, 200);
        ImGui::SetItemTooltip("How many squares from the middle to each edge");
        ImGui::SetNextItemWidth(140);
        ImGui::SliderInt("Line thickness", &viewport->lineThickness, 1, 4);
        ImGui::SetItemTooltip("The grid, gizmos, paths and collision lines, in pixels");
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Editor Camera"))
    {
        ImGui::SetNextItemWidth(140);
        ImGui::DragFloat("Near", &viewport->camera.nearPlane, 0.05f, 0.01f, 100.0f, "%.2f");
        ImGui::SetNextItemWidth(140);
        ImGui::DragFloat("Far", &viewport->camera.farPlane, 50.0f, 10.0f, 200000.0f, "%.0f");
        ImGui::SetNextItemWidth(140);
        ImGui::DragFloat("Fov", &viewport->camera.fov, 0.5f, 10.0f, 150.0f, "%.0f");
        ImGui::EndMenu();
    }
    ImGui::EndMenu();
}
