#include "editor_input.hpp"
#include "editor_cam.hpp"
#include "editor_templates.hpp"
#include "editor_sound.hpp"
#include "editor_selection.hpp"
#include "imgui.h"
#include "raylib.h"
#include "editor_inspector.hpp"
#include "editor_light.hpp"
#include "editor_undo.hpp"
#include "editor_atlas.hpp"
#include "editor_hud.hpp"
#include <string.h>
#include <stdio.h>
#include <raymath.h>

EditorSelection gSelected = { SELECTION_NONE, -1 };
EditorSelection gHovered = { SELECTION_NONE, -1 };

static float currentClosestDist = -1.0f;

extern bool gRightMouseDragged; // main.cpp
static EditorSelection sRightPressHover = { SELECTION_NONE, -1 };
static EditorSelection sContextTarget = { SELECTION_NONE, -1 };
static bool sContextOpenRequest = false;

void Select_Register(Inspector* inspector, SelectionType type, int index, Vector3* posPtr, Vector3* rotPtr, Vector3* scalePtr, float radius, int* selectedModePtr)
{
    if (inspector->selectableCount >= 512)
    {
        return;
    }

    int idx = inspector->selectableCount;
    inspector->selectables[idx] = (SelectableRef){
        .type = type,
        .index = index,
        .posPtr = posPtr,
        .rotPtr = rotPtr,
        .scalePtr = scalePtr,
        .radius = radius,
        .selectedModePtr = selectedModePtr
    };
    if (type == SELECTION_ACTOR)
    {
        snprintf(inspector->selectables[idx].name, sizeof(inspector->selectables[idx].name), "Actor %d", index);
    }
    else if (type == SELECTION_LIGHT)
    {
        snprintf(inspector->selectables[idx].name, sizeof(inspector->selectables[idx].name), "Light %d", index);
    }
    else if (type == SELECTION_CAMERA)
    {
        snprintf(inspector->selectables[idx].name, sizeof(inspector->selectables[idx].name), "Camera %d", index);
    }
    else
    {
        snprintf(inspector->selectables[idx].name, sizeof(inspector->selectables[idx].name), "GameObject %d", index);
    }
    inspector->selectableCount++;
}

void Select_StartFrame()
{
    currentClosestDist = -1.0f;
}

// is the sphere under the mouse?
bool Select_CheckSphere(Ray ray, Vector3 center, float radius, SelectionType type, int index, EditorSelection* outSelection)
{
    RayCollision collision = GetRayCollisionSphere(ray, center, radius);
    if (collision.hit)
    {
        if (currentClosestDist < 0.0f || collision.distance < currentClosestDist)
        {
            currentClosestDist = collision.distance;
            outSelection->type = type;
            outSelection->index = index;
            return true;
        }
    }
    return false;
}

void Select_UpdateAll(Inspector* inspector)
{
    Undo_Update(inspector);

    // X deletes what is selected (not while typing in a text field, nor while
    // moving it with G: there X locks the move to the X axis).
    if (IsKeyPressed(KEY_X) && gSelected.type != SELECTION_NONE && !inspector->dragActorMode && !ImGui::GetIO().WantTextInput && !SoundEditor_WantsKeys() && !InputEditor_WantsKeys() && !AtlasEditor_WantsKeys() && !HudEditor_WantsKeys())
    {
        Select_DeleteObject(inspector, gSelected.type, gSelected.index);
    }

    // clear all, but keep the selected one marked (gSelected)
    for (int i = 0; i < inspector->selectableCount; i++)
    {
        SelectableRef* ref = &inspector->selectables[i];

        if (gSelected.type == ref->type && gSelected.index == ref->index)
        {
            *ref->selectedModePtr = 2; // Valgt (beholdes selv over ImGui)
        }
        else
        {
            *ref->selectedModePtr = 0; // Standard / uvalgt
        }
    }

    gHovered = (EditorSelection){ SELECTION_NONE, -1 };

    // Right click released without turning the camera (main.cpp) on an actor,
    // light or camera: open the context menu for it.
    if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT))
    {
        if (sRightPressHover.type != SELECTION_NONE && !gRightMouseDragged)
        {
            sContextTarget = sRightPressHover;
            sContextOpenRequest = true;
        }
        sRightPressHover = (EditorSelection){ SELECTION_NONE, -1 };
    }

    // the mouse over ImGui: no 3D hover or picking under the menus
    if (ImGui::GetIO().WantCaptureMouse)
    {
        return;
    }

    Ray ray = Viewport_MouseRay(GetMousePosition(), inspector->camera);
    Select_StartFrame();

    currentClosestDist = -1.0f;

    for (int i = 0; i < inspector->selectableCount; i++)
    {
        SelectableRef* ref = &inspector->selectables[i];
        Select_CheckSphere(ray, *ref->posPtr, ref->radius, ref->type, ref->index, &gHovered);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        gSelected = gHovered;
    }

    // Right click: remember what was under the mouse when it was pressed.
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))
    {
        sRightPressHover = gHovered;
    }

    // hover color (1) on what the mouse points at in 3D
    for (int i = 0; i < inspector->selectableCount; i++)
    {
        SelectableRef* ref = &inspector->selectables[i];

        if (gHovered.type == ref->type && gHovered.index == ref->index)
        {
            // keep the selected color (2) over the hover color (1)
            if (*ref->selectedModePtr != 2)
            {
                *ref->selectedModePtr = 1;
            }
        }
    }
}

SelectableRef* Select_GetSelectedRef(Inspector* inspector)
{
    if (gSelected.type == SELECTION_NONE || gSelected.index < 0)
    {
        return NULL; // Ingenting er valgt
    }

    for (int i = 0; i < inspector->selectableCount; i++)
    {
        if (inspector->selectables[i].type == gSelected.type &&
            inspector->selectables[i].index == gSelected.index)
        {
            return &inspector->selectables[i]; // Returnerer peker til den valgte referansen
        }
    }
    return NULL;
}

void nTransform_Update(nTransform* t)
{
    // a rotation matrix from the Euler angles (radians)
    Matrix matRot = MatrixRotateXYZ((Vector3){
        DEG2RAD * t->rotation.x,
        DEG2RAD * t->rotation.y,
        DEG2RAD * t->rotation.z });

    // the local axes are its columns (raylib layout)
    t->right = (Vector3){ matRot.m0, matRot.m1, matRot.m2 };
    t->up = (Vector3){ matRot.m4, matRot.m5, matRot.m6 };
    t->forward = (Vector3){ matRot.m8, matRot.m9, matRot.m10 };
}

void Select_UpdateCurSelection(Inspector* inspector)
{
    // A new object selected (in the scene, the hierarchy, a menu...):
    // the inspector shows its data, like Unity. Deselecting keeps the tab.
    static EditorSelection sLast = { SELECTION_NONE, -1 };
    bool changed = gSelected.type != sLast.type || gSelected.index != sLast.index;
    if (changed && gSelected.type != SELECTION_NONE)
    {
        inspector->tab = TAB_SELECTABLE;
    }
    sLast = gSelected;
}
/* Where the data of selectable (type, index) lives. */
static void Select_PointToData(Inspector* inspector, SelectableRef* ref)
{
    int i = ref->index;
    switch (ref->type)
    {
        case SELECTION_ACTOR:
        {
            EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[i];
            ref->posPtr = &a->pos;
            ref->rotPtr = &a->rot;
            ref->scalePtr = &a->scale;
            ref->selectedModePtr = &a->selectedMode;
            break;
        }
        case SELECTION_LIGHT:
        {
            EngineLight* l = &inspector->lightInfo.lights[i];
            ref->posPtr = &l->pos;
            ref->rotPtr = &l->dir;
            ref->scalePtr = NULL;
            ref->selectedModePtr = &l->selectedMode;
            break;
        }
        case SELECTION_CAMERA:
        {
            Cam* c = &inspector->camCtx.camera[i];
            ref->posPtr = &c->pos;
            ref->rotPtr = &c->rot;
            ref->scalePtr = NULL;
            ref->selectedModePtr = &c->selectedMode;
            break;
        }
        default:
            break;
    }
}

static const char* DefaultNameFormat(SelectionType type)
{
    switch (type)
    {
        case SELECTION_ACTOR: return "Actor %d";
        case SELECTION_LIGHT: return "Light %d";
        case SELECTION_CAMERA: return "Camera %d";
        default: return NULL;
    }
}

void Select_DeleteObject(Inspector* inspector, SelectionType type, int index)
{
    bool valid = (type == SELECTION_ACTOR && index >= 0 && index < inspector->actorInfo.count) ||
                 (type == SELECTION_LIGHT && index >= 0 && index < inspector->lightInfo.count) ||
                 (type == SELECTION_CAMERA && index >= 0 && index < inspector->camCtx.camCount);
    if (!valid)
        return;

    Undo_RecordDelete(inspector, type, index); // before the data is gone

    switch (type)
    {
        case SELECTION_ACTOR:
            if (index >= inspector->actorInfo.count) return;
            Engine_ActorDelete(inspector, index);
            break;
        case SELECTION_LIGHT:
            if (index >= inspector->lightInfo.count) return;
            Engine_LightDelete(inspector, index);
            break;
        case SELECTION_CAMERA:
            if (index >= inspector->camCtx.camCount) return;
            Engine_CameraDelete(inspector, index);
            break;
        default:
            return;
    }

    // Selectables: drop the deleted one, move the later ones of the same type down.
    const char* fmt = DefaultNameFormat(type);
    int out = 0;
    for (int i = 0; i < inspector->selectableCount; i++)
    {
        SelectableRef ref = inspector->selectables[i];
        if (ref.type == type)
        {
            if (ref.index == index)
                continue;
            if (ref.index > index)
            {
                char oldDefault[64];
                snprintf(oldDefault, sizeof(oldDefault), fmt, ref.index);
                ref.index--;
                if (strcmp(ref.name, oldDefault) == 0) // keep names the user typed
                    snprintf(ref.name, sizeof(ref.name), fmt, ref.index);
            }
            Select_PointToData(inspector, &ref);
        }
        inspector->selectables[out++] = ref;
    }
    inspector->selectableCount = out;

    gSelected = (EditorSelection){ SELECTION_NONE, -1 };
    gHovered = (EditorSelection){ SELECTION_NONE, -1 };
    sRightPressHover = gHovered;
    inspector->dragActorMode = false;
}

void Select_DrawContextMenu(Inspector* inspector)
{
    if (sContextOpenRequest)
    {
        ImGui::OpenPopup("##viewportObjectMenu");
        sContextOpenRequest = false;
    }

    if (!ImGui::BeginPopup("##viewportObjectMenu"))
        return;

    const SelectableRef* target = NULL;
    for (int i = 0; i < inspector->selectableCount; i++)
        if (inspector->selectables[i].type == sContextTarget.type &&
            inspector->selectables[i].index == sContextTarget.index)
            target = &inspector->selectables[i];

    if (!target)
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
        return;
    }

    ImGui::TextDisabled("%s", target->name);
    ImGui::Separator();
    if (ImGui::MenuItem("Select"))
        gSelected = sContextTarget;
    Templates_MenuItems(inspector, sContextTarget.type, sContextTarget.index);
    if (ImGui::MenuItem("Delete", "X"))
    {
        Select_DeleteObject(inspector, sContextTarget.type, sContextTarget.index);
        sContextTarget = (EditorSelection){ SELECTION_NONE, -1 };
    }
    ImGui::EndPopup();
}

void Select_InsertRestored(Inspector* inspector, int selPos, SelectableRef ref)
{
    const char* fmt = DefaultNameFormat(ref.type);

    // Later objects of the same type move up one index again.
    for (int i = 0; i < inspector->selectableCount; i++)
    {
        SelectableRef* r = &inspector->selectables[i];
        if (r->type != ref.type || r->index < ref.index)
            continue;
        if (fmt)
        {
            char oldDefault[64];
            snprintf(oldDefault, sizeof(oldDefault), fmt, r->index);
            r->index++;
            if (strcmp(r->name, oldDefault) == 0)
                snprintf(r->name, sizeof(r->name), fmt, r->index);
        }
        else
        {
            r->index++;
        }
    }

    if (inspector->selectableCount < 512)
    {
        if (selPos < 0 || selPos > inspector->selectableCount)
            selPos = inspector->selectableCount;
        memmove(&inspector->selectables[selPos + 1], &inspector->selectables[selPos],
                sizeof(inspector->selectables[0]) * (size_t)(inspector->selectableCount - selPos));
        inspector->selectables[selPos] = ref;
        inspector->selectableCount++;
    }

    // Arrays moved: every selectable of this type points at its data again.
    for (int i = 0; i < inspector->selectableCount; i++)
        if (inspector->selectables[i].type == ref.type)
            Select_PointToData(inspector, &inspector->selectables[i]);
}
