/* Panel layout: see editor_layout.hpp. */
#include "editor_layout.hpp"
#include "editor_status.hpp"
#include "editor_inspector.hpp"
#include "editor_cutscenes.hpp"
#include "editor_light.hpp"
#include "editor_templates.hpp"
#include "imgui.h"
#include <algorithm>

EditorLayout gLayout = { 20.0f, 200.0f, 280.0f, 220.0f, 0.0f, false };
int gBottomTab = 0;
int gBottomTabRequest = -1;

static const ImGuiWindowFlags kPanelFlags = ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoCollapse |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus;

void Scene_DrawUI(Inspector* inspector); // scene.cpp
void DrawContextMenu(Inspector* inspector); // inspector.cpp

static float ScreenW() { return ImGui::GetIO().DisplaySize.x; }
static float ScreenH() { return ImGui::GetIO().DisplaySize.y; }

void Layout_Begin()
{
    gLayout.top = ImGui::GetFrameHeight(); // the main menu bar
    gLayout.status = Status_Height();      // the status bar along the bottom
    // keep room for the viewport when the window is small
    float w = ScreenW(), h = ScreenH() - gLayout.top - gLayout.status;
    gLayout.left = std::clamp(gLayout.left, 120.0f, std::max(120.0f, w * 0.35f));
    gLayout.right = std::clamp(gLayout.right, 180.0f, std::max(180.0f, w * 0.45f));
    gLayout.bottom = std::clamp(gLayout.bottom, 80.0f, std::max(80.0f, h * 0.7f));
}

/* Only the inner edge resizes: the window's position is set every frame and the
 * size constraints pin the other axis, so a drag changes one number. The size
 * is set only on first use, so the one saved in imgui.ini wins. */
void Layout_LeftPanel(Inspector* inspector)
{
    float h = ScreenH() - gLayout.top - gLayout.status;
    ImGui::SetNextWindowPos(ImVec2(0, gLayout.top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(gLayout.left, h), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(120, h), ImVec2(ScreenW() * 0.35f, h));
    if (ImGui::Begin("Left Panel", NULL, kPanelFlags))
        Hierarchy_Draw(inspector);
    gLayout.left = ImGui::GetWindowWidth();
    ImGui::End();

    DrawContextMenu(inspector); // appends the right-click menu to "Left Panel"
}

void Layout_RightPanel(Inspector* inspector)
{
    float h = ScreenH() - gLayout.top - gLayout.status;
    ImGui::SetNextWindowPos(ImVec2(ScreenW() - gLayout.right, gLayout.top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(gLayout.right, h), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(180, h), ImVec2(ScreenW() * 0.45f, h));
    if (ImGui::Begin("Inspector Panel", NULL, kPanelFlags))
    {
        Scene_DrawUI(inspector);
        ImGui::Separator();
    }
    gLayout.right = ImGui::GetWindowWidth();
    ImGui::End();
}

void Layout_BottomPanel(Inspector* inspector)
{
    float w = std::max(100.0f, ScreenW() - gLayout.left - gLayout.right);
    float maxH = (ScreenH() - gLayout.top - gLayout.status) * 0.7f;
    ImGui::SetNextWindowPos(ImVec2(gLayout.left, ScreenH() - gLayout.status - gLayout.bottom), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, gLayout.bottom), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(w, 80), ImVec2(w, std::max(80.0f, maxH)));

    // no title bar: the tabs are the title
    if (ImGui::Begin("Bottom Panel", NULL, kPanelFlags | ImGuiWindowFlags_NoTitleBar))
    {
        if (ImGui::BeginTabBar("##bottomTabs"))
        {
            // gBottomTabRequest: chosen once (the editor coming back as it was left)
            ImGuiTabItemFlags f0 = gBottomTabRequest == 0 ? ImGuiTabItemFlags_SetSelected : 0;
            ImGuiTabItemFlags f1 = gBottomTabRequest == 1 ? ImGuiTabItemFlags_SetSelected : 0;
            gBottomTabRequest = -1;
            if (ImGui::BeginTabItem("Timeline", NULL, f0))
            {
                gBottomTab = 0;
                DrawTimeline(inspector);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Templates", NULL, f1))
            {
                gBottomTab = 1;
                Templates_DrawPanel(inspector);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    // a drag of the top edge moves the window up; the height is what counts
    gLayout.bottom = ImGui::GetWindowHeight();
    ImGui::End();
}

/* ---------- status bar ---------- */

static std::string sStatusText;
static StatusKind sStatusKind = STATUS_INFO;

void Status_Set(StatusKind kind, const std::string& text)
{
    sStatusKind = kind;
    sStatusText = text;
}

void Status_Clear()
{
    sStatusText.clear();
    sStatusKind = STATUS_INFO;
}

float Status_Height()
{
    return ImGui::GetFrameHeight() + 6.0f;
}

void Status_DrawBar()
{
    float h = Status_Height();
    ImGui::SetNextWindowPos(ImVec2(0, ScreenH() - h), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(ScreenW(), h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 3));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
    if (ImGui::Begin("##StatusBar", NULL, flags))
    {
        ImGui::BeginDisabled(sStatusText.empty());
        if (ImGui::SmallButton("Clear"))
            Status_Clear();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        if (sStatusKind == STATUS_INFO)
            ImGui::TextDisabled("%s", sStatusText.c_str());
        else
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s%s",
                               sStatusKind == STATUS_ERROR ? "Error: " : "Warning: ", sStatusText.c_str());
        if (!sStatusText.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", sStatusText.c_str()); // the whole of a long message
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}
