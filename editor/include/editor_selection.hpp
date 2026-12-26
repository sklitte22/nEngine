#pragma once

#include <raylib.h>
#include "types.h"

struct Inspector;

typedef enum
{
    SELECTION_NONE = 0,
    SELECTION_LIGHT,
    SELECTION_MESH,
    SELECTION_OBJECT,
    SELECTION_ACTOR,
    SELECTION_CAMERA
} SelectionType;

typedef struct nTransform
{
    Vector3 position;
    Vector3 rotation;
    Vector3 up;
    Vector3 forward;
    Vector3 right;
} nTransform;

typedef struct
{
    SelectionType type;
    char name[64];
    int index;
    float radius;
} SavedSelectableRef;

typedef struct
{
    SelectionType type;
    char name[64];
    int index;
    Vector3* posPtr;
    Vector3* rotPtr;
    Vector3* scalePtr;
    nTransform transform;
    float radius;
    int* selectedModePtr; // matches EngineLight's int
    char folder[64];      // hierarchy folder ("Enemies/Grass", "" = top level)
} SelectableRef;

typedef struct
{
    SelectionType type;
    int index;
} EditorSelection;

extern EditorSelection gSelected;

void Select_Register(Inspector* inspector, SelectionType type, int index, Vector3* posPtr, Vector3* rotPtr, Vector3* scalePtr, float radius, int* selectedModePtr);
void Select_UpdateAll(Inspector* inspector);
SelectableRef* Select_GetSelectedRef(Inspector* inspector);
void Select_UpdateCurSelection(Inspector* inspector);
/* Deletes an actor, light or camera, and fixes every selectable after it. */
void Select_DeleteObject(Inspector* inspector, SelectionType type, int index);
/* Right-click menu in the viewport (call inside the ImGui frame). */
void Select_DrawContextMenu(Inspector* inspector);
/* Undo: puts a selectable back at list position `selPos`, moving the later ones
 * of the same type up one index. The object's data must already be back. */
void Select_InsertRestored(Inspector* inspector, int selPos, SelectableRef ref);
