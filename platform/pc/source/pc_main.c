#include "postfx.h"
#include "audio.h"
#include "raylib.h"
#include "game.h"
#include "raymath.h"
#include "rlgl.h"
#include "play.h"
#include "debug.h"
#include "pc_devtools.h"
#include <stdlib.h>
#include <string.h>

#define CONCRETE_IDX 3

f32 gDeltaTime;

int main(int argc, char** argv)
{
    // the editor's Play: --scene N --header H [--spawn S] [--cutscene C]
    for (int i = 1; i + 1 < argc; i++)
    {
        if (strcmp(argv[i], "--scene") == 0)
            gStartSceneOverride = (s16)atoi(argv[++i]);
        else if (strcmp(argv[i], "--header") == 0)
            gStartHeaderOverride = (s16)atoi(argv[++i]);
        else if (strcmp(argv[i], "--spawn") == 0)
            gStartSpawnOverride = (s16)atoi(argv[++i]);
        else if (strcmp(argv[i], "--cutscene") == 0)
            gStartCutsceneOverride = (s16)atoi(argv[++i]);
    }

    screenMultiply = 4.0f;

    screenWidth = 320 * screenMultiply;
    screenHeight = 240 * screenMultiply;

    InitWindow(screenWidth, screenHeight, "Nengine Game");
    Audio_Init(); // before Game_Init: scenes may start a sequence
    shader0 = LoadShader("shaders/nengine_material.vs", "shaders/nengine_material.fs");
    SetTargetFPS(Game_TargetFps()); // config/game.h GAME_FPS_PC

    Camera3D camera = { 0 };

    camera.fovy = 45.0f; // Synsvinkel (FOV)
    camera.projection = CAMERA_PERSPECTIVE;

    PlayState* play = Play_Create();
    GameState* state = &play->gameState;
    Game_Init(state);

#ifdef NE_DEBUG
    DevTools_Init(); // F1 (debug builds only)
#endif

#ifdef NE_DEBUG
    Platform_PostFx_Always(true);         // F1's lines get the world's depth in their own layer,
    Platform_PostFx_OverlayThickness(2);  // two pixels thick, over any effect
#endif
    while (!WindowShouldClose()) // Detect window close button or ESC key
    {
        gDeltaTime = GetFrameTime();
        Play_SetFrameTime(play, gDeltaTime);
        gGfxFrame++;
#ifdef NE_DEBUG
        if (DevTools_BeginUpdate(play)) // 0 while paused
        {
            Game_Update(state);
        }
        DevTools_EndUpdate(play);
#else
        Game_Update(state);
#endif
        Audio_Update();
        camera.position = (Vector3){
            play->mainCam.eye.x,
            play->mainCam.eye.y,
            play->mainCam.eye.z
        };
        camera.target = (Vector3){
            play->mainCam.at.x,
            play->mainCam.at.y,
            play->mainCam.at.z
        };
        camera.up = (Vector3){
            play->mainCam.up.x,
            play->mainCam.up.y,
            play->mainCam.up.z
        };
        BeginDrawing();
        bool postFx = Platform_PostFx_Begin(); // a screen effect on: the world goes to a texture first
        ClearBackground((Color){
            state->backgroundColor.r,
            state->backgroundColor.g,
            state->backgroundColor.b,
            state->backgroundColor.a });

        BeginMode3D(camera);

        // DrawSphereEx(camera.target, 5, 10, 10, RED);

        float aspect = (float)GetScreenWidth() / (float)GetScreenHeight();
        // Projection from the game camera every frame, like Wii and 3DS.
        nCamera* cam = &play->mainCam;
        f32 fov = (cam->fov > 1.0f && cam->fov < 179.0f) ? cam->fov : 60.0f;
        f32 zNear = cam->near > 0.0f ? cam->near : 1.0f;
        f32 zFar = cam->far > zNear ? cam->far : 10000.0f;
        Matrix customProjection = MatrixPerspective(fov * DEG2RAD, aspect, zNear, zFar);

        rlSetMatrixProjection(customProjection);

        Game_Draw(state);
        // DrawCollisionTriangle3D(play->colCtx.colHeader, 0);

        EndMode3D();
        if (postFx)
        {
            Platform_PostFx_End(); // the effect over the world, under the HUD
        }
#ifdef NE_DEBUG
        // F1's lines over the effect (no bloom or grading on them); the world still hides them
        {
            bool layer = postFx && Platform_PostFx_OverlayBegin();
            BeginMode3D(camera);
            rlSetMatrixProjection(customProjection);
            DevTools_Draw3D(play);
            EndMode3D();
            if (layer)
                Platform_PostFx_OverlayEnd();
        }
#endif
        Hud_Draw(play);
        Debug_TextRender();
#ifdef NE_DEBUG
        DevTools_DrawUI(play);
#endif
        EndDrawing();
    }

#ifdef NE_DEBUG
    DevTools_Shutdown();
#endif
    Game_Close(state);
    Audio_Shutdown();
    CloseWindow();

    return 0;
}