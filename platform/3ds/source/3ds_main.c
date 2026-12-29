#include "postfx.h"
#include "vshader_shbin.h"
#include <3ds.h>
#include <citro3d.h>
#include <string.h>

#include "game.h"
#include "play.h"
#include "gfx.h"

#include "debug.h"
#include "audio.h"

#include <stdio.h>
#include <unistd.h>
#include "n3ds.h"
#include "hud_layout.h"

C3D_Mtx view;
C3D_Mtx mvp;
DVLB_s* vshader_dvlb;

shaderProgram_s program;

int uLoc_projection;
C3D_Mtx viewProjection;

int uLoc_modelView;
int uLoc_normalMatrix;

int uLoc_texMtx[3];
int uLoc_sphere[3];
int uLoc_bones;
int uLoc_isSkinned;
C3D_Mtx texMtx[3];

C3D_Mtx orthoProjection;
C3D_Mtx projection;

f32 gDeltaTime;

#define DISPLAY_TRANSFER_FLAGS                                                \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |                    \
     GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | \
     GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |                           \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

void Platform_SetProjection(const C3D_Mtx* matrix)
{
    C3D_FVUnifMtx4x4(
        GPU_VERTEX_SHADER,
        uLoc_projection,
        matrix);
}

static C3D_FVec Platform_WorldDirectionToView(Vec3f worldDir)
{
    C3D_FVec dir;

    dir.x =
        view.r[0].x * worldDir.x +
        view.r[0].y * worldDir.y +
        view.r[0].z * worldDir.z;

    dir.y =
        view.r[1].x * worldDir.x +
        view.r[1].y * worldDir.y +
        view.r[1].z * worldDir.z;

    dir.z =
        view.r[2].x * worldDir.x +
        view.r[2].y * worldDir.y +
        view.r[2].z * worldDir.z;

    dir.w = 0.0f;

    float len = sqrtf(
        dir.x * dir.x +
        dir.y * dir.y +
        dir.z * dir.z);

    if (len > 0.0001f)
    {
        dir.x /= len;
        dir.y /= len;
        dir.z /= len;
    }

    return dir;
}

static C3D_FVec Platform_WorldPositionToView(Vec3f pos)
{
    C3D_FVec result;

    result.x =
        view.r[0].x * pos.x +
        view.r[0].y * pos.y +
        view.r[0].z * pos.z +
        view.r[0].w;

    result.y =
        view.r[1].x * pos.x +
        view.r[1].y * pos.y +
        view.r[1].z * pos.z +
        view.r[1].w;

    result.z =
        view.r[2].x * pos.x +
        view.r[2].y * pos.y +
        view.r[2].z * pos.z +
        view.r[2].w;

    result.w = 1.0f;

    return result;
}

static void Platform_CreateLightAttenuation(
    C3D_LightLutDA* lut,
    float range)
{
    LightLutDA_Quadratic(
        lut,
        0.0f,
        range,
        0.0f,
        100.0f / (range * range));
}

#define N3DS_MAX_LIGHTS 8

static C3D_Light gHardwareLights[N3DS_MAX_LIGHTS];
static C3D_LightLutDA gLightAttenuation[N3DS_MAX_LIGHTS];
static bool gLightingReady = false;

C3D_LightEnv gLightEnv;

static void Platform_LightingInit(void)
{
    if (gLightingReady)
    {
        return;
    }

    C3D_LightEnvInit(&gLightEnv);
    C3D_LightEnvAmbient(&gLightEnv, 1.0f, 1.0f, 1.0f);

    C3D_Material material = {
        .ambient   = { 1.0f, 1.0f, 1.0f },
        .diffuse   = { 1.0f, 1.0f, 1.0f },
        .specular0 = { 0.0f, 0.0f, 0.0f },
        .specular1 = { 0.0f, 0.0f, 0.0f },
        .emission  = { 0.0f, 0.0f, 0.0f }
    };
    C3D_LightEnvMaterial(&gLightEnv, &material);

    for (int i = 0; i < N3DS_MAX_LIGHTS; i++)
    {
        int rc = C3D_LightInit(&gHardwareLights[i], &gLightEnv);
        if (rc >= 0)
        {
            C3D_LightEnable(&gHardwareLights[i], false);
            C3D_LightDistAttn(&gHardwareLights[i], &gLightAttenuation[i]);
            C3D_LightDistAttnEnable(&gHardwareLights[i], false);
        }
    }

    gLightingReady = true;
}

void Platform_DrawAllLight(LightingContext* ctx)
{
    if (!ctx || !gLightingReady)
    {
        return;
    }

    for (int i = 0; i < N3DS_MAX_LIGHTS; i++)
    {
        const nLight* src = &ctx->lights[i];
        C3D_Light* dst = &gHardwareLights[i];

        if (!src->enabled || src->intensity <= 0.0f)
        {
            C3D_LightEnable(dst, false);
            continue;
        }

        f32 r = ((f32)src->color.r / 255.0f) * src->intensity;
        f32 g = ((f32)src->color.g / 255.0f) * src->intensity;
        f32 b = ((f32)src->color.b / 255.0f) * src->intensity;

        C3D_LightAmbient(dst, 0.0f, 0.0f, 0.0f);
        C3D_LightDiffuse(dst, r, g, b);

        switch (src->type)
        {
            case LIGHT_DIRECTIONAL:
            {
                Vec3f dir = Nengine_DirFromDeg(src->pitch, src->yaw);
                Vec3f toLight = { -dir.x, -dir.y, -dir.z };
                C3D_FVec viewDir = Platform_WorldDirectionToView(toLight);
                viewDir.w = 0.0f;

                C3D_LightDistAttnEnable(dst, false);
                C3D_LightPosition(dst, &viewDir);
                break;
            }

            case LIGHT_POINT:
            {
                C3D_FVec pos = Platform_WorldPositionToView(src->position);
                C3D_LightPosition(dst, &pos);

                if (src->range > 0.0f)
                {
                    Platform_CreateLightAttenuation(&gLightAttenuation[i], src->range);
                    C3D_LightDistAttn(dst, &gLightAttenuation[i]);
                    C3D_LightDistAttnEnable(dst, true);
                }
                else
                {
                    C3D_LightDistAttnEnable(dst, false);
                }
                break;
            }

            default:
                C3D_LightEnable(dst, false);
                continue;
        }

        C3D_LightEnable(dst, true);
    }

    C3D_LightEnvAmbient(&gLightEnv, ctx->ambientColor.x, ctx->ambientColor.y, ctx->ambientColor.z);
    C3D_LightEnvBind(&gLightEnv);
}

static void sceneInit(void)
{
    vshader_dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    Mtx_OrthoTilt(&orthoProjection, 0.0, 400.0, 0.0, 240.0, 0.0, 1.0, true);

    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &vshader_dvlb->DVLE[0]);

    Platform_LightingInit();

    C3D_CullFace(GPU_CULL_NONE);

    uLoc_projection =
        shaderInstanceGetUniformLocation(program.vertexShader, "projection");
    uLoc_texMtx[0] = shaderInstanceGetUniformLocation(program.vertexShader, "TexMtx0");
    uLoc_texMtx[1] = shaderInstanceGetUniformLocation(program.vertexShader, "TexMtx1");
    uLoc_texMtx[2] = shaderInstanceGetUniformLocation(program.vertexShader, "TexMtx2");
    uLoc_sphere[0] = shaderInstanceGetUniformLocation(program.vertexShader, "sphere0");
    uLoc_sphere[1] = shaderInstanceGetUniformLocation(program.vertexShader, "sphere1");
    uLoc_sphere[2] = shaderInstanceGetUniformLocation(program.vertexShader, "sphere2");
    uLoc_modelView =
        shaderInstanceGetUniformLocation(program.vertexShader, "modelView");

    uLoc_normalMatrix =
        shaderInstanceGetUniformLocation(program.vertexShader, "normalMatrix");

    uLoc_bones = shaderInstanceGetUniformLocation(program.vertexShader, "bones");
    uLoc_isSkinned = shaderInstanceGetUniformLocation(program.vertexShader, "isSkinned");
    C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_isSkinned, false);
    for (int i = 0; i < 3; i++)
    {
        C3D_BoolUnifSet(GPU_VERTEX_SHADER, uLoc_sphere[i], false);
    }

    C3D_AttrInfo* attrInfo = C3D_GetAttrInfo();
    AttrInfo_Init(attrInfo);

    AttrInfo_AddLoader(attrInfo, 0, GPU_FLOAT, 3); // v0 = position (x, y, z)
    AttrInfo_AddLoader(attrInfo, 1, GPU_FLOAT, 3); // v1 = normal (nx, ny, nz)
    AttrInfo_AddLoader(attrInfo, 2, GPU_FLOAT, 2); // v2 = texture coord (s, t)
    AttrInfo_AddLoader(attrInfo, 3, GPU_FLOAT, 4);
    AttrInfo_AddLoader(attrInfo, 4, GPU_UNSIGNED_BYTE, 4);
    AttrInfo_AddLoader(attrInfo, 5, GPU_UNSIGNED_BYTE, 4);

    C3D_FixedAttribSet(1, 1.0, 1.0, 1.0, 1.0);

    Platform_DrawInit();
}

static void sceneRender(Game* state)
{
    PlayState* play = (PlayState*)state;
    nCamera* cam = &play->mainCam;

    // Projection from the game camera every frame (fov/near/far can change), like PC and Wii.
    {
        f32 fov = (cam->fov > 1.0f && cam->fov < 179.0f) ? cam->fov : 60.0f;
        f32 zNear = cam->near > 0.0f ? cam->near : 1.0f;
        f32 zFar = cam->far > zNear ? cam->far : 10000.0f;
        Mtx_PerspTilt(&projection, C3D_AngleFromDegrees(fov), 400.0f / 240.0f, zNear, zFar, false);
        // W-buffer: depth goes straight from 1 (near) to 0 (far) with the distance, so
        // the fog table (fog.c) covers the whole view evenly; with the Z-buffer nearly
        // all of it sat in the first of its 128 steps. Same test as before (GREATER, 0 = far).
        C3D_DepthMap(false, -1.0f / zNear, 0.0f);
    }

    C3D_BindProgram(&program);

    Mtx_LookAt(
        &view,
        FVec3_New(cam->eye.x, cam->eye.y, cam->eye.z),
        FVec3_New(cam->at.x, cam->at.y, cam->at.z),
        FVec3_New(0.0f, 1.0f, 0.0f),
        false);

    // hardware lights from the engine's LightingContext
    Platform_DrawAllLight(&play->lights);

    C3D_FVUnifMtx4x4(
        GPU_VERTEX_SHADER,
        uLoc_projection,
        &projection);
}

static void sceneExit(void)
{
    Platform_DrawExit();
    shaderProgramFree(&program);
    DVLB_Free(vshader_dvlb);
}

void printfile(const char* path)
{
    FILE* f = fopen(path, "r");
    if (f)
    {
        char mystring[100];
        while (fgets(mystring, sizeof(mystring), f))
        {
            int a = strlen(mystring);
            if (mystring[a - 1] == '\n')
            {
                mystring[a - 1] = 0;
                if (mystring[a - 2] == '\r')
                {
                    mystring[a - 2] = 0;
                }
            }
            puts(mystring);
        }
        printf(">>EOF<<\n");
        fclose(f);
    }
}

int main()
{

    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C3D_FrameRate((float)Game_TargetFps()); // config/game.h GAME_FPS_3DS: C3D_FrameBegin waits for it

    screenWidth = 400;
    screenHeight = 240;
    screenMultiply = 1.2f;

    C3D_RenderTarget* target =
        C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    C3D_RenderTargetSetOutput(target, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);

    Result rc = romfsInit();

    // The bottom screen: the game's bottom HUD (HUD_BOTTOM, HUD Editor) if it
    // has items, else the debug console.
    C3D_RenderTarget* bottomTarget = NULL;
    static C3D_Mtx orthoBottom;
    char bottomRel[64];
    snprintf(bottomRel, sizeof(bottomRel), "hud/%s.nhud", HUD_BOTTOM);
    HudLayout bottomHud;
    bool bottomUsed = !rc && HudLayout_Read(Engine_GetAssetPath(bottomRel), &bottomHud) >= 0;
    if (bottomUsed)
    {
        bottomUsed = bottomHud.count > 0;
        HudLayout_Free(&bottomHud);
    }
    if (bottomUsed)
    {
        bottomTarget = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        C3D_RenderTargetSetOutput(bottomTarget, GFX_BOTTOM, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
        Mtx_OrthoTilt(&orthoBottom, 0.0, 320.0, 0.0, 240.0, 0.0, 1.0, true);
    }
    else
    {
        consoleInit(GFX_BOTTOM, NULL);
    }
    if (rc)
    {
        printf("romfsInit: %08lX\n", rc);
    }
    else
    {
        printf("romfs Init Successful!\n");
        // printfile("romfs:/folder/file.txt");
        ////  Test reading a file with non-ASCII characters in the name
        // printfile("romfs:/フォルダ/ファイル.txt");
    }

    sceneInit();

    PlayState* play = Play_Create();
    Game* state = &play->game;
    Audio_Init(); // before Game_Init: scenes may start a sequence (no sound out yet: mixed to measure)
    Game_Init(state);

    f32 near = play->mainCam.near;
    f32 far = play->mainCam.far;
    Mtx_PerspTilt(
        &projection,
        C3D_AngleFromDegrees(45.0f),
        400.0f / 240.0f,
        near,
        far,
        false);


    u64 lastTick = svcGetSystemTick(); // CPU ticks: much finer than osGetTime's whole milliseconds

    while (aptMainLoop())
    {
        u64 tick = svcGetSystemTick();
        gDeltaTime = (f32)((f64)(tick - lastTick) / (f64)SYSCLOCK_ARM11);
        lastTick = tick;
        Play_SetFrameTime(play, gDeltaTime);
        gGfxFrame++;

        hidScanInput(); // once a frame: everything reads this scan (controller.c, the debug buttons)
        // back to the Homebrew Launcher: hold SELECT and press START (START alone is the game's)
        if ((hidKeysHeld() & KEY_SELECT) && (hidKeysDown() & KEY_START))
        {
            break;
        }

        Game_Update(state);
        Audio_Update();
        u32 ClearColor = (state->backgroundColor.r << 24) |
                         (state->backgroundColor.g << 16) |
                         (state->backgroundColor.b << 8) | state->backgroundColor.a;

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        // a screen effect on: the world goes to a texture first (postfx.h)
        bool postFx = Platform_PostFx_Begin(target, ClearColor);
        if (!postFx)
        {
            C3D_RenderTargetClear(target, C3D_CLEAR_ALL, ClearColor, 0);
            C3D_FrameDrawOn(target);
        }

        sceneRender(state);

        Game_Draw(state);
        if (postFx)
        {
            Platform_PostFx_End(); // the effect over the world, under the HUD
        }

        HUD_Begin();
        C3D_DepthTest(false, GPU_GREATER, GPU_WRITE_ALL);
        Hud_Draw(play);

        if (bottomTarget)
        {
            C3D_RenderTargetClear(bottomTarget, C3D_CLEAR_ALL, 0x000000FF, 0);
            C3D_FrameDrawOn(bottomTarget);
            HUD_UseProjection(&orthoBottom);
            HudCtx_DrawBottom(&play->hud, 320.0f, 240.0f);
        }

        C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);

        HUD_FlushQuads(); // all HUD quads in one cache flush
        C3D_FrameEnd(0);
    }

    // Quitting (SELECT+START, HOME > Close, or the power button): the sound
    // first. Its thread and the DSP keep running on their own and read the
    // game's memory: still running when the rest is torn down, they crash it.
    Audio_Shutdown();
    Game_Close(state);
    sceneExit();
    C3D_Fini();
    romfsExit();
    gfxExit();
    return 0;
}
