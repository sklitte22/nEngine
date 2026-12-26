#pragma once

/* What the editor looks like, kept over an auto reload, a project switch and a
 * restart: the window (size, place, maximized, full screen), which headers and
 * tree nodes are open in every panel, the bottom panel's tab, the selected
 * object, cutscene and camera point. (imgui.ini keeps the panel sizes.) */

#include <nlohmann/json.hpp>
#include <string>

typedef struct Inspector Inspector;

/* the window: saved to a file of its own (it is the editor's, not a project's) */
void UiState_SaveWindow(const std::string& path);
void UiState_LoadWindow(const std::string& path); // once, after InitWindow
void UiState_Update();                            // every frame, inside the ImGui frame

/* the rest: into a project's session json */
void UiState_Save(nlohmann::json& j, Inspector* inspector);
void UiState_Apply(const nlohmann::json& j, Inspector* inspector); // after the scene is loaded
