#include "editor_hud.hpp"
#include "editor_project.hpp"
#include "editor_atlas.hpp"

#include "imgui.h"
#include "rlImGui.h"
#include <raylib.h>

#include <nfd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#define this _this // the engine's C headers use `this` as a parameter name
extern "C"
{
#include "gfx.h"
#include "hud_layout.h"
}
#undef this

namespace fs = std::filesystem;

/* ========================================================================= */
/* State                                                                     */
/* ========================================================================= */

struct PreviewScreen
{
    const char* name;
    float w, h;
};

static const PreviewScreen kScreens[] = {
    { "Wii (640x480)", 640.0f, 480.0f },
    { "Wii widescreen (854x480)", 854.0f, 480.0f },
    { "3DS top (400x240)", 400.0f, 240.0f },
    { "3DS bottom (320x240)", 320.0f, 240.0f }, // the "bottom" layout: only the 3DS shows it
    { "PC (1280x960)", 1280.0f, 960.0f },
};
static const int kScreenCount = (int)(sizeof(kScreens) / sizeof(kScreens[0]));
static const int kScreenBottom = 3; // kScreens' 3DS bottom

/* The game's two HUDs (config/game.h): always there, renamed but never deleted.
 * Read when the editor opens and after a rename. */
static std::string sTopName, sBottomName;
static bool sNamesRead = false;

static const char* kAnchorNames[HUD_ANCHOR_COUNT] = {
    "Top left", "Top", "Top right", "Left", "Center", "Right", "Bottom left", "Bottom", "Bottom right",
};

static bool sOpen = false;
static std::string sLayoutName;     // "" = nothing open
static std::vector<HudItem> sItems; // drawn in order: later on top
static bool sDirty = false;
static int sSel = -1;
static int sScreen = 0;
static bool sShowAnchors = true;
static std::string sStatus;

// Textures in assets/textures: name ("test/bow_icon") -> file
static std::vector<std::string> sTexNames;
static std::map<std::string, std::string> sTexFiles;
static std::map<std::string, Texture2D> sTexCache;
static std::map<std::string, std::array<int, 4>> sSpriteRects; // atlas sprites ("hud/hearts:half"): x y w h
static bool sTexScanned = false;

// Mouse
enum DragMode
{
    DRAG_NONE,
    DRAG_MOVE,
    DRAG_RESIZE,
};
static DragMode sDrag = DRAG_NONE;
static ImVec2 sDragMouse;
static HudItem sDragStart;

/* Undo: a copy of the items before each change. A change is seen at the end of
 * a frame in which nothing is being dragged or typed, so a whole drag (on the
 * canvas or a field) is one step. Opening another HUD clears it. */
struct HudSnapshot
{
    std::vector<HudItem> items;
    int sel;
};
static const size_t kMaxUndo = 200;
static std::vector<HudSnapshot> sUndo, sRedo;
static HudSnapshot sStable; // the items as they were after the last step
static bool sFocused = false;

static bool SameItem(const HudItem& a, const HudItem& b)
{
    return !strcmp(a.name, b.name) && !strcmp(a.texName, b.texName) && a.anchor == b.anchor &&
           a.visible == b.visible && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h && a.scale == b.scale &&
           a.srcX == b.srcX && a.srcY == b.srcY && a.srcW == b.srcW && a.srcH == b.srcH && a.color.r == b.color.r &&
           a.color.g == b.color.g && a.color.b == b.color.b && a.color.a == b.color.a && a.type == b.type &&
           a.font == b.font && a.textScale == b.textScale && !strcmp(a.text, b.text);
}

static bool SameItems(const std::vector<HudItem>& a, const std::vector<HudItem>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (!SameItem(a[i], b[i]))
            return false;
    return true;
}

static void History_Reset()
{
    sUndo.clear();
    sRedo.clear();
    sStable = { sItems, sSel };
}

// End of a frame: a finished change becomes a step.
static void History_Commit()
{
    if (sDrag != DRAG_NONE || ImGui::IsAnyItemActive())
        return; // still dragging or typing
    if (SameItems(sItems, sStable.items))
    {
        sStable.sel = sSel;
        return;
    }
    sUndo.push_back(sStable);
    if (sUndo.size() > kMaxUndo)
        sUndo.erase(sUndo.begin());
    sRedo.clear();
    sStable = { sItems, sSel };
}

static void History_Step(std::vector<HudSnapshot>& from, std::vector<HudSnapshot>& to, const char* what)
{
    if (from.empty() || sDrag != DRAG_NONE)
        return;
    to.push_back({ sItems, sSel });
    HudSnapshot s = from.back();
    from.pop_back();
    sItems = s.items;
    sSel = s.sel < (int)sItems.size() ? s.sel : -1;
    sStable = { sItems, sSel };
    sDirty = true;
    sStatus = std::string(what) + " (" + std::to_string(from.size()) + " more)";
}

static void Undo() { History_Step(sUndo, sRedo, "Undo"); }
static void Redo() { History_Step(sRedo, sUndo, "Redo"); }

static void UndoKeys()
{
    ImGuiIO& io = ImGui::GetIO();
    sFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    if (!sFocused || io.WantTextInput || !(io.KeyCtrl || io.KeySuper))
        return; // a text field has its own undo
    if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
        io.KeyShift ? Redo() : Undo();
    else if (ImGui::IsKeyPressed(ImGuiKey_Y, false))
        Redo();
}

/* ========================================================================= */
/* Files                                                                     */
/* ========================================================================= */

static std::string AssetPath(const std::string& rel)
{
    return std::string(Engine_GetAssetPath(rel.c_str())); // copy: static buffer
}

static void ScanTextures()
{
    sTexNames.clear();
    sTexFiles.clear();
    sSpriteRects.clear();

    fs::path root = AssetPath("textures");
    std::error_code ec;
    if (!fs::exists(root, ec))
    {
        sTexScanned = true;
        return;
    }

    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
    {
        if (!it->is_regular_file())
            continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".png" && ext != ".jpg" && ext != ".jpeg")
            continue;

        // The same name as tex2c.py gives it: path under textures/, no extension.
        fs::path rel = fs::relative(it->path(), root, ec);
        std::string name = (rel.parent_path() / rel.stem()).generic_string();
        sTexNames.push_back(name);
        sTexFiles[name] = it->path().string();

        // its atlas' sprites (Atlas Editor), as "<image>:<sprite>"
        std::vector<AtlasSprite> sprites;
        if (Atlas_Read(Atlas_PathFor(it->path().string()), sprites))
            for (const AtlasSprite& s : sprites)
            {
                std::string full = name + ":" + s.name;
                sTexNames.push_back(full);
                sSpriteRects[full] = { s.x, s.y, s.w, s.h };
            }
    }
    std::sort(sTexNames.begin(), sTexNames.end());
    sTexScanned = true;
}

static const Texture2D* GetTexture(const std::string& name)
{
    if (name.empty())
        return nullptr;
    size_t colon = name.find(':');
    if (colon != std::string::npos)
        return GetTexture(name.substr(0, colon)); // a sprite: its atlas' image

    auto cached = sTexCache.find(name);
    if (cached != sTexCache.end())
        return cached->second.id > 0 ? &cached->second : nullptr;

    Texture2D tex = {};
    auto file = sTexFiles.find(name);
    if (file != sTexFiles.end())
    {
        tex = LoadTexture(file->second.c_str());
        if (tex.id > 0)
            SetTextureFilter(tex, TEXTURE_FILTER_POINT); // the HUD draws with nearest on 3DS/Wii
    }
    sTexCache[name] = tex;
    return tex.id > 0 ? &sTexCache[name] : nullptr;
}

/* The game's fonts (font.h): the same table the game draws with. */
static bool IsSprite(const char* texName) { return strchr(texName, ':') != nullptr; }

/* An item's texture by name: an image, or an atlas sprite, whose pixels come
 * from the atlas (as in the game). */
static void SetItemTexture(HudItem& it, const std::string& name)
{
    bool wasSprite = IsSprite(it.texName);
    snprintf(it.texName, sizeof(it.texName), "%s", name.c_str());
    auto r = sSpriteRects.find(name);
    if (r != sSpriteRects.end())
    {
        it.srcX = (s16)r->second[0];
        it.srcY = (s16)r->second[1];
        it.srcW = (s16)r->second[2];
        it.srcH = (s16)r->second[3];
    }
    else if (wasSprite)
    {
        it.srcX = it.srcY = it.srcW = it.srcH = 0;
    }
}

static const Texture2D* GetFont(int font)
{
    nTex* tex = Font_Texture(Font_Get((u8)font));
    if (tex->gpu.id == 0)
        return nullptr;
    SetTextureFilter(tex->gpu, TEXTURE_FILTER_POINT); // the HUD draws with nearest on 3DS/Wii
    return &tex->gpu;
}

/* The item with a text item's measured size, ready for Hud_ElementRect. */
static HudItem Measured(const HudItem& it)
{
    return Hud_ItemWithTextSize(&it);
}

struct CanvasGlyphs
{
    ImDrawList* dl;
    const Texture2D* font;
    ImVec2 origin;
    ImU32 color;
    ImU32 shadow;
    float shadowOffset;
};

static void CanvasGlyph(void* user, s16 srcX, s16 srcY, s16 srcW, s16 srcH, f32 x, f32 y, f32 w, f32 h)
{
    CanvasGlyphs* g = (CanvasGlyphs*)user;
    float tw = (float)g->font->width, th = (float)g->font->height;
    ImVec2 uv0(srcX / tw, srcY / th), uv1((srcX + srcW) / tw, (srcY + srcH) / th);
    ImVec2 p0(g->origin.x + x, g->origin.y + y), p1(p0.x + w, p0.y + h);
    float so = g->shadowOffset;
    g->dl->AddImage((ImTextureID)(intptr_t)g->font->id, ImVec2(p0.x + so, p0.y + so), ImVec2(p1.x + so, p1.y + so), uv0, uv1, g->shadow);
    g->dl->AddImage((ImTextureID)(intptr_t)g->font->id, p0, p1, uv0, uv1, g->color);
}

/* Draws a text on the canvas: canvasScale = canvas pixels per font pixel. */
static void DrawCanvasText(ImDrawList* dl, const char* text, int font, ImVec2 origin, float canvasScale, nColor c)
{
    const Texture2D* f = GetFont(font);
    if (!f)
        return;
    CanvasGlyphs g = { dl, f, origin, IM_COL32(c.r, c.g, c.b, c.a), IM_COL32(0, 0, 0, c.a * 150 / 255), 1.5f * canvasScale };
    Hud_LayoutText(text, Font_Get((u8)font), canvasScale, CanvasGlyph, &g);
}

static std::vector<std::string> ListLayouts()
{
    std::vector<std::string> names;
    std::error_code ec;
    fs::path dir = AssetPath("hud");
    if (fs::exists(dir, ec))
    {
        for (auto& entry : fs::directory_iterator(dir, ec))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".nhud")
                names.push_back(entry.path().stem().string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

static void OpenLayout(const std::string& name)
{
    sItems.clear();
    sSel = -1;
    sDirty = false;
    sLayoutName = name;

    HudLayout layout;
    if (HudLayout_Read(AssetPath("hud/" + name + ".nhud").c_str(), &layout) >= 0)
    {
        sItems.assign(layout.elements, layout.elements + layout.count);
        HudLayout_Free(&layout);
        sStatus = "Opened " + name + ".nhud";
    }
    else
    {
        sStatus = "New HUD '" + name + "' (not saved yet)";
    }
    if (!sTexScanned)
        ScanTextures();
    for (HudItem& it : sItems)
    {
        it.tex = nullptr; // runtime only
        if (IsSprite(it.texName))
            SetItemTexture(it, it.texName); // the atlas as it is now
    }
    History_Reset();

    // the bottom screen's HUD is seen at its own size; another leaves it
    if (name == sBottomName)
        sScreen = kScreenBottom;
    else if (sScreen == kScreenBottom)
        sScreen = 0;
    if (name == sBottomName)
        sStatus += ": the 3DS bottom screen (320x240). Wii and PC do not show it; while it is empty "
                   "the 3DS shows the debug console there.";
}

static bool ValidHudName(const char* s)
{
    if (!s[0])
        return false;
    for (const char* c = s; *c; c++)
        if (!isalnum((unsigned char)*c) && *c != '_' && *c != '-')
            return false;
    return true;
}

static bool HudExists(const std::string& name)
{
    std::error_code ec;
    return fs::exists(AssetPath("hud/" + name + ".nhud"), ec);
}

static void WriteEmptyHud(const std::string& name)
{
    std::error_code ec;
    fs::create_directories(AssetPath("hud"), ec);
    HudLayout layout = {};
    snprintf(layout.name, sizeof(layout.name), "%s", name.c_str());
    HudLayout_Write(AssetPath("hud/" + name + ".nhud").c_str(), &layout);
}

// The two HUDs' names, and their files (made empty if missing): they always exist.
static void ReadHudNames()
{
    sTopName = Project_HudName(false);
    sBottomName = Project_HudName(true);
    sNamesRead = true;
    for (const std::string& name : { sTopName, sBottomName })
        if (!HudExists(name))
            WriteEmptyHud(name);
    if (sLayoutName.empty())
        OpenLayout(sTopName);
}

static std::string HudLabel(const std::string& name)
{
    if (name == sTopName)
        return name + "  (top: the screen)";
    if (name == sBottomName)
        return name + "  (bottom: 3DS bottom screen)";
    return name;
}

static void RenameHud(const std::string& from, const std::string& to)
{
    std::error_code ec;
    fs::rename(AssetPath("hud/" + from + ".nhud"), AssetPath("hud/" + to + ".nhud"), ec);
    if (ec)
    {
        sStatus = "Could not rename " + from + ": " + ec.message();
        return;
    }
    bool top = from == sTopName, bottom = from == sBottomName;
    if ((top || bottom) && !Project_SetHudName(bottom, to))
    {
        fs::rename(AssetPath("hud/" + to + ".nhud"), AssetPath("hud/" + from + ".nhud"), ec); // back
        sStatus = "Could not write config/game.h: not renamed.";
        return;
    }
    if (top)
        sTopName = to;
    if (bottom)
        sBottomName = to;
    if (sLayoutName == from)
        sLayoutName = to;
    sStatus = "Renamed " + from + " to " + to + "." +
              (top || bottom ? std::string(" HUD_") + (top ? "TOP" : "BOTTOM") + " follows by itself;" : "") +
              " code that names \"" + from + "\" must change. The game takes it at its next build.";
}

static void SaveLayout()
{
    if (sLayoutName.empty())
        return;

    std::error_code ec;
    fs::create_directories(AssetPath("hud"), ec);

    HudLayout layout = {};
    snprintf(layout.name, sizeof(layout.name), "%s", sLayoutName.c_str());
    layout.count = (u16)sItems.size();
    layout.elements = sItems.empty() ? nullptr : sItems.data();

    std::string path = AssetPath("hud/" + sLayoutName + ".nhud");
    int result = HudLayout_Write(path.c_str(), &layout);
    if (result >= 0)
    {
        sDirty = false;
        sStatus = "Saved " + sLayoutName + ".nhud (" + std::to_string(result) + " items)";
    }
    else
    {
        sStatus = "Could not save " + path;
    }
}

/* ========================================================================= */
/* Items                                                                     */
/* ========================================================================= */

static bool NameTaken(const char* name, int except)
{
    for (int i = 0; i < (int)sItems.size(); i++)
        if (i != except && strcmp(sItems[i].name, name) == 0)
            return true;
    return false;
}

static void UniqueName(char* name, size_t size, const char* base, int except)
{
    snprintf(name, size, "%s", base);
    for (int n = 1; NameTaken(name, except); n++)
        snprintf(name, size, "%s%d", base, n);
}

static void SizeFromTexture(HudItem* it)
{
    const Texture2D* tex = GetTexture(it->texName);
    if (!tex)
        return;
    // One texture pixel = one unit of the 640x480 canvas.
    it->w = (float)(it->srcW > 0 ? it->srcW : tex->width);
    it->h = (float)(it->srcH > 0 ? it->srcH : tex->height);
}

static void AddItem(const std::string& texName)
{
    HudItem it = {};
    std::string base = texName.substr(texName.find_last_of("/:") + 1);
    UniqueName(it.name, sizeof(it.name), base.c_str(), -1);
    SetItemTexture(it, texName);
    it.anchor = HUD_ANCHOR_TOP_LEFT;
    it.visible = 1;
    it.x = 16.0f;
    it.y = 16.0f;
    it.w = it.h = 32.0f;
    it.scale = 1.0f;
    it.color = (nColor){ 255, 255, 255, 255 };
    SizeFromTexture(&it);
    sItems.push_back(it);
    sSel = (int)sItems.size() - 1;
    sDirty = true;
}

static void AddText(bool messageBox)
{
    HudItem it = {};
    UniqueName(it.name, sizeof(it.name), messageBox ? "message" : "text", -1);
    it.type = messageBox ? HUD_ITEM_MESSAGE : HUD_ITEM_TEXT;
    it.visible = 1;
    it.font = 0;
    it.textScale = 2.0f;
    it.scale = 1.0f;
    it.color = (nColor){ 255, 255, 255, 255 };
    if (messageBox)
    {
        // Where the dialogue used to be: bottom of the screen.
        it.anchor = HUD_ANCHOR_BOTTOM;
        it.w = 512.0f;
        it.h = 112.0f;
        it.y = -24.0f;
    }
    else
    {
        it.anchor = HUD_ANCHOR_CENTER; // offset 0,0 = the middle of the screen
        snprintf(it.text, sizeof(it.text), "Text");
    }
    sItems.push_back(it);
    sSel = (int)sItems.size() - 1;
    sDirty = true;
}

static bool HasMessageBox()
{
    for (const HudItem& it : sItems)
        if (it.type == HUD_ITEM_MESSAGE)
            return true;
    return false;
}

/* Import image...: copies a PNG/JPG the user picks into assets/textures/hud
 * (a file and C name: lower case, letters, digits and _) and rescans. The
 * game takes it in at its next build (Play builds). Says so if it is too
 * big for the 3DS (1024 at most a side) or big for a HUD. Returns the new
 * texture's name, or "" (cancelled or failed: sStatus says why). */
static std::string ImportImage()
{
    nfdchar_t* path = NULL;
    nfdfilteritem_t filter = { "Image", "png,jpg,jpeg" };
    if (NFD_OpenDialog(&path, &filter, 1, NULL) != NFD_OKAY)
        return "";
    fs::path src = path;
    NFD_FreePath(path);

    std::string base;
    for (char c : src.stem().string())
        base += isalnum((unsigned char)c) ? (char)tolower((unsigned char)c) : '_';
    if (base.empty() || isdigit((unsigned char)base[0]))
        base = "img_" + base;
    std::string ext = src.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    fs::path dir = fs::path(AssetPath("textures")) / "hud";
    std::error_code ec;
    fs::create_directories(dir, ec);
    fs::path dst = dir / (base + ext);
    for (int n = 2; fs::exists(dst, ec) && !fs::equivalent(src, dst, ec); n++)
        dst = dir / (base + "_" + std::to_string(n) + ext); // never over another image
    if (!fs::exists(dst, ec))
        fs::copy_file(src, dst, ec);
    if (ec)
    {
        sStatus = "Could not copy " + src.filename().string() + ": " + ec.message();
        return "";
    }

    for (auto& kv : sTexCache)
        if (kv.second.id > 0)
            UnloadTexture(kv.second);
    sTexCache.clear();
    ScanTextures();

    std::string name = "hud/" + dst.stem().string();
    const Texture2D* tex = GetTexture(name);
    if (!tex)
    {
        sStatus = "Imported " + name + ", but it could not be read as an image.";
        return name;
    }
    int kb = tex->width * tex->height * 4 / 1024;
    sStatus = "Imported " + name + " (" + std::to_string(tex->width) + "x" + std::to_string(tex->height) +
              "): in the game from its next build (Play builds).";
    if (tex->width > 1024 || tex->height > 1024)
        sStatus += " WARNING: bigger than 1024 on a side: the 3DS cannot show it. Make it smaller.";
    else if (tex->width * tex->height > 256 * 256)
        sStatus += " Note: big for a HUD image (" + std::to_string(kb) +
                   " KB on Wii/3DS); smaller is better if it can be.";
    return name;
}

/* A grid of every texture in assets/textures. Returns the picked name, or "". */
static std::string TextureGrid(const char* current)
{
    std::string picked;
    if (ImGui::Button("Import image..."))
        picked = ImportImage(); // picked at once
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Copies a PNG or JPG into the project (assets/textures/hud)");
    if (!sStatus.empty() && sStatus.rfind("Imported", 0) == 0)
        ImGui::TextWrapped("%s", sStatus.c_str());
    if (!picked.empty())
        return picked;
    if (sTexNames.empty())
    {
        ImGui::TextDisabled("No images yet: Import image... adds one.");
        return picked;
    }

    static std::string deleteImage, deleteFile;
    static std::vector<std::string> deleteUsers;
    std::string deleteAsk;
    static std::string renameImage, renameFile;
    std::string renameAsk;

    const float cell = 56.0f;
    int perRow = std::max(1, (int)(400.0f / (cell + ImGui::GetStyle().ItemSpacing.x + 8.0f)));
    ImGui::BeginChild("##texgrid", ImVec2(420, std::min(340.0f, ((float)sTexNames.size() / perRow + 1) * (cell + 16))));
    for (int i = 0; i < (int)sTexNames.size(); i++)
    {
        const std::string& name = sTexNames[i];
        const Texture2D* tex = GetTexture(name);
        ImGui::PushID(i);
        bool isCurrent = current && name == current;
        if (isCurrent)
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        auto sprite = sSpriteRects.find(name);
        bool clicked;
        int shownW = tex ? tex->width : 0, shownH = tex ? tex->height : 0;
        if (tex && sprite != sSpriteRects.end())
        {
            const std::array<int, 4>& r = sprite->second;
            ImVec2 uv0(r[0] / (float)tex->width, r[1] / (float)tex->height);
            ImVec2 uv1((r[0] + r[2]) / (float)tex->width, (r[1] + r[3]) / (float)tex->height);
            clicked = ImGui::ImageButton("##t", (ImTextureID)(intptr_t)tex->id, ImVec2(cell, cell), uv0, uv1);
            shownW = r[2];
            shownH = r[3];
        }
        else
        {
            clicked = tex ? rlImGuiImageButtonSize("##t", tex, Vector2{ cell, cell })
                          : ImGui::Button("?", ImVec2(cell + 8, cell + 8));
        }
        if (isCurrent)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\n%dx%d\nRight-click: rename, delete", name.c_str(), shownW, shownH);
        if (clicked)
            picked = name;
        if (ImGui::BeginPopupContextItem("##texmenu"))
        {
            std::string image = name.substr(0, name.find(':')); // a sprite: its sheet
            std::string label = "Delete image " + image + "...";
            std::string renameLabel = "Rename image " + image + "...";
            if (ImGui::MenuItem(renameLabel.c_str()))
                renameAsk = image;
            if (ImGui::MenuItem(label.c_str()))
                deleteAsk = image;
            if (image != name)
                ImGui::TextDisabled("(the whole sheet with all its sprites;\n one sprite goes in the Atlas Editor)");
            ImGui::EndPopup();
        }
        ImGui::PopID();
        if ((i + 1) % perRow != 0 && i + 1 < (int)sTexNames.size())
            ImGui::SameLine();
    }
    ImGui::EndChild();

    // Delete image...: asks first (the same window as the Atlas Editor's)
    if (!deleteAsk.empty() && sTexFiles.count(deleteAsk))
    {
        deleteImage = deleteAsk;
        deleteFile = sTexFiles[deleteAsk];
        deleteUsers = Atlas_ImageUsers(deleteImage);
        for (const HudItem& it : sItems) // the open HUD, saved or not
        {
            std::string tex = it.texName;
            if (sDirty && (tex == deleteImage || tex.rfind(deleteImage + ":", 0) == 0))
                deleteUsers.push_back(sLayoutName + " (not saved): " + it.name);
        }
        ImGui::OpenPopup("Delete image?##hud");
    }
    Atlas_DeleteImagePopup("Delete image?##hud", deleteImage, deleteFile, deleteUsers, &sStatus);

    if (!renameAsk.empty() && sTexFiles.count(renameAsk))
    {
        renameImage = renameAsk;
        renameFile = sTexFiles[renameAsk];
        ImGui::OpenPopup("Rename image##hud");
    }
    Atlas_RenameImagePopup("Rename image##hud", renameImage, renameFile, &sStatus);
    return picked;
}

/* ========================================================================= */
/* Canvas                                                                    */
/* ========================================================================= */

static void DrawCanvas()
{
    const PreviewScreen& scr = kScreens[sScreen];
    ImVec2 avail = ImGui::GetContentRegionAvail();
    avail.y = std::max(avail.y, 120.0f);

    // Fit the screen into the area, keeping its shape.
    float k = std::min(avail.x / scr.w, avail.y / scr.h);
    ImVec2 size(scr.w * k, scr.h * k);
    ImVec2 cursor = ImGui::GetCursorScreenPos();
    ImVec2 o(cursor.x + (avail.x - size.x) * 0.5f, cursor.y + (avail.y - size.y) * 0.5f);

    ImGui::InvisibleButton("##hudcanvas", avail, ImGuiButtonFlags_MouseButtonLeft);
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), IM_COL32(40, 46, 58, 255));
    dl->PushClipRect(o, ImVec2(o.x + size.x, o.y + size.y), true);

    // Items, back to front.
    std::vector<ImVec4> rects(sItems.size());
    for (int i = 0; i < (int)sItems.size(); i++)
    {
        HudItem& it = sItems[i];
        HudItem m = Measured(it);
        float x, y, w, h;
        Hud_ElementRect(&m, scr.w, scr.h, &x, &y, &w, &h);
        ImVec2 p0(o.x + x * k, o.y + y * k);
        ImVec2 p1(o.x + (x + w) * k, o.y + (y + h) * k);
        rects[i] = ImVec4(p0.x, p0.y, p1.x, p1.y);
        float fontScale = it.textScale * (scr.h / HUD_VIRTUAL_H) * k; // canvas px per font px

        if (it.type == HUD_ITEM_MESSAGE)
        {
            dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 70));
            dl->AddRect(p0, p1, IM_COL32(120, 200, 255, it.visible ? 200 : 80));
            dl->PushClipRect(p0, p1, true);
            if (it.visible)
                DrawCanvasText(dl, "Message box (message.c)\nThe dialogue starts here.\n4 lines is the max amount\nthat´s properly supported", it.font, p0, fontScale, (nColor){ 255, 255, 255, 255 });
            dl->PopClipRect();
            continue;
        }

        if (!it.visible)
        {
            dl->AddRect(p0, p1, IM_COL32(150, 150, 150, 120));
            continue;
        }

        if (it.type == HUD_ITEM_TEXT)
        {
            DrawCanvasText(dl, it.text, it.font, p0, fontScale, it.color);
            continue;
        }

        const Texture2D* tex = GetTexture(it.texName);
        if (tex)
        {
            float sw = (float)(it.srcW > 0 ? it.srcW : tex->width);
            float sh = (float)(it.srcH > 0 ? it.srcH : tex->height);
            ImVec2 uv0(it.srcX / (float)tex->width, it.srcY / (float)tex->height);
            ImVec2 uv1((it.srcX + sw) / (float)tex->width, (it.srcY + sh) / (float)tex->height);
            dl->AddImage((ImTextureID)(intptr_t)tex->id, p0, p1, uv0, uv1,
                         IM_COL32(it.color.r, it.color.g, it.color.b, it.color.a));
        }
        else
        {
            dl->AddRectFilled(p0, p1, IM_COL32(200, 60, 60, 120));
            dl->AddText(p0, IM_COL32(255, 255, 255, 255), "missing texture");
        }
    }

    // Anchor points.
    if (sShowAnchors)
    {
        for (int a = 0; a < HUD_ANCHOR_COUNT; a++)
        {
            ImVec2 p(o.x + (a % 3) * 0.5f * size.x, o.y + (a / 3) * 0.5f * size.y);
            bool selAnchor = sSel >= 0 && sItems[sSel].anchor == a;
            dl->AddCircleFilled(p, selAnchor ? 5.0f : 3.0f, selAnchor ? IM_COL32(255, 210, 40, 255) : IM_COL32(255, 255, 255, 90));
        }
    }

    // Selection.
    const float handle = 7.0f;
    if (sSel >= 0 && sSel < (int)sItems.size())
    {
        ImVec4 r = rects[sSel];
        dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.z, r.w), IM_COL32(255, 210, 40, 255), 0.0f, 0, 2.0f);
        dl->AddRectFilled(ImVec2(r.z - handle, r.w - handle), ImVec2(r.z + handle * 0.3f, r.w + handle * 0.3f), IM_COL32(255, 210, 40, 255));
        // Line from the anchor point to the item.
        const HudItem& it = sItems[sSel];
        ImVec2 ap(o.x + (it.anchor % 3) * 0.5f * size.x, o.y + (it.anchor / 3) * 0.5f * size.y);
        ImVec2 corner(r.x + (r.z - r.x) * (it.anchor % 3) * 0.5f, r.y + (r.w - r.y) * (it.anchor / 3) * 0.5f);
        dl->AddLine(ap, corner, IM_COL32(255, 210, 40, 140), 1.0f);
    }

    dl->PopClipRect();
    dl->AddRect(o, ImVec2(o.x + size.x, o.y + size.y), IM_COL32(255, 255, 255, 60));

    // Mouse: one canvas pixel = 1/k screen pixels = 480/(screenH*k) units.
    ImVec2 mouse = ImGui::GetIO().MousePos;
    float unitsPerPixel = HUD_VIRTUAL_H / (scr.h * k);

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        sDrag = DRAG_NONE;
        if (sSel >= 0 && sSel < (int)sItems.size())
        {
            ImVec4 r = rects[sSel];
            if (fabsf(mouse.x - r.z) <= handle && fabsf(mouse.y - r.w) <= handle)
                sDrag = DRAG_RESIZE;
        }
        if (sDrag == DRAG_NONE)
        {
            int hit = -1;
            for (int i = (int)sItems.size() - 1; i >= 0 && hit < 0; i--)
            {
                ImVec4 r = rects[i];
                if (mouse.x >= r.x && mouse.x <= r.z && mouse.y >= r.y && mouse.y <= r.w)
                    hit = i;
            }
            sSel = hit;
            if (hit >= 0)
                sDrag = DRAG_MOVE;
        }
        if (sDrag != DRAG_NONE)
        {
            sDragMouse = mouse;
            sDragStart = sItems[sSel];
        }
    }

    if (sDrag != DRAG_NONE && sSel >= 0 && sSel < (int)sItems.size())
    {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            float du = (mouse.x - sDragMouse.x) * unitsPerPixel;
            float dv = (mouse.y - sDragMouse.y) * unitsPerPixel;
            bool snap = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeySuper;
            HudItem& it = sItems[sSel];
            if (sDrag == DRAG_MOVE)
            {
                it.x = sDragStart.x + du;
                it.y = sDragStart.y + dv;
                if (snap)
                {
                    it.x = roundf(it.x / 8.0f) * 8.0f;
                    it.y = roundf(it.y / 8.0f) * 8.0f;
                }
            }
            else
            {
                // The handle is the bottom-right corner: the left/top edges stay,
                // the right/bottom edges follow the mouse. With the item's pivot at
                // its anchor (col/row 0, 0.5, 1), that means w += d and x += col * d.
                float colF = (it.anchor % 3) * 0.5f;
                float rowF = (it.anchor / 3) * 0.5f;
                if (it.type == HUD_ITEM_TEXT)
                {
                    // Text: the handle scales the text; its box follows.
                    HudItem start = Measured(sDragStart);
                    float r = std::max(0.05f, (start.w + du) / std::max(1.0f, start.w));
                    it.textScale = sDragStart.textScale * r;
                    if (snap)
                        it.textScale = std::max(0.25f, roundf(it.textScale * 4.0f) / 4.0f);
                    HudItem now = Measured(it);
                    it.x = sDragStart.x + colF * (now.w - start.w);
                    it.y = sDragStart.y + rowF * (now.h - start.h);
                }
                else if (!ImGui::GetIO().KeyAlt)
                {
                    // Image / box: the handle changes Scale (same for w and h); the base size stays.
                    float k0 = sDragStart.scale > 0.0f ? sDragStart.scale : 1.0f;
                    float w0 = sDragStart.w * k0, h0 = sDragStart.h * k0;
                    float k = k0 * std::max(0.01f, (w0 + du) / std::max(1.0f, w0));
                    if (snap)
                        k = std::max(0.125f, roundf(k * 8.0f) / 8.0f);
                    it.scale = k;
                    it.x = sDragStart.x + colF * (sDragStart.w * k - w0);
                    it.y = sDragStart.y + rowF * (sDragStart.h * k - h0);
                }
                else
                {
                    // Alt: change the base size (w/h) instead; Scale stays.
                    float k0 = sDragStart.scale > 0.0f ? sDragStart.scale : 1.0f;
                    du /= k0;
                    dv /= k0;
                    float w = std::max(1.0f, sDragStart.w + du);
                    float h = std::max(1.0f, sDragStart.h + dv);
                    if (ImGui::GetIO().KeyShift && sDragStart.w > 0.0f)
                        h = std::max(1.0f, w * (sDragStart.h / sDragStart.w)); // keep the shape
                    if (snap)
                    {
                        w = std::max(1.0f, roundf(w));
                        h = std::max(1.0f, roundf(h));
                    }
                    it.w = w;
                    it.h = h;
                    it.x = sDragStart.x + colF * (w - sDragStart.w) * k0;
                    it.y = sDragStart.y + rowF * (h - sDragStart.h) * k0;
                }
            }
            if (memcmp(&it, &sDragStart, sizeof(HudItem)) != 0)
                sDirty = true;
        }
        else
        {
            sDrag = DRAG_NONE;
        }
    }

    // Keys while the canvas is hovered: arrows nudge, Delete removes.
    if (hovered && sSel >= 0 && sSel < (int)sItems.size() && !ImGui::GetIO().WantTextInput)
    {
        float step = ImGui::GetIO().KeyShift ? 8.0f : 1.0f;
        HudItem& it = sItems[sSel];
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) { it.x -= step; sDirty = true; }
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) { it.x += step; sDirty = true; }
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { it.y -= step; sDirty = true; }
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { it.y += step; sDirty = true; }
        if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))
        {
            sItems.erase(sItems.begin() + sSel);
            sSel = -1;
            sDirty = true;
        }
    }

    if (hovered && sSel >= 0 && sSel < (int)sItems.size() && sDrag == DRAG_NONE)
    {
        ImVec4 r = rects[sSel];
        if (fabsf(mouse.x - r.z) <= handle && fabsf(mouse.y - r.w) <= handle)
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    }
}

/* ========================================================================= */
/* Panels                                                                    */
/* ========================================================================= */

static void DrawFileBar()
{
    std::vector<std::string> layouts = ListLayouts();
    std::string preview = sLayoutName.empty() ? "(open a HUD)" : HudLabel(sLayoutName) + (sDirty ? " *" : "");
    bool fixed = sLayoutName == sTopName || sLayoutName == sBottomName;

    ImGui::SetNextItemWidth(300);
    if (ImGui::BeginCombo("##hudfile", preview.c_str()))
    {
        // the two that are always there first, then the others
        for (const std::string& name : { sTopName, sBottomName })
            if (ImGui::Selectable(HudLabel(name).c_str(), name == sLayoutName))
                OpenLayout(name);
        ImGui::Separator();
        bool others = false;
        for (const std::string& name : layouts)
        {
            if (name == sTopName || name == sBottomName)
                continue;
            others = true;
            if (ImGui::Selectable(name.c_str(), name == sLayoutName))
                OpenLayout(name);
        }
        if (!others)
            ImGui::TextDisabled("No other HUDs (New makes one).");
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    if (ImGui::Button("New"))
        ImGui::OpenPopup("New HUD");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Another HUD for the screen; the game shows it with HudCtx_Load(&play->hudCtx, \"name\")");

    ImGui::SameLine();
    ImGui::BeginDisabled(sLayoutName.empty());
    if (ImGui::Button("Rename"))
        ImGui::OpenPopup("Rename HUD");
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(sLayoutName.empty() || fixed);
    if (ImGui::Button("Delete"))
        ImGui::OpenPopup("Delete HUD");
    ImGui::EndDisabled();
    if (fixed && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("The top and bottom HUDs are always there: they can be renamed, not deleted");

    ImGui::SameLine();
    ImGui::BeginDisabled(sLayoutName.empty());
    if (ImGui::Button("Save"))
        SaveLayout();
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(sUndo.empty());
    if (ImGui::Button("Undo"))
        Undo();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Cmd/Ctrl+Z");
    ImGui::SameLine();
    ImGui::BeginDisabled(sRedo.empty());
    if (ImGui::Button("Redo"))
        Redo();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Shift+Cmd/Ctrl+Z or Ctrl+Y");

    ImGui::SameLine();
    if (ImGui::Button("Rescan textures"))
    {
        for (auto& kv : sTexCache)
            if (kv.second.id > 0)
                UnloadTexture(kv.second);
        sTexCache.clear();
        ScanTextures();
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(190);
    if (ImGui::BeginCombo("##screen", kScreens[sScreen].name))
    {
        for (int i = 0; i < kScreenCount; i++)
            if (ImGui::Selectable(kScreens[i].name, i == sScreen))
                sScreen = i;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::Checkbox("Anchors", &sShowAnchors);

    if (ImGui::BeginPopup("New HUD"))
    {
        static char name[32] = "";
        ImGui::TextUnformatted("Name (letters, digits, _ and -):");
        ImGui::SetNextItemWidth(200);
        bool enter = ImGui::InputText("##newname", name, sizeof(name), ImGuiInputTextFlags_EnterReturnsTrue);
        bool taken = HudExists(name);
        bool valid = ValidHudName(name) && !taken;
        if (taken)
            ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "There is a HUD with that name.");
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Create") || (enter && valid))
        {
            WriteEmptyHud(name);
            OpenLayout(name);
            sStatus = std::string("New HUD ") + name + ". The game shows it with HudCtx_Load(&play->hudCtx, \"" +
                      name + "\").";
            name[0] = '\0';
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("Rename HUD"))
    {
        static char name[32] = "";
        static std::string forName;
        if (forName != sLayoutName)
        {
            snprintf(name, sizeof(name), "%s", sLayoutName.c_str());
            forName = sLayoutName;
        }
        ImGui::Text("Rename %s to:", sLayoutName.c_str());
        ImGui::SetNextItemWidth(200);
        bool enter = ImGui::InputText("##renamename", name, sizeof(name), ImGuiInputTextFlags_EnterReturnsTrue);
        bool same = sLayoutName == name;
        bool taken = !same && HudExists(name);
        bool valid = ValidHudName(name) && !taken && !same;
        if (taken)
            ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "There is a HUD with that name.");
        ImGui::BeginDisabled(!valid);
        if (ImGui::Button("Rename") || (enter && valid))
        {
            if (sDirty)
                SaveLayout(); // the changes go with it
            RenameHud(sLayoutName, name);
            forName.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (ImGui::BeginPopup("Delete HUD"))
    {
        ImGui::Text("Delete %s? Its file goes; this cannot be undone.", sLayoutName.c_str());
        if (ImGui::Button("Delete"))
        {
            std::error_code ec;
            std::string gone = sLayoutName;
            fs::remove(AssetPath("hud/" + gone + ".nhud"), ec);
            sLayoutName.clear();
            OpenLayout(sTopName);
            sStatus = ec ? "Could not delete " + gone + ": " + ec.message() : "Deleted " + gone + ".";
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (!sStatus.empty())
        ImGui::TextDisabled("%s", sStatus.c_str());
}

static void DrawItemList()
{
    ImGui::SeparatorText("Items");

    ImGui::BeginDisabled(sLayoutName.empty());
    if (ImGui::Button("+ Image"))
        ImGui::OpenPopup("Add image");
    ImGui::SameLine();
    if (ImGui::Button("+ Text"))
        AddText(false);
    ImGui::SameLine();
    ImGui::BeginDisabled(HasMessageBox());
    if (ImGui::Button("+ Message box"))
        AddText(true);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Where message.c draws the dialogue (one per HUD)");
    ImGui::EndDisabled();

    if (ImGui::BeginPopup("Add image"))
    {
        std::string picked = TextureGrid(nullptr);
        if (!picked.empty())
        {
            AddItem(picked);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    bool haveSel = sSel >= 0 && sSel < (int)sItems.size();
    ImGui::SameLine();
    ImGui::BeginDisabled(!haveSel || sSel == 0);
    if (ImGui::ArrowButton("##up", ImGuiDir_Up))
    {
        std::swap(sItems[sSel], sItems[sSel - 1]);
        sSel--;
        sDirty = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!haveSel || sSel + 1 >= (int)sItems.size());
    if (ImGui::ArrowButton("##down", ImGuiDir_Down))
    {
        std::swap(sItems[sSel], sItems[sSel + 1]);
        sSel++;
        sDirty = true;
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Draw order: lower in the list = drawn on top");

    ImGui::BeginChild("##items", ImVec2(0, 160), ImGuiChildFlags_Borders);
    int removeAt = -1;
    for (int i = 0; i < (int)sItems.size(); i++)
    {
        ImGui::PushID(i);
        char label[96];
        static const char* kTypeTag[HUD_ITEM_TYPE_COUNT] = { "[img] ", "[txt] ", "[msg] " };
        snprintf(label, sizeof(label), "%s%s%s", kTypeTag[sItems[i].type < HUD_ITEM_TYPE_COUNT ? sItems[i].type : 0],
                 sItems[i].name, sItems[i].visible ? "" : "  (hidden)");
        if (ImGui::Selectable(label, i == sSel))
            sSel = i;
        if (ImGui::BeginPopupContextItem("##itemMenu"))
        {
            if (ImGui::MenuItem("Duplicate"))
            {
                HudItem copy = sItems[i];
                UniqueName(copy.name, sizeof(copy.name), sItems[i].name, -1);
                copy.x += 8.0f;
                copy.y += 8.0f;
                sItems.insert(sItems.begin() + i + 1, copy);
                sSel = i + 1;
                sDirty = true;
            }
            if (ImGui::MenuItem("Delete"))
                removeAt = i;
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::EndChild();

    if (removeAt >= 0)
    {
        sItems.erase(sItems.begin() + removeAt);
        sSel = -1;
        sDirty = true;
    }
}

static void DrawProperties()
{
    if (sSel < 0 || sSel >= (int)sItems.size())
    {
        ImGui::TextDisabled("Click an item on the screen or in the list.");
        return;
    }

    HudItem& it = sItems[sSel];
    bool changed = false;

    ImGui::SeparatorText("Item");

    char name[HUD_NAME_LEN];
    snprintf(name, sizeof(name), "%s", it.name);
    if (ImGui::InputText("Name", name, sizeof(name)))
    {
        if (name[0] && !NameTaken(name, sSel))
        {
            snprintf(it.name, sizeof(it.name), "%s", name);
            changed = true;
        }
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The game finds it with\nHudCtx_FindItem(&play->hudCtx, \"%s\", \"%s\")", sLayoutName.c_str(), it.name);

    bool vis = it.visible != 0;
    if (ImGui::Checkbox("Visible", &vis))
    {
        it.visible = vis ? 1 : 0;
        changed = true;
    }

    if (it.type == HUD_ITEM_IMAGE)
    {
        // Texture
        const Texture2D* tex = GetTexture(it.texName);
        if (tex)
        {
            if (rlImGuiImageButtonSize("##tex", tex, Vector2{ 40, 40 }))
                ImGui::OpenPopup("Pick texture");
        }
        else if (ImGui::Button("pick##tex", ImVec2(48, 48)))
        {
            ImGui::OpenPopup("Pick texture");
        }
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("%s", it.texName[0] ? it.texName : "(no texture)");
        if (tex)
            ImGui::TextDisabled("%dx%d", tex->width, tex->height);
        else if (it.texName[0])
            ImGui::TextColored(ImVec4(1, 0.5f, 0.3f, 1), "not found in assets/textures");
        ImGui::EndGroup();

        if (ImGui::BeginPopup("Pick texture"))
        {
            std::string picked = TextureGrid(it.texName);
            if (!picked.empty())
            {
                bool sprite = IsSprite(picked.c_str());
                SetItemTexture(it, picked);
                if (sprite)
                    SizeFromTexture(&it); // a sprite's own size
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    else
    {
        if (it.type == HUD_ITEM_TEXT)
        {
            ImGui::TextUnformatted("Text (the game can change it)");
            if (ImGui::InputTextMultiline("##text", it.text, sizeof(it.text), ImVec2(-1, 54)))
                changed = true;
        }
        else
        {
            ImGui::TextWrapped("The dialogue from message.c starts at the top-left corner of this box, "
                               "with this font and size. Without a message box the old spot is used.");
        }

        if (Font_Count() == 0)
        {
            ImGui::TextDisabled("No fonts: put a .ttf in the game's assets/font and run make.");
        }
        else
        {
            int font = it.font < Font_Count() ? it.font : 0;
            auto fontName = [](void*, int i) -> const char* { return Font_Get((u8)i)->name; };
            if (ImGui::Combo("nFont", &font, fontName, nullptr, Font_Count()))
            {
                it.font = (u8)font;
                changed = true;
            }
        }
        changed |= ImGui::DragFloat("Text size", &it.textScale, 0.02f, 0.1f, 20.0f, "%.2f");
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Units per font pixel. 2.0 = a 24 px font is 48 units tall\n(10%% of the screen height on every platform).");
    }

    // Anchor: a 3x3 grid of buttons, like the screen.
    ImGui::SeparatorText("Anchor");
    for (int a = 0; a < HUD_ANCHOR_COUNT; a++)
    {
        ImGui::PushID(a);
        bool cur = it.anchor == a;
        if (cur)
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.95f, 0.75f, 0.15f, 1.0f));
        if (ImGui::Button("##a", ImVec2(22, 16)) && !cur)
        {
            // Keep the item where it is on screen: recompute the offset.
            const PreviewScreen& scr = kScreens[sScreen];
            float x, y, w, h;
            HudItem m = Measured(it);
            Hud_ElementRect(&m, scr.w, scr.h, &x, &y, &w, &h);
            float s = scr.h / HUD_VIRTUAL_H;
            float col = (a % 3) * 0.5f, row = (a / 3) * 0.5f;
            it.anchor = (u8)a;
            it.x = (x + col * w - col * scr.w) / s;
            it.y = (y + row * h - row * scr.h) / s;
            changed = true;
        }
        if (cur)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", kAnchorNames[a]);
        ImGui::PopID();
        if (a % 3 != 2)
            ImGui::SameLine(0, 3);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", kAnchorNames[it.anchor < HUD_ANCHOR_COUNT ? it.anchor : 0]);

    ImGui::SeparatorText("Place (640x480 units)");
    changed |= ImGui::DragFloat2("Offset", &it.x, 0.5f, 0.0f, 0.0f, "%.1f");
    if (it.anchor == HUD_ANCHOR_CENTER)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("0,0 = middle");
    }
    if (it.type == HUD_ITEM_TEXT)
    {
        HudItem m = Measured(it);
        ImGui::TextDisabled("Size %.1f x %.1f (from the text)", m.w, m.h);
    }
    else
    {
        changed |= ImGui::DragFloat2(it.type == HUD_ITEM_MESSAGE ? "Box size" : "Size", &it.w, 0.5f, 1.0f, 4096.0f, "%.1f");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Base size, e.g. the texture's own 64 x 128. Scale multiplies it.");
        changed |= ImGui::DragFloat("Scale", &it.scale, 0.01f, 0.01f, 64.0f, "%.3f");
        if (it.scale < 0.01f)
            it.scale = 0.01f;
        ImGui::SameLine();
        if (ImGui::SmallButton("1x"))
        {
            it.scale = 1.0f;
            changed = true;
        }
        ImGui::TextDisabled("Drawn %.1f x %.1f  (corner handle = Scale, Alt+handle = Size)", it.w * it.scale, it.h * it.scale);
    }
    if (it.type == HUD_ITEM_IMAGE)
    {
        if (ImGui::Button("Size from texture"))
        {
            SizeFromTexture(&it);
            changed = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(1 texture pixel = 1 unit)");
    }

    if (it.type == HUD_ITEM_IMAGE)
    {
    ImGui::SeparatorText("Part of the texture (pixels)");
    bool fromAtlas = IsSprite(it.texName);
    if (fromAtlas)
        ImGui::TextDisabled("From the atlas (Tools > Atlas Editor)");
    ImGui::BeginDisabled(fromAtlas);
    int src[4] = { it.srcX, it.srcY, it.srcW, it.srcH };
    if (ImGui::DragInt4("X Y W H", src, 0.25f, 0, 4096))
    {
        it.srcX = (s16)src[0];
        it.srcY = (s16)src[1];
        it.srcW = (s16)src[2];
        it.srcH = (s16)src[3];
        changed = true;
    }
    if (ImGui::Button("Whole texture"))
    {
        it.srcX = it.srcY = it.srcW = it.srcH = 0;
        changed = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("W/H 0 = whole texture");
    ImGui::EndDisabled();
    }

    if (it.type == HUD_ITEM_MESSAGE)
    {
        if (changed)
            sDirty = true;
        return; // message.c picks its own colors
    }

    ImGui::SeparatorText("Color");
    float c[4] = { it.color.r / 255.0f, it.color.g / 255.0f, it.color.b / 255.0f, it.color.a / 255.0f };
    if (ImGui::ColorEdit4("Color / alpha", c, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
    {
        it.color = (nColor){ (u8)(c[0] * 255 + 0.5f), (u8)(c[1] * 255 + 0.5f), (u8)(c[2] * 255 + 0.5f), (u8)(c[3] * 255 + 0.5f) };
        changed = true;
    }

    if (changed)
        sDirty = true;
}

/* ========================================================================= */
/* Public                                                                    */
/* ========================================================================= */

void HudEditor_Toggle(void)
{
    sOpen = !sOpen;
    sNamesRead = false; // read the two HUDs' names again (Project Settings or a new build)
}
bool HudEditor_IsOpen(void) { return sOpen; }
bool HudEditor_WantsKeys(void) { return sOpen && sFocused; }

void HudEditor_Draw(void)
{
    if (!sOpen)
    {
        sFocused = false;
        return;
    }

    if (!sTexScanned)
        ScanTextures();
    if (!sNamesRead)
        ReadHudNames();

    ImGui::SetNextWindowSize(ImVec2(1000, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("HUD Editor", &sOpen))
    {
        sFocused = false;
        ImGui::End();
        return;
    }

    UndoKeys();
    DrawFileBar();
    ImGui::Separator();

    if (ImGui::BeginTable("##hudlayout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("Canvas", ImGuiTableColumnFlags_WidthStretch, 0.68f);
        ImGui::TableSetupColumn("Panel", ImGuiTableColumnFlags_WidthStretch, 0.32f);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        if (sLayoutName.empty())
            ImGui::TextDisabled("Pick a HUD above.");
        else
            DrawCanvas();

        ImGui::TableSetColumnIndex(1);
        ImGui::BeginChild("##hudpanel");
        DrawItemList();
        DrawProperties();
        ImGui::EndChild();

        ImGui::EndTable();
    }

    History_Commit();
    ImGui::End();
}

void HudEditor_RescanTextures(void)
{
    for (auto& kv : sTexCache)
        if (kv.second.id > 0)
            UnloadTexture(kv.second);
    sTexCache.clear();
    ScanTextures();
    for (HudItem& it : sItems)
        if (IsSprite(it.texName))
            SetItemTexture(it, it.texName);
    for (HudItem& it : sStable.items)
        if (IsSprite(it.texName))
            SetItemTexture(it, it.texName); // the atlas changed, not the HUD: no undo step
}

void HudEditor_RenameTexture(const std::string& from, const std::string& to)
{
    auto fix = [&](std::vector<HudItem>& items) {
        for (HudItem& it : items)
        {
            std::string tex = it.texName;
            if (tex == from || tex.rfind(from + ":", 0) == 0)
                snprintf(it.texName, sizeof(it.texName), "%s", (to + tex.substr(from.size())).c_str());
        }
    };
    fix(sItems); // the file on disk has it already: a rename is no undo step
    fix(sStable.items);
    for (HudSnapshot& snap : sUndo)
        fix(snap.items);
    for (HudSnapshot& snap : sRedo)
        fix(snap.items);
    HudEditor_RescanTextures();
}

std::string HudEditor_ImportImage(void)
{
    return ImportImage();
}
