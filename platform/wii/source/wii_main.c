#include "debug_stats.h"
#include "postfx.h"
#include <gccore.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wiiuse/wpad.h>
#include "game.h"
#include "play.h"
#include "gfx.h"
#include <stdarg.h>
#include "debug.h"
#include "hud.h"
#include "audio.h"
#include <ogc/pad.h>
#include <fat.h>
#include <ogc/system.h>

GXRModeObj* rmode;
Mtx view;
Mtx44 projection;
f32 gDeltaTime;

void Debug_Memory(void)
{
    u32 mem1Free = (u32)SYS_GetArena1Hi() -
                   (u32)SYS_GetArena1Lo();

    u32 mem2Free = (u32)SYS_GetArena2Hi() -
                   (u32)SYS_GetArena2Lo();

    //Debug_Text(10, 20, 255, 255, 255, "MEM1: %u KB free", mem1Free / 1024);
    //Debug_Text(10, 22, 255, 255, 255, "MEM2: %u KB free", mem2Free / 1024);
}
void UI_BeginTextured(GXTexObj* tex)
{
    Mtx44 ortho;
    guOrtho(ortho, 0, rmode->efbHeight, 0, rmode->fbWidth, 0, 1000);
    GX_LoadProjectionMtx(ortho, GX_ORTHOGRAPHIC);

    Mtx identity;
    guMtxIdentity(identity);
    GX_LoadPosMtxImm(identity, GX_PNMTX0);

    if (tex)
    {
        GX_LoadTexObj(tex, GX_TEXMAP0);
    }

    // TEV: texture times the vertex color (CLR0)
    GX_SetNumTevStages(1);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE);

    GX_SetNumChans(1);

    // the channel takes the color we send with GX_Color4u8
    GX_SetChanCtrl(
        GX_COLOR0A0,
        GX_DISABLE,   // no lighting in 2D
        GX_SRC_VTX,   // ambient color from the vertex (GX_Color4u8)
        GX_SRC_VTX,   // diffuse color from the vertex
        GX_LIGHTNULL,
        GX_DF_NONE,
        GX_AF_NONE);

    GX_SetNumTexGens(1);
    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);

    // no z-buffer in 2D
    GX_SetZMode(GX_FALSE, GX_LEQUAL, GX_FALSE);

    // 2D vertex format: position, UV, color
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GX_SetVtxDesc(GX_VA_CLR0, GX_DIRECT);

    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT2, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);

    GX_SetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_COPY);
}

void UI_DrawTexturedSquare(f32 x, f32 y, f32 w, f32 h, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a)
{
    GX_Begin(GX_QUADS, GX_VTXFMT2, 4);

    // Topp venstre
    GX_Position3f32(x, y, 0.0f);
    GX_Color4u8(r, g, b, a);
    GX_TexCoord2f32(u1, v1);

    // top right
    GX_Position3f32(x + w, y, 0.0f);
    GX_Color4u8(r, g, b, a);
    GX_TexCoord2f32(u2, v1);

    // bottom right
    GX_Position3f32(x + w, y + h, 0.0f);
    GX_Color4u8(r, g, b, a);
    GX_TexCoord2f32(u2, v2);

    // Bunn venstre
    GX_Position3f32(x, y + h, 0.0f);
    GX_Color4u8(r, g, b, a);
    GX_TexCoord2f32(u1, v2);

    GX_End();
}

// after UI/2D: back to the 3D state
void UI_End()
{
    GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
    GX_SetNumTexGens(1);

    // color channels and TEV for 3D
    GX_SetNumChans(1);
    GX_SetNumTevStages(1);
    GX_SetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
    GX_SetTevOp(GX_TEVSTAGE0, GX_MODULATE); // Standard 3D-modulasjon

    // the 3D vertex formats (GX_VTXFMT0) Game_Draw uses
    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);

    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);
}

#define DEFAULT_FIFO_SIZE (256 * 1024)

static void* frameBuffer[2] = { NULL, NULL };

// screen refreshes so far (VIDEO_SetPostRetraceCallback): for GAME_FPS_WII
static volatile u32 sRetraceCount = 0;
// how long the last frame was on screen, in seconds (screen refreshes / rate)
static f32 sFrameTime = 0.0f;
static void CountRetrace(u32 retraceCnt)
{
    (void)retraceCnt;
    sRetraceCount++;
}

int main(int argc, char** argv)
{
    f32 yscale;
    u32 xfbHeight;

    Mtx44 perspective;
    Mtx model, modelview;

    screenWidth = 640;
    screenHeight = 480;
    screenMultiply = 3.0f;

    u32 fb = 0; // initial framebuffer index

    // Init systemer
    VIDEO_Init();
    fatInitDefault();

    WPAD_Init();
    PAD_Init();
    PlayState* play = Play_Create();
    GameState* state = &play->gameState;
    Audio_Init(); // before Game_Init: scenes may start a sequence (no sound out yet: mixed to measure)
    Game_Init(state);

    rmode = VIDEO_GetPreferredMode(NULL);

    // Alloker 2 framebuffers for double buffering
    frameBuffer[0] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));
    frameBuffer[1] = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));

    VIDEO_Configure(rmode);
    VIDEO_SetPostRetraceCallback(CountRetrace); // the frame rate cap counts screen refreshes
    VIDEO_SetNextFramebuffer(frameBuffer[fb]);
    VIDEO_SetBlack(false);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE)
    {
        VIDEO_WaitVSync();
    }

    // Setup FIFO for GX
    void* gp_fifo = NULL;
    gp_fifo = memalign(32, DEFAULT_FIFO_SIZE);
    memset(gp_fifo, 0, DEFAULT_FIFO_SIZE);

    GX_Init(gp_fifo, DEFAULT_FIFO_SIZE);

    // GX Oppsett
    GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);
    yscale = GX_GetYScaleFactor(rmode->efbHeight, rmode->xfbHeight);
    xfbHeight = GX_SetDispCopyYScale(yscale);
    GX_SetScissor(0, 0, rmode->fbWidth, rmode->efbHeight);
    GX_SetDispCopySrc(0, 0, rmode->fbWidth, rmode->efbHeight);
    GX_SetDispCopyDst(rmode->fbWidth, xfbHeight);
    GX_SetCopyFilter(rmode->aa, rmode->sample_pattern, GX_TRUE, rmode->vfilter);
    GX_SetFieldMode(
        rmode->field_rendering,
        ((rmode->viHeight == 2 * rmode->xfbHeight) ? GX_ENABLE : GX_DISABLE));

    GX_SetCullMode(GX_CULL_NONE);
    GX_CopyDisp(frameBuffer[fb], GX_TRUE);
    GX_SetDispCopyGamma(GX_GM_1_0);

    GX_ClearVtxDesc();
    GX_SetVtxDesc(GX_VA_POS, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_NRM, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_TEX0, GX_INDEX16);
    GX_SetVtxDesc(GX_VA_CLR0, GX_INDEX16);

    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_NRM, GX_NRM_XYZ, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GX_SetVtxAttrFmt(GX_VTXFMT0, GX_VA_CLR0, GX_CLR_RGBA, GX_RGBA8, 0);

    GX_SetNumChans(1);
    GX_SetNumTexGens(3);

    GX_SetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX0);
    GX_SetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX3);
    GX_SetTexCoordGen(GX_TEXCOORD2, GX_TG_MTX2x4, GX_TG_TEX0, GX_TEXMTX6);

    // Kamera

    // Projeksjon
    f32 w = rmode->viWidth;
    f32 h = rmode->viHeight;
    f32 near = play->mainCam.near;
    f32 far = play->mainCam.far;
    guPerspective(perspective, 45, (f32)w / h, near, far);
    GX_LoadProjectionMtx(perspective, GX_PERSPECTIVE);


    while (SYS_MainLoop())
    {
        WPAD_ScanPads();
        PAD_ScanPads();
        // the time the last frame was on screen, counted in screen refreshes
        // (set at the flip below): steady, where a clock read here jitters
        gDeltaTime = sFrameTime > 0.0f ? sFrameTime : 1.0f / (f32)Game_TargetFps();
        Play_SetFrameTime(play, gDeltaTime);
        gGfxFrame++;

        if (WPAD_ButtonsDown(0) & WPAD_BUTTON_HOME)
        {
            Audio_Shutdown(); // the sound thread and DMA stop before the exit
            exit(0);
        }
        Game_Update(state);
        Audio_Update();

        Debug_Memory();

        nCamera* cam = &play->mainCam;

        // Projection from the game camera every frame (fov/near/far can change), like PC and 3DS.
        {
            f32 fov = (cam->fov > 1.0f && cam->fov < 179.0f) ? cam->fov : 60.0f;
            f32 zNear = cam->near > 0.0f ? cam->near : 1.0f;
            f32 zFar = cam->far > zNear ? cam->far : 10000.0f;
            guPerspective(perspective, fov, (f32)rmode->viWidth / (f32)rmode->viHeight, zNear, zFar);
        }
        GX_LoadProjectionMtx(perspective, GX_PERSPECTIVE);

        guVector eye = {
            cam->eye.x,
            cam->eye.y,
            cam->eye.z
        };

        guVector up = {
            cam->up.x,
            cam->up.y,
            cam->up.z
        };

        guVector at = {
            cam->at.x,
            cam->at.y,
            cam->at.z
        };

        guLookAt(view, &eye, &up, &at);

        // the GX view matrix into the engine's nMatrix
        for (int r = 0; r < 3; r++)
        {
            for (int c = 0; c < 4; c++)
            {
                play->viewMatrix.m[r][c] = view[r][c];
            }
        }

        // Fjerde rad i 4x4-matrisen
        play->viewMatrix.m[3][0] = 0.0f;
        play->viewMatrix.m[3][1] = 0.0f;
        play->viewMatrix.m[3][2] = 0.0f;
        play->viewMatrix.m[3][3] = 1.0f;

        // background color
        GXColor background = { state->backgroundColor.r, state->backgroundColor.g, state->backgroundColor.b, state->backgroundColor.a };
        GX_SetCopyClear(background, 0x00ffffff);

        GX_SetViewport(0, 0, rmode->fbWidth, rmode->efbHeight, 0, 1);

        Mtx model;
        Mtx modelview;
        guMtxIdentity(model);
        guMtxTransApply(model, model, 0, 0, 0);
        guMtxConcat(view, model, modelview);
        GX_LoadPosMtxImm(modelview, GX_PNMTX0);

        // the 3D world
        bool postFx = Platform_PostFx_Begin();
        Game_Draw(state);
        if (postFx)
        {
            Platform_PostFx_End(); // the screen effect over the world, under the HUD
        }

        GX_SetCullMode(GX_CULL_NONE);

        Hud_Draw(play);

        UI_End();

        u64 gpuWait = DebugStats_TimeUs();
        GX_DrawDone();
        gDebugGpuUs = (u32)(DebugStats_TimeUs() - gpuWait); // how long the CPU waited for the GPU
        Wii_FrameDone(); // the GPU is done with this frame's skinned vertices

        fb ^= 1;
        GX_SetZMode(GX_TRUE, GX_LEQUAL, GX_TRUE);
        GX_SetColorUpdate(GX_TRUE);
        GX_CopyDisp(frameBuffer[fb], GX_TRUE);

        // config/game.h GAME_FPS_WII: at 30 a frame lasts two screen refreshes.
        // The new frame is handed over one refresh before its turn and shown on
        // the refresh itself, so every frame is on screen just as long. (Handed
        // over as soon as it was drawn, a frame drawn in about one refresh was
        // shown after one or after three, by turns: jerky movement.)
        {
            u32 refresh = (rmode->viTVMode >> 2) == VI_PAL ? 50 : 60;
            u32 vsyncs = (u32)((refresh + Game_TargetFps() / 2) / Game_TargetFps());
            if (vsyncs < 1)
                vsyncs = 1;
            static u32 lastFlip = 0;
            while (sRetraceCount - lastFlip < vsyncs - 1)
            {
                VIDEO_WaitVSync();
            }
            VIDEO_SetNextFramebuffer(frameBuffer[fb]);
            VIDEO_Flush();
            VIDEO_WaitVSync(); // shown from this refresh
            u32 shown = sRetraceCount - lastFlip;
            if (lastFlip == 0 || shown > (u32)refresh / 4)
                shown = vsyncs; // the first frame, or a long stop (loading): one frame's time
            sFrameTime = (f32)shown / (f32)refresh;
            lastFlip = sRetraceCount;
        }
    }

    // Quitting (the console's power or reset button: SYS_MainLoop): the sound
    // first. Its thread and DMA keep running on their own and read the game's
    // memory: still running when libogc powers off or resets, they crash it.
    Audio_Shutdown();
    Game_Close(state);
    return 0;
}