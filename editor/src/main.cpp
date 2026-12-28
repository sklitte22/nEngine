#include "editor_shell.hpp"
#include "editor_music.hpp"
#include "editor_wav.hpp"
#include "editor_input.hpp"
#include "pc_gamepad.h"
#include "editor_collision_view.hpp"
#include "editor_layout.hpp"
#include "editor_status.hpp"
#include "editor_templates.hpp"
#include "editor_project.hpp"
#include "editor_sound.hpp"
#include "editor_hud.hpp"
#include "editor_atlas.hpp"
#include "editor_setup.hpp"
#include "raylib.h"
#define IMGUI_IMPLEMENTATION

#include "editor_cam.hpp"
#include <cmath>
#include "imgui.h"

#include "scene_info.hpp"
#include "editor_light.hpp"
#include "editor_inspector.hpp"
#include "editor_selection.hpp"
#include "editor_undo.hpp"
#include "scene_info.hpp"
#include "editor_cam.hpp"
#include "editor_cutscenes.hpp"
#include "editor_material.hpp"
#include <cstring>
#include <vector>
#include <string>

#include <rlgl.h>
#include <raymath.h>

#include <nfd.h>
extern "C" void MacWindow_SetDockIcon(const char* pngPath); // window_mac.m

#include "gfx.h"

#include <cfloat>

#define this _this
extern "C"
{
#include "play.h"
#include "postfx.h"
#include "cutscene.h"
#include "actor.h"
#include "collision.h"
};
#undef this

// shader0: defined in the engine (pc_gfx.c), declared in gfx.h
f32 gDeltaTime;

static CollisionTriangle curTri;

bool Editor_RaycastCollision(
    const CollisionHeader* header,
    Ray ray,
    Vector3* hitPoint)
{
    if (header == NULL || header->triangles == NULL)
        return false;

    float closestDistance = FLT_MAX;
    bool foundHit = false;

    for (int i = 0; i < header->triangleCount; i++)
    {
        const CollisionTriangle* tri = &header->triangles[i];

        Vector3 v0 = {
            tri->p0[0] / 10.0f,
            tri->p0[1] / 10.0f,
            tri->p0[2] / 10.0f
        };

        Vector3 v1 = {
            tri->p1[0] / 10.0f,
            tri->p1[1] / 10.0f,
            tri->p1[2] / 10.0f
        };

        Vector3 v2 = {
            tri->p2[0] / 10.0f,
            tri->p2[1] / 10.0f,
            tri->p2[2] / 10.0f
        };

        RayCollision hit = GetRayCollisionTriangle(ray, v0, v1, v2);

        if (hit.hit && hit.distance < closestDistance)
        {
            closestDistance = hit.distance;
            *hitPoint = hit.point;
            curTri = *tri;
            foundHit = true;
        }
    }

    return foundHit;
}

/* True once the right button, since it was pressed, has turned or moved the
 * camera. A right click without that opens the context menu (select.cpp). */
bool gRightMouseDragged = false;
static float sRightMouseMoved = 0.0f;

void UpdateEditorCamera(EditorCamera& cam)
{
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
    {
        gRightMouseDragged = false;
        sRightMouseMoved = 0.0f;
    }

    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT))
    {
        Vector2 mouseDelta = GetMouseDelta();

        // Turn only after the mouse has moved a few pixels: a plain right click
        // (a trackpad click moves a little) must not move the camera.
        if (!gRightMouseDragged)
        {
            sRightMouseMoved += fabsf(mouseDelta.x) + fabsf(mouseDelta.y);
            if (sRightMouseMoved > 8.0f)
            {
                gRightMouseDragged = true;
            }
            mouseDelta = (Vector2){ 0.0f, 0.0f };
        }

        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_A) || IsKeyDown(KEY_S) || IsKeyDown(KEY_D) ||
            IsKeyDown(KEY_Q) || IsKeyDown(KEY_E))
        {
            gRightMouseDragged = true; // flying counts as a drag too
        }

        if (gRightMouseDragged)
        {
            HideCursor();
        }

        float sensitivity = 0.3f;

        cam.rot.y -= mouseDelta.x * sensitivity;
        cam.rot.x -= mouseDelta.y * sensitivity;

        if (cam.rot.x > 89.0f)
        {
            cam.rot.x = 89.0f;
        }
        if (cam.rot.x < -89.0f)
        {
            cam.rot.x = -89.0f;
        }

        float speed = 0.2f;
        if (IsKeyDown(KEY_LEFT_SHIFT))
        {
            speed = 0.5f;
        }
        speed *= cam.speedMultiply;

        float yawRad = cam.rot.y * DEG2RAD;
        Vector3 forward = { sinf(yawRad), 0.0f, cosf(yawRad) };
        Vector3 right = { -cosf(yawRad), 0.0f, sinf(yawRad) };

        if (IsKeyDown(KEY_W))
        {
            cam.pos.x += forward.x * speed;
            cam.pos.z += forward.z * speed;
        }
        if (IsKeyDown(KEY_S))
        {
            cam.pos.x -= forward.x * speed;
            cam.pos.z -= forward.z * speed;
        }
        if (IsKeyDown(KEY_D))
        {
            cam.pos.x += right.x * speed;
            cam.pos.z += right.z * speed;
        }
        if (IsKeyDown(KEY_A))
        {
            cam.pos.x -= right.x * speed;
            cam.pos.z -= right.z * speed;
        }
        if (IsKeyDown(KEY_E))
        {
            cam.pos.y += speed;
        }
        if (IsKeyDown(KEY_Q))
        {
            cam.pos.y -= speed;
        }
    }
    else
    {
        ShowCursor();
    }
}

std::vector<std::string> headerNames = {
    "Day",
    "Night",
    "Cs0",
    "Cs1",
    "Cs2",
    "Cs3",
    "Cs4",
    "Cs5",
    "Cs6",
    "Cs7",
    "Cs8",
    "Cs9",
    "CsA",
    "CsB",
    "CsC",
    "CsD",
    "CsE",
    "CsF",
};

std::vector<std::string> envNames = {
    "Env 0",
    "Env 1",
};

void Init_names(Inspector* inspector)
{
    for (int i = 0; i < 16; i++)
    {
        snprintf(inspector->headerNames[i], sizeof(inspector->headerNames[i]), "%s", headerNames[i].c_str());

        for (int j = 0; j < 16; j++)
        {
            if (j < 2)
            {
                snprintf(inspector->header[i].envNames[j], sizeof(inspector->header[i].envNames[j]), "%s", envNames[j].c_str());
            }
            else
            {
                snprintf(inspector->header[i].envNames[j], sizeof(inspector->header[i].envNames[j]), "env %i", j);
            }
        }
    }
}

void Init_Light()
{
}

Vector3 prevDragPos;

/* G moves the selection; X, Y or Z while moving lock it to that axis through
 * where it started (the same key again frees it). */
static int sDragAxis = -1; // -1: free (on the ground under the mouse), 0 X, 1 Y, 2 Z

static Vector3 AxisDir(int axis)
{
    return axis == 0 ? (Vector3){ 1, 0, 0 } : (axis == 1 ? (Vector3){ 0, 1, 0 } : (Vector3){ 0, 0, 1 });
}

/* the point on the line origin + t * dir nearest to the ray; false if they run side by side */
static bool AxisPointNearRay(Vector3 origin, Vector3 dir, Ray ray, Vector3* out)
{
    Vector3 w0 = Vector3Subtract(origin, ray.position);
    float b = Vector3DotProduct(dir, ray.direction);
    float c = Vector3DotProduct(ray.direction, ray.direction);
    float d = Vector3DotProduct(dir, w0);
    float e = Vector3DotProduct(ray.direction, w0);
    float denom = Vector3DotProduct(dir, dir) * c - b * b;
    if (fabsf(denom) < 1e-6f)
        return false;
    float t = (b * e - c * d) / denom;
    *out = Vector3Add(origin, Vector3Scale(dir, t));
    return true;
}

#define WINDOW_SIZE_SCALE 3.0f

int main()
{
    Shell_Watchdog_Start(); // first of all: .editor_watch.log says where the editor stands if it ever hangs
    Shell_Stage("startup: opening the window (InitWindow)");
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "nEngine Level Editor");
    Shell_Stage("startup: ImGui, shaders, materials");
    MacWindow_SetDockIcon(NENGINE_TOP_DIR "/editor/logo/nengine_logo.png");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    rlImGuiSetup(true);
    ImGui::StyleColorsDark();

    shader0 = LoadShader(
        "shaders/nengine_material.vs",
        "shaders/nengine_material.fs");

    MaterialEditor_Init();

    Inspector inspector = { 0 };
    inspector.lightInfo = Lights_GetDefaultLightSettings();
    ViewportSettings viewport = GetDefaultViewportSettings();
    inspector.drawAllRooms = true;
    inspector.viewSettings = &viewport;
    viewport.cameraPreview = LoadRenderTexture(640, 360);

    inspector.editorPlayState =
        (PlayState*)calloc(1, sizeof(PlayState));

    nCamera cam = { 0 };

    inspector.editorPlayState->mainCam = cam;

    if (inspector.editorPlayState == NULL)
    {
        TraceLog(LOG_ERROR, "Could not allocate the editor's PlayState");
        CloseWindow();
        return 1;
    }

    Shell_Stage("startup: names and lights");
    Init_names(&inspector);

    Init_Light(&inspector);

    Camera3D raylibCamera = { 0 };
    raylibCamera.up = (Vector3){ 0.0f, 1.0f, 0.0f };

    inspector.headerCount = 1;

    screenWidth = 1000 * WINDOW_SIZE_SCALE;
    screenHeight = 1000 * WINDOW_SIZE_SCALE;

    Shell_Stage("startup: the project and its scene (Project_Startup)");
    Project_Startup(&inspector, &viewport.camera); // back in the scene after an auto reload
    Shell_Stage("startup: Setup Check");
    SetupCheck_Startup();                          // opens only when a must-have tool is missing

    Platform_PostFx_Always(true); // the world through a texture: the helpers' layer gets its depth
    while (!WindowShouldClose())
    {
        Shell_Watchdog_Tick();
        Shell_Stage("frame: input and update");
        // Cmd+Q (macOS): run as a plain binary, the window has no app menu with Quit
        if ((IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER)) && IsKeyPressed(KEY_Q))
            break;

        gDeltaTime = GetFrameTime();
        Shell_Stage("frame: the gamepad (SDL)");
        NE_Pad_Update(); // the gamepad (SDL), for Tools > Input
        Shell_Stage("frame: input and update");
        UpdateEditorCamera(viewport.camera);
        inspector.camera.position = viewport.camera.pos;
        inspector.camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
        inspector.camera.fovy = viewport.camera.fov;
        inspector.camera.projection = viewport.camera.orthographic ? CAMERA_ORTHOGRAPHIC : CAMERA_PERSPECTIVE;
        float pitchRad = viewport.camera.rot.x * DEG2RAD;
        float yawRad = viewport.camera.rot.y * DEG2RAD;
        Vector3 forward = {
            cosf(pitchRad) * sinf(yawRad),
            sinf(pitchRad),
            cosf(pitchRad) * cosf(yawRad)
        };
        inspector.camera.target = (Vector3){
            viewport.camera.pos.x + forward.x,
            viewport.camera.pos.y + forward.y,
            viewport.camera.pos.z + forward.z
        };
        bool cuePlacing = CueEditor_UpdatePlacing(&inspector); // a cue point on the mouse: it gets the clicks
        if (!cuePlacing)
            Select_UpdateAll(&inspector);
        MaterialEditor_ScenePick(&inspector);
        Light_SetKankyoLights(&inspector);
        BeginDrawing();
        gGfxFrame++;
        // The env's bloom (Scene_QueueEnvPreview sets it, for the next frame):
        // the world goes to a texture first. Not over the object view of the Material tab.
        if (MaterialEditor_ShowsObject())
        {
            PostFx_EnvBloom(false, 0.0f, 0.0f);
            PostFx_EnvColorGrade(false, (nColor){ 255, 255, 255, 255 }, 1.0f, 1.0f, 1.0f);
        }
        // the cutscene's Grayscale at the timeline's frame, while the Cutscenes tab is open
        {
            float gray = 0.0f;
            if (inspector.tab == TAB_CUTSCENES && inspector.curCutscene >= 0 &&
                inspector.curCutscene < inspector.cutsceneCount)
            {
                gray = Cutscene_GrayscaleAt(&inspector.cutscenes[inspector.curCutscene], inspector.timeLine.curFrame);
            }
            PostFx_Grayscale(gray > 0.0f ? gray : 0.0f);
        }
        bool postFx = Platform_PostFx_Begin();
        Color color = (Color){
            (unsigned char)(viewport.backgroundColor.x * 255.0f),
            (unsigned char)(viewport.backgroundColor.y * 255.0f),
            (unsigned char)(viewport.backgroundColor.z * 255.0f),
            255
        };

        ClearBackground(color);

        Viewport_SetClipPlanes(viewport.camera.nearPlane, viewport.camera.farPlane);
        gLayout.shown = inspector.currentMap != NULL; // the panels (drawn later this frame) frame the view
        Viewport_Begin3D(inspector.camera);

        Cutscene_Update(&inspector);

        Engine_DrawLights(shader0, inspector.lightInfo, &inspector);
        MaterialEditor_SetLights(&inspector);
        Mesh_ResetOrder();

        Vector3 pos = { 0.0f, 0.0f, 0.0f };
        Vector3 rot = { 0.0f, 0.0f, 0.0f };
        PC_Set_Matrix_Vec_ScaleSep(pos, rot, 1.0f);

        nMap* map = inspector.currentMap;
        if (map && (gCollisionView.showScene || !CollisionView_Active(&inspector)))
        {
            for (u32 room = 0; room < map->roomCount; room++)
            {
                if (!inspector.drawAllRooms &&
                    !inspector.showRooms[room])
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
                    if (!mesh)
                    {
                        TraceLog(LOG_ERROR, "Mesh pointer is NULL!");
                        continue;
                    }
                    Mesh_Draw(mesh);
                }
            }
        }

        for (int i = 0; i < inspector.actorInfo.count; i++)
        {
            Actor* actor = inspector.runtimeActors[i];
            EngineActorSpawn* spawn = &inspector.actorInfo.actorSpawn[i];

            if (actor == NULL)
            {
                continue;
            }

            actor->world.pos = (Vec3f){
                spawn->pos.x,
                spawn->pos.y,
                spawn->pos.z
            };

            const float degreesToAngle = 32768.0f / 180.0f;

            actor->shape.rot = (Vec3s){
                (s16)(spawn->rot.x * degreesToAngle),
                (s16)(spawn->rot.y * -degreesToAngle),
                (s16)(spawn->rot.z * degreesToAngle)
            };

            actor->scale = (Vec3f){
                spawn->scale.x,
                spawn->scale.y,
                spawn->scale.z
            };
        }

        if (!gEditorActorsSpawned && inspector.actorInfo.count > 0)
        {
            printf("Spawning %d editor actors...\n",
                   inspector.actorInfo.count);

            Editor_SpawnActors(&inspector);

            printf("Runtime actor count: %d\n",
                   inspector.editorPlayState->actorList.count);

            gEditorActorsSpawned = true;
        }

        if (gCollisionView.showActors || !CollisionView_Active(&inspector))
            ActorPreview_DrawAll(&inspector);

        // Actor_DrawEditor(&inspector);


        Mesh_SetSortCamera(inspector.camera.position.x, inspector.camera.position.y, inspector.camera.position.z);
        Scene_QueueEnvPreview(&inspector, inspector.camera.position, inspector.camera.target,
                              viewport.camera.nearPlane, viewport.camera.farPlane,
                              viewport.showSky && !viewport.camera.orthographic, viewport.showFog);
        Mesh_Rendering();
        Scene_EndEnvPreview();

        SelectableRef* currentSelection =
            Select_GetSelectedRef(&inspector);

        if (currentSelection != NULL)
        {
            bool keysFree = !SoundEditor_WantsKeys() && !InputEditor_WantsKeys() && !ImGui::GetIO().WantTextInput;
            if (IsKeyPressed(KEY_G) && keysFree)
            {
                inspector.dragActorMode = !inspector.dragActorMode;
                sDragAxis = -1;
                if (inspector.dragActorMode)
                    Status_Set(STATUS_INFO, "Moving: X, Y or Z locks an axis (again: free). Click to place, Esc to cancel.");
            }

            if (inspector.dragActorMode)
            {
                bool cmd = IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER) ||
                           IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
                if (keysFree && !cmd)
                {
                    const int keys[3] = { KEY_X, KEY_Y, KEY_Z };
                    for (int a = 0; a < 3; a++)
                    {
                        if (IsKeyPressed(keys[a]))
                        {
                            sDragAxis = sDragAxis == a ? -1 : a;
                            *currentSelection->posPtr = prevDragPos; // from where it started
                        }
                    }
                }

                Ray ray = Viewport_MouseRay(GetMousePosition(), inspector.camera);
                Vector3 hitPoint;
                if (sDragAxis >= 0)
                {
                    if (AxisPointNearRay(prevDragPos, AxisDir(sDragAxis), ray, &hitPoint))
                        *currentSelection->posPtr = hitPoint;
                }
                else if (Editor_RaycastCollision(
                             inspector.collision.colHeader,
                             ray,
                             &hitPoint))
                {
                    *currentSelection->posPtr = hitPoint;
                }

                if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
                {
                    inspector.dragActorMode = 0;
                    sDragAxis = -1;
                    Status_Clear();
                    Undo_RecordMove(currentSelection->type, currentSelection->index,
                                    prevDragPos, *currentSelection->posPtr);
                }

                if (IsKeyPressed(KEY_ESCAPE))
                {
                    *currentSelection->posPtr = prevDragPos;
                    inspector.dragActorMode = 0;
                    sDragAxis = -1;
                    Status_Clear();
                }
            }
            else
            {
                prevDragPos = *currentSelection->posPtr;
            }
        }
        else
        {

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !ImGui::GetIO().WantCaptureMouse && !cuePlacing)
            {
                Ray ray = Viewport_MouseRay(GetMousePosition(), inspector.camera);
                Vector3 hitPoint;
                if (Editor_RaycastCollision(inspector.collision.colHeader, ray, &hitPoint))
                {
                    Debug_Log("cur triangle idx: %d", curTri.mat_idx);
                    inspector.selectedSurface = curTri.mat_idx;
                }
                else
                {
                    inspector.selectedSurface = 0xFF;
                }
            }
        }

        Viewport_End3D();
        if (postFx)
            Platform_PostFx_End(); // the effect over the world, under the panels

        // the editor's helpers (grid, gizmos, paths, collision, highlights) over the
        // effect: no bloom or grading on them, and the world still hides them
        {
            // first the grid's light lines, thin (a layer of their own), then the rest thick
            Platform_PostFx_OverlayThickness(1);
            bool thin = postFx && Platform_PostFx_OverlayBegin();
            Viewport_Begin3D(inspector.camera);
            Viewport_DrawGrid(&viewport, true);
            Viewport_End3D();
            if (thin)
                Platform_PostFx_OverlayEnd();

            Platform_PostFx_OverlayThickness(viewport.lineThickness);
            bool layer = postFx && Platform_PostFx_OverlayBegin();
            Viewport_Begin3D(inspector.camera);
            DrawViewPortSettings(&viewport, &inspector);
            if (inspector.dragActorMode && sDragAxis >= 0)
            {
                // the locked axis through where the move started, in the axis' colour
                const Color axisColors[3] = { (Color){ 235, 70, 70, 255 }, (Color){ 90, 220, 90, 255 }, (Color){ 80, 140, 255, 255 } };
                Vector3 d = Vector3Scale(AxisDir(sDragAxis), 100000.0f);
                DrawLine3D(Vector3Subtract(prevDragPos, d), Vector3Add(prevDragPos, d), axisColors[sDragAxis]);
            }
            CollisionView_Draw(&inspector); // over the scene: never fights its faces
            MaterialEditor_DrawSceneHighlight(&inspector);
            Viewport_DrawSelectionGizmo(&inspector); // last: always in front
            Viewport_End3D();
            if (layer)
                Platform_PostFx_OverlayEnd();
        }
        Viewport_ResetClipPlanes();
        if (inspector.previewCameraActive && viewport.showCameraPreview && !MaterialEditor_ShowsObject())
        {
            RenderCameraPreview(&inspector, inspector.previewCamera);
        }

        MaterialEditor_RenderObjectView(&inspector);

        rlImGuiBegin();
        Select_DrawContextMenu(&inspector);
        if (inspector.currentMap != NULL)
            Templates_Draw(&inspector);

        if (inspector.currentMap != NULL)
        {

            Layout_Begin();
            Layout_RightPanel(&inspector);
            Layout_LeftPanel(&inspector);
            Layout_BottomPanel(&inspector);
            RenderViewportSettingsWindow(viewport, &inspector);
            Render_LightData(inspector.lightInfo, &inspector);
            Select_UpdateCurSelection(&inspector);

        }

        MaterialEditor_Draw(&inspector);
        HudEditor_Draw();
        AtlasEditor_Draw();
        InputEditor_Draw();
        SoundEditor_Draw();
        MusicEditor_Draw();
        WavEditor_Draw();
        ActorCreate_Draw();

        DrawRectangle(0, 0, screenWidth, screenHeight, inspector.fadeColor);

        // END
        DrawTopToolbar(&inspector);
        Project_Draw(&inspector);
        SetupCheck_Draw(); // on top of the start screen
        Status_DrawBar();

        rlImGuiEnd();
        Shell_Stage("EndDrawing (draws, swaps, reads the window's events)");
        EndDrawing();
        Shell_Stage("frame: after EndDrawing");
    }

    Project_Shutdown(&inspector); // opens as it is now, next time
    rlImGuiShutdown();
    CloseWindow();
    return 0;
}