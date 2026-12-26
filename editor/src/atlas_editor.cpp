#include "editor_atlas.hpp"
#include "editor_hud.hpp"

#include "imgui.h"
#include "rlImGui.h"
#include <raylib.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#define this _this // the engine's C headers use `this` as a parameter name
extern "C"
{
#include "gfx.h"
#include "hud_layout.h"
}
#undef this

namespace fs = std::filesystem;

/* ========================================================================= */
/* Files                                                                     */
/* ========================================================================= */

std::string Atlas_PathFor(const std::string& imageFile)
{
    return fs::path(imageFile).replace_extension(".atlas").string();
}

bool Atlas_Read(const std::string& file, std::vector<AtlasSprite>& out)
{
    out.clear();
    std::ifstream in(file);
    if (!in.is_open())
        return false;
    std::string line;
    while (std::getline(in, line))
    {
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        AtlasSprite s;
        if (words >> s.name >> s.x >> s.y >> s.w >> s.h)
            out.push_back(s);
    }
    return true;
}

bool Atlas_Write(const std::string& file, const std::string& image, const std::vector<AtlasSprite>& sprites)
{
    std::ofstream out(file, std::ios::trunc);
    if (!out.is_open())
        return false;
    out << "# nengine atlas (Atlas Editor): the sprites of " << image << ", one a line: name x y w h (pixels).\n"
        << "# In the HUD Editor and in code: \"" << image << ":<name>\".\n";
    for (const AtlasSprite& s : sprites)
        out << s.name << " " << s.x << " " << s.y << " " << s.w << " " << s.h << "\n";
    return true;
}

/* ========================================================================= */
/* State                                                                     */
/* ========================================================================= */

static bool sOpen = false;
static std::string sImage;     // the image's texture name ("hud/hearts"); "" = none open
static std::string sImageFile; // its file
static Texture2D sTex = {};
static std::vector<AtlasSprite> sSprites;
static int sSel = -1;
static bool sDirty = false;
static std::string sStatus;

static float sZoom = 4.0f;
static bool sSnap = true;
static int sGridW = 16, sGridH = 16;

enum DragMode
{
    DRAG_NONE,
    DRAG_CREATE,
    DRAG_MOVE,
};
static DragMode sDrag = DRAG_NONE;
static int sDragX = 0, sDragY = 0; // the pixel the drag started at
static AtlasSprite sDragOrig;

/* Undo: a copy of the sprite list before each change. A change is seen at the
 * end of a frame in which nothing is being dragged or typed, so a whole drag
 * (on the image or on X Y W H) is one step. Opening another image clears it. */
struct AtlasSnapshot
{
    std::vector<AtlasSprite> sprites;
    int sel;
};
static const size_t kMaxUndo = 200;
static std::vector<AtlasSnapshot> sUndo, sRedo;
static AtlasSnapshot sStable; // the list as it was after the last step
static bool sFocused = false; // the window has the keys (Cmd/Ctrl+Z is ours, not the scene's)

static bool SameSprites(const std::vector<AtlasSprite>& a, const std::vector<AtlasSprite>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i].name != b[i].name || a[i].x != b[i].x || a[i].y != b[i].y || a[i].w != b[i].w || a[i].h != b[i].h)
            return false;
    return true;
}

static void History_Reset()
{
    sUndo.clear();
    sRedo.clear();
    sStable = { sSprites, sSel };
}

// End of a frame: a finished change becomes a step.
static void History_Commit()
{
    if (sDrag != DRAG_NONE || ImGui::IsAnyItemActive())
        return; // still dragging or typing
    if (SameSprites(sSprites, sStable.sprites))
    {
        sStable.sel = sSel;
        return;
    }
    sUndo.push_back(sStable);
    if (sUndo.size() > kMaxUndo)
        sUndo.erase(sUndo.begin());
    sRedo.clear();
    sStable = { sSprites, sSel };
}

static void History_Step(std::vector<AtlasSnapshot>& from, std::vector<AtlasSnapshot>& to, const char* what)
{
    if (from.empty() || sDrag != DRAG_NONE)
        return;
    to.push_back({ sSprites, sSel });
    AtlasSnapshot s = from.back();
    from.pop_back();
    sSprites = s.sprites;
    sSel = s.sel < (int)sSprites.size() ? s.sel : -1;
    sStable = { sSprites, sSel };
    sDirty = true;
    sStatus = std::string(what) + " (" + std::to_string(from.size()) + " more)";
}

static void Undo() { History_Step(sUndo, sRedo, "Undo"); }
static void Redo() { History_Step(sRedo, sUndo, "Redo"); }

static std::string TexturesDir()
{
    return std::string(Engine_GetAssetPath("textures")); // copy: static buffer
}

// Every image under assets/textures: (texture name, file)
static std::vector<std::pair<std::string, std::string>> ListImages()
{
    std::vector<std::pair<std::string, std::string>> list;
    fs::path root = TexturesDir();
    std::error_code ec;
    if (!fs::exists(root, ec))
        return list;
    for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec))
    {
        if (!it->is_regular_file())
            continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (ext != ".png" && ext != ".jpg" && ext != ".jpeg")
            continue;
        fs::path rel = fs::relative(it->path(), root, ec);
        list.push_back({ (rel.parent_path() / rel.stem()).generic_string(), it->path().string() });
    }
    std::sort(list.begin(), list.end());
    return list;
}

static bool HasAtlas(const std::string& imageFile)
{
    std::error_code ec;
    return fs::exists(Atlas_PathFor(imageFile), ec);
}

static void Save()
{
    if (sImage.empty())
        return;
    if (sSprites.empty())
    {
        // an empty atlas is no atlas: the image is a plain image again
        std::error_code ec;
        fs::remove(Atlas_PathFor(sImageFile), ec);
        sDirty = false;
        sStatus = "No sprites: " + sImage + " has no atlas now (a plain image again).";
        HudEditor_RescanTextures();
        return;
    }
    if (Atlas_Write(Atlas_PathFor(sImageFile), sImage, sSprites))
    {
        sDirty = false;
        sStatus = "Saved " + std::to_string(sSprites.size()) + " sprites. In the HUD Editor and code: " + sImage +
                  ":<name>. The game takes them at its next build.";
        HudEditor_RescanTextures();
    }
    else
    {
        sStatus = "Could not write " + Atlas_PathFor(sImageFile);
    }
}

static void Open(const std::string& image, const std::string& file)
{
    if (sDirty)
        Save(); // nothing is lost by switching
    if (sTex.id > 0)
        UnloadTexture(sTex);
    sTex = LoadTexture(file.c_str());
    if (sTex.id > 0)
        SetTextureFilter(sTex, TEXTURE_FILTER_POINT); // the pixels, sharp
    sImage = image;
    sImageFile = file;
    sSel = -1;
    sDirty = false;
    sDrag = DRAG_NONE;
    if (Atlas_Read(Atlas_PathFor(file), sSprites))
        sStatus = "Opened the atlas of " + image + " (" + std::to_string(sSprites.size()) + " sprites)";
    else
        sStatus = "New atlas for " + image + ": drag rectangles on the image, or Slice by grid. Save when done.";
    History_Reset();
    // a zoom that shows the image whole at first
    float longest = (float)std::max(1, std::max(sTex.width, sTex.height));
    sZoom = std::max(1.0f, std::min(8.0f, std::floor(512.0f / longest)));
}

/* ========================================================================= */
/* Sprites                                                                   */
/* ========================================================================= */

// a C-like name: lower case, letters, digits and _
static std::string CleanName(const std::string& text)
{
    std::string out;
    for (char c : text)
        out += isalnum((unsigned char)c) ? (char)tolower((unsigned char)c) : '_';
    if (out.empty())
        out = "sprite";
    return out;
}

static bool NameTaken(const std::string& name, int except)
{
    for (int i = 0; i < (int)sSprites.size(); i++)
        if (i != except && sSprites[i].name == name)
            return true;
    return false;
}

static std::string UniqueName(const std::string& base, int except)
{
    std::string name = CleanName(base);
    if (!NameTaken(name, except))
        return name;
    for (int n = 2;; n++)
    {
        std::string next = name + "_" + std::to_string(n);
        if (!NameTaken(next, except))
            return next;
    }
}

static int SnapDown(int v, int grid) { return sSnap && grid > 0 ? (v / grid) * grid : v; }
static int SnapUp(int v, int grid) { return sSnap && grid > 0 ? ((v + grid - 1) / grid) * grid : v; }

// Every cell of the grid with something in it (not fully see-through) becomes a sprite.
static void SliceByGrid()
{
    if (sImage.empty() || sGridW <= 0 || sGridH <= 0)
        return;
    Image img = LoadImage(sImageFile.c_str());
    if (!img.data)
        return;
    Color* px = LoadImageColors(img);
    int added = 0;
    for (int cy = 0; cy + sGridH <= img.height; cy += sGridH)
        for (int cx = 0; cx + sGridW <= img.width; cx += sGridW)
        {
            bool used = false;
            for (int y = cy; y < cy + sGridH && !used; y++)
                for (int x = cx; x < cx + sGridW && !used; x++)
                    used = px[y * img.width + x].a > 0;
            bool there = false;
            for (const AtlasSprite& s : sSprites)
                there |= s.x == cx && s.y == cy && s.w == sGridW && s.h == sGridH;
            if (!used || there)
                continue;
            AtlasSprite s;
            s.name = UniqueName(std::to_string(cy / sGridH * (img.width / sGridW) + cx / sGridW), -1);
            s.x = cx;
            s.y = cy;
            s.w = sGridW;
            s.h = sGridH;
            sSprites.push_back(s);
            added++;
        }
    UnloadImageColors(px);
    UnloadImage(img);
    if (added)
        sDirty = true;
    sStatus = "Slice by grid: " + std::to_string(added) + " new sprites (empty cells left out). Name them in the list.";
}

/* ========================================================================= */
/* Deleting an image                                                         */
/* ========================================================================= */

// The HUDs that use an image or its sprites: "top: heart0, heart1"
std::vector<std::string> Atlas_ImageUsers(const std::string& image)
{
    std::vector<std::string> users;
    fs::path dir = Engine_GetAssetPath("hud");
    std::error_code ec;
    if (!fs::exists(dir, ec))
        return users;
    for (auto& entry : fs::directory_iterator(dir, ec))
    {
        if (entry.path().extension() != ".nhud")
            continue;
        HudLayout layout;
        if (HudLayout_Read(entry.path().string().c_str(), &layout) < 0)
            continue;
        std::string items;
        for (int i = 0; i < layout.count; i++)
        {
            std::string tex = layout.elements[i].texName;
            if (tex == image || tex.rfind(image + ":", 0) == 0)
                items += (items.empty() ? "" : ", ") + std::string(layout.elements[i].name);
        }
        HudLayout_Free(&layout);
        if (!items.empty())
            users.push_back(entry.path().stem().string() + ": " + items);
    }
    std::sort(users.begin(), users.end());
    return users;
}

// To the Trash where there is one (macOS: ~/.Trash), so it can be taken back; else gone.
static bool RemoveFile(const fs::path& file, bool& trashed)
{
    std::error_code ec;
    trashed = false;
    if (!fs::exists(file, ec))
        return true;
    const char* home = getenv("HOME");
    fs::path trash = home ? fs::path(home) / ".Trash" : fs::path();
    if (!trash.empty() && fs::is_directory(trash, ec))
    {
        fs::path to = trash / file.filename();
        if (fs::exists(to, ec))
            to = trash / (file.stem().string() + " " + std::to_string((long long)time(nullptr)) +
                          file.extension().string());
        fs::rename(file, to, ec);
        if (!ec)
        {
            trashed = true;
            return true;
        }
        ec.clear(); // another disk: copy, then remove
        if (fs::copy_file(file, to, ec) && fs::remove(file, ec))
        {
            trashed = true;
            return true;
        }
        ec.clear();
    }
    return fs::remove(file, ec) && !ec;
}

std::string Atlas_DeleteImage(const std::string& image, const std::string& file)
{
    bool trashed = false, atlasTrashed = false;
    bool ok = RemoveFile(file, trashed) && RemoveFile(Atlas_PathFor(file), atlasTrashed);
    if (image == sImage)
    {
        // it was open here: nothing to save, nothing to undo
        if (sTex.id > 0)
            UnloadTexture(sTex);
        sTex = {};
        sImage.clear();
        sImageFile.clear();
        sSprites.clear();
        sSel = -1;
        sDirty = false;
        sDrag = DRAG_NONE;
        History_Reset();
    }
    HudEditor_RescanTextures();
    std::string status = ok ? "Deleted " + image + (trashed ? " (in the Trash, if you want it back)" : "") +
                                  ". The game drops it at its next build."
                            : "Could not delete " + file;
    if (image.empty() || sImage.empty())
        sStatus = status;
    return status;
}

void Atlas_DeleteImagePopup(const char* id, const std::string& image, const std::string& file,
                            const std::vector<std::string>& users, std::string* status)
{
    if (!ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::Text("Delete %s from the project?", image.c_str());
    ImGui::TextDisabled("%s", file.c_str());
    if (HasAtlas(file))
        ImGui::TextDisabled("%s (its atlas: every sprite of it)", Atlas_PathFor(file).c_str());
    if (users.empty())
    {
        ImGui::Text("No saved HUD uses it.");
    }
    else
    {
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "These HUD items use it, and will show nothing:");
        for (const std::string& u : users)
            ImGui::BulletText("%s", u.c_str());
    }
    ImGui::TextDisabled("The files go to the Trash (macOS); Undo cannot bring them back.");
    if (ImGui::Button("Delete"))
    {
        std::string done = Atlas_DeleteImage(image, file);
        if (status)
            *status = done;
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

/* ========================================================================= */
/* Renaming an image                                                         */
/* ========================================================================= */

static bool IsImageFile(const fs::path& p)
{
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
}

// The game's own source files that still name the old texture ("hud/old" or "hud/old:sprite")
static std::vector<std::string> CodeUsers(const std::string& image)
{
    std::vector<std::string> files;
    fs::path game = NENGINE_GAME_DIR;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(game, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec))
    {
        std::string name = it->path().filename().string();
        if (it->is_directory() && (name == "build" || name == "assets" || name[0] == '.'))
        {
            it.disable_recursion_pending();
            continue;
        }
        std::string ext = it->path().extension().string();
        if (!it->is_regular_file() || (ext != ".c" && ext != ".h"))
            continue;
        std::ifstream in(it->path());
        std::stringstream text;
        text << in.rdbuf();
        std::string all = text.str();
        if (all.find("\"" + image + "\"") != std::string::npos || all.find("\"" + image + ":") != std::string::npos)
            files.push_back(fs::relative(it->path(), game, ec).generic_string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::string Atlas_RenameImage(const std::string& image, const std::string& file, const std::string& wanted,
                              std::string* newImageOut)
{
    std::string base;
    for (char c : wanted)
        base += isalnum((unsigned char)c) ? (char)tolower((unsigned char)c) : '_';
    if (base.empty())
        return "A name needs a letter or a digit.";

    fs::path oldFile = file;
    fs::path newFile = oldFile.parent_path() / (base + oldFile.extension().string());
    std::string folder = fs::path(image).parent_path().generic_string();
    std::string newImage = folder.empty() ? base : folder + "/" + base;
    if (newImage == image)
        return "That is its name already.";

    std::error_code ec;
    for (auto& e : fs::directory_iterator(oldFile.parent_path(), ec))
        if (IsImageFile(e.path()) && e.path().stem().string() == base)
            return newImage + " is taken: pick another name.";

    if (image == sImage && sDirty)
        Save(); // the open atlas as it is now, then it moves with the image

    fs::rename(oldFile, newFile, ec);
    if (ec)
        return "Could not rename " + oldFile.string() + ": " + ec.message();

    // its atlas: the new file, its header naming the new image
    std::vector<AtlasSprite> sprites;
    if (Atlas_Read(Atlas_PathFor(oldFile.string()), sprites))
    {
        Atlas_Write(Atlas_PathFor(newFile.string()), newImage, sprites);
        fs::remove(Atlas_PathFor(oldFile.string()), ec);
    }

    // every saved HUD that used it
    int items = 0;
    fs::path hudDir = Engine_GetAssetPath("hud");
    for (auto& e : fs::directory_iterator(hudDir, ec))
    {
        if (e.path().extension() != ".nhud")
            continue;
        HudLayout layout;
        if (HudLayout_Read(e.path().string().c_str(), &layout) < 0)
            continue;
        int changed = 0;
        for (int i = 0; i < layout.count; i++)
        {
            HudItem& it = layout.elements[i];
            std::string tex = it.texName;
            if (tex == image || tex.rfind(image + ":", 0) == 0)
            {
                snprintf(it.texName, sizeof(it.texName), "%s", (newImage + tex.substr(image.size())).c_str());
                changed++;
            }
        }
        if (changed)
            HudLayout_Write(e.path().string().c_str(), &layout);
        items += changed;
        HudLayout_Free(&layout);
    }

    if (image == sImage)
    {
        sImage = newImage;
        sImageFile = newFile.string();
    }
    HudEditor_RenameTexture(image, newImage); // the open HUD, and the picker
    if (newImageOut)
        *newImageOut = newImage;

    std::string status = "Renamed " + image + " to " + newImage;
    if (items)
        status += "; " + std::to_string(items) + " HUD items follow";
    std::vector<std::string> code = CodeUsers(image);
    if (!code.empty())
    {
        status += ". Your code still says \"" + image + "\" in:";
        for (const std::string& f : code)
            status += " " + f;
    }
    return status + ".";
}

void Atlas_RenameImagePopup(const char* id, const std::string& image, const std::string& file, std::string* status)
{
    static char buf[64];
    static std::string error;
    if (!ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (ImGui::IsWindowAppearing())
    {
        snprintf(buf, sizeof(buf), "%s", fs::path(image).filename().string().c_str());
        error.clear();
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::Text("Rename %s", image.c_str());
    bool enter = ImGui::InputText("Name", buf, sizeof(buf), ImGuiInputTextFlags_EnterReturnsTrue);
    std::string folder = fs::path(image).parent_path().generic_string();
    std::string clean;
    for (const char* c = buf; *c; c++)
        clean += isalnum((unsigned char)*c) ? (char)tolower((unsigned char)*c) : '_';
    ImGui::TextDisabled("In the HUD Editor and code: %s%s%s", folder.c_str(), folder.empty() ? "" : "/",
                        clean.c_str());
    ImGui::TextDisabled("Its atlas and the HUDs that use it follow; code you wrote does not.");
    if (!error.empty())
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.4f, 1.0f), "%s", error.c_str());
    if (ImGui::Button("Rename") || enter)
    {
        std::string newImage;
        std::string done = Atlas_RenameImage(image, file, buf, &newImage);
        if (newImage.empty())
        {
            error = done; // stay open: another name
        }
        else
        {
            if (status)
                *status = done;
            sStatus = done;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

/* ========================================================================= */
/* Panels                                                                    */
/* ========================================================================= */

static void DrawBar()
{
    std::vector<std::pair<std::string, std::string>> images = ListImages();
    std::string preview = sImage.empty() ? "(pick an image)" : sImage + (sDirty ? " *" : "");
    ImGui::SetNextItemWidth(260);
    if (ImGui::BeginCombo("##atlasimage", preview.c_str()))
    {
        for (auto& [name, file] : images)
        {
            std::string label = name + (HasAtlas(file) ? "   [atlas]" : "");
            if (ImGui::Selectable(label.c_str(), name == sImage))
                Open(name, file);
        }
        if (images.empty())
            ImGui::TextDisabled("No images yet: Import image...");
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("The image to cut up. [atlas]: it has sprites already");

    bool askName = false;
    ImGui::SameLine();
    ImGui::BeginDisabled(sImage.empty());
    if (ImGui::Button("Rename..."))
        askName = true;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("A short name for the image, e.g. hud/hearts (its atlas and HUDs follow)");

    ImGui::SameLine();
    if (ImGui::Button("Import image..."))
    {
        std::string name = HudEditor_ImportImage();
        if (!name.empty())
            for (auto& [n, file] : ListImages())
                if (n == name)
                {
                    Open(n, file);
                    askName = true; // a fresh image: name it now (Cancel keeps the file's name)
                }
    }
    if (askName)
        ImGui::OpenPopup("Rename image");
    {
        std::string image = sImage, file = sImageFile; // copies: renaming changes them
        Atlas_RenameImagePopup("Rename image", image, file, nullptr);
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(sImage.empty());
    if (ImGui::Button("Save"))
        Save();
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
    ImGui::SetNextItemWidth(110);
    ImGui::SliderFloat("Zoom", &sZoom, 1.0f, 12.0f, "%.0fx");
    ImGui::SameLine();
    ImGui::Checkbox("Snap to grid", &sSnap);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90);
    int grid[2] = { sGridW, sGridH };
    if (ImGui::InputInt2("##grid", grid))
    {
        sGridW = std::max(1, std::min(1024, grid[0]));
        sGridH = std::max(1, std::min(1024, grid[1]));
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(sImage.empty());
    if (ImGui::Button("Slice by grid"))
        SliceByGrid();
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("A sprite for every %dx%d cell with something in it", sGridW, sGridH);

    ImGui::SameLine();
    ImGui::BeginDisabled(sSprites.empty());
    if (ImGui::Button("Clear all"))
    {
        sSprites.clear();
        sSel = -1;
        sDirty = true;
        sStatus = "Cleared every sprite (Undo brings them back). Saved empty, the image has no atlas.";
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Start this atlas over: every sprite goes (Undo brings them back)");

    static std::vector<std::string> users;
    ImGui::SameLine();
    ImGui::BeginDisabled(sImage.empty());
    if (ImGui::Button("Delete image..."))
    {
        users = Atlas_ImageUsers(sImage);
        ImGui::OpenPopup("Delete image?");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Takes the image and its atlas out of the project");
    {
        std::string image = sImage, file = sImageFile; // copies: deleting clears them
        Atlas_DeleteImagePopup("Delete image?", image, file, users, nullptr);
    }

    if (!sStatus.empty())
        ImGui::TextDisabled("%s", sStatus.c_str());
}

static void DrawCanvas()
{
    if (sImage.empty() || sTex.id == 0)
    {
        ImGui::TextDisabled("Pick an image above (or Import image...).\n\n"
                            "Then drag a rectangle around each part you want to use: a heart, a button, a number.\n"
                            "Each becomes a sprite in the list on the right; give it a name there.\n"
                            "For a sheet of equal cells: set the grid size and press Slice by grid.");
        return;
    }

    ImGui::BeginChild("##atlascanvas", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 size(sTex.width * sZoom, sTex.height * sZoom);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // a checkerboard under the image, so see-through parts show
    const float check = 8.0f * std::max(1.0f, sZoom / 2.0f);
    for (float y = 0; y < size.y; y += check)
        for (float x = 0; x < size.x; x += check)
        {
            bool dark = ((int)(x / check) + (int)(y / check)) % 2;
            dl->AddRectFilled(ImVec2(p0.x + x, p0.y + y),
                              ImVec2(p0.x + std::min(x + check, size.x), p0.y + std::min(y + check, size.y)),
                              dark ? IM_COL32(60, 60, 64, 255) : IM_COL32(80, 80, 86, 255));
        }
    dl->AddImage((ImTextureID)(intptr_t)sTex.id, p0, ImVec2(p0.x + size.x, p0.y + size.y));

    ImGui::InvisibleButton("##atlaspixels", size);
    bool hovered = ImGui::IsItemHovered();
    ImVec2 m = ImGui::GetIO().MousePos;
    int mx = std::max(0, std::min(sTex.width, (int)std::floor((m.x - p0.x) / sZoom)));
    int my = std::max(0, std::min(sTex.height, (int)std::floor((m.y - p0.y) / sZoom)));

    if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
    {
        int hit = -1;
        for (int i = (int)sSprites.size() - 1; i >= 0 && hit < 0; i--)
        {
            const AtlasSprite& s = sSprites[i];
            if (mx >= s.x && mx < s.x + s.w && my >= s.y && my < s.y + s.h)
                hit = i;
        }
        sDragX = mx;
        sDragY = my;
        if (hit >= 0)
        {
            sSel = hit;
            sDrag = DRAG_MOVE;
            sDragOrig = sSprites[hit];
        }
        else
        {
            sDrag = DRAG_CREATE;
            sSel = -1;
        }
    }

    // the rectangle being made
    int cx0 = SnapDown(std::min(sDragX, mx), sGridW), cy0 = SnapDown(std::min(sDragY, my), sGridH);
    int cx1 = SnapUp(std::max(sDragX, mx), sGridW), cy1 = SnapUp(std::max(sDragY, my), sGridH);
    if (sSnap && cx1 == cx0)
        cx1 = cx0 + sGridW; // a click makes one cell
    if (sSnap && cy1 == cy0)
        cy1 = cy0 + sGridH;
    cx1 = std::min(cx1, sTex.width);
    cy1 = std::min(cy1, sTex.height);

    if (sDrag == DRAG_MOVE && sSel >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        AtlasSprite& s = sSprites[sSel];
        int nx = sDragOrig.x + (mx - sDragX), ny = sDragOrig.y + (my - sDragY);
        if (sSnap)
        {
            nx = (int)std::lround((float)nx / sGridW) * sGridW;
            ny = (int)std::lround((float)ny / sGridH) * sGridH;
        }
        nx = std::max(0, std::min(sTex.width - s.w, nx));
        ny = std::max(0, std::min(sTex.height - s.h, ny));
        if (nx != s.x || ny != s.y)
        {
            s.x = nx;
            s.y = ny;
            sDirty = true;
        }
    }
    if (sDrag != DRAG_NONE && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        if (sDrag == DRAG_CREATE && cx1 > cx0 && cy1 > cy0)
        {
            AtlasSprite s;
            s.name = UniqueName("sprite_" + std::to_string(sSprites.size()), -1);
            s.x = cx0;
            s.y = cy0;
            s.w = cx1 - cx0;
            s.h = cy1 - cy0;
            sSprites.push_back(s);
            sSel = (int)sSprites.size() - 1;
            sDirty = true;
        }
        sDrag = DRAG_NONE;
    }

    for (int i = 0; i < (int)sSprites.size(); i++)
    {
        const AtlasSprite& s = sSprites[i];
        ImVec2 a(p0.x + s.x * sZoom, p0.y + s.y * sZoom), b(p0.x + (s.x + s.w) * sZoom, p0.y + (s.y + s.h) * sZoom);
        ImU32 col = i == sSel ? IM_COL32(255, 210, 60, 255) : IM_COL32(255, 255, 255, 170);
        dl->AddRect(a, b, col, 0.0f, 0, i == sSel ? 2.0f : 1.0f);
        dl->AddText(ImVec2(a.x + 2, a.y + 1), col, s.name.c_str());
    }
    if (sDrag == DRAG_CREATE)
        dl->AddRect(ImVec2(p0.x + cx0 * sZoom, p0.y + cy0 * sZoom), ImVec2(p0.x + cx1 * sZoom, p0.y + cy1 * sZoom),
                    IM_COL32(120, 220, 255, 255), 0.0f, 0, 2.0f);

    if (hovered)
    {
        ImGui::SetTooltip("%d, %d", mx, my);
        if (sSel >= 0 && (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)))
        {
            sSprites.erase(sSprites.begin() + sSel);
            sSel = -1;
            sDirty = true;
        }
    }
    ImGui::EndChild();
}

static void DrawIndex()
{
    ImGui::SeparatorText("Sprites");
    if (sImage.empty())
        return;
    if (sSprites.empty())
        ImGui::TextDisabled("None yet: drag on the image.");

    for (int i = 0; i < (int)sSprites.size(); i++)
    {
        AtlasSprite& s = sSprites[i];
        ImGui::PushID(i);
        if (sTex.id > 0)
        {
            ImVec2 uv0(s.x / (float)sTex.width, s.y / (float)sTex.height);
            ImVec2 uv1((s.x + s.w) / (float)sTex.width, (s.y + s.h) / (float)sTex.height);
            float k = 28.0f / (float)std::max(1, std::max(s.w, s.h));
            ImGui::Image((ImTextureID)(intptr_t)sTex.id, ImVec2(s.w * k, s.h * k), uv0, uv1);
            ImGui::SameLine(40);
        }
        if (ImGui::Selectable(s.name.c_str(), i == sSel, 0, ImVec2(0, 28)))
            sSel = i;
        ImGui::PopID();
    }

    if (sSel < 0 || sSel >= (int)sSprites.size())
        return;

    AtlasSprite& s = sSprites[sSel];
    ImGui::SeparatorText("Sprite");
    char name[64];
    snprintf(name, sizeof(name), "%s", s.name.c_str());
    if (ImGui::InputText("Name", name, sizeof(name), ImGuiInputTextFlags_EnterReturnsTrue) ||
        (ImGui::IsItemDeactivatedAfterEdit()))
    {
        std::string clean = UniqueName(name, sSel);
        if (clean != s.name)
        {
            s.name = clean;
            sDirty = true;
        }
    }
    int r[4] = { s.x, s.y, s.w, s.h };
    if (ImGui::DragInt4("X Y W H", r, 0.25f, 0, 4096))
    {
        s.x = std::max(0, r[0]);
        s.y = std::max(0, r[1]);
        s.w = std::max(1, r[2]);
        s.h = std::max(1, r[3]);
        sDirty = true;
    }
    ImGui::TextDisabled("In the HUD Editor and code:");
    std::string full = sImage + ":" + s.name;
    ImGui::TextWrapped("%s", full.c_str());
    if (ImGui::Button("Copy name"))
        ImGui::SetClipboardText(full.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Delete"))
    {
        sSprites.erase(sSprites.begin() + sSel);
        sSel = -1;
        sDirty = true;
    }
}

/* ========================================================================= */
/* Window                                                                    */
/* ========================================================================= */

void AtlasEditor_Toggle(void) { sOpen = !sOpen; }
bool AtlasEditor_IsOpen(void) { return sOpen; }
bool AtlasEditor_WantsKeys(void) { return sOpen && sFocused; }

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

void AtlasEditor_Draw(void)
{
    if (!sOpen)
    {
        sFocused = false;
        return;
    }
    ImGui::SetNextWindowSize(ImVec2(1000, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Atlas Editor", &sOpen))
    {
        sFocused = false;
        ImGui::End();
        return;
    }
    UndoKeys();
    DrawBar();
    ImGui::Separator();
    if (ImGui::BeginTable("##atlaslayout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("Image", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("Index", ImGuiTableColumnFlags_WidthStretch, 0.3f);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        DrawCanvas();
        ImGui::TableSetColumnIndex(1);
        ImGui::BeginChild("##atlasindex");
        DrawIndex();
        ImGui::EndChild();
        ImGui::EndTable();
    }
    History_Commit();
    ImGui::End();
    if (!sOpen && sDirty)
        Save(); // closed: keep what was made
}
