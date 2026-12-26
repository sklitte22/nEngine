#pragma once

#include <raylib.h>
#include "editor_selection.hpp"

struct Inspector;

/* Undo / redo for the scene viewport: deleting actors, lights and cameras, and
 * moving them with G. Cmd/Ctrl+Z undoes, Cmd/Ctrl+Shift+Z (or Ctrl+Y) redoes.
 * The history is cleared when another map is loaded. */

void Undo_RecordDelete(Inspector* inspector, SelectionType type, int index); // call before deleting
void Undo_RecordCreate(Inspector* inspector, SelectionType type, int index); // call after placing
void Undo_RecordMove(SelectionType type, int index, Vector3 from, Vector3 to);

void Undo_Undo(Inspector* inspector);
void Undo_Redo(Inspector* inspector);
bool Undo_CanUndo(void);
bool Undo_CanRedo(void);
const char* Undo_UndoLabel(void); // "" if nothing
const char* Undo_RedoLabel(void);
void Undo_Clear(void);

/* Every frame: keyboard shortcuts, and clearing the history on a map change. */
void Undo_Update(Inspector* inspector);
