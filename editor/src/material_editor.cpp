#include <vector>
#include "editor_cam.hpp"
#include <algorithm>
#include "editor_material.hpp"

#include "imgui.h"
#include "rlImGui.h"
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>

#include <cmath>

#include <cstdio>
#include <cstring>
#include <cctype>
#include <string>

#define this _this
extern "C"
{
#include "nmat.h"
#include <nfd.h>
#include "object.h"
#include "scene.h"

    extern u8 gPcPreviewWii;
    extern Shader gPcWiiShader;
}
#undef this

#include "editor_inspector.hpp"
#include "editor_light.hpp"
#include "editor_layout.hpp"

/* ========================================================================= */
/* Enum tables                                                               */
/* ========================================================================= */

struct EnumItem
{
    int value;
    const char* name;  // in the combo
    const char* shortName; // in formulas
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

// A named bool so MenuItem(label, nullptr, x, enabled) does not clash with the bool* overload.
static const bool kNotSelected = false;

// ---- 3DS (citro3d) ----

static const EnumItem k3dsSources[] = {
    { 0x00, "PRIMARY_COLOR (vertex color)", "VTX" },
    { 0x01, "FRAGMENT_PRIMARY_COLOR (light)", "LIGHT" },
    { 0x02, "FRAGMENT_SECONDARY_COLOR (specular)", "SPEC" },
    { 0x03, "TEXTURE0", "TEX0" },
    { 0x04, "TEXTURE1", "TEX1" },
    { 0x05, "TEXTURE2", "TEX2" },
    { 0x0D, "PREVIOUS_BUFFER", "BUF" },
    { 0x0E, "CONSTANT", "CONST" },
    { 0x0F, "PREVIOUS", "PREV" },
};

static const EnumItem k3dsRgbOperands[] = {
    { 0x00, "SRC_COLOR", "" },
    { 0x01, "ONE_MINUS_SRC_COLOR", "1-" },
    { 0x02, "SRC_ALPHA", ".a" },
    { 0x03, "ONE_MINUS_SRC_ALPHA", "1-.a" },
    { 0x04, "SRC_R", ".r" },
    { 0x05, "ONE_MINUS_SRC_R", "1-.r" },
    { 0x08, "SRC_G", ".g" },
    { 0x09, "ONE_MINUS_SRC_G", "1-.g" },
    { 0x0C, "SRC_B", ".b" },
    { 0x0D, "ONE_MINUS_SRC_B", "1-.b" },
};

static const EnumItem k3dsAlphaOperands[] = {
    { 0x00, "SRC_ALPHA", ".a" },
    { 0x01, "ONE_MINUS_SRC_ALPHA", "1-.a" },
    { 0x02, "SRC_R", ".r" },
    { 0x03, "ONE_MINUS_SRC_R", "1-.r" },
    { 0x04, "SRC_G", ".g" },
    { 0x05, "ONE_MINUS_SRC_G", "1-.g" },
    { 0x06, "SRC_B", ".b" },
    { 0x07, "ONE_MINUS_SRC_B", "1-.b" },
};

static const EnumItem k3dsFuncs[] = {
    { 0x00, "REPLACE        A", "A" },
    { 0x01, "MODULATE       A * B", "A * B" },
    { 0x02, "ADD            A + B", "A + B" },
    { 0x03, "ADD_SIGNED     A + B - 0.5", "A + B - 0.5" },
    { 0x04, "INTERPOLATE    A*C + B*(1-C)", "A*C + B*(1-C)" },
    { 0x05, "SUBTRACT       A - B", "A - B" },
    { 0x06, "DOT3_RGB", "dot3(A, B)" },
    { 0x07, "DOT3_RGBA", "dot3(A, B)" },
    { 0x08, "MULTIPLY_ADD   A * B + C", "A * B + C" },
    { 0x09, "ADD_MULTIPLY   (A + B) * C", "(A + B) * C" },
};

static const EnumItem k3dsScales[] = {
    { 0, "x1", "" },
    { 1, "x2", " * 2" },
    { 2, "x4", " * 4" },
};

// ---- Wii (GX) ----

static const EnumItem kWiiColorIn[] = {
    { NWII_CC_CPREV, "CPREV", "PREV.rgb" },
    { NWII_CC_APREV, "APREV", "PREV.a" },
    { NWII_CC_C0, "C0", "C0" },
    { NWII_CC_A0, "A0", "A0" },
    { NWII_CC_C1, "C1", "C1" },
    { NWII_CC_A1, "A1", "A1" },
    { NWII_CC_C2, "C2", "C2" },
    { NWII_CC_A2, "A2", "A2" },
    { NWII_CC_TEXC, "TEXC (texture color)", "TEX.rgb" },
    { NWII_CC_TEXA, "TEXA (texture alpha)", "TEX.a" },
    { NWII_CC_RASC, "RASC (raster color)", "RAS.rgb" },
    { NWII_CC_RASA, "RASA (raster alpha)", "RAS.a" },
    { NWII_CC_ONE, "ONE", "1" },
    { NWII_CC_HALF, "HALF", "0.5" },
    { NWII_CC_KONST, "KONST", "K" },
    { NWII_CC_ZERO, "ZERO", "0" },
};

static const EnumItem kWiiAlphaIn[] = {
    { NWII_CA_APREV, "APREV", "PREV.a" },
    { NWII_CA_A0, "A0", "A0" },
    { NWII_CA_A1, "A1", "A1" },
    { NWII_CA_A2, "A2", "A2" },
    { NWII_CA_TEXA, "TEXA (texture alpha)", "TEX.a" },
    { NWII_CA_RASA, "RASA (raster alpha)", "RAS.a" },
    { NWII_CA_KONST, "KONST", "K" },
    { NWII_CA_ZERO, "ZERO", "0" },
};

static const EnumItem kWiiColorOps[] = {
    { NWII_TEV_ADD, "ADD     d + lerp(a, b, c)", "+" },
    { NWII_TEV_SUB, "SUB     d - lerp(a, b, c)", "-" },
    { NWII_TEV_COMP_R8_GT, "COMP_R8_GT", "R8 >" },
    { NWII_TEV_COMP_R8_EQ, "COMP_R8_EQ", "R8 ==" },
    { NWII_TEV_COMP_GR16_GT, "COMP_GR16_GT", "GR16 >" },
    { NWII_TEV_COMP_GR16_EQ, "COMP_GR16_EQ", "GR16 ==" },
    { NWII_TEV_COMP_BGR24_GT, "COMP_BGR24_GT", "BGR24 >" },
    { NWII_TEV_COMP_BGR24_EQ, "COMP_BGR24_EQ", "BGR24 ==" },
    { NWII_TEV_COMP_RGB8_GT, "COMP_RGB8_GT", "RGB8 >" },
    { NWII_TEV_COMP_RGB8_EQ, "COMP_RGB8_EQ", "RGB8 ==" },
};

static const EnumItem kWiiAlphaOps[] = {
    { NWII_TEV_ADD, "ADD     d + lerp(a, b, c)", "+" },
    { NWII_TEV_SUB, "SUB     d - lerp(a, b, c)", "-" },
    { NWII_TEV_COMP_R8_GT, "COMP_R8_GT", "R8 >" },
    { NWII_TEV_COMP_R8_EQ, "COMP_R8_EQ", "R8 ==" },
    { NWII_TEV_COMP_GR16_GT, "COMP_GR16_GT", "GR16 >" },
    { NWII_TEV_COMP_GR16_EQ, "COMP_GR16_EQ", "GR16 ==" },
    { NWII_TEV_COMP_BGR24_GT, "COMP_BGR24_GT", "BGR24 >" },
    { NWII_TEV_COMP_BGR24_EQ, "COMP_BGR24_EQ", "BGR24 ==" },
    { NWII_TEV_COMP_RGB8_GT, "COMP_A8_GT", "A8 >" },
    { NWII_TEV_COMP_RGB8_EQ, "COMP_A8_EQ", "A8 ==" },
};

static const EnumItem kWiiBias[] = {
    { NWII_TB_ZERO, "ZERO", "" },
    { NWII_TB_ADDHALF, "ADDHALF  +0.5", " + 0.5" },
    { NWII_TB_SUBHALF, "SUBHALF  -0.5", " - 0.5" },
};

static const EnumItem kWiiScale[] = {
    { NWII_CS_SCALE_1, "SCALE_1", "" },
    { NWII_CS_SCALE_2, "SCALE_2", " * 2" },
    { NWII_CS_SCALE_4, "SCALE_4", " * 4" },
    { NWII_CS_DIVIDE_2, "DIVIDE_2", " / 2" },
};

static const EnumItem kWiiDest[] = {
    { NWII_TEVPREV, "PREV", "PREV" },
    { NWII_TEVREG0, "REG0 (C0/A0)", "C0" },
    { NWII_TEVREG1, "REG1 (C1/A1)", "C1" },
    { NWII_TEVREG2, "REG2 (C2/A2)", "C2" },
};

static const EnumItem kWiiTexCoord[] = {
    { 0, "TEXCOORD0 (transform 0)", "" },
    { 1, "TEXCOORD1 (transform 1)", "" },
    { 2, "TEXCOORD2 (transform 2)", "" },
    { NWII_TEXCOORD_NULL, "TEXCOORDNULL", "" },
};

static const EnumItem kWiiTexMap[] = {
    { 0, "TEXMAP0 (texture 0)", "" },
    { 1, "TEXMAP1 (texture 1)", "" },
    { 2, "TEXMAP2 (texture 2)", "" },
    { NWII_TEXMAP_NULL, "TEXMAP_NULL", "" },
};

static const EnumItem kWiiTexSwap[] = {
    { NWII_TEXSWAP_RGBA, "Alpha (normal)", "TEXA is the texture's alpha." },
    { NWII_TEXSWAP_A_RED, "Red", "TEXA reads the red channel: a texture with no alpha (black background) is transparent where it is black. TEXC is unchanged." },
    { NWII_TEXSWAP_A_GREEN, "Green", "TEXA reads the green channel. TEXC is unchanged." },
    { NWII_TEXSWAP_A_BLUE, "Blue", "TEXA reads the blue channel. TEXC is unchanged." },
};

static const EnumItem kWiiChannel[] = {
    { NWII_CHAN_VERTEX, "COLOR0A0 (vertex color)", "" },
    { NWII_CHAN_LIGHT, "COLOR1A1 (lighting)", "" },
    { NWII_CHAN_NULL, "COLORNULL", "" },
};

static const EnumItem kWiiKColorSel[] = {
    { 0x00, "1", "" },
    { 0x01, "7/8", "" },
    { 0x02, "3/4", "" },
    { 0x03, "5/8", "" },
    { 0x04, "1/2", "" },
    { 0x05, "3/8", "" },
    { 0x06, "1/4", "" },
    { 0x07, "1/8", "" },
    { 0x0C, "K0", "" },
    { 0x0D, "K1", "" },
    { 0x0E, "K2", "" },
    { 0x0F, "K3", "" },
    { 0x10, "K0_R", "" },
    { 0x11, "K1_R", "" },
    { 0x12, "K2_R", "" },
    { 0x13, "K3_R", "" },
    { 0x14, "K0_G", "" },
    { 0x15, "K1_G", "" },
    { 0x16, "K2_G", "" },
    { 0x17, "K3_G", "" },
    { 0x18, "K0_B", "" },
    { 0x19, "K1_B", "" },
    { 0x1A, "K2_B", "" },
    { 0x1B, "K3_B", "" },
    { 0x1C, "K0_A", "" },
    { 0x1D, "K1_A", "" },
    { 0x1E, "K2_A", "" },
    { 0x1F, "K3_A", "" },
};

static const EnumItem kWiiKAlphaSel[] = {
    { 0x00, "1", "" },
    { 0x01, "7/8", "" },
    { 0x02, "3/4", "" },
    { 0x03, "5/8", "" },
    { 0x04, "1/2", "" },
    { 0x05, "3/8", "" },
    { 0x06, "1/4", "" },
    { 0x07, "1/8", "" },
    { 0x10, "K0_R", "" },
    { 0x11, "K1_R", "" },
    { 0x12, "K2_R", "" },
    { 0x13, "K3_R", "" },
    { 0x14, "K0_G", "" },
    { 0x15, "K1_G", "" },
    { 0x16, "K2_G", "" },
    { 0x17, "K3_G", "" },
    { 0x18, "K0_B", "" },
    { 0x19, "K1_B", "" },
    { 0x1A, "K2_B", "" },
    { 0x1B, "K3_B", "" },
    { 0x1C, "K0_A", "" },
    { 0x1D, "K1_A", "" },
    { 0x1E, "K2_A", "" },
    { 0x1F, "K3_A", "" },
};

static const char* kBlendModes[] = { "Opaque", "Transparent", "Cutout" };

/* ========================================================================= */
/* State                                                                     */
/* ========================================================================= */

enum MatSource
{
    MATSRC_OBJECT = 0,
    MATSRC_MAP = 1,
};

static bool sOpen = false;    // the Material tab of the right panel is showing (last frame)
static bool sPanelDrawn = false; // ... drawn this frame (MaterialEditor_DrawPanel)
static int sTabRequest = 0;   // 1: show the Material tab, -1: leave it (from the menu / "Edit materials")
static int sSource = MATSRC_OBJECT;
static int sObjectId = -1;
static int sNmb = -1;
static int sMat = -1; // index in the nmb's material table

static bool sDirtyObject[OBJECT_ID_MAX + 1]; // + 1: a game with no objects yet
static bool sDirtyMap = false;

static char sStatus[512] = "";
static bool sStatusError = false;
static char sConvertWarnings[4096] = "";

static bool sHas3dsClipboard = false;
static nTevStage s3dsClipboard;
static bool sHasWiiClipboard = false;
static nWiiTevStage sWiiClipboard;

static void SetStatus(bool error, const char* fmt, const char* arg)
{
    snprintf(sStatus, sizeof(sStatus), fmt, arg);
    sStatusError = error;
}

/* ========================================================================= */
/* Helpers                                                                   */
/* ========================================================================= */

static const EnumItem* FindItem(const EnumItem* items, int count, int value)
{
    for (int i = 0; i < count; i++)
    {
        if (items[i].value == value)
        {
            return &items[i];
        }
    }
    return nullptr;
}

static const char* ShortName(const EnumItem* items, int count, int value)
{
    const EnumItem* it = FindItem(items, count, value);
    return it ? it->shortName : "?";
}

static bool EnumCombo(const char* label, u8* value, const EnumItem* items, int count)
{
    const EnumItem* cur = FindItem(items, count, *value);
    char preview[64];
    if (cur)
    {
        snprintf(preview, sizeof(preview), "%s", cur->name);
    }
    else
    {
        snprintf(preview, sizeof(preview), "? (0x%02X)", *value);
    }

    bool changed = false;
    if (ImGui::BeginCombo(label, preview))
    {
        for (int i = 0; i < count; i++)
        {
            bool selected = cur == &items[i];
            if (ImGui::Selectable(items[i].name, selected))
            {
                *value = (u8)items[i].value;
                changed = true;
            }
            if (selected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

static bool ColorEditU8(const char* label, nColor* c)
{
    float f[4] = { c->r / 255.0f, c->g / 255.0f, c->b / 255.0f, c->a / 255.0f };
    if (ImGui::ColorEdit4(label, f, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
    {
        c->r = (u8)(f[0] * 255.0f + 0.5f);
        c->g = (u8)(f[1] * 255.0f + 0.5f);
        c->b = (u8)(f[2] * 255.0f + 0.5f);
        c->a = (u8)(f[3] * 255.0f + 0.5f);
        return true;
    }
    return false;
}

/* One Wii register: its color, and which 3DS stage's actor color replaces it. */
static bool WiiRegisterRow(const nMaterial* mat, const char* label, nColor* color, u8* link)
{
    static const char* kLinkNames[] = { "No actor", "Actor: stage 0", "Actor: stage 1", "Actor: stage 2",
                                        "Actor: stage 3", "Actor: stage 4", "Actor: stage 5" };
    bool changed = false;

    ImGui::PushID(label);
    ImGui::SetNextItemWidth(ImGui::CalcItemWidth() - 140.0f);
    changed |= ColorEditU8(label, color);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(130.0f);
    int cur = (*link <= NMAT_3DS_MAX_STAGES) ? *link : 0;
    if (ImGui::Combo("##link", &cur, kLinkNames, IM_ARRAYSIZE(kLinkNames)))
    {
        *link = (u8)cur;
        changed = true;
    }

    if (*link != NWII_LINK_NONE)
    {
        int stage = *link - 1;
        const char* problem = nullptr;
        if (stage >= mat->tevStages)
            problem = "This 3DS stage does not exist, so actors never reach this register.";
        else if (!mat->stages[stage].overrideConstant)
            problem = "'Actor can override the constant' is off for this 3DS stage, so actors never reach this register.";

        if (problem)
        {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "(!)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", problem);
        }
    }
    ImGui::PopID();
    return changed;
}

static void WarnText(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.25f, 1.0f));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

/* A little extra space between groups of fields (src / op / func). */
static void GroupGap()
{
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
}

static void HelpMarker(const char* text)
{
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered())
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

static void Default3dsStage(nTevStage* t)
{
    memset(t, 0, sizeof(*t));
    t->srcA = t->srcB = t->srcC = 0x0F; // PREVIOUS
    t->srcA_alpha = t->srcB_alpha = t->srcC_alpha = 0x0F;
    t->func = t->func_alpha = 0x00; // REPLACE
    t->constant = (nColor){ 255, 255, 255, 255 };
}

/* ========================================================================= */
/* Current asset                                                             */
/* ========================================================================= */

struct AssetRef
{
    Nmb** nmbs;
    int count;
    bool* dirty;
    std::string nmatPath; // full path for saving
    std::string label;
};

static bool GetAsset(Inspector* inspector, AssetRef* out)
{
    if (sSource == MATSRC_OBJECT)
    {
        if (sObjectId < 0 || sObjectId >= OBJECT_ID_MAX)
        {
            return false;
        }

        nObject* obj = Object_set((s16)sObjectId);
        if (!obj || !obj->nmb)
        {
            return false;
        }

        char rel[256];
        NMat_PathFor(gObjectTable[sObjectId].filepath, rel, sizeof(rel));

        out->nmbs = obj->nmb;
        out->count = obj->nmbCount;
        out->dirty = &sDirtyObject[sObjectId];
        out->nmatPath = Engine_GetAssetPath(rel);
        out->label = gObjectTable[sObjectId].name;
        return true;
    }

    nMap* map = inspector->currentMap;
    if (!map || !map->roomNmb || map->roomCount == 0)
    {
        return false;
    }

    char path[1024];
    NMat_PathFor(inspector->mapPath, path, sizeof(path));

    out->nmbs = map->roomNmb;
    out->count = map->roomCount;
    out->dirty = &sDirtyMap;
    out->nmatPath = path;
    out->label = GetFileName(inspector->mapPath);
    return true;
}

static nMaterialSlot* GetSelectedSlot(const AssetRef& a)
{
    if (sNmb < 0 || sNmb >= a.count || !a.nmbs[sNmb])
    {
        return nullptr;
    }

    Nmb* nmb = a.nmbs[sNmb];
    if (sMat < 0 || sMat >= nmb->materialCount)
    {
        return nullptr;
    }
    return &nmb->materials[sMat];
}

/* A submesh uses the selected material. */
static bool SubSelected(int n, const nSubMesh* sub)
{
    return n == sNmb && sub->material_id == sMat;
}

static void SelectSub(int n, const nSubMesh* sub)
{
    sNmb = n;
    sMat = sub->material_id;
    sConvertWarnings[0] = '\0';
}

static void ClearSelection()
{
    sNmb = sMat = -1;
    sConvertWarnings[0] = '\0';
}

/* ========================================================================= */
/* Public                                                                    */
/* ========================================================================= */

void MaterialEditor_Init(void)
{
    gPcWiiShader = LoadShader("shaders/nengine_material.vs", "shaders/nengine_wii_tev.fs");

    if (gPcWiiShader.id == 0)
    {
        TraceLog(LOG_WARNING, "Material Editor: could not load shaders/nengine_wii_tev.fs, no Wii preview");
    }
}

void MaterialEditor_Toggle(void)
{
    sTabRequest = sOpen ? -1 : 1;
}

bool MaterialEditor_IsOpen(void)
{
    return sOpen;
}

void MaterialEditor_OpenObject(int objectId)
{
    if (objectId < 0 || objectId >= OBJECT_ID_MAX)
    {
        return;
    }

    Object_Load((s16)objectId);

    sTabRequest = 1;
    sSource = MATSRC_OBJECT;
    if (sObjectId != objectId)
    {
        sObjectId = objectId;
        ClearSelection();
    }
}

void MaterialEditor_SetLights(Inspector* inspector)
{
    if (gPcWiiShader.id > 0)
    {
        Engine_UploadLights(gPcWiiShader, inspector->lightInfo, inspector);
    }
}

/* ========================================================================= */
/* Common section                                                            */
/* ========================================================================= */

/* Every texture in the current object / scene (the Blender textures, once each). */
struct TexChoice
{
    nTex* tex;
    const char* material;
    int slot;
};

static void CollectTextures(const AssetRef& a, std::vector<TexChoice>* out)
{
    out->clear();
    for (int n = 0; n < a.count; n++)
    {
        for (int i = 0; a.nmbs[n] && i < a.nmbs[n]->materialCount; i++)
        {
            const nMaterialSlot* slot = &a.nmbs[n]->materials[i];
            for (int t = 0; t < 3; t++)
            {
                nTex* tex = slot->blenderMat.textures[t];
                if (!tex)
                    continue;
                bool seen = false;
                for (const TexChoice& c : *out)
                    seen |= (c.tex == tex);
                if (!seen)
                    out->push_back({ tex, slot->name, t });
            }
        }
    }
}

static bool DrawTexturePicker(const AssetRef& a, nMaterialSlot* sub, int slot)
{
    bool changed = false;
    if (!ImGui::BeginPopup("texPicker"))
        return false;

    nMaterial* mat = &sub->mat;
    nTex* blender = sub->blenderMat.textures[slot];

    ImGui::Text("Texture %d", slot);
    ImGui::Separator();
    if (ImGui::Selectable("Blender texture", mat->textures[slot] == blender))
    {
        mat->textures[slot] = blender;
        changed = true;
    }
    if (ImGui::Selectable("Empty", mat->textures[slot] == NULL))
    {
        mat->textures[slot] = NULL;
        changed = true;
    }
    ImGui::Separator();

    static std::vector<TexChoice> choices;
    CollectTextures(a, &choices);
    if (choices.empty())
        ImGui::TextDisabled("No textures in this %s.", sSource == MATSRC_OBJECT ? "object" : "scene");

    const float cell = 64.0f;
    int perRow = (int)(420.0f / (cell + ImGui::GetStyle().ItemSpacing.x));
    if (perRow < 1)
        perRow = 1;

    int rows = ((int)choices.size() + perRow - 1) / perRow;
    float rowH = cell + ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetStyle().ItemSpacing.y;
    float gridH = rows * rowH + ImGui::GetStyle().WindowPadding.y;
    ImGui::BeginChild("##texgrid", ImVec2(440, gridH < 330.0f ? gridH : 330.0f));
    for (size_t i = 0; i < choices.size(); i++)
    {
        const TexChoice& c = choices[i];
        ImGui::PushID((int)i);
        bool current = (mat->textures[slot] == c.tex);
        if (current)
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (rlImGuiImageButtonSize("##t", &c.tex->gpu, Vector2{ cell, cell }))
        {
            mat->textures[slot] = c.tex;
            changed = true;
            ImGui::CloseCurrentPopup();
        }
        if (current)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s / tex %d\n%dx%d, wrap %s/%s", c.material, c.slot,
                              c.tex->width, c.tex->height, c.tex->repeatX ? "repeat" : "clamp",
                              c.tex->repeatY ? "repeat" : "clamp");
        ImGui::PopID();
        if ((int)(i + 1) % perRow != 0 && i + 1 < choices.size())
            ImGui::SameLine();
    }
    ImGui::EndChild();
    ImGui::EndPopup();

    if (changed)
        mat->nmatFlags |= NMAT_FLAG_TEX;
    return changed;
}

/* ------------------------------------------------------------------------- */
/* Extra textures (stored in the .nmat, handed to segments by the game)      */
/* ------------------------------------------------------------------------- */

// Removed extra textures are freed a frame later: ImGui may still draw them this frame.
static std::vector<nTex*> sDeadExtras;

static void FreeDeadExtras()
{
    for (nTex* t : sDeadExtras)
        Object_FreeTexture(t);
    sDeadExtras.clear();
}

static bool IsPow2(int v)
{
    return v > 0 && (v & (v - 1)) == 0;
}

/* A PNG as an nTex in the .nmb's layout (RGBA8, bottom row first, like Blender
 * writes it). NULL with a message in `err` if it cannot be used on 3DS/Wii. */
static nTex* ExtraFromImage(const char* path, const nMaterial* mat, std::string* err)
{
    Image img = LoadImage(path);
    if (!img.data)
    {
        *err = std::string("could not read ") + path;
        return nullptr;
    }
    if (!IsPow2(img.width) || !IsPow2(img.height) || img.width < 8 || img.height < 8 ||
        img.width > 1024 || img.height > 1024)
    {
        char msg[200];
        snprintf(msg, sizeof(msg), "%dx%d: must be a power of two from 8 to 1024 (3DS/Wii)", img.width, img.height);
        *err = msg;
        UnloadImage(img);
        return nullptr;
    }
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    ImageFlipVertical(&img);

    size_t size = (size_t)img.width * (size_t)img.height * 4;
    nTex* tex = (nTex*)malloc(sizeof(nTex));
    unsigned char* pixels = (unsigned char*)malloc(size);
    if (!tex || !pixels)
    {
        free(tex);
        free(pixels);
        UnloadImage(img);
        *err = "out of memory";
        return nullptr;
    }
    memcpy(pixels, img.data, size);
    UnloadImage(img);

    memset(tex, 0, sizeof(*tex));
    tex->data = pixels;
    tex->width = (u16)img.width;
    tex->height = (u16)img.height;
    // the same wrap and filter as the material's own first texture
    const nTex* own = mat->textures[0];
    tex->repeatX = own ? own->repeatX : 0;
    tex->repeatY = own ? own->repeatY : 0;
    tex->blendMode = own ? own->blendMode : 1;
    Platform_Tex_EnsureUploaded(tex);
    return tex;
}

static bool DrawExtraTextures(nMaterialSlot* sub)
{
    bool changed = false;
    FreeDeadExtras();

    ImGui::SeparatorText("Extra textures");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Textures that no mesh draws by itself: eyes open / half / closed, mouths,\n"
                          "water frames. They are saved in the .nmat. Set a texture's Source above to a\n"
                          "segment, and the game picks one by its number:\n"
                          "  Init:   this->m = Object_FindMaterial(OBJECT_X, \"%s\");  (Scene_FindMaterial)\n"
                          "  Draw:   Gfx_SetSegment(8, Material_GetExtra(this->m, 1));  (Scene_SetSegment)\n"
                          "NULL puts the material's own texture back.",
                          sub->codeName[0] ? sub->codeName : sub->name);

    std::vector<nTex*> list(sub->extraTex, sub->extraTex + sub->extraCount);
    int moveFrom = -1, moveTo = -1, removeAt = -1;

    for (int i = 0; i < (int)list.size(); i++)
    {
        nTex* tex = list[i];
        ImGui::PushID(1000 + i);
        if (tex->gpu.id > 0)
            rlImGuiImageSize(&tex->gpu, 40, 40);
        else
            ImGui::Dummy(ImVec2(40, 40));
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("%d   %dx%d", i, tex->width, tex->height);
        ImGui::BeginDisabled(i == 0);
        if (ImGui::SmallButton("Up"))
        {
            moveFrom = i;
            moveTo = i - 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == (int)list.size());
        if (ImGui::SmallButton("Down"))
        {
            moveFrom = i;
            moveTo = i + 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove"))
            removeAt = i;
        ImGui::EndGroup();
        ImGui::PopID();
    }

    static std::string sExtraError;
    ImGui::BeginDisabled(list.size() >= NMAT_MAX_EXTRA);
    if (ImGui::Button("Add PNG..."))
    {
        const nfdpathset_t* set = nullptr;
        nfdfilteritem_t filter = { "Image", "png" };
        sExtraError.clear();
        if (NFD_OpenDialogMultiple(&set, &filter, 1, nullptr) == NFD_OKAY)
        {
            nfdpathsetsize_t n = 0;
            NFD_PathSet_GetCount(set, &n);
            for (nfdpathsetsize_t k = 0; k < n && list.size() < NMAT_MAX_EXTRA; k++)
            {
                nfdchar_t* p = nullptr;
                if (NFD_PathSet_GetPath(set, k, &p) != NFD_OKAY)
                    continue;
                std::string err;
                nTex* tex = ExtraFromImage(p, &sub->mat, &err);
                if (tex)
                {
                    list.push_back(tex);
                    changed = true;
                }
                else
                {
                    sExtraError = err;
                }
                NFD_PathSet_FreePath(p);
            }
            NFD_PathSet_Free(set);
        }
    }
    ImGui::EndDisabled();
    if (list.empty())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("none");
    }
    if (!sExtraError.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "%s", sExtraError.c_str());

    if (moveFrom >= 0)
    {
        std::swap(list[moveFrom], list[moveTo]);
        changed = true;
    }
    if (removeAt >= 0)
    {
        sDeadExtras.push_back(list[removeAt]); // freed next frame, not by Nmb_SetMaterialExtras
        list.erase(list.begin() + removeAt);
        changed = true;
    }
    if (changed)
    {
        // a removed texture is still in the old list: take it out of it first,
        // so Nmb_SetMaterialExtras does not free it while ImGui still draws it
        if (removeAt >= 0)
        {
            for (int i = 0; i < sub->extraCount; i++)
                if (sub->extraTex[i] == sDeadExtras.back())
                    sub->extraTex[i] = list.empty() ? nullptr : list[0];
        }
        Nmb_SetMaterialExtras(sub, list.data(), (int)list.size());
    }
    return changed;
}

/* The name the game's code finds the material by (Object_FindMaterial). Letters,
 * digits and _ only, so it reads the same in C and cannot hide a space. */
static int CodeNameFilter(ImGuiInputTextCallbackData* d)
{
    ImWchar c = d->EventChar;
    return (isalnum((int)c) || c == '_') ? 0 : 1;
}

static bool DrawCodeName(const AssetRef& a, nMaterialSlot* sub)
{
    char buf[NMAT_CODE_NAME_LEN];
    snprintf(buf, sizeof(buf), "%s", sub->codeName);
    ImGui::SetNextItemWidth(180);
    bool changed = ImGui::InputTextWithHint("Code name", "e.g. eyes", buf, sizeof(buf),
                                            ImGuiInputTextFlags_CallbackCharFilter, CodeNameFilter);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The name the game's code finds this material by, so renaming it in\n"
                          "Blender does not break the code. Saved in the .nmat.\n"
                          "  Init:  this->eyes = Object_FindMaterial(OBJECT_X, \"%s\");\n"
                          "  Draw:  Gfx_SetSegment(8, Material_GetExtra(this->eyes, 1));\n"
                          "Scene:   Scene_FindMaterial(\"%s\")\n"
                          "Empty: the Blender name (%s) still works.",
                          buf[0] ? buf : "eyes", buf[0] ? buf : "water", sub->name);
    if (changed)
        snprintf(sub->codeName, sizeof(sub->codeName), "%s", buf);

    // another material of this object / scene that answers to the same name
    if (sub->codeName[0])
    {
        for (int n = 0; n < a.count; n++)
        {
            for (int i = 0; a.nmbs[n] && i < a.nmbs[n]->materialCount; i++)
            {
                const nMaterialSlot* o = &a.nmbs[n]->materials[i];
                if (o != sub && (strcmp(o->codeName, sub->codeName) == 0 || strcmp(o->name, sub->codeName) == 0))
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.3f, 1.0f), "'%s' is also the name of %s: the code finds only one",
                                       sub->codeName, o->name);
                    n = a.count;
                    break;
                }
            }
        }
    }
    return changed;
}

static bool DrawCommon(const AssetRef& a, nMaterialSlot* sub)
{
    nMaterial* mat = &sub->mat;
    bool changed = false;

    int blend = mat->blendMode;
    if (ImGui::Combo("Blend mode", &blend, kBlendModes, COUNT(kBlendModes)))
    {
        mat->blendMode = (u8)blend;
        changed = true;
    }

    // which side of the triangles is hidden
    {
        static const char* kCullModes[] = { "Back (one-sided)", "None (both sides)", "Front (inside)" };
        int cull = mat->cullMode <= MAT_CULL_FRONT ? mat->cullMode : MAT_CULL_BACK;
        if (ImGui::Combo("Hide side", &cull, kCullModes, COUNT(kCullModes)))
        {
            mat->cullMode = (u8)cull;
            changed = true;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Back: only the side the normals point to is drawn (the default, the cheapest).\n"
                              "None: both sides, for leaves, cloth, fences and other thin things.\n"
                              "Front: only the inside, e.g. a dome or room seen from within.\n"
                              "A mirrored model (negative scale) swaps the sides by itself.");
    }

    ImGui::SeparatorText("Textures");

    for (int t = 0; t < 3; t++)
    {
        ImGui::PushID(t);
        nTex* tex = mat->textures[t];

        ImGui::BeginGroup();
        if (tex && tex->gpu.id > 0)
        {
            if (rlImGuiImageButtonSize("##pick", &tex->gpu, Vector2{ 48, 48 }))
                ImGui::OpenPopup("texPicker");
        }
        else if (ImGui::Button("empty##pick", ImVec2(56, 56)))
        {
            ImGui::OpenPopup("texPicker");
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Click to pick any texture in this %s", sSource == MATSRC_OBJECT ? "object" : "scene");
        ImGui::EndGroup();

        changed |= DrawTexturePicker(a, sub, t);

        ImGui::SameLine();
        ImGui::BeginGroup();
        if (tex)
        {
            ImGui::Text("Texture %d: %dx%d%s", t, tex->width, tex->height,
                        tex == sub->blenderMat.textures[t] ? "" : "  (picked)");
        }
        else
        {
            ImGui::TextDisabled("Texture %d: (empty)%s", t, sub->blenderMat.textures[t] ? "  (picked)" : "");
        }

        // Source: the texture itself, or a segment the game fills in while it runs
        {
            int seg = mat->texSegment[t];
            char cur[24];
            if (seg >= GFX_SEGMENT_FIRST && seg < GFX_SEGMENT_FIRST + GFX_SEGMENT_COUNT)
                snprintf(cur, sizeof(cur), "Segment %d", seg);
            else
                snprintf(cur, sizeof(cur), "This texture");
            ImGui::SetNextItemWidth(130);
            if (ImGui::BeginCombo("Source", cur))
            {
                if (ImGui::Selectable("This texture", seg == 0))
                {
                    mat->texSegment[t] = 0;
                    changed = true;
                }
                for (int s = GFX_SEGMENT_FIRST; s < GFX_SEGMENT_FIRST + GFX_SEGMENT_COUNT; s++)
                {
                    char name[24];
                    snprintf(name, sizeof(name), "Segment %d", s);
                    if (ImGui::Selectable(name, seg == s))
                    {
                        mat->texSegment[t] = (u8)s;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Segment: the game picks this slot's texture while it runs\n"
                                  "(eyes, mouths, water). Until it does, the texture here is drawn.\n"
                                  "Pick the textures under Extra textures below, and in the code:\n"
                                  "  actor:  Gfx_SetSegment(8, Material_GetExtra(this->eyes, 1));\n"
                                  "  scene:  Scene_SetSegment(8, Material_GetExtra(water, frame));");
        }

        // Coordinates: the model's UVs, or the way the surface faces the camera
        {
            static const char* kTexGens[] = { "UV", "Sphere (follows the camera)" };
            int gen = mat->texGen[t] == MAT_TEXGEN_SPHERE ? 1 : 0;
            if (ImGui::Combo("Coordinates", &gen, kTexGens, COUNT(kTexGens)))
            {
                mat->texGen[t] = (u8)(gen ? MAT_TEXGEN_SPHERE : MAT_TEXGEN_UV);
                changed = true;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("UV: the model's own UVs.\n"
                                  "Sphere: no UVs. The middle of the texture is where the surface faces\n"
                                  "the camera, the top where it faces up, so the texture stays put while\n"
                                  "the model turns: shine, metal, glass (N64: texture gen).\n"
                                  "Use a picture of a shaded ball that fills the texture.\n"
                                  "Scale works around the middle: under 1 zooms in.");
        }

        TexCoord* tc = &mat->texCoords[t];
        changed |= ImGui::DragFloat2("Scale", &tc->scaleX, 0.01f);
        changed |= ImGui::DragFloat2("Offset", &tc->tileX, 0.01f);
        changed |= ImGui::DragFloat2("Scroll", &tc->scrollX, 0.01f);
        ImGui::EndGroup();
        ImGui::PopID();
    }

    bool extrasChanged = DrawExtraTextures(sub); // not a COMMON edit: the slot keeps them

    if (ImGui::TreeNode("Prim / Env color"))
    {
        ImGui::TextDisabled("Stored in the material, but not used by any renderer yet.");
        changed |= ColorEditU8("Prim", &mat->colPrim);
        changed |= ColorEditU8("Env", &mat->colEnv);
        ImGui::TreePop();
    }

    if (changed)
    {
        mat->nmatFlags |= NMAT_FLAG_COMMON;
    }

    bool texPicked = false;
    for (int t = 0; t < 3; t++)
        texPicked |= (mat->textures[t] != sub->blenderMat.textures[t]);

    if ((mat->nmatFlags & NMAT_FLAG_COMMON) || texPicked)
    {
        if (ImGui::Button("Reset common to Blender"))
        {
            const nMaterial* orig = &sub->blenderMat;
            mat->blendMode = orig->blendMode;
            mat->cullMode = orig->cullMode;
            memcpy(mat->texSegment, orig->texSegment, sizeof(mat->texSegment));
            memcpy(mat->texGen, orig->texGen, sizeof(mat->texGen));
            mat->colPrim = orig->colPrim;
            mat->colEnv = orig->colEnv;
            memcpy(mat->texCoords, orig->texCoords, sizeof(mat->texCoords));
            for (int t = 0; t < 3; t++)
                mat->textures[t] = orig->textures[t];
            mat->nmatFlags &= (u8)~(NMAT_FLAG_COMMON | NMAT_FLAG_TEX);
            changed = true;
        }
    }

    return changed || extrasChanged;
}

/* ========================================================================= */
/* 3DS / PC                                                                  */
/* ========================================================================= */

static bool StageUses3ds(const nTevStage* t, u8 src)
{
    return t->srcA == src || t->srcB == src || t->srcC == src ||
           t->srcA_alpha == src || t->srcB_alpha == src || t->srcC_alpha == src;
}

static std::string Formula3ds(const nTevStage* t, bool alpha)
{
    const EnumItem* ops = alpha ? k3dsAlphaOperands : k3dsRgbOperands;
    int opCount = alpha ? COUNT(k3dsAlphaOperands) : COUNT(k3dsRgbOperands);

    u8 src[3] = { alpha ? t->srcA_alpha : t->srcA, alpha ? t->srcB_alpha : t->srcB, alpha ? t->srcC_alpha : t->srcC };
    u8 mode[3] = { alpha ? t->modeA_alpha : t->modeA, alpha ? t->modeB_alpha : t->modeB, alpha ? t->modeC_alpha : t->modeC };

    std::string names[3];
    for (int i = 0; i < 3; i++)
    {
        const char* op = ShortName(ops, opCount, mode[i]);
        std::string s = ShortName(k3dsSources, COUNT(k3dsSources), src[i]);
        if (strncmp(op, "1-", 2) == 0)
        {
            s = "(1-" + s + std::string(op + 2) + ")";
        }
        else
        {
            s += op;
        }
        names[i] = s;
    }

    std::string f = ShortName(k3dsFuncs, COUNT(k3dsFuncs), alpha ? t->func_alpha : t->func);
    std::string out;
    for (char ch : f)
    {
        if (ch == 'A')
            out += names[0];
        else if (ch == 'B')
            out += names[1];
        else if (ch == 'C')
            out += names[2];
        else
            out += ch;
    }

    out += ShortName(k3dsScales, COUNT(k3dsScales), alpha ? t->scale_alpha : t->scale);
    return out;
}

static bool Draw3dsStage(nMaterial* mat, int i, bool* removeStage, int* moveStage)
{
    nTevStage* t = &mat->stages[i];
    bool changed = false;

    ImGui::PushID(i);

    char header[256];
    snprintf(header, sizeof(header), "Stage %d   rgb = %s   a = %s###stage3ds",
             i, Formula3ds(t, false).c_str(), Formula3ds(t, true).c_str());

    bool open = ImGui::CollapsingHeader(header, ImGuiTreeNodeFlags_DefaultOpen);

    if (ImGui::BeginPopupContextItem())
    {
        if (ImGui::MenuItem("Move up", nullptr, kNotSelected, i > 0))
            *moveStage = -1;
        if (ImGui::MenuItem("Move down", nullptr, kNotSelected, i < mat->tevStages - 1))
            *moveStage = 1;
        if (ImGui::MenuItem("Copy stage"))
        {
            s3dsClipboard = *t;
            sHas3dsClipboard = true;
        }
        if (ImGui::MenuItem("Paste stage", nullptr, kNotSelected, sHas3dsClipboard))
        {
            *t = s3dsClipboard;
            changed = true;
        }
        if (ImGui::MenuItem("Remove stage"))
            *removeStage = true;
        ImGui::EndPopup();
    }

    if (open)
    {
        ImGui::Indent();

        if (ImGui::BeginTable("rgba", 2, ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted("RGB");
            ImGui::PushID("rgb");
            changed |= EnumCombo("Src A", &t->srcA, k3dsSources, COUNT(k3dsSources));
            changed |= EnumCombo("Src B", &t->srcB, k3dsSources, COUNT(k3dsSources));
            changed |= EnumCombo("Src C", &t->srcC, k3dsSources, COUNT(k3dsSources));
            GroupGap();
            changed |= EnumCombo("Op A", &t->modeA, k3dsRgbOperands, COUNT(k3dsRgbOperands));
            changed |= EnumCombo("Op B", &t->modeB, k3dsRgbOperands, COUNT(k3dsRgbOperands));
            changed |= EnumCombo("Op C", &t->modeC, k3dsRgbOperands, COUNT(k3dsRgbOperands));
            GroupGap();
            changed |= EnumCombo("Func", &t->func, k3dsFuncs, COUNT(k3dsFuncs));
            changed |= EnumCombo("Scale", &t->scale, k3dsScales, COUNT(k3dsScales));
            ImGui::PopID();

            ImGui::TableNextColumn();
            ImGui::TextUnformatted("Alpha");
            ImGui::PushID("alpha");
            changed |= EnumCombo("Src A", &t->srcA_alpha, k3dsSources, COUNT(k3dsSources));
            changed |= EnumCombo("Src B", &t->srcB_alpha, k3dsSources, COUNT(k3dsSources));
            changed |= EnumCombo("Src C", &t->srcC_alpha, k3dsSources, COUNT(k3dsSources));
            GroupGap();
            changed |= EnumCombo("Op A", &t->modeA_alpha, k3dsAlphaOperands, COUNT(k3dsAlphaOperands));
            changed |= EnumCombo("Op B", &t->modeB_alpha, k3dsAlphaOperands, COUNT(k3dsAlphaOperands));
            changed |= EnumCombo("Op C", &t->modeC_alpha, k3dsAlphaOperands, COUNT(k3dsAlphaOperands));
            GroupGap();
            changed |= EnumCombo("Func", &t->func_alpha, k3dsFuncs, COUNT(k3dsFuncs));
            changed |= EnumCombo("Scale", &t->scale_alpha, k3dsScales, COUNT(k3dsScales));
            ImGui::PopID();

            ImGui::EndTable();
        }

        changed |= ColorEditU8("Constant", &t->constant);

        bool ov = t->overrideConstant != 0;
        if (ImGui::Checkbox("Actor can override the constant", &ov))
        {
            t->overrideConstant = ov ? 1 : 0;
            changed = true;
        }
        HelpMarker("The constant above is always shown. When an actor calls Object_ReplaceTevStageColor(stage, color), that color is used instead (also K<stage> on Wii).");

        ImGui::BeginDisabled(i >= 4);
        bool bufRgb = (t->saveToBuffer & NMAT_BUF_RGB) != 0;
        bool bufA = (t->saveToBuffer & NMAT_BUF_ALPHA) != 0;
        if (ImGui::Checkbox("Write RGB to buffer", &bufRgb))
        {
            t->saveToBuffer = (u8)((t->saveToBuffer & ~NMAT_BUF_RGB) | (bufRgb ? NMAT_BUF_RGB : 0));
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Write alpha to buffer", &bufA))
        {
            t->saveToBuffer = (u8)((t->saveToBuffer & ~NMAT_BUF_ALPHA) | (bufA ? NMAT_BUF_ALPHA : 0));
            changed = true;
        }
        ImGui::EndDisabled();
        HelpMarker("The output of this stage goes to the combiner buffer (stages 0-3 only). PREVIOUS_BUFFER reads it from stage i+2 onwards.");

        // Validation
        for (int tx = 0; tx < 3; tx++)
        {
            if (StageUses3ds(t, (u8)(0x03 + tx)) && mat->textures[tx] == NULL)
            {
                char w[96];
                snprintf(w, sizeof(w), "TEXTURE%d is used, but the material has no texture %d.", tx, tx);
                WarnText(w);
            }
        }

        if (StageUses3ds(t, 0x0D))
        {
            bool written = false;
            for (int j = 0; j <= i - 2 && j < 4; j++)
            {
                written |= mat->stages[j].saveToBuffer != 0;
            }
            if (!written)
            {
                WarnText("PREVIOUS_BUFFER is read, but no stage <= i-2 writes to the buffer (the buffer color is used).");
            }
        }

        ImGui::Unindent();
    }

    ImGui::PopID();
    return changed;
}

static bool Draw3ds(nMaterialSlot* sub)
{
    nMaterial* mat = &sub->mat;
    bool changed = false;

    ImGui::TextDisabled("citro3d combiner (PICA200). PC uses the same setup.");
    ImGui::Text("Stages: %d / %d", mat->tevStages, NMAT_3DS_MAX_STAGES);
    ImGui::SameLine();

    ImGui::BeginDisabled(mat->tevStages >= NMAT_3DS_MAX_STAGES);
    if (ImGui::Button("+ Stage"))
    {
        Default3dsStage(&mat->stages[mat->tevStages]);
        mat->tevStages++;
        changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("(right-click a stage: move/copy/remove)");

    int remove = -1;
    int moveFrom = -1;
    int moveDir = 0;

    for (int i = 0; i < mat->tevStages; i++)
    {
        bool rm = false;
        int mv = 0;
        changed |= Draw3dsStage(mat, i, &rm, &mv);
        if (rm)
            remove = i;
        if (mv != 0)
        {
            moveFrom = i;
            moveDir = mv;
        }
    }

    if (remove >= 0)
    {
        for (int i = remove; i < mat->tevStages - 1; i++)
        {
            mat->stages[i] = mat->stages[i + 1];
        }
        mat->tevStages--;
        changed = true;
    }
    else if (moveFrom >= 0)
    {
        int to = moveFrom + moveDir;
        nTevStage tmp = mat->stages[moveFrom];
        mat->stages[moveFrom] = mat->stages[to];
        mat->stages[to] = tmp;
        changed = true;
    }

    ImGui::Separator();
    changed |= ColorEditU8("Buffer color", &mat->bufferColor);
    HelpMarker("Initial value of the combiner buffer (C3D_TexEnvBufColor).");

    if (changed)
    {
        mat->nmatFlags |= NMAT_FLAG_3DS;
    }

    if (mat->nmatFlags & NMAT_FLAG_3DS)
    {
        if (ImGui::Button("Reset 3DS/PC to Blender"))
        {
            const nMaterial* orig = &sub->blenderMat;
            mat->tevStages = orig->tevStages;
            memcpy(mat->stages, orig->stages, sizeof(mat->stages));
            mat->bufferColor = orig->bufferColor;
            mat->nmatFlags &= (u8)~NMAT_FLAG_3DS;
            changed = true;
        }
    }

    return changed;
}

/* ========================================================================= */
/* Wii                                                                       */
/* ========================================================================= */

static bool WiiColorUses(const nWiiTevStage* s, u8 cc)
{
    for (int i = 0; i < 4; i++)
        if (s->colorIn[i] == cc)
            return true;
    return false;
}

static bool WiiAlphaUses(const nWiiTevStage* s, u8 ca)
{
    for (int i = 0; i < 4; i++)
        if (s->alphaIn[i] == ca)
            return true;
    return false;
}

static std::string FormulaWii(const nWiiTevStage* s, bool alpha)
{
    const EnumItem* ins = alpha ? kWiiAlphaIn : kWiiColorIn;
    int inCount = alpha ? COUNT(kWiiAlphaIn) : COUNT(kWiiColorIn);
    const u8* in = alpha ? s->alphaIn : s->colorIn;
    u8 op = alpha ? s->alphaOp : s->colorOp;
    u8 bias = alpha ? s->alphaBias : s->colorBias;
    u8 scale = alpha ? s->alphaScale : s->colorScale;
    u8 dest = alpha ? s->alphaDest : s->colorDest;

    std::string a = ShortName(ins, inCount, in[0]);
    std::string b = ShortName(ins, inCount, in[1]);
    std::string c = ShortName(ins, inCount, in[2]);
    std::string d = ShortName(ins, inCount, in[3]);

    std::string out = std::string(ShortName(kWiiDest, COUNT(kWiiDest), dest)) + " = ";

    if (op <= NWII_TEV_SUB)
    {
        std::string body = d + (op == NWII_TEV_SUB ? " - " : " + ") + "lerp(" + a + ", " + b + ", " + c + ")";
        body += ShortName(kWiiBias, COUNT(kWiiBias), bias);
        const char* sc = ShortName(kWiiScale, COUNT(kWiiScale), scale);
        out += (sc[0] != '\0') ? "(" + body + ")" + sc : body;
    }
    else
    {
        const EnumItem* ops = alpha ? kWiiAlphaOps : kWiiColorOps;
        int opCount = alpha ? COUNT(kWiiAlphaOps) : COUNT(kWiiColorOps);
        out += d + " + (" + a + " " + ShortName(ops, opCount, op) + " " + b + " ? " + c + " : 0)";
    }

    return out;
}

static bool DrawWiiStage(nMaterial* mat, int i, bool* removeStage, int* moveStage, bool* insertAfter)
{
    nWiiMaterial* w = mat->wii;
    nWiiTevStage* s = &w->stages[i];
    bool changed = false;

    ImGui::PushID(i);

    char header[320];
    snprintf(header, sizeof(header), "Stage %d   %s   |   %s###stageWii",
             i, FormulaWii(s, false).c_str(), FormulaWii(s, true).c_str());

    bool open = ImGui::CollapsingHeader(header, ImGuiTreeNodeFlags_DefaultOpen);

    if (ImGui::BeginPopupContextItem())
    {
        if (ImGui::MenuItem("Move up", nullptr, kNotSelected, i > 0))
            *moveStage = -1;
        if (ImGui::MenuItem("Move down", nullptr, kNotSelected, i < w->stageCount - 1))
            *moveStage = 1;
        if (ImGui::MenuItem("Insert stage after", nullptr, kNotSelected, w->stageCount < NMAT_WII_MAX_STAGES))
            *insertAfter = true;
        if (ImGui::MenuItem("Copy stage"))
        {
            sWiiClipboard = *s;
            sHasWiiClipboard = true;
        }
        if (ImGui::MenuItem("Paste stage", nullptr, kNotSelected, sHasWiiClipboard))
        {
            *s = sWiiClipboard;
            changed = true;
        }
        if (ImGui::MenuItem("Remove stage", nullptr, kNotSelected, w->stageCount > 1))
            *removeStage = true;
        ImGui::EndPopup();
    }

    if (open)
    {
        ImGui::Indent();

        ImGui::TextUnformatted("TevOrder");
        changed |= EnumCombo("TexCoord", &s->texCoord, kWiiTexCoord, COUNT(kWiiTexCoord));
        changed |= EnumCombo("TexMap", &s->texMap, kWiiTexMap, COUNT(kWiiTexMap));
        changed |= EnumCombo("TEXA from", &s->texSwap, kWiiTexSwap, COUNT(kWiiTexSwap));
        HelpMarker("GX swap table: which texture channel TEXA (the texture's alpha input) reads in this stage. "
                   "Pick Red for a texture without alpha where black should be transparent.");
        changed |= EnumCombo("Channel", &s->channel, kWiiChannel, COUNT(kWiiChannel));

        if (ImGui::BeginTable("rgba", 2, ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableNextColumn();
            ImGui::TextUnformatted("Color (GX_SetTevColorIn/Op)");
            ImGui::PushID("c");
            changed |= EnumCombo("a", &s->colorIn[0], kWiiColorIn, COUNT(kWiiColorIn));
            changed |= EnumCombo("b", &s->colorIn[1], kWiiColorIn, COUNT(kWiiColorIn));
            changed |= EnumCombo("c", &s->colorIn[2], kWiiColorIn, COUNT(kWiiColorIn));
            changed |= EnumCombo("d", &s->colorIn[3], kWiiColorIn, COUNT(kWiiColorIn));
            GroupGap();
            changed |= EnumCombo("Op", &s->colorOp, kWiiColorOps, COUNT(kWiiColorOps));
            ImGui::BeginDisabled(s->colorOp > NWII_TEV_SUB);
            changed |= EnumCombo("Bias", &s->colorBias, kWiiBias, COUNT(kWiiBias));
            changed |= EnumCombo("Scale", &s->colorScale, kWiiScale, COUNT(kWiiScale));
            ImGui::EndDisabled();
            bool cl = s->colorClamp != 0;
            if (ImGui::Checkbox("Clamp", &cl))
            {
                s->colorClamp = cl ? 1 : 0;
                changed = true;
            }
            GroupGap();
            changed |= EnumCombo("Dest", &s->colorDest, kWiiDest, COUNT(kWiiDest));
            changed |= EnumCombo("KColorSel", &s->kColorSel, kWiiKColorSel, COUNT(kWiiKColorSel));
            ImGui::PopID();

            ImGui::TableNextColumn();
            ImGui::TextUnformatted("Alpha (GX_SetTevAlphaIn/Op)");
            ImGui::PushID("a");
            changed |= EnumCombo("a", &s->alphaIn[0], kWiiAlphaIn, COUNT(kWiiAlphaIn));
            changed |= EnumCombo("b", &s->alphaIn[1], kWiiAlphaIn, COUNT(kWiiAlphaIn));
            changed |= EnumCombo("c", &s->alphaIn[2], kWiiAlphaIn, COUNT(kWiiAlphaIn));
            changed |= EnumCombo("d", &s->alphaIn[3], kWiiAlphaIn, COUNT(kWiiAlphaIn));
            GroupGap();
            changed |= EnumCombo("Op", &s->alphaOp, kWiiAlphaOps, COUNT(kWiiAlphaOps));
            ImGui::BeginDisabled(s->alphaOp > NWII_TEV_SUB);
            changed |= EnumCombo("Bias", &s->alphaBias, kWiiBias, COUNT(kWiiBias));
            changed |= EnumCombo("Scale", &s->alphaScale, kWiiScale, COUNT(kWiiScale));
            ImGui::EndDisabled();
            bool al = s->alphaClamp != 0;
            if (ImGui::Checkbox("Clamp", &al))
            {
                s->alphaClamp = al ? 1 : 0;
                changed = true;
            }
            GroupGap();
            changed |= EnumCombo("Dest", &s->alphaDest, kWiiDest, COUNT(kWiiDest));
            changed |= EnumCombo("KAlphaSel", &s->kAlphaSel, kWiiKAlphaSel, COUNT(kWiiKAlphaSel));
            ImGui::PopID();

            ImGui::EndTable();
        }

        // Validation
        bool usesTex = WiiColorUses(s, NWII_CC_TEXC) || WiiColorUses(s, NWII_CC_TEXA) || WiiAlphaUses(s, NWII_CA_TEXA);
        bool usesRas = WiiColorUses(s, NWII_CC_RASC) || WiiColorUses(s, NWII_CC_RASA) || WiiAlphaUses(s, NWII_CA_RASA);

        if (usesTex && s->texMap == NWII_TEXMAP_NULL)
            WarnText("TEXC/TEXA is used, but TexMap is NULL.");
        if (usesTex && s->texMap <= 2 && mat->textures[s->texMap] == NULL)
            WarnText("TexMap points to an empty texture slot (gives black).");
        if (usesTex && s->texCoord == NWII_TEXCOORD_NULL)
            WarnText("A texture is sampled with TEXCOORDNULL.");
        if (usesRas && s->channel == NWII_CHAN_NULL)
            WarnText("RASC/RASA is used, but Channel is COLORNULL (gives 0).");
        if (i == w->stageCount - 1 && (s->colorDest != NWII_TEVPREV || s->alphaDest != NWII_TEVPREV))
            WarnText("The last stage should write to PREV; GX outputs PREV.");

        ImGui::Unindent();
    }

    ImGui::PopID();
    return changed;
}

static bool DrawWii(nMaterialSlot* sub)
{
    nMaterial* mat = &sub->mat;
    bool changed = false;

    if (!mat->wii)
    {
        ImGui::TextWrapped("This material has no Wii setup. Wii uses the automatic translation of the 3DS stages.");
        ImGui::Spacing();

        if (ImGui::Button("Create Wii material from 3DS setup"))
        {
            mat->wii = NMat_AllocWii();
            if (mat->wii)
            {
                NMat_ConvertToWii(mat, mat->wii, sConvertWarnings, sizeof(sConvertWarnings));
                changed = true;
            }
        }
        HelpMarker("Translates the 3DS stages to native GX. Whatever GX cannot do directly is listed as a warning so you can fix it by hand.");

        if (ImGui::Button("Create empty Wii material (texture * vertex color)"))
        {
            mat->wii = NMat_AllocWii();
            sConvertWarnings[0] = '\0';
            changed = true;
        }

        if (changed)
        {
            mat->nmatFlags |= NMAT_FLAG_WII;
        }
        return changed;
    }

    nWiiMaterial* w = mat->wii;

    ImGui::TextDisabled("GX TEV (Hollywood). Sent straight to GX_SetTev* on Wii.");

    if (sConvertWarnings[0] != '\0')
    {
        if (ImGui::TreeNodeEx("Conversion warnings", ImGuiTreeNodeFlags_DefaultOpen))
        {
            WarnText(sConvertWarnings);
            if (ImGui::SmallButton("Hide"))
            {
                sConvertWarnings[0] = '\0';
            }
            ImGui::TreePop();
        }
    }

    if (ImGui::TreeNodeEx("Registers", ImGuiTreeNodeFlags_DefaultOpen))
    {
        for (int k = 0; k < NMAT_WII_KCOLORS; k++)
        {
            char label[16];
            snprintf(label, sizeof(label), "K%d", k);
            changed |= WiiRegisterRow(mat, label, &w->kColors[k], &w->kLink[k]);
        }
        HelpMarker("Konst colors (GX_SetTevKColor).\n\nActor: which 3DS stage's Object_ReplaceTevStageColor(stage, color) replaces this register on Wii. "
                   "The same call works on every platform: 3DS replaces the stage constant, Wii replaces every register linked to that stage. "
                   "Only if 'Actor can override the constant' is on for that 3DS stage.");

        for (int r = 0; r < NMAT_WII_TEVREGS; r++)
        {
            char label[32];
            snprintf(label, sizeof(label), "C%d / A%d (start)", r, r);
            changed |= WiiRegisterRow(mat, label, &w->tevRegs[r], &w->regLink[r]);
        }
        HelpMarker("Initial value of REG0-2 (GX_SetTevColor). Stages can overwrite them with Dest. Actor: as for K.");
        ImGui::TreePop();
    }

    ImGui::Text("Stages: %d / %d", w->stageCount, NMAT_WII_MAX_STAGES);
    ImGui::SameLine();
    ImGui::BeginDisabled(w->stageCount >= NMAT_WII_MAX_STAGES);
    if (ImGui::Button("+ Stage"))
    {
        NMat_WiiStageDefault(&w->stages[w->stageCount]);
        w->stageCount++;
        changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("(right-click a stage: move/copy/remove)");

    int remove = -1;
    int moveFrom = -1;
    int moveDir = 0;
    int insertAt = -1;

    for (int i = 0; i < w->stageCount; i++)
    {
        bool rm = false;
        bool ins = false;
        int mv = 0;
        changed |= DrawWiiStage(mat, i, &rm, &mv, &ins);
        if (rm)
            remove = i;
        if (ins)
            insertAt = i + 1;
        if (mv != 0)
        {
            moveFrom = i;
            moveDir = mv;
        }
    }

    if (remove >= 0 && w->stageCount > 1)
    {
        for (int i = remove; i < w->stageCount - 1; i++)
        {
            w->stages[i] = w->stages[i + 1];
        }
        w->stageCount--;
        changed = true;
    }
    else if (insertAt >= 0 && w->stageCount < NMAT_WII_MAX_STAGES)
    {
        for (int i = w->stageCount; i > insertAt; i--)
        {
            w->stages[i] = w->stages[i - 1];
        }
        NMat_WiiStageDefault(&w->stages[insertAt]);
        w->stageCount++;
        changed = true;
    }
    else if (moveFrom >= 0)
    {
        int to = moveFrom + moveDir;
        nWiiTevStage tmp = w->stages[moveFrom];
        w->stages[moveFrom] = w->stages[to];
        w->stages[to] = tmp;
        changed = true;
    }

    ImGui::Separator();

    if (ImGui::Button("Convert from 3DS again"))
    {
        NMat_ConvertToWii(mat, w, sConvertWarnings, sizeof(sConvertWarnings));
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove Wii material"))
    {
        NMat_FreeWii(mat);
        mat->nmatFlags &= (u8)~NMAT_FLAG_WII;
        sConvertWarnings[0] = '\0';
        return true;
    }

    if (changed)
    {
        mat->nmatFlags |= NMAT_FLAG_WII;
    }
    return changed;
}

/* ========================================================================= */
/* Window                                                                    */
/* ========================================================================= */

static void DrawAssetPicker(Inspector* inspector)
{
    int source = sSource;
    ImGui::RadioButton("Object##source", &source, MATSRC_OBJECT);
    ImGui::SameLine();
    ImGui::BeginDisabled(inspector->currentMap == nullptr);
    ImGui::RadioButton("Scene rooms##source", &source, MATSRC_MAP);
    ImGui::EndDisabled();

    if (source != sSource)
    {
        sSource = source;
        ClearSelection();
    }

    if (sSource == MATSRC_OBJECT)
    {
        const char* preview = (sObjectId >= 0) ? gObjectTable[sObjectId].name : "(choose an object)";
        if (ImGui::BeginCombo("Object##objectCombo", preview))
        {
            for (int id = 0; id < OBJECT_ID_MAX; id++)
            {
                const char* path = gObjectTable[id].filepath;
                if (!path || path[0] == '\0')
                {
                    continue;
                }

                char label[128];
                snprintf(label, sizeof(label), "%s%s", gObjectTable[id].name, sDirtyObject[id] ? " *" : "");
                if (ImGui::Selectable(label, sObjectId == id))
                {
                    MaterialEditor_OpenObject(id);
                }
            }
            ImGui::EndCombo();
        }
    }
}

/* How many submeshes use a material, and which meshes (for the tooltip). */
static int MaterialUsers(Nmb* nmb, int matIndex, std::string* meshes)
{
    int users = 0;
    for (int m = 0; m < nmb->meshCount; m++)
    {
        nMesh* mesh = nmb->mesh[m];
        bool listed = false;
        for (int s = 0; mesh && s < mesh->submesh_count; s++)
        {
            if (mesh->submeshes[s].material_id != matIndex)
                continue;
            users++;
            if (meshes && !listed)
            {
                if (!meshes->empty())
                    *meshes += ", ";
                *meshes += mesh->name;
                listed = true;
            }
        }
    }
    return users;
}

static void DrawMaterialList(const AssetRef& a)
{
    static char filter[64] = "";
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##matFilter", "Filter materials", filter, sizeof(filter));

    for (int n = 0; n < a.count; n++)
    {
        Nmb* nmb = a.nmbs[n];
        if (!nmb)
        {
            continue;
        }

        ImGui::PushID(n);
        bool open = true;
        if (a.count > 1)
        {
            char nmbLabel[64];
            snprintf(nmbLabel, sizeof(nmbLabel), (sSource == MATSRC_MAP) ? "Room %d  (%d materials)" : "NMB %d  (%d materials)",
                     n, nmb->materialCount);
            open = ImGui::TreeNodeEx(nmbLabel, (n == sNmb) ? ImGuiTreeNodeFlags_DefaultOpen : 0);
        }

        if (open)
        {
            for (int i = 0; i < nmb->materialCount; i++)
            {
                nMaterialSlot* slot = &nmb->materials[i];
                if (filter[0] && !strstr(slot->name, filter) && !strstr(slot->codeName, filter))
                    continue;

                nMaterial* mat = &slot->mat;
                bool edited = mat->nmatFlags != 0;
                int users = MaterialUsers(nmb, i, nullptr);

                char label[160];
                if (slot->codeName[0])
                    snprintf(label, sizeof(label), "%s  (%s)%s##mat%d", slot->codeName, slot->name, edited ? " *" : "", i);
                else
                    snprintf(label, sizeof(label), "%s%s##mat%d", slot->name, edited ? " *" : "", i);

                bool selected = (sNmb == n && sMat == i);
                if (ImGui::Selectable(label, selected))
                {
                    sNmb = n;
                    sMat = i;
                    sConvertWarnings[0] = '\0';
                }
                if (ImGui::IsItemHovered())
                {
                    std::string meshes;
                    MaterialUsers(nmb, i, &meshes);
                    ImGui::SetTooltip("Used by %d part%s: %s\n3DS/PC %d stages%s   Wii %s%s",
                                      users, users == 1 ? "" : "s", meshes.empty() ? "-" : meshes.c_str(),
                                      mat->tevStages, (mat->nmatFlags & NMAT_FLAG_3DS) ? " (edited)" : "",
                                      mat->wii ? (std::to_string(mat->wii->stageCount) + " stages").c_str() : "auto",
                                      (mat->nmatFlags & NMAT_FLAG_WII) ? " (edited)" : "");
                }
                ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 28.0f);
                ImGui::TextDisabled("x%d", users);
            }
            if (a.count > 1)
                ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

static void SaveAsset(const AssetRef& a)
{
    int result = NMat_SaveFile(a.nmatPath.c_str(), a.nmbs, a.count);

    if (result < 0)
    {
        SetStatus(true, "Could not save %s", a.nmatPath.c_str());
        return;
    }

    *a.dirty = false;

    if (result == 0)
    {
        SetStatus(false, "No changes left: %s removed (the Blender materials are used)", a.nmatPath.c_str());
    }
    else
    {
        char msg[600];
        snprintf(msg, sizeof(msg), "Saved %d materials to %%s", result);
        SetStatus(false, msg, a.nmatPath.c_str());
    }
}

static void DrawObjectViewport(Inspector* inspector);

/* The Material tab of the right panel (Scene_DrawUI). */
void MaterialEditor_DrawPanel(Inspector* inspector)
{
    sPanelDrawn = true;

    DrawAssetPicker(inspector);

    bool preview = gPcPreviewWii != 0;
    if (ImGui::Checkbox("Preview as Wii in the viewport", &preview))
    {
        gPcPreviewWii = preview ? 1 : 0;
    }
    HelpMarker("On: materials with a Wii setup are drawn with a GLSL copy of GX TEV. Materials without one show the 3DS/PC setup.");

    if (gPcPreviewWii && gPcWiiShader.id == 0)
    {
        WarnText("The Wii shader (shaders/nengine_wii_tev.fs) is not loaded.");
    }

    AssetRef asset;
    if (!GetAsset(inspector, &asset))
    {
        ImGui::Separator();
        ImGui::TextDisabled(sSource == MATSRC_OBJECT ? "Choose an object." : "No scene is open.");
        return;
    }

    ImGui::Separator();

    bool dirty = *asset.dirty;
    ImGui::BeginDisabled(!dirty);
    if (ImGui::Button(dirty ? "Save .nmat *" : "Save .nmat"))
    {
        SaveAsset(asset);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", GetFileName(asset.nmatPath.c_str()));

    if (sStatus[0] != '\0')
    {
        if (sStatusError)
            WarnText(sStatus);
        else
            ImGui::TextWrapped("%s", sStatus);
    }

    ImGui::Separator();

    // Top: every material of the object / scene (drag its lower edge). Under it: the material.
    ImGui::BeginChild("tree", ImVec2(0, 200), ImGuiChildFlags_ResizeY | ImGuiChildFlags_Borders);
    DrawMaterialList(asset);
    ImGui::EndChild();

    ImGui::BeginChild("material", ImVec2(0, 0));

    nMaterialSlot* sub = GetSelectedSlot(asset);

    if (!sub)
    {
        ImGui::TextDisabled("Choose a material in the list (or click on the model).");
    }
    else
    {
        std::string meshes;
        int users = MaterialUsers(asset.nmbs[sNmb], sMat, &meshes);
        ImGui::Text("%s", sub->name);
        ImGui::TextDisabled("Used by %d part%s: %s", users, users == 1 ? "" : "s", meshes.c_str());
        if (users > 1)
        {
            ImGui::SameLine();
            HelpMarker("Shared material: a change here changes every part that uses it.");
        }
        ImGui::TextDisabled("In .nmat: %s%s%s%s",
                            (sub->mat.nmatFlags & NMAT_FLAG_COMMON) ? "common " : "",
                            (sub->mat.nmatFlags & NMAT_FLAG_3DS) ? "3DS/PC " : "",
                            (sub->mat.nmatFlags & NMAT_FLAG_WII) ? "Wii " : "",
                            (sub->mat.nmatFlags == 0) ? "nothing (Blender material)" : "");

        bool changed = DrawCodeName(asset, sub);

        if (ImGui::CollapsingHeader("Common (all platforms)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::PushID("common");
            changed |= DrawCommon(asset, sub);
            ImGui::PopID();
        }

        if (ImGui::BeginTabBar("platform"))
        {
            if (ImGui::BeginTabItem("3DS / PC"))
            {
                ImGui::PushID("3ds");
                changed |= Draw3ds(sub);
                ImGui::PopID();
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("Wii"))
            {
                ImGui::PushID("wii");
                changed |= DrawWii(sub);
                ImGui::PopID();
                ImGui::EndTabItem();
            }

            ImGui::EndTabBar();
        }

        if (changed)
        {
            *asset.dirty = true;
            sStatus[0] = '\0';
        }
    }

    ImGui::EndChild();
}

/* ========================================================================= */
/* Object View                                                               */
/* ========================================================================= */

static RenderTexture2D sViewRT = {};
static int sViewWantW = 0; // size of the image in the ImGui window (last frame)
static int sViewWantH = 0;

static Vector3 sViewTarget = { 0, 0, 0 };
static float sViewYaw = 35.0f;   // degrees around Y
static float sViewPitch = 20.0f; // degrees up
static float sViewDist = 5.0f;
static float sViewRadius = 1.0f;
static Camera3D sViewCam = {};

static const void* sViewFramedAsset = nullptr; // reframe when the asset changes
static bool sViewFrameRequest = true;

static bool sViewIsolate = false;
static bool sViewHighlight = true;
static bool sViewGrid = true;
static bool sViewStudioLight = true;
static float sViewBg[3] = { 0.16f, 0.17f, 0.19f };

static Camera3D ViewCamera(void)
{
    float yaw = sViewYaw * DEG2RAD;
    float pitch = sViewPitch * DEG2RAD;

    Camera3D cam = {};
    cam.target = sViewTarget;
    cam.position = (Vector3){
        sViewTarget.x + sViewDist * cosf(pitch) * sinf(yaw),
        sViewTarget.y + sViewDist * sinf(pitch),
        sViewTarget.z + sViewDist * cosf(pitch) * cosf(yaw)
    };
    cam.up = (Vector3){ 0, 1, 0 };
    cam.fovy = 45.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}

static Vector3 VtxPos(const nSubMesh* sub, int i)
{
    const nVtxSkinned* v = &((const nVtxSkinned*)sub->vertices)[i];
    return (Vector3){ v->vtx.x, v->vtx.y, v->vtx.z };
}

/* Frames the object (or only the selected material when "isolate" is on).
 * The box is from 2 % to 98 % of the vertices on each axis, so a few stray
 * parts far away (a mesh left somewhere in Blender) do not push the camera off. */
static void FrameAsset(const AssetRef& a)
{
    std::vector<float> xs, ys, zs;

    for (int n = 0; n < a.count; n++)
    {
        if (!a.nmbs[n])
            continue;
        for (int m = 0; m < a.nmbs[n]->meshCount; m++)
        {
            nMesh* mesh = a.nmbs[n]->mesh[m];
            if (!mesh)
                continue;
            for (int s = 0; s < mesh->submesh_count; s++)
            {
                nSubMesh* sub = &mesh->submeshes[s];
                if (sViewIsolate && !SubSelected(n, sub))
                    continue;
                for (int i = 0; i < sub->vertex_count; i++)
                {
                    Vector3 p = VtxPos(sub, i);
                    xs.push_back(p.x);
                    ys.push_back(p.y);
                    zs.push_back(p.z);
                }
            }
        }
    }

    if (xs.empty())
    {
        return;
    }

    auto range = [](std::vector<float>& v, float* lo, float* hi) {
        size_t a = v.size() * 2 / 100;
        size_t b = v.size() - 1 - a;
        std::nth_element(v.begin(), v.begin() + a, v.end());
        *lo = v[a];
        std::nth_element(v.begin(), v.begin() + b, v.end());
        *hi = v[b];
    };
    Vector3 mn, mx;
    range(xs, &mn.x, &mx.x);
    range(ys, &mn.y, &mx.y);
    range(zs, &mn.z, &mx.z);

    sViewTarget = Vector3Scale(Vector3Add(mn, mx), 0.5f);
    sViewRadius = fmaxf(Vector3Length(Vector3Subtract(mx, mn)) * 0.5f, 0.001f);
    sViewDist = sViewRadius / tanf(22.5f * DEG2RAD) * 1.15f;
}

/* Which submesh is under the ray (in object space, the same as the drawing). */
static bool PickSubmesh(const AssetRef& a, Ray ray, int* outN, const nSubMesh** outSub)
{
    float best = 1e30f;
    bool hit = false;

    for (int n = 0; n < a.count; n++)
    {
        if (!a.nmbs[n])
            continue;
        for (int m = 0; m < a.nmbs[n]->meshCount; m++)
        {
            nMesh* mesh = a.nmbs[n]->mesh[m];
            if (!mesh)
                continue;
            for (int s = 0; s < mesh->submesh_count; s++)
            {
                nSubMesh* sub = &mesh->submeshes[s];
                if (sViewIsolate && !SubSelected(n, sub))
                    continue;
                for (int i = 0; i + 2 < sub->index_count; i += 3)
                {
                    Vector3 p0 = VtxPos(sub, sub->indices[i]);
                    Vector3 p1 = VtxPos(sub, sub->indices[i + 1]);
                    Vector3 p2 = VtxPos(sub, sub->indices[i + 2]);

                    // Both sides: the meshes are drawn without culling.
                    RayCollision c = GetRayCollisionTriangle(ray, p0, p1, p2);
                    if (!c.hit)
                        c = GetRayCollisionTriangle(ray, p0, p2, p1);

                    if (c.hit && c.distance < best)
                    {
                        best = c.distance;
                        *outN = n;
                        *outSub = sub;
                        hit = true;
                    }
                }
            }
        }
    }

    return hit;
}

static void DrawSubmeshWire(const nSubMesh* sub, Color color)
{
    for (int i = 0; i + 2 < sub->index_count; i += 3)
    {
        Vector3 p0 = VtxPos(sub, sub->indices[i]);
        Vector3 p1 = VtxPos(sub, sub->indices[i + 1]);
        Vector3 p2 = VtxPos(sub, sub->indices[i + 2]);
        DrawLine3D(p0, p1, color);
        DrawLine3D(p1, p2, color);
        DrawLine3D(p2, p0, color);
    }
}

/* Wireframe over every part that uses the selected material. */
static void DrawSelectedWire(Nmb* nmb)
{
    if (!nmb)
        return;
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    for (int m = 0; m < nmb->meshCount; m++)
        for (int s = 0; nmb->mesh[m] && s < nmb->mesh[m]->submesh_count; s++)
            if (SubSelected(sNmb, &nmb->mesh[m]->submeshes[s]))
                DrawSubmeshWire(&nmb->mesh[m]->submeshes[s], (Color){ 255, 210, 40, 160 });
    rlDrawRenderBatchActive();
    rlEnableDepthTest();
}

/* Studio light: ambient + one directional light from the camera side. */
static void UploadViewLights(Inspector* inspector)
{
    if (!sViewStudioLight)
    {
        Engine_UploadLights(shader0, inspector->lightInfo, inspector);
        MaterialEditor_SetLights(inspector);
        return;
    }

    EngineLightInfo studio;
    memset(&studio, 0, sizeof(studio));
    studio.ambient[0] = studio.ambient[1] = studio.ambient[2] = 0.35f;

    studio.key.type = 0;
    studio.key.color[0] = studio.key.color[1] = studio.key.color[2] = 1.0f;
    studio.key.strength = 0.8f;
    studio.key.dir = (Vector3){ -(sViewPitch + 25.0f), -(sViewYaw + 30.0f), 0.0f }; // pitch, yaw (degrees)

    Engine_UploadLights(shader0, studio, inspector);
    if (gPcWiiShader.id > 0)
    {
        Engine_UploadLights(gPcWiiShader, studio, inspector);
    }
}

static bool ObjectViewShown(void)
{
    return sOpen && sSource == MATSRC_OBJECT;
}

bool MaterialEditor_ShowsObject(void)
{
    return ObjectViewShown();
}

void MaterialEditor_RenderObjectView(Inspector* inspector)
{
    if (!ObjectViewShown())
    {
        return;
    }

    AssetRef asset;
    if (!GetAsset(inspector, &asset))
    {
        return;
    }

    // (Re)create the render texture at the size of the window.
    int w = (sViewWantW > 16) ? sViewWantW : 16;
    int h = (sViewWantH > 16) ? sViewWantH : 16;
    if (sViewRT.id == 0 || sViewRT.texture.width != w || sViewRT.texture.height != h)
    {
        if (sViewRT.id != 0)
        {
            UnloadRenderTexture(sViewRT);
        }
        sViewRT = LoadRenderTexture(w, h);
    }

    if (sViewFramedAsset != (const void*)asset.nmbs || sViewFrameRequest)
    {
        FrameAsset(asset);
        sViewFramedAsset = (const void*)asset.nmbs;
        sViewFrameRequest = false;
    }

    sViewCam = ViewCamera();

    nMatrix savedMatrix = gCurrentModelMatrix;
    nMatrix identity;
    memset(&identity, 0, sizeof(identity));
    identity.m0 = identity.m5 = identity.m10 = identity.m15 = 1.0f;

    BeginTextureMode(sViewRT);
    ClearBackground((Color){ (unsigned char)(sViewBg[0] * 255), (unsigned char)(sViewBg[1] * 255), (unsigned char)(sViewBg[2] * 255), 255 });
    BeginMode3D(sViewCam);

    UploadViewLights(inspector);

    if (sViewGrid)
    {
        float spacing = powf(10.0f, floorf(log10f(sViewRadius)));
        rlPushMatrix();
        rlTranslatef(0.0f, sViewTarget.y - sViewRadius * 0.5f, 0.0f);
        rlScalef(spacing, spacing, spacing);
        DrawGrid(20, 1.0f);
        rlPopMatrix();
    }

    nMaterialSlot* selSlot = GetSelectedSlot(asset);

    gCurrentModelMatrix = identity;

    if (sViewIsolate && selSlot)
    {
        // Every part that uses the material.
        Nmb* nmb = asset.nmbs[sNmb];
        for (int m = 0; m < nmb->meshCount; m++)
            for (int s = 0; nmb->mesh[m] && s < nmb->mesh[m]->submesh_count; s++)
                if (SubSelected(sNmb, &nmb->mesh[m]->submeshes[s]))
                    Platform_SubMesh_Draw(&nmb->mesh[m]->submeshes[s], nmb->mesh[m]->submeshes[s].material, nmb->mesh[m]->skel);
    }
    else
    {
        // The same order as the game (opaque, cutout, transparent).
        Mesh_ResetOrder();
        for (int n = 0; n < asset.count; n++)
        {
            if (!asset.nmbs[n])
                continue;
            for (int m = 0; m < asset.nmbs[n]->meshCount; m++)
            {
                if (asset.nmbs[n]->mesh[m])
                    Mesh_Draw(asset.nmbs[n]->mesh[m]);
            }
        }
        Mesh_Rendering();
        Mesh_ResetOrder();
    }

    if (sViewHighlight && selSlot)
    {
        DrawSelectedWire(asset.nmbs[sNmb]);
    }

    EndMode3D();
    EndTextureMode();

    gCurrentModelMatrix = savedMatrix;
}

/* The object alone, in the middle of the editor where the scene is otherwise
 * (between the panels), while the Material tab edits an object. */
static void DrawObjectViewport(Inspector* inspector)
{
    if (!ObjectViewShown())
    {
        return;
    }

    ImVec2 screen = ImGui::GetIO().DisplaySize;
    float w = screen.x - gLayout.left - gLayout.right;
    float h = screen.y - gLayout.top - gLayout.bottom - gLayout.status;
    if (w < 32.0f || h < 32.0f)
    {
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(gLayout.left, gLayout.top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
    if (!ImGui::Begin("##ObjectViewport", nullptr, flags))
    {
        ImGui::End();
        return;
    }

    AssetRef asset;
    bool hasAsset = GetAsset(inspector, &asset);

    if (ImGui::Button("Frame (F)"))
    {
        sViewFrameRequest = true;
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("Isolate", &sViewIsolate))
    {
        sViewFrameRequest = true;
    }
    HelpMarker("Show only the selected material.");
    ImGui::SameLine();
    ImGui::Checkbox("Highlight", &sViewHighlight);
    ImGui::SameLine();
    ImGui::Checkbox("Grid", &sViewGrid);
    ImGui::SameLine();
    ImGui::Checkbox("Studio light", &sViewStudioLight);
    HelpMarker("On: ambient + a light from the camera side. Off: the scene's lights.");
    ImGui::SameLine();
    ImGui::ColorEdit3("##bg", sViewBg, ImGuiColorEditFlags_NoInputs);

    ImVec2 avail = ImGui::GetContentRegionAvail();
    sViewWantW = (int)fmaxf(avail.x, 16.0f);
    sViewWantH = (int)fmaxf(avail.y, 16.0f);

    if (!hasAsset)
    {
        ImGui::TextDisabled("Choose an object in the Material tab (right).");
        ImGui::End();
        return;
    }

    if (sViewRT.id == 0)
    {
        ImGui::End();
        return;
    }

    ImVec2 size((float)sViewRT.texture.width, (float)sViewRT.texture.height);
    ImVec2 p0 = ImGui::GetCursorScreenPos();

    ImGui::InvisibleButton("##objectview", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    bool hovered = ImGui::IsItemHovered();
    bool active = ImGui::IsItemActive();
    ImGuiIO& io = ImGui::GetIO();

    if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f))
    {
        sViewYaw -= io.MouseDelta.x * 0.4f;
        sViewPitch += io.MouseDelta.y * 0.4f;
        sViewPitch = Clamp(sViewPitch, -89.0f, 89.0f);
    }

    if (active && (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 2.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 2.0f)))
    {
        Vector3 forward = Vector3Normalize(Vector3Subtract(sViewCam.target, sViewCam.position));
        Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, (Vector3){ 0, 1, 0 }));
        Vector3 up = Vector3CrossProduct(right, forward);
        float k = sViewDist * 0.0015f;
        sViewTarget = Vector3Add(sViewTarget, Vector3Scale(right, -io.MouseDelta.x * k));
        sViewTarget = Vector3Add(sViewTarget, Vector3Scale(up, io.MouseDelta.y * k));
    }

    if (hovered && io.MouseWheel != 0.0f)
    {
        sViewDist *= powf(0.88f, io.MouseWheel);
        sViewDist = Clamp(sViewDist, sViewRadius * 0.05f, sViewRadius * 50.0f);
    }

    if (hovered && ImGui::IsKeyPressed(ImGuiKey_F))
    {
        sViewFrameRequest = true;
    }

    // Click (without dragging) = choose the material under the mouse.
    if (ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
        io.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < 16.0f)
    {
        Vector2 local = { io.MousePos.x - p0.x, io.MousePos.y - p0.y };
        Ray ray = GetScreenToWorldRayEx(local, sViewCam, sViewRT.texture.width, sViewRT.texture.height);

        int n;
        const nSubMesh* hit = nullptr;
        if (PickSubmesh(asset, ray, &n, &hit))
        {
            SelectSub(n, hit);
        }
    }

    // The render texture is upside down in OpenGL.
    ImGui::SetCursorScreenPos(p0);
    rlImGuiImageRect(&sViewRT.texture, sViewRT.texture.width, sViewRT.texture.height,
                     Rectangle{ 0, 0, (float)sViewRT.texture.width, -(float)sViewRT.texture.height });

    ImDrawList* dl = ImGui::GetWindowDrawList();
    char info[256];
    nMaterialSlot* selSlot = GetSelectedSlot(asset);
    if (selSlot)
        snprintf(info, sizeof(info), "%s  |  %s%s", asset.label.c_str(), selSlot->name,
                 gPcPreviewWii ? "  |  Wii preview" : "");
    else
        snprintf(info, sizeof(info), "%s%s", asset.label.c_str(), gPcPreviewWii ? "  |  Wii preview" : "");
    dl->AddText(ImVec2(p0.x + 8, p0.y + 6), IM_COL32(255, 255, 255, 220), info);
    dl->AddText(ImVec2(p0.x + 8, p0.y + size.y - 20), IM_COL32(255, 255, 255, 130),
                "LMB: rotate   RMB/MMB: pan   Wheel: zoom   Click: choose material   F: frame");

    ImGui::End();
}

void MaterialEditor_Draw(Inspector* inspector)
{
    // the tab asked for from the menu or an actor's "Edit materials"
    if (sTabRequest != 0 && inspector->currentMap != NULL)
    {
        if (sTabRequest > 0)
            inspector->tab = TAB_MATERIAL;
        else if (inspector->tab == TAB_MATERIAL)
            inspector->tab = TAB_SELECTABLE;
        sTabRequest = 0;
    }

    // open while the tab was drawn this frame (the right panel comes first)
    sOpen = sPanelDrawn;
    sPanelDrawn = false;

    DrawObjectViewport(inspector);
}

/* ========================================================================= */
/* Picking in the scene viewport                                             */
/* ========================================================================= */

#include "editor_selection.hpp"
extern EditorSelection gHovered; // select.cpp

static bool RoomVisible(const Inspector* inspector, int room)
{
    return room >= 0 && (inspector->drawAllRooms || (room < 64 && inspector->showRooms[room]));
}

void MaterialEditor_ScenePick(Inspector* inspector)
{
    // Only while the Material Editor is open, so normal scene clicks stay as they were.
    if (!sOpen || !inspector->currentMap || inspector->dragActorMode)
        return;
    if (ImGui::GetIO().WantCaptureMouse || !IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
        return;
    if (gHovered.type != SELECTION_NONE)
        return; // an actor, light or camera under the mouse wins

    nMap* map = inspector->currentMap;
    if (!map->roomNmb)
        return;

    Ray ray = Viewport_MouseRay(GetMousePosition(), inspector->camera);
    float best = 1e30f;
    int bn = -1;
    const nSubMesh* bsub = nullptr;

    // The rooms are drawn with the identity matrix, so file positions are world positions.
    for (u32 n = 0; n < map->roomCount; n++)
    {
        Nmb* nmb = map->roomNmb[n];
        if (!nmb || !RoomVisible(inspector, (int)n))
            continue;
        for (int m = 0; m < nmb->meshCount; m++)
        {
            nMesh* mesh = nmb->mesh[m];
            if (!mesh)
                continue;
            for (int s = 0; s < mesh->submesh_count; s++)
            {
                const nSubMesh* sub = &mesh->submeshes[s];
                for (int i = 0; i + 2 < sub->index_count; i += 3)
                {
                    Vector3 p0 = VtxPos(sub, sub->indices[i]);
                    Vector3 p1 = VtxPos(sub, sub->indices[i + 1]);
                    Vector3 p2 = VtxPos(sub, sub->indices[i + 2]);
                    RayCollision c = GetRayCollisionTriangle(ray, p0, p1, p2);
                    if (!c.hit)
                        c = GetRayCollisionTriangle(ray, p0, p2, p1);
                    if (c.hit && c.distance < best)
                    {
                        best = c.distance;
                        bn = (int)n;
                        bsub = sub;
                    }
                }
            }
        }
    }

    if (bn < 0)
        return;

    if (sSource != MATSRC_MAP)
    {
        sSource = MATSRC_MAP; // a click on the map edits the scene's materials
    }
    SelectSub(bn, bsub);
}

void MaterialEditor_DrawSceneHighlight(Inspector* inspector)
{
    if (!sOpen || !sViewHighlight || sSource != MATSRC_MAP || !inspector->currentMap)
        return;
    if (!RoomVisible(inspector, sNmb))
        return;

    AssetRef asset;
    if (!GetAsset(inspector, &asset))
        return;
    if (!GetSelectedSlot(asset))
        return;

    DrawSelectedWire(asset.nmbs[sNmb]);
}
