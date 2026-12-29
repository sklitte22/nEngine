#include "debug_stats.h"
#include "raylib.h"
#include "gfx.h"
#include "raymath.h"
#include "global.h"
#include "rlgl.h"

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>
#include "matrix.h"
#include "npc.h"

f32 pos;

Shader shader0;

void DrawCollisionTriangle3D(const CollisionHeader* header, u8 selected)
{
    if (header == NULL || header->triangles == NULL)
    {
        return;
    }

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

        Color color = (tri->mat_idx == selected)
                          ? Fade(GREEN, 0.5f)
                          : Fade(LIGHTGRAY, 0.12f);

        DrawTriangle3D(v0, v1, v2, color);
        DrawLine3D(v0, v1, WHITE);
        DrawLine3D(v1, v2, WHITE);
        DrawLine3D(v2, v0, WHITE);
    }
}

void PC_Debug_Bone(nSkeleton* skel)
{

    for (int i = 0; i < skel->bone_count; i++)
    {
        nBone* bone = &skel->bones[i];
        Vector3 bonePos = {
            bone->world.m[0][3],
            bone->world.m[1][3],
            bone->world.m[2][3]
        };

        DrawSphere(bonePos, 2.0f, RED);

        if (bone->parent != -1)
        {
            nBone* parentBone = &skel->bones[bone->parent];
            Vector3 parentPos = {
                parentBone->world.m[0][3],
                parentBone->world.m[1][3],
                parentBone->world.m[2][3]
            };

            DrawLine3D(bonePos, parentPos, BLUE);
        }
    }
}

static nMatrix Matrix_ToNMatrix(Matrix src)
{
    nMatrix dst;

    dst.m0 = src.m0;
    dst.m4 = src.m4;
    dst.m8 = src.m8;
    dst.m12 = src.m12;

    dst.m1 = src.m1;
    dst.m5 = src.m5;
    dst.m9 = src.m9;
    dst.m13 = src.m13;

    dst.m2 = src.m2;
    dst.m6 = src.m6;
    dst.m10 = src.m10;
    dst.m14 = src.m14;

    dst.m3 = src.m3;
    dst.m7 = src.m7;
    dst.m11 = src.m11;
    dst.m15 = src.m15;

    return dst;
}

static Matrix NMatrix_ToMatrix(const nMatrix* src)
{
    Matrix dst;

    dst.m0 = src->m0;
    dst.m1 = src->m1;
    dst.m2 = src->m2;
    dst.m3 = src->m3;

    dst.m4 = src->m4;
    dst.m5 = src->m5;
    dst.m6 = src->m6;
    dst.m7 = src->m7;

    dst.m8 = src->m8;
    dst.m9 = src->m9;
    dst.m10 = src->m10;
    dst.m11 = src->m11;

    dst.m12 = src->m12;
    dst.m13 = src->m13;
    dst.m14 = src->m14;
    dst.m15 = src->m15;

    return dst;
}

void C_Set_Matrix_vec(Vector3 pos, Vector3 rot, Vector3 scl)
{
    Matrix scale = MatrixScale(
        scl.x,
        scl.y,
        scl.z);

    Matrix rotation = MatrixRotateXYZ((Vector3){
        rot.x * (M_PI / 32768.0f),
        rot.y * (M_PI / 32768.0f),
        rot.z * (M_PI / 32768.0f) });

    Matrix translation = MatrixTranslate(
        pos.x,
        pos.y,
        pos.z);

    gCurrentModelMatrix = Matrix_ToNMatrix(
        MatrixMultiply(
            MatrixMultiply(translation, rotation),
            scale));
}

void PC_Set_Matrix_Vec_ScaleSep(Vector3 pos, Vector3 rot, float scl)
{
    Matrix scale = MatrixScale(
        scl,
        scl,
        scl);

    Matrix rotation = MatrixRotateXYZ((Vector3){
        rot.x * (M_PI / 32768.0f),
        rot.y * (M_PI / 32768.0f),
        rot.z * (M_PI / 32768.0f) });

    Matrix translation = MatrixTranslate(
        pos.x,
        pos.y,
        pos.z);

    gCurrentModelMatrix = Matrix_ToNMatrix(
        MatrixMultiply(
            MatrixMultiply(scale, rotation),
            translation));
}

void Platform_SetMtx(Vec3f pos, Vec3s rot, Vec3f scale)
{
    Matrix scl = MatrixScale(
        scale.x,
        scale.y,
        scale.z);

    float degreesToRad = M_PI / 32768.0f;

    Quaternion q = QuaternionIdentity();

    Quaternion rotY = QuaternionFromAxisAngle(
        (Vector3){ 0, 1, 0 },
        rot.y * degreesToRad);

    Quaternion rotX = QuaternionFromAxisAngle(
        (Vector3){ 1, 0, 0 },
        rot.x * degreesToRad);

    Quaternion rotZ = QuaternionFromAxisAngle(
        (Vector3){ 0, 0, 1 },
        rot.z * degreesToRad);

    q = QuaternionMultiply(rotY, rotX);
    q = QuaternionMultiply(q, rotZ);

    Matrix rotation = QuaternionToMatrix(q);

    Matrix translation = MatrixTranslate(
        pos.x,
        pos.y,
        pos.z);

    Matrix model = MatrixMultiply(
        MatrixMultiply(scl, rotation),
        translation);

    gCurrentModelMatrix = Matrix_ToNMatrix(model);
}

f32 gPcStageConstOverride[6][4] = { 0 };
u8 gPcStageConstOverrideMask[6] = { 0 };

static void Pc_SetTexGen(const nMaterial* mat, Shader sh)
{
    int gen[3] = { mat->texGen[0], mat->texGen[1], mat->texGen[2] };
    SetShaderValueV(sh, GetShaderLocation(sh, "textureGen"), gen, SHADER_UNIFORM_INT, 3);
}

void ComputeMaterial(nMaterial* mat)
{
    if (!mat)
    {
        return;
    }

    int loc_constant = GetShaderLocation(shader0, "constants");
    int loc_srcColor = GetShaderLocation(shader0, "srcColor");
    int loc_srcAlpha = GetShaderLocation(shader0, "srcAlpha");
    int loc_operandColor = GetShaderLocation(shader0, "operandColor");
    int loc_operandAlpha = GetShaderLocation(shader0, "operandAlpha");
    int loc_activeStages = GetShaderLocation(shader0, "tevStageCount");
    int loc_texCoordScale = GetShaderLocation(shader0, "textureScale");
    int loc_texCoordScroll = GetShaderLocation(shader0, "textureScroll");
    int loc_func = GetShaderLocation(shader0, "func");
    int loc_scale = GetShaderLocation(shader0, "scale");

    int activeStages = mat->tevStages;
    if (activeStages < 0)
    {
        activeStages = 0;
    }
    else if (activeStages > 6)
    {
        activeStages = 6;
    }

    SetShaderValue(shader0, loc_activeStages, &activeStages, SHADER_UNIFORM_INT);

    int tex_Locs[3] = {
        GetShaderLocation(shader0, "texture0"),
        GetShaderLocation(shader0, "texture1"),
        GetShaderLocation(shader0, "texture2")
    };

    for (u8 i = 0; i < 3; i++)
    {
        if (mat->textures[i] != NULL && mat->textures[i]->gpu.id > 0)
        {
            SetShaderValueTexture(
                shader0,
                tex_Locs[i],
                mat->textures[i]->gpu);
        }
    }

    float constants[6][4] = { 0 };
    int srcColor[6][3] = { 0 };
    int srcAlpha[6][3] = { 0 };
    int operandColor[6][3] = { 0 };
    int operandAlpha[6][3] = { 0 };
    int func[6][2] = { 0 };
    int scale[6][2] = { 0 };

    for (int i = 0; i < activeStages; i++)
    {
        nTevStage* st = &mat->stages[i];

        // The material's own constant always; the actor's color only if this
        // stage accepts it and an actor has actually set one.
        constants[i][0] = st->constant.r / 255.0f;
        constants[i][1] = st->constant.g / 255.0f;
        constants[i][2] = st->constant.b / 255.0f;
        constants[i][3] = st->constant.a / 255.0f;

        if (st->overrideConstant && gPcStageConstOverrideMask[i])
        {
            constants[i][0] = gPcStageConstOverride[i][0];
            constants[i][1] = gPcStageConstOverride[i][1];
            constants[i][2] = gPcStageConstOverride[i][2];
            constants[i][3] = gPcStageConstOverride[i][3];
        }

        srcColor[i][0] = st->srcA;
        srcColor[i][1] = st->srcB;
        srcColor[i][2] = st->srcC;

        srcAlpha[i][0] = st->srcA_alpha;
        srcAlpha[i][1] = st->srcB_alpha;
        srcAlpha[i][2] = st->srcC_alpha;

        operandColor[i][0] = st->modeA;
        operandColor[i][1] = st->modeB;
        operandColor[i][2] = st->modeC;

        operandAlpha[i][0] = st->modeA_alpha;
        operandAlpha[i][1] = st->modeB_alpha;
        operandAlpha[i][2] = st->modeC_alpha;

        func[i][0] = st->func;
        func[i][1] = st->func_alpha;

        scale[i][0] = st->scale;
        scale[i][1] = st->scale_alpha;
    }

    NMat_StepScroll(mat);
    Vector2 textureScale[3];
    Vector2 textureScroll[3];

    for (int i = 0; i < 3; i++)
    {
        TexCoord* tc = &mat->texCoords[i];

        textureScale[i] = (Vector2){
            tc->scaleX,
            tc->scaleY
        };

        textureScroll[i] = (Vector2){
            tc->tileX,
            -tc->tileY
        };
    }

    if (activeStages > 0)
    {
        SetShaderValueV(shader0, loc_constant, constants, SHADER_UNIFORM_VEC4, activeStages);
        SetShaderValueV(shader0, loc_srcColor, srcColor, SHADER_UNIFORM_IVEC3, activeStages);
        SetShaderValueV(shader0, loc_srcAlpha, srcAlpha, SHADER_UNIFORM_IVEC3, activeStages);
        SetShaderValueV(shader0, loc_operandColor, operandColor, SHADER_UNIFORM_IVEC3, activeStages);
        SetShaderValueV(shader0, loc_operandAlpha, operandAlpha, SHADER_UNIFORM_IVEC3, activeStages);
        SetShaderValueV(shader0, loc_func, func, SHADER_UNIFORM_IVEC2, activeStages);
        SetShaderValueV(shader0, loc_scale, scale, SHADER_UNIFORM_IVEC2, activeStages);
    }

    SetShaderValueV(shader0, loc_texCoordScale, textureScale, SHADER_UNIFORM_VEC2, 3);
    SetShaderValueV(shader0, loc_texCoordScroll, textureScroll, SHADER_UNIFORM_VEC2, 3);
    Pc_SetTexGen(mat, shader0);

    // 3DS combiner buffer (the same as SetupCombiner in n3ds.h)
    int bufferUpdate[2] = { 0, 0 };
    for (int i = 0; i < activeStages && i < 4; i++)
    {
        if (mat->stages[i].saveToBuffer & NMAT_BUF_RGB)
        {
            bufferUpdate[0] |= 1 << i;
        }
        if (mat->stages[i].saveToBuffer & NMAT_BUF_ALPHA)
        {
            bufferUpdate[1] |= 1 << i;
        }
    }

    float bufferColor[4] = {
        mat->bufferColor.r / 255.0f,
        mat->bufferColor.g / 255.0f,
        mat->bufferColor.b / 255.0f,
        mat->bufferColor.a / 255.0f
    };

    SetShaderValue(shader0, GetShaderLocation(shader0, "bufferUpdate"), bufferUpdate, SHADER_UNIFORM_IVEC2);
    SetShaderValue(shader0, GetShaderLocation(shader0, "bufferColor"), bufferColor, SHADER_UNIFORM_VEC4);
}

/* ---------------------------------------------------------------------------
 * Wii preview (editor): mat->wii is rendered with a GLSL copy of GX TEV
 * (shaders/nengine_wii_tev.fs). Turned on with gPcPreviewWii.
 * ------------------------------------------------------------------------- */

u8 gPcPreviewWii = 0;
Shader gPcWiiShader = { 0 };

/* Same as Wii_LinkedOverride in nwii.h: the actor's color for a Wii register
 * linked to a 3DS stage, if that stage accepts actor colors and one is set. */
static void PcWii_LinkedOverride(const nMaterial* mat, u8 link, float color[4])
{
    if (link == NWII_LINK_NONE)
    {
        return;
    }

    int stage = link - 1;
    if (stage < mat->tevStages && stage < 6 &&
        mat->stages[stage].overrideConstant && gPcStageConstOverrideMask[stage])
    {
        for (int c = 0; c < 4; c++)
        {
            color[c] = gPcStageConstOverride[stage][c];
        }
    }
}

static void ComputeWiiMaterial(nMaterial* mat, Shader sh)
{
    nWiiMaterial* w = mat->wii;

    int count = w->stageCount;
    if (count > NMAT_WII_MAX_STAGES)
    {
        count = NMAT_WII_MAX_STAGES;
    }

    int colorIn[NMAT_WII_MAX_STAGES][4];
    int alphaIn[NMAT_WII_MAX_STAGES][4];
    int colorOp[NMAT_WII_MAX_STAGES][4];
    int alphaOp[NMAT_WII_MAX_STAGES][4];
    int order[NMAT_WII_MAX_STAGES][4];
    int dest[NMAT_WII_MAX_STAGES][4];

    for (int i = 0; i < count; i++)
    {
        nWiiTevStage* st = &w->stages[i];

        for (int k = 0; k < 4; k++)
        {
            colorIn[i][k] = st->colorIn[k];
            alphaIn[i][k] = st->alphaIn[k];
        }

        colorOp[i][0] = st->colorOp;
        colorOp[i][1] = st->colorBias;
        colorOp[i][2] = st->colorScale;
        colorOp[i][3] = st->colorClamp;

        alphaOp[i][0] = st->alphaOp;
        alphaOp[i][1] = st->alphaBias;
        alphaOp[i][2] = st->alphaScale;
        alphaOp[i][3] = st->alphaClamp;

        // A texmap with no texture gives black, as on GX with an empty slot.
        int texMap = (st->texMap <= 2 && mat->textures[st->texMap] != NULL) ? st->texMap : -1;
        order[i][0] = (st->texCoord <= 2) ? st->texCoord : -1;
        order[i][1] = texMap;
        order[i][2] = (st->channel == NWII_CHAN_VERTEX || st->channel == NWII_CHAN_LIGHT) ? st->channel : -1;
        order[i][3] = (st->texSwap < NWII_TEXSWAP_COUNT) ? st->texSwap : 0; // TEXA from: 0 A, 1 R, 2 G, 3 B

        dest[i][0] = st->colorDest;
        dest[i][1] = st->alphaDest;
        dest[i][2] = st->kColorSel;
        dest[i][3] = st->kAlphaSel;
    }

    float kColors[NMAT_WII_KCOLORS][4];
    for (int k = 0; k < NMAT_WII_KCOLORS; k++)
    {
        kColors[k][0] = w->kColors[k].r / 255.0f;
        kColors[k][1] = w->kColors[k].g / 255.0f;
        kColors[k][2] = w->kColors[k].b / 255.0f;
        kColors[k][3] = w->kColors[k].a / 255.0f;
        PcWii_LinkedOverride(mat, w->kLink[k], kColors[k]);
    }

    float tevRegs[NMAT_WII_TEVREGS][4];
    for (int r = 0; r < NMAT_WII_TEVREGS; r++)
    {
        tevRegs[r][0] = w->tevRegs[r].r / 255.0f;
        tevRegs[r][1] = w->tevRegs[r].g / 255.0f;
        tevRegs[r][2] = w->tevRegs[r].b / 255.0f;
        tevRegs[r][3] = w->tevRegs[r].a / 255.0f;
        PcWii_LinkedOverride(mat, w->regLink[r], tevRegs[r]);
    }

    SetShaderValue(sh, GetShaderLocation(sh, "wiiStageCount"), &count, SHADER_UNIFORM_INT);

    if (count > 0)
    {
        SetShaderValueV(sh, GetShaderLocation(sh, "wColorIn"), colorIn, SHADER_UNIFORM_IVEC4, count);
        SetShaderValueV(sh, GetShaderLocation(sh, "wAlphaIn"), alphaIn, SHADER_UNIFORM_IVEC4, count);
        SetShaderValueV(sh, GetShaderLocation(sh, "wColorOp"), colorOp, SHADER_UNIFORM_IVEC4, count);
        SetShaderValueV(sh, GetShaderLocation(sh, "wAlphaOp"), alphaOp, SHADER_UNIFORM_IVEC4, count);
        SetShaderValueV(sh, GetShaderLocation(sh, "wOrder"), order, SHADER_UNIFORM_IVEC4, count);
        SetShaderValueV(sh, GetShaderLocation(sh, "wDest"), dest, SHADER_UNIFORM_IVEC4, count);
    }

    SetShaderValueV(sh, GetShaderLocation(sh, "wKColor"), kColors, SHADER_UNIFORM_VEC4, NMAT_WII_KCOLORS);
    SetShaderValueV(sh, GetShaderLocation(sh, "wTevReg"), tevRegs, SHADER_UNIFORM_VEC4, NMAT_WII_TEVREGS);

    // The same texture transform as the 3DS path (scale + scroll per texcoord).
    NMat_StepScroll(mat);
    Vector2 textureScale[3];
    Vector2 textureScroll[3];

    for (int i = 0; i < 3; i++)
    {
        TexCoord* tc = &mat->texCoords[i];
        textureScale[i] = (Vector2){ tc->scaleX, tc->scaleY };
        textureScroll[i] = (Vector2){ tc->tileX, -tc->tileY };
    }

    SetShaderValueV(sh, GetShaderLocation(sh, "textureScale"), textureScale, SHADER_UNIFORM_VEC2, 3);
    SetShaderValueV(sh, GetShaderLocation(sh, "textureScroll"), textureScroll, SHADER_UNIFORM_VEC2, 3);
    Pc_SetTexGen(mat, sh);
}

void Platform_SubMesh_Skin(nSubMesh* mesh, nSkeleton* skel)
{
    if (!mesh || !skel || !mesh->skinned)
    {
        return;
    }

    nVtxSkinned* src = (nVtxSkinned*)mesh->vertices;

    Mesh* gpuMesh = &mesh->gpu_model.meshes[0];

    float* rl_vertices = gpuMesh->vertices;
    float* rl_normals = gpuMesh->normals;

    for (int i = 0; i < mesh->vertex_count; i++)
    {
        nVtxSkinned* in = &src[i];

        float px = 0.0f, py = 0.0f, pz = 0.0f;
        float nx = 0.0f, ny = 0.0f, nz = 0.0f;
        float totalWeight = 0.0f;

        for (int j = 0; j < 4; j++)
        {
            int paletteIndex = in->bones[j];
            float weight = (float)in->weights[j] / 255.0f;

            if (weight <= 0.0f)
            {
                continue;
            }

            if (paletteIndex >= mesh->bone_count)
            {
                continue;
            }

            int boneIndex = mesh->bone_palette[paletteIndex];

            if (boneIndex < 0 || boneIndex >= skel->bone_count)
            {
                continue;
            }

            nBone* bone = &skel->bones[boneIndex];

            nMtx skin;
            nMtx_Multiply(
                &skin,
                &bone->world,
                &bone->inverseBind);

            float x = in->vtx.x;
            float y = in->vtx.y;
            float z = in->vtx.z;

            float tx =
                skin.m[0][0] * x +
                skin.m[0][1] * y +
                skin.m[0][2] * z +
                skin.m[0][3];

            float ty =
                skin.m[1][0] * x +
                skin.m[1][1] * y +
                skin.m[1][2] * z +
                skin.m[1][3];

            float tz =
                skin.m[2][0] * x +
                skin.m[2][1] * y +
                skin.m[2][2] * z +
                skin.m[2][3];

            px += tx * weight;
            py += ty * weight;
            pz += tz * weight;

            float ox = in->vtx.nx;
            float oy = in->vtx.ny;
            float oz = in->vtx.nz;

            float tnx =
                skin.m[0][0] * ox +
                skin.m[0][1] * oy +
                skin.m[0][2] * oz;

            float tny =
                skin.m[1][0] * ox +
                skin.m[1][1] * oy +
                skin.m[1][2] * oz;

            float tnz =
                skin.m[2][0] * ox +
                skin.m[2][1] * oy +
                skin.m[2][2] * oz;

            nx += tnx * weight;
            ny += tny * weight;
            nz += tnz * weight;

            totalWeight += weight;
        }

        if (totalWeight > 0.0f)
        {
            float invWeight = 1.0f / totalWeight;

            px *= invWeight;
            py *= invWeight;
            pz *= invWeight;

            nx *= invWeight;
            ny *= invWeight;
            nz *= invWeight;

            float len = sqrtf(nx * nx + ny * ny + nz * nz);

            if (len > 0.00001f)
            {
                nx /= len;
                ny /= len;
                nz /= len;
            }
        }
        else
        {
            px = in->vtx.x;
            py = in->vtx.y;
            pz = in->vtx.z;

            nx = in->vtx.nx;
            ny = in->vtx.ny;
            nz = in->vtx.nz;
        }

        rl_vertices[i * 3 + 0] = px;
        rl_vertices[i * 3 + 1] = py;
        rl_vertices[i * 3 + 2] = pz;

        rl_normals[i * 3 + 0] = nx;
        rl_normals[i * 3 + 1] = ny;
        rl_normals[i * 3 + 2] = nz;
    }

    UpdateMeshBuffer(
        *gpuMesh,
        0,
        gpuMesh->vertices,
        mesh->vertex_count * 3 * sizeof(float),
        0);

    UpdateMeshBuffer(
        *gpuMesh,
        2,
        gpuMesh->normals,
        mesh->vertex_count * 3 * sizeof(float),
        0);
}

void Platform_SubMesh_Draw(nSubMesh* mesh, nMaterial* mat, nSkeleton* skel)
{
    if (!mesh || !mesh->is_initialized)
    {
        return;
    }
    NE_COUNT_DRAW(mesh->index_count / 3); // the F4 / L+R+START overlay

    if (mesh->gpu_model.meshCount <= 0)
    {
        return;
    }

    Mesh* gpuMesh = &mesh->gpu_model.meshes[0];

    if (gpuMesh->vertexCount <= 0 || gpuMesh->triangleCount <= 0)
    {
        return;
    }

#ifndef __EDITOR__
    if (mesh->skinned && skel != NULL)
    {
        Platform_SubMesh_Skin(mesh, skel);
    }
#endif

    Material material = mesh->gpu_model.materials[0];
    // DrawMesh binds the maps' textures: take them from the material now, so a
    // texture segment (gfx.h) or an editor pick shows up on this draw
    for (int i = 0; i < 3; i++)
    {
        nTex* tex = mesh->material ? mesh->material->textures[i] : NULL;
        if (tex != NULL && tex->gpu.id > 0)
        {
            material.maps[i].texture = tex->gpu;
        }
    }

    if (gPcPreviewWii && mesh->material->wii && gPcWiiShader.id > 0)
    {
        ComputeWiiMaterial(mesh->material, gPcWiiShader);
        material.shader = gPcWiiShader;
    }
    else
    {
        ComputeMaterial(mesh->material);
    }

    // Alpha test in the shader (discard): cutout drops pixels under half alpha,
    // transparent the fully invisible ones, so they write no depth.
    {
        float cutoff = -1.0f;
        if (mesh->material->blendMode == BLEND_MODE_CUTOUT)
            cutoff = 0.5f;
        else if (mesh->material->blendMode == BLEND_MODE_TRANSPARENT)
            cutoff = 0.5f / 255.0f;
        int loc = GetShaderLocation(material.shader, "alphaCutoff");
        if (loc >= 0)
            SetShaderValue(material.shader, loc, &cutoff, SHADER_UNIFORM_FLOAT);
    }

    BeginBlendMode(BLEND_ALPHA);

    // the material's side (raylib: counter-clockwise is the front, as in Blender)
    u8 cull = Material_CullFor(mesh->material);
    if (cull == MAT_CULL_NONE)
    {
        rlDisableBackfaceCulling();
    }
    else
    {
        rlEnableBackfaceCulling();
        rlSetCullFace(cull == MAT_CULL_FRONT ? RL_CULL_FACE_FRONT : RL_CULL_FACE_BACK);
    }

    DrawMesh(
        *gpuMesh,
        material,
        NMatrix_ToMatrix(&gCurrentModelMatrix));

    // back to raylib's default for everything else
    rlEnableBackfaceCulling();
    rlSetCullFace(RL_CULL_FACE_BACK);

    EndBlendMode();
}

Image Texture_LoadImageDataFromNTex(const nTex* tex)
{
    Image img = {
        .data = (void*)tex->data,
        .width = tex->width,
        .height = tex->height,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
        .mipmaps = 1
    };

    return img;
}

Texture2D Texture_LoadTexture2DFromNTex(const nTex* tex)
{
    Image img = Texture_LoadImageDataFromNTex(tex);
    Texture2D texture = LoadTextureFromImage(img);
    SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);

    return texture;
}

void Platform_Tex_Init(nTex* tex, u8 flipX, u8 flipY)
{
    tex->gpu = Texture_LoadTexture2DFromNTex(tex);
}

void Platform_Tex_EnsureUploaded(nTex* tex)
{
    if (tex != NULL && tex->gpu.id == 0)
    {
        tex->gpu = Texture_LoadTexture2DFromNTex(tex);
    }
}

void Pc_Gfx_Material_Init(nSubMesh* mesh)
{
    nMaterial* mat = mesh->material;

    for (int i = 0; i < 3; i++)
    {
        if (mat->textures[i] != NULL && mat->textures[i]->gpu.id == 0) // shared textures: upload once
        {
            mat->textures[i]->gpu = Texture_LoadTexture2DFromNTex(mat->textures[i]);
        }
    }

    mesh->gpu_model.materials[0].shader = shader0;

    // material textures
    if (mat != NULL && mat->textures[0] != NULL)
    {
        mesh->gpu_model.materials[0].maps[0].texture = mat->textures[0]->gpu;
    }

    if (mat != NULL && mat->textures[1] != NULL)
    {
        mesh->gpu_model.materials[0].maps[1].texture = mat->textures[1]->gpu;
    }

    if (mat != NULL && mat->textures[2] != NULL)
    {
        mesh->gpu_model.materials[0].maps[2].texture = mat->textures[2]->gpu;
    }
}

void Platform_SubMesh_Init(nSubMesh* mesh)
{
    nMaterial* mat = mesh->material;

    if (mesh->is_initialized)
    {
        return;
    }

    // nSubMesh to a raylib Mesh
    Mesh rlMesh = { 0 };
    rlMesh.vertexCount = mesh->vertex_count;
    rlMesh.triangleCount = mesh->index_count / 3;

    // raylib's buffers from our data
    rlMesh.vertices = (float*)MemAlloc(rlMesh.vertexCount * 3 * sizeof(float));
    rlMesh.normals = (float*)MemAlloc(rlMesh.vertexCount * 3 * sizeof(float));
    rlMesh.texcoords = (float*)MemAlloc(rlMesh.vertexCount * 2 * sizeof(float)); // <--- VIKTIG: Alloker her!
    rlMesh.indices = (unsigned short*)MemAlloc(mesh->index_count * sizeof(unsigned short));
    rlMesh.colors = (unsigned char*)MemAlloc(rlMesh.vertexCount * 4 * sizeof(unsigned char));

    for (int i = 0; i < mesh->index_count; i++)
    {
        rlMesh.indices[i] = mesh->indices[i];
    }

    nVtxSkinned* vtx_array = (nVtxSkinned*)mesh->vertices;
    for (int i = 0; i < mesh->vertex_count; i++)
    {

        rlMesh.vertices[i * 3 + 0] = vtx_array[i].vtx.x;
        rlMesh.vertices[i * 3 + 1] = vtx_array[i].vtx.y;
        rlMesh.vertices[i * 3 + 2] = vtx_array[i].vtx.z;
        rlMesh.texcoords[i * 2 + 0] = vtx_array[i].vtx.s;
        rlMesh.texcoords[i * 2 + 1] = 1.0f - vtx_array[i].vtx.t;
        rlMesh.colors[i * 4 + 0] = (unsigned char)((vtx_array[i].vtx.rgba >> 24) & 0xFF);
        rlMesh.colors[i * 4 + 1] = (unsigned char)((vtx_array[i].vtx.rgba >> 16) & 0xFF);
        rlMesh.colors[i * 4 + 2] = (unsigned char)((vtx_array[i].vtx.rgba >> 8) & 0xFF);
        rlMesh.colors[i * 4 + 3] = (unsigned char)(vtx_array[i].vtx.rgba & 0xFF);
        rlMesh.normals[i * 3 + 0] = vtx_array[i].vtx.nx;
        rlMesh.normals[i * 3 + 1] = vtx_array[i].vtx.ny;
        rlMesh.normals[i * 3 + 2] = vtx_array[i].vtx.nz;
    }

    UploadMesh(&rlMesh, false);

    // the model
    mesh->gpu_model = LoadModelFromMesh(rlMesh);

    if (mat != NULL)
    {
        Pc_Gfx_Material_Init(mesh);
    }

    mesh->is_initialized = true;
}

void Platform_SubMesh_Stream(nSubMesh* mesh, int vertexCount)
{
    Mesh* gpu = &mesh->gpu_model.meshes[0];
    const nVtxSkinned* v = (const nVtxSkinned*)mesh->vertices;
    for (int i = 0; i < vertexCount; i++)
    {
        gpu->vertices[i * 3 + 0] = v[i].vtx.x;
        gpu->vertices[i * 3 + 1] = v[i].vtx.y;
        gpu->vertices[i * 3 + 2] = v[i].vtx.z;
        gpu->colors[i * 4 + 0] = (unsigned char)(v[i].vtx.rgba >> 24);
        gpu->colors[i * 4 + 1] = (unsigned char)(v[i].vtx.rgba >> 16);
        gpu->colors[i * 4 + 2] = (unsigned char)(v[i].vtx.rgba >> 8);
        gpu->colors[i * 4 + 3] = (unsigned char)v[i].vtx.rgba;
    }
    UpdateMeshBuffer(*gpu, 0, gpu->vertices, vertexCount * 3 * sizeof(float), 0);
    UpdateMeshBuffer(*gpu, 3, gpu->colors, vertexCount * 4, 0);
    gpu->triangleCount = mesh->index_count / 3;
}

void PC_HUD_DrawQuadUV(nTex* tex, f32 x, f32 y, f32 width, f32 height, f32 u1, f32 v1, f32 u2, f32 v2, u8 r, u8 g, u8 b, u8 a)
{
    float srcX = u1 * tex->width;
    float srcY = v1 * tex->height;
    float srcWidth = (u2 - u1) * tex->width;
    float srcHeight = (v2 - v1) * tex->height;

    Rectangle sourceRec = { srcX, srcY, srcWidth, srcHeight };

    float finalX = x;
    float finalY = y;
    float finalHeight = height;

    if (height < 0)
    {
        finalHeight = -height;
        finalY = y - finalHeight;
    }

    Rectangle destRec = { finalX, finalY, width, finalHeight };
    Vector2 origin = { 0.0f, 0.0f };
    float rotation = 0.0f;
    Color tint = { r, g, b, a };

    TextureFilter filter = (tex->blendMode == TBM_NEAREST) ? TEXTURE_FILTER_POINT : TEXTURE_FILTER_BILINEAR;
    SetTextureFilter(tex->gpu, filter);

    DrawTexturePro(tex->gpu, sourceRec, destRec, origin, rotation, tint);
}

f32 Platform_GetDeltaTime(void)
{
    return GetFrameTime();
}

/* ---------------------------------------------------------------- screen effects (postfx.h)
 * PC: the world is drawn into a render texture the size of the window; the
 * effect's material (shader0, texture 0 = that texture) draws it to the screen. */
#include "postfx.h"
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

static RenderTexture2D sPostRT = { 0 };
static nTex sPostTex;
static RenderTexture2D sPfxRT[POSTFX_LEVELS + 1];
static nTex sPfxTex[POSTFX_LEVELS + 1];

static void Pfx_FitRT(RenderTexture2D* rt, int w, int h)
{
    if (w < 1)
        w = 1;
    if (h < 1)
        h = 1;
    if (rt->id == 0 || rt->texture.width != w || rt->texture.height != h)
    {
        if (rt->id != 0)
        {
            UnloadRenderTexture(*rt);
        }
        *rt = LoadRenderTexture(w, h);
        SetTextureFilter(rt->texture, TEXTURE_FILTER_BILINEAR); // halving = a 2x2 average
    }
}

static nTex* Pfx_AsTex(nTex* t, RenderTexture2D* rt)
{
    memset(t, 0, sizeof(*t));
    t->gpu = rt->texture;
    t->width = (u16)rt->texture.width;
    t->height = (u16)rt->texture.height;
    t->uploaded = 1;
    return t;
}

/* src (a render texture, upside down like all of them) through mat, w x h at 0,0 */
static void Pfx_Draw(nTex* src, nMaterial* mat, float w, float h)
{
    mat->textures[0] = src;
    ComputeMaterial(mat);
    float cutoff = -1.0f;
    SetShaderValue(shader0, GetShaderLocation(shader0, "alphaCutoff"), &cutoff, SHADER_UNIFORM_FLOAT);
    float sw = (float)src->gpu.width;
    float sh = (float)src->gpu.height;
    BeginShaderMode(shader0);
    DrawTexturePro(src->gpu, (Rectangle){ 0, 0, sw, -sh }, (Rectangle){ 0, 0, w, h }, (Vector2){ 0, 0 }, 0.0f, WHITE);
    EndShaderMode();
}

nTex* Platform_Pfx_Level(int level)
{
    return &sPfxTex[level];
}

void Platform_Pfx_Pass(nTex* src, int level, nMaterial* mat)
{
    RenderTexture2D* rt = &sPfxRT[level];
    Pfx_FitRT(rt, sPostRT.texture.width >> level, sPostRT.texture.height >> level);
    Pfx_AsTex(&sPfxTex[level], rt);
    BeginTextureMode(*rt);
    Pfx_Draw(src, mat, (float)rt->texture.width, (float)rt->texture.height);
    EndTextureMode();
}

void Platform_Pfx_AddInto(int level, nTex* src, nMaterial* mat)
{
    RenderTexture2D* rt = &sPfxRT[level];
    if (rt->id == 0)
    {
        return;
    }
    BeginTextureMode(*rt); // what it holds stays
    BeginBlendMode(BLEND_ADDITIVE); // alpha is 1: ONE + ONE
    Pfx_Draw(src, mat, (float)rt->texture.width, (float)rt->texture.height);
    EndBlendMode();
    EndTextureMode();
}

void Platform_Pfx_Screen(nTex* src, nMaterial* mat, bool add)
{
    if (add)
    {
        BeginBlendMode(BLEND_ADDITIVE); // alpha is 1: ONE + ONE
    }
    Pfx_Draw(src, mat, (float)GetScreenWidth(), (float)GetScreenHeight());
    if (add)
    {
        EndBlendMode();
    }
}

static bool sPfxAlways;    // Platform_PostFx_Always: through the texture with no effect too
static bool sPfxThisFrame; // the world went to sPostRT this frame (its depth is there)
static int sOverlayThick = 1;

void Platform_PostFx_Always(bool on)
{
    sPfxAlways = on;
}

void Platform_PostFx_OverlayThickness(int pixels)
{
    sOverlayThick = pixels < 1 ? 1 : (pixels > 4 ? 4 : pixels);
}

bool Platform_PostFx_Begin(void)
{
    sPfxThisFrame = false;
    if (!PostFx_Active() && !sPfxAlways)
    {
        return false;
    }
    Pfx_FitRT(&sPostRT, GetScreenWidth(), GetScreenHeight());
    BeginTextureMode(sPostRT);
    sPfxThisFrame = true;
    return true;
}

void Platform_PostFx_End(void)
{
    EndTextureMode();
    PostFx_Compose(Pfx_AsTex(&sPostTex, &sPostRT));
}

/* Helper lines over the effect (postfx.h): a layer of their own whose depth is
 * the world's (sPostRT's renderbuffer, borrowed), cleared to nothing, then laid
 * over the screen. Premultiplied, so see-through lines mix right. */
static RenderTexture2D sOverlayRT;
static bool sOverlayOn;

static void Overlay_Free(void)
{
    if (sOverlayRT.id == 0)
        return;
    // give the borrowed depth back first: rlUnloadFramebuffer deletes an attached one
    rlFramebufferAttach(sOverlayRT.id, 0, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
    rlUnloadFramebuffer(sOverlayRT.id);
    rlUnloadTexture(sOverlayRT.texture.id);
    memset(&sOverlayRT, 0, sizeof(sOverlayRT));
}

bool Platform_PostFx_OverlayBegin(void)
{
    sOverlayOn = false;
    if (sPostRT.id == 0 || !sPfxThisFrame)
        return false; // the world went straight to the screen: its depth is there, draw straight there
    int w = sPostRT.texture.width, h = sPostRT.texture.height;
    // sPostRT is made again only for a new size: then this layer is too
    if (sOverlayRT.id == 0 || sOverlayRT.texture.width != w || sOverlayRT.texture.height != h ||
        sOverlayRT.depth.id != sPostRT.depth.id)
    {
        Overlay_Free();
        sOverlayRT.id = rlLoadFramebuffer();
        sOverlayRT.texture.id = rlLoadTexture(NULL, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
        sOverlayRT.texture.width = w;
        sOverlayRT.texture.height = h;
        sOverlayRT.texture.mipmaps = 1;
        sOverlayRT.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
        sOverlayRT.depth = sPostRT.depth;
        rlFramebufferAttach(sOverlayRT.id, sOverlayRT.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
        rlFramebufferAttach(sOverlayRT.id, sPostRT.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
        if (!rlFramebufferComplete(sOverlayRT.id))
        {
            Overlay_Free();
            return false;
        }
    }
    BeginTextureMode(sOverlayRT);
    // the colour only: the depth is the world's, kept
    rlClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    // straight alpha in, premultiplied colour and summed coverage out
    rlSetBlendFactorsSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_FUNC_ADD, GL_FUNC_ADD);
    BeginBlendMode(BLEND_CUSTOM_SEPARATE);
    sOverlayOn = true;
    return true;
}

/* thicker lines: each pixel the strongest of the size x size pixels around it
 * (OpenGL core has no wide lines; this widens every helper at once) */
static const char* kThickFs =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "uniform sampler2D texture0;\n"
    "uniform vec2 texel;\n"
    "uniform int size;\n"
    "out vec4 finalColor;\n"
    "void main()\n"
    "{\n"
    "    vec4 m = vec4(0.0);\n"
    "    float o = float(size - 1) * 0.5;\n"
    "    for (int y = 0; y < 4; y++)\n"
    "        for (int x = 0; x < 4; x++)\n"
    "            if (x < size && y < size)\n"
    "                m = max(m, texture(texture0, fragTexCoord + (vec2(float(x), float(y)) - o) * texel));\n"
    "    finalColor = m;\n"
    "}\n";
static Shader sThickShader;
static bool sThickTried;

void Platform_PostFx_OverlayEnd(void)
{
    if (!sOverlayOn)
        return;
    sOverlayOn = false;
    EndBlendMode();
    EndTextureMode();
    float w = (float)sOverlayRT.texture.width, h = (float)sOverlayRT.texture.height;

    bool thick = false;
    if (sOverlayThick > 1)
    {
        if (!sThickTried)
        {
            sThickTried = true;
            sThickShader = LoadShaderFromMemory(NULL, kThickFs);
        }
        if (IsShaderValid(sThickShader))
        {
            float texel[2] = { 1.0f / w, 1.0f / h };
            SetShaderValue(sThickShader, GetShaderLocation(sThickShader, "texel"), texel, SHADER_UNIFORM_VEC2);
            SetShaderValue(sThickShader, GetShaderLocation(sThickShader, "size"), &sOverlayThick, SHADER_UNIFORM_INT);
            BeginShaderMode(sThickShader);
            thick = true;
        }
    }
    BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
    DrawTexturePro(sOverlayRT.texture, (Rectangle){ 0, 0, w, -h },
                   (Rectangle){ 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() }, (Vector2){ 0, 0 }, 0.0f, WHITE);
    EndBlendMode();
    if (thick)
        EndShaderMode();
}

/* hud.h: a filled quad on the screen, in the HUD's pass (raylib wants the other turn) */
void Platform_Quad2D(const f32 x[4], const f32 y[4], u8 r, u8 g, u8 b, u8 a)
{
    Color color = { r, g, b, a };
    DrawTriangle((Vector2){ x[0], y[0] }, (Vector2){ x[2], y[2] }, (Vector2){ x[1], y[1] }, color);
    DrawTriangle((Vector2){ x[0], y[0] }, (Vector2){ x[3], y[3] }, (Vector2){ x[2], y[2] }, color);
}

/* debug_draw.h: one line on the screen, in the HUD's pass */
void Platform_DebugLine2D(f32 x0, f32 y0, f32 x1, f32 y1, f32 thick, u8 r, u8 g, u8 b, u8 a)
{
    DrawLineEx((Vector2){ x0, y0 }, (Vector2){ x1, y1 }, thick, (Color){ r, g, b, a });
}
