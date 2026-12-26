#pragma once

#include <string>

/* The status bar along the bottom of the editor: the last message (saved,
 * imported, warnings...), with a Clear button. Warnings and errors are red. */
enum StatusKind
{
    STATUS_INFO,
    STATUS_WARNING,
    STATUS_ERROR,
};

void Status_Set(StatusKind kind, const std::string& text);
void Status_Clear();
float Status_Height();   // the bar's height: the panels end above it
void Status_DrawBar();   // every frame, inside the ImGui frame
