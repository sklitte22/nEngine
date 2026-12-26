#include "editor_templates.hpp"
/* Left panel: the scene hierarchy with folders.
 *
 *  - Folders are paths ("Enemies/Grass"); a selectable's folder is in
 *    SelectableRef::folder ("" = top level).
 *  - Drag an object onto a folder to move it there, onto another object to
 *    move it just above that one (and into its folder), or onto the empty
 *    space at the bottom to move it to the top level.
 *  - Drag a folder onto another folder to nest it.
 *  - The order in the list is the order of inspector->selectables.
 *  - Saved in the project (.nprj version 5): Hierarchy_Write / Hierarchy_Read. */

#include "editor_inspector.hpp"
#include "editor_light.hpp"
#include "editor_selection.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static const char* kItemPayload = "HIER_ITEM";
static const char* kFolderPayload = "HIER_FOLDER";

struct ItemPayload
{
    int type;
    int index;
};

/* Changes are made after the tree is drawn (they move entries of the arrays). */
enum PendingKind
{
    PENDING_NONE,
    PENDING_ITEM_TO_FOLDER, // item -> folder (end of the list)
    PENDING_ITEM_BEFORE,    // item -> just above another item, in its folder
    PENDING_FOLDER_MOVE,    // folder -> into another folder
    PENDING_FOLDER_DELETE,  // remove folder, contents go up one level
    PENDING_NEW_FOLDER,     // new folder inside `path`
    PENDING_SPAWN,          // new actor/light/camera inside `path`
    PENDING_DELETE_ITEM
};

struct Pending
{
    PendingKind kind = PENDING_NONE;
    ItemPayload item = { 0, -1 };
    ItemPayload target = { 0, -1 };
    std::string path;
    std::string path2;
    int spawnType = 0;
};

static Pending sPending;
static std::string sRenameFolder; // folder being renamed ("" = none)
static char sRenameBuf[64];
static bool sRenameFocus = false;
static char sFilter[64] = "";
static EditorSelection sLastSelected = { SELECTION_NONE, -1 };
static bool sRevealSelected = false;

/* ------------------------------------------------------------------------- */
/* Folder paths                                                              */
/* ------------------------------------------------------------------------- */

static std::string ParentOf(const std::string& path)
{
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

static std::string LeafOf(const std::string& path)
{
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

static bool IsInside(const std::string& path, const std::string& folder)
{
    return path == folder || (path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 &&
                              path[folder.size()] == '/');
}

static int FindFolder(Inspector* in, const std::string& path)
{
    for (int i = 0; i < in->folderCount; i++)
        if (path == in->folders[i])
            return i;
    return -1;
}

static void AddFolder(Inspector* in, const std::string& path)
{
    if (path.empty() || path.size() >= sizeof(in->folders[0]) || FindFolder(in, path) >= 0)
        return;
    AddFolder(in, ParentOf(path)); // parents first
    if (in->folderCount >= (int)(sizeof(in->folders) / sizeof(in->folders[0])))
        return;
    snprintf(in->folders[in->folderCount++], sizeof(in->folders[0]), "%s", path.c_str());
}

static void RemoveFolderEntry(Inspector* in, int i)
{
    for (int j = i; j + 1 < in->folderCount; j++)
        memcpy(in->folders[j], in->folders[j + 1], sizeof(in->folders[0]));
    in->folderCount--;
}

/* Every folder that an object is in is in the list too. */
static void SyncFolders(Inspector* in)
{
    for (int i = 0; i < in->selectableCount; i++)
        if (in->selectables[i].folder[0])
            AddFolder(in, in->selectables[i].folder);
}

/* `from` (and everything in it) becomes `to`. */
static bool RePath(Inspector* in, const std::string& from, const std::string& to)
{
    if (from.empty() || from == to || IsInside(to, from))
        return false; // into itself
    const size_t cap = sizeof(in->folders[0]);

    // Check the lengths first, so nothing changes half way.
    for (int i = 0; i < in->folderCount; i++)
        if (IsInside(in->folders[i], from) && to.size() + strlen(in->folders[i]) - from.size() >= cap)
            return false;

    for (int i = 0; i < in->folderCount; i++)
        if (IsInside(in->folders[i], from))
        {
            std::string p = to + std::string(in->folders[i]).substr(from.size());
            snprintf(in->folders[i], cap, "%s", p.c_str());
        }
    for (int i = 0; i < in->selectableCount; i++)
    {
        SelectableRef* r = &in->selectables[i];
        if (r->folder[0] && IsInside(r->folder, from))
        {
            std::string p = to + std::string(r->folder).substr(from.size());
            snprintf(r->folder, sizeof(r->folder), "%s", p.c_str());
        }
    }

    // Merging into a folder that existed: drop the duplicates.
    for (int i = 0; i < in->folderCount; i++)
        for (int j = in->folderCount - 1; j > i; j--)
            if (strcmp(in->folders[i], in->folders[j]) == 0)
                RemoveFolderEntry(in, j);
    AddFolder(in, ParentOf(to));
    return true;
}

static std::string UniqueFolder(Inspector* in, const std::string& parent, const char* base)
{
    for (int n = 1; n < 1000; n++)
    {
        char leaf[48];
        if (n == 1)
            snprintf(leaf, sizeof(leaf), "%s", base);
        else
            snprintf(leaf, sizeof(leaf), "%s %d", base, n);
        std::string p = parent.empty() ? std::string(leaf) : parent + "/" + leaf;
        if (FindFolder(in, p) < 0)
            return p;
    }
    return std::string();
}

static std::vector<std::string> ChildFolders(Inspector* in, const std::string& parent)
{
    std::vector<std::string> out;
    for (int i = 0; i < in->folderCount; i++)
        if (ParentOf(in->folders[i]) == parent)
            out.push_back(in->folders[i]);
    std::sort(out.begin(), out.end());
    return out;
}

/* ------------------------------------------------------------------------- */
/* Items                                                                     */
/* ------------------------------------------------------------------------- */

static int FindItem(Inspector* in, ItemPayload p)
{
    for (int i = 0; i < in->selectableCount; i++)
        if ((int)in->selectables[i].type == p.type && in->selectables[i].index == p.index)
            return i;
    return -1;
}

static void MoveItem(Inspector* in, int from, int to)
{
    if (from < 0 || from >= in->selectableCount || from == to)
        return;
    SelectableRef tmp = in->selectables[from];
    if (from < to)
    {
        memmove(&in->selectables[from], &in->selectables[from + 1], sizeof(SelectableRef) * (size_t)(to - from - 1));
        in->selectables[to - 1] = tmp;
    }
    else
    {
        memmove(&in->selectables[to + 1], &in->selectables[to], sizeof(SelectableRef) * (size_t)(from - to));
        in->selectables[to] = tmp;
    }
}

static const char* TypeTag(SelectionType t)
{
    switch (t)
    {
        case SELECTION_ACTOR: return "A";
        case SELECTION_LIGHT: return "L";
        case SELECTION_CAMERA: return "C";
        default: return "?";
    }
}

static ImVec4 TypeColor(SelectionType t)
{
    switch (t)
    {
        case SELECTION_ACTOR: return ImVec4(0.45f, 0.75f, 1.0f, 1.0f);
        case SELECTION_LIGHT: return ImVec4(1.0f, 0.85f, 0.35f, 1.0f);
        case SELECTION_CAMERA: return ImVec4(0.6f, 1.0f, 0.6f, 1.0f);
        default: return ImVec4(0.7f, 0.7f, 0.7f, 1.0f);
    }
}

static bool Matches(const SelectableRef* r)
{
    if (!sFilter[0])
        return true;
    // case-insensitive "contains"
    std::string a = r->name, b = sFilter;
    std::transform(a.begin(), a.end(), a.begin(), ::tolower);
    std::transform(b.begin(), b.end(), b.begin(), ::tolower);
    return a.find(b) != std::string::npos;
}

static bool FolderHasMatch(Inspector* in, const std::string& folder)
{
    for (int i = 0; i < in->selectableCount; i++)
        if (in->selectables[i].folder[0] && IsInside(in->selectables[i].folder, folder) && Matches(&in->selectables[i]))
            return true;
    return false;
}

static int CountInFolder(Inspector* in, const std::string& folder)
{
    int n = 0;
    for (int i = 0; i < in->selectableCount; i++)
        if (in->selectables[i].folder[0] && IsInside(in->selectables[i].folder, folder))
            n++;
    return n;
}

/* ------------------------------------------------------------------------- */
/* Drawing                                                                   */
/* ------------------------------------------------------------------------- */

static void ItemDropTarget(const std::string& folder)
{
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kItemPayload))
        {
            sPending.kind = PENDING_ITEM_TO_FOLDER;
            sPending.item = *(const ItemPayload*)p->Data;
            sPending.path = folder;
        }
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kFolderPayload))
        {
            sPending.kind = PENDING_FOLDER_MOVE;
            sPending.path = (const char*)p->Data;
            sPending.path2 = folder;
        }
        ImGui::EndDragDropTarget();
    }
}

static void MoveToMenu(Inspector* in, ItemPayload item, const std::string& current)
{
    if (!ImGui::BeginMenu("Move to"))
        return;
    if (ImGui::MenuItem("(top level)", nullptr, current.empty()))
    {
        sPending.kind = PENDING_ITEM_TO_FOLDER;
        sPending.item = item;
        sPending.path.clear();
    }
    for (int i = 0; i < in->folderCount; i++)
    {
        if (ImGui::MenuItem(in->folders[i], nullptr, current == in->folders[i]))
        {
            sPending.kind = PENDING_ITEM_TO_FOLDER;
            sPending.item = item;
            sPending.path = in->folders[i];
        }
    }
    ImGui::EndMenu();
}

static void DrawItem(Inspector* in, int i, const SelectableRef* selected)
{
    SelectableRef* ref = &in->selectables[i];
    if (!Matches(ref))
        return;

    bool isSelected = selected && selected->index == ref->index && selected->type == ref->type;

    char name[96];
    if (ref->name[0])
        snprintf(name, sizeof(name), "%s", ref->name);
    else
        snprintf(name, sizeof(name), "(Unnamed) %d", ref->index);

    ImGui::PushID(i);
    ImGui::TextColored(TypeColor(ref->type), "%s", TypeTag(ref->type));
    ImGui::SameLine();
    if (ImGui::Selectable(name, isSelected))
        gSelected = (EditorSelection){ ref->type, ref->index };
    if (isSelected && sRevealSelected)
    {
        ImGui::SetScrollHereY(0.5f);
        sRevealSelected = false;
    }

    ItemPayload me = { (int)ref->type, ref->index };
    if (ImGui::BeginDragDropSource())
    {
        ImGui::SetDragDropPayload(kItemPayload, &me, sizeof(me));
        ImGui::Text("%s", name);
        ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget())
    {
        if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload(kItemPayload))
        {
            sPending.kind = PENDING_ITEM_BEFORE;
            sPending.item = *(const ItemPayload*)p->Data;
            sPending.target = me;
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextItem("##itemMenu"))
    {
        ImGui::TextDisabled("%s", name);
        ImGui::Separator();
        if (ImGui::MenuItem("Select"))
            gSelected = (EditorSelection){ ref->type, ref->index };
        MoveToMenu(in, me, ref->folder);
        Templates_MenuItems(in, ref->type, ref->index);
        if (ImGui::MenuItem("Delete", "X"))
        {
            sPending.kind = PENDING_DELETE_ITEM;
            sPending.item = me;
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

static void DrawFolderContents(Inspector* in, const std::string& folder, const SelectableRef* selected);

static void DrawFolder(Inspector* in, const std::string& path, const SelectableRef* selected)
{
    if (sFilter[0] && !FolderHasMatch(in, path))
        return;

    ImGui::PushID(path.c_str());

    if (sFilter[0])
        ImGui::SetNextItemOpen(true);
    else if (sRevealSelected && selected && selected->folder[0] && IsInside(selected->folder, path))
        ImGui::SetNextItemOpen(true);

    bool renaming = (sRenameFolder == path);
    char label[96];
    snprintf(label, sizeof(label), "%s  (%d)", LeafOf(path).c_str(), CountInFolder(in, path));
    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_SpanAvailWidth;
    bool open = ImGui::TreeNodeEx("##folder", flags, "%s", renaming ? "" : label);

    if (!renaming)
    {
        if (ImGui::BeginDragDropSource())
        {
            ImGui::SetDragDropPayload(kFolderPayload, path.c_str(), path.size() + 1);
            ImGui::Text("Folder %s", LeafOf(path).c_str());
            ImGui::EndDragDropSource();
        }
        ItemDropTarget(path);
    }

    if (ImGui::BeginPopupContextItem("##folderMenu"))
    {
        ImGui::TextDisabled("%s", path.c_str());
        ImGui::Separator();
        if (ImGui::MenuItem("New Actor here"))
        {
            sPending.kind = PENDING_SPAWN;
            sPending.spawnType = SELECTION_ACTOR;
            sPending.path = path;
        }
        if (ImGui::MenuItem("New Light here"))
        {
            sPending.kind = PENDING_SPAWN;
            sPending.spawnType = SELECTION_LIGHT;
            sPending.path = path;
        }
        if (ImGui::MenuItem("New Camera here"))
        {
            sPending.kind = PENDING_SPAWN;
            sPending.spawnType = SELECTION_CAMERA;
            sPending.path = path;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("New Folder inside"))
        {
            sPending.kind = PENDING_NEW_FOLDER;
            sPending.path = path;
        }
        if (ImGui::MenuItem("Rename"))
        {
            sRenameFolder = path;
            sRenameFocus = true;
            snprintf(sRenameBuf, sizeof(sRenameBuf), "%s", LeafOf(path).c_str());
        }
        if (ImGui::MenuItem("Delete folder (keep contents)"))
        {
            sPending.kind = PENDING_FOLDER_DELETE;
            sPending.path = path;
        }
        ImGui::EndPopup();
    }

    if (renaming)
    {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1);
        if (sRenameFocus)
        {
            ImGui::SetKeyboardFocusHere();
            sRenameFocus = false;
        }
        bool done = ImGui::InputText("##rename", sRenameBuf, sizeof(sRenameBuf),
                                     ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (done)
        {
            std::string leaf = sRenameBuf;
            std::replace(leaf.begin(), leaf.end(), '/', '_');
            if (!leaf.empty() && leaf != LeafOf(path))
            {
                std::string parent = ParentOf(path);
                sPending.kind = PENDING_FOLDER_MOVE; // a rename is a move to a new path
                sPending.path = path;
                sPending.path2 = "\x01" + (parent.empty() ? leaf : parent + "/" + leaf);
            }
            sRenameFolder.clear();
        }
        else if (ImGui::IsItemDeactivated())
        {
            sRenameFolder.clear();
        }
    }

    if (open)
    {
        DrawFolderContents(in, path, selected);
        ImGui::TreePop();
    }
    ImGui::PopID();
}

static void DrawFolderContents(Inspector* in, const std::string& folder, const SelectableRef* selected)
{
    for (const std::string& child : ChildFolders(in, folder))
        DrawFolder(in, child, selected);
    for (int i = 0; i < in->selectableCount; i++)
        if (folder == in->selectables[i].folder)
            DrawItem(in, i, selected);
}

static void ApplyPending(Inspector* in)
{
    Pending p = sPending;
    sPending = Pending();

    switch (p.kind)
    {
        case PENDING_ITEM_TO_FOLDER:
        {
            int i = FindItem(in, p.item);
            if (i < 0)
                break;
            snprintf(in->selectables[i].folder, sizeof(in->selectables[i].folder), "%s", p.path.c_str());
            MoveItem(in, i, in->selectableCount); // last in its folder
            break;
        }
        case PENDING_ITEM_BEFORE:
        {
            int from = FindItem(in, p.item);
            int to = FindItem(in, p.target);
            if (from < 0 || to < 0 || from == to)
                break;
            snprintf(in->selectables[from].folder, sizeof(in->selectables[from].folder), "%s", in->selectables[to].folder);
            MoveItem(in, from, to);
            break;
        }
        case PENDING_FOLDER_MOVE:
        {
            std::string to;
            if (!p.path2.empty() && p.path2[0] == '\x01')
                to = p.path2.substr(1); // rename: the full new path
            else
                to = p.path2.empty() ? LeafOf(p.path) : p.path2 + "/" + LeafOf(p.path);
            RePath(in, p.path, to);
            break;
        }
        case PENDING_FOLDER_DELETE:
        {
            std::string parent = ParentOf(p.path);
            // Objects directly in it go up one level; sub folders move up too.
            for (int i = 0; i < in->selectableCount; i++)
                if (p.path == in->selectables[i].folder)
                    snprintf(in->selectables[i].folder, sizeof(in->selectables[i].folder), "%s", parent.c_str());
            for (const std::string& child : ChildFolders(in, p.path))
                RePath(in, child, parent.empty() ? LeafOf(child) : parent + "/" + LeafOf(child));
            int idx = FindFolder(in, p.path);
            if (idx >= 0)
                RemoveFolderEntry(in, idx);
            break;
        }
        case PENDING_NEW_FOLDER:
        {
            std::string path = UniqueFolder(in, p.path, "New Folder");
            AddFolder(in, path);
            sRenameFolder = path;
            sRenameFocus = true;
            snprintf(sRenameBuf, sizeof(sRenameBuf), "%s", LeafOf(path).c_str());
            break;
        }
        case PENDING_SPAWN:
        {
            int before = in->selectableCount;
            if (p.spawnType == SELECTION_ACTOR)
                Engine_ActorSpawn(in);
            else if (p.spawnType == SELECTION_LIGHT)
                Engine_Light_Spawn(&in->lightInfo, in);
            else if (p.spawnType == SELECTION_CAMERA)
                Engine_CameraSpawn(in);
            if (in->selectableCount > before)
            {
                SelectableRef* r = &in->selectables[in->selectableCount - 1];
                snprintf(r->folder, sizeof(r->folder), "%s", p.path.c_str());
                gSelected = (EditorSelection){ r->type, r->index };
            }
            break;
        }
        case PENDING_DELETE_ITEM:
            Select_DeleteObject(in, (SelectionType)p.item.type, p.item.index);
            break;
        default:
            break;
    }
}

void Hierarchy_Draw(Inspector* in)
{
    SyncFolders(in);

    if (gSelected.type != sLastSelected.type || gSelected.index != sLastSelected.index)
    {
        sLastSelected = gSelected;
        sRevealSelected = gSelected.type != SELECTION_NONE; // open its folders and scroll to it
    }

    ImGui::Text("Scene Objects (%d)", in->selectableCount);
    ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 22.0f);
    if (ImGui::SmallButton("+##newFolder"))
    {
        sPending.kind = PENDING_NEW_FOLDER;
        sPending.path.clear();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("New folder");

    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##hierFilter", "Search", sFilter, sizeof(sFilter));
    ImGui::Separator();

    const SelectableRef* selected = Select_GetSelectedRef(in);

    ImGui::BeginChild("##hierarchy", ImVec2(0, 0));
    DrawFolderContents(in, "", selected);

    // The empty space below the list: drop here = top level.
    ImVec2 rest = ImGui::GetContentRegionAvail();
    if (rest.y < 40.0f)
        rest.y = 40.0f;
    ImGui::InvisibleButton("##hierRoot", ImVec2(rest.x > 1.0f ? rest.x : 1.0f, rest.y));
    ItemDropTarget("");
    // right-click the empty space: new things at the top level
    if (ImGui::BeginPopupContextItem("##rootMenu"))
    {
        if (ImGui::MenuItem("New Actor"))
        {
            sPending.kind = PENDING_SPAWN;
            sPending.spawnType = SELECTION_ACTOR;
            sPending.path.clear();
        }
        if (ImGui::MenuItem("New Light"))
        {
            sPending.kind = PENDING_SPAWN;
            sPending.spawnType = SELECTION_LIGHT;
            sPending.path.clear();
        }
        if (ImGui::MenuItem("New Camera"))
        {
            sPending.kind = PENDING_SPAWN;
            sPending.spawnType = SELECTION_CAMERA;
            sPending.path.clear();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("New Folder"))
        {
            sPending.kind = PENDING_NEW_FOLDER;
            sPending.path.clear();
        }
        ImGui::EndPopup();
    }
    ImGui::EndChild();

    sRevealSelected = false;

    if (sPending.kind != PENDING_NONE)
        ApplyPending(in);
}

/* ------------------------------------------------------------------------- */
/* Saving (in the .nprj, version 5+)                                         */
/* ------------------------------------------------------------------------- */

void Hierarchy_Write(FILE* f, Inspector* in)
{
    SyncFolders(in);
    int folderCount = in->folderCount;
    fwrite(&folderCount, sizeof(int), 1, f);
    for (int i = 0; i < folderCount; i++)
        fwrite(in->folders[i], 1, sizeof(in->folders[i]), f);

    int count = in->selectableCount;
    fwrite(&count, sizeof(int), 1, f);
    for (int i = 0; i < count; i++)
    {
        int type = (int)in->selectables[i].type;
        int index = in->selectables[i].index;
        fwrite(&type, sizeof(int), 1, f);
        fwrite(&index, sizeof(int), 1, f);
        fwrite(in->selectables[i].folder, 1, sizeof(in->selectables[i].folder), f);
    }
}

void Hierarchy_Read(FILE* f, Inspector* in)
{
    in->folderCount = 0;
    int folderCount = 0;
    if (fread(&folderCount, sizeof(int), 1, f) != 1 || folderCount < 0 || folderCount > 4096)
        return;
    for (int i = 0; i < folderCount; i++)
    {
        char path[sizeof(in->folders[0])];
        if (fread(path, 1, sizeof(path), f) != sizeof(path))
            return;
        path[sizeof(path) - 1] = '\0';
        AddFolder(in, path);
    }

    int count = 0;
    if (fread(&count, sizeof(int), 1, f) != 1 || count < 0 || count > 4096)
        return;
    for (int i = 0; i < count; i++)
    {
        int type = 0, index = 0;
        char folder[sizeof(in->selectables[0].folder)];
        if (fread(&type, sizeof(int), 1, f) != 1 || fread(&index, sizeof(int), 1, f) != 1 ||
            fread(folder, 1, sizeof(folder), f) != sizeof(folder))
            return;
        folder[sizeof(folder) - 1] = '\0';
        int at = FindItem(in, ItemPayload{ type, index });
        if (at >= 0)
            memcpy(in->selectables[at].folder, folder, sizeof(folder));
    }
}
