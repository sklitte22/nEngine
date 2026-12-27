/* The collision overlay: see editor_collision_view.hpp. */
#include "editor_collision_view.hpp"
#include "editor_inspector.hpp"
#include "imgui.h"
#include <raylib.h>
#include <raymath.h>
#include <rlgl.h>
#include <cmath>

CollisionView gCollisionView = {
    .showScene = true,
    .showActors = true,
    .fill = true,
    .wire = true,
    .xray = false,
    .showExits = true,
    .always = false,
    .colorMode = COLVIEW_COLOR_SURFACE,
    .opacity = 0.35f,
};

bool CollisionView_Active(const Inspector* inspector)
{
    return inspector->inCollisionMode || gCollisionView.always;
}

/* A point moved a little toward the eye: the overlay never fights the mesh it
 * lies on (z-fighting), at any distance, since the step grows with it. */
static Vector3 TowardEye(Vector3 v, Vector3 eye, float amount)
{
    return Vector3Add(v, Vector3Scale(Vector3Subtract(eye, v), amount));
}

static Color SurfaceColor(int surface)
{
    // golden-ratio hues: neighbors differ a lot
    float hue = fmodf(surface * 137.508f + 200.0f, 360.0f);
    return ColorFromHSV(hue, 0.55f, 0.95f);
}

static Color TypeColor(Vector3 n)
{
    if (n.y > 0.5f)
        return (Color){ 80, 150, 255, 255 };  // floor
    if (n.y < -0.8f)
        return (Color){ 230, 90, 200, 255 };  // ceiling
    return (Color){ 90, 220, 120, 255 };      // wall
}

void CollisionView_Draw(Inspector* inspector)
{
    const CollisionHeader* header = inspector->collision.colHeader;
    if (!CollisionView_Active(inspector) || header == NULL || header->triangles == NULL)
        return;
    const CollisionView* cv = &gCollisionView;
    Vector3 eye = inspector->camera.position;
    int selected = inspector->inCollisionMode ? inspector->selectedSurface : -1;
    if (selected == 0xFF)
        selected = -1;

    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    if (cv->xray)
        rlDisableDepthTest();

    for (int pass = 0; pass < 2; pass++) // faces, then edges over them
    {
        if (pass == 0 && !cv->fill)
            continue;
        if (pass == 1 && !cv->wire)
            continue;
        if (pass == 0)
            rlDisableDepthMask(); // see-through faces must not hide each other

        for (int i = 0; i < header->triangleCount; i++)
        {
            const CollisionTriangle* tri = &header->triangles[i];
            Vector3 v[3] = {
                { tri->p0[0] / 10.0f, tri->p0[1] / 10.0f, tri->p0[2] / 10.0f },
                { tri->p1[0] / 10.0f, tri->p1[1] / 10.0f, tri->p1[2] / 10.0f },
                { tri->p2[0] / 10.0f, tri->p2[1] / 10.0f, tri->p2[2] / 10.0f },
            };
            bool isSel = tri->mat_idx == selected;
            bool isExit = cv->showExits && inspector->surfaceData && tri->mat_idx < inspector->surfaceDataCount &&
                          inspector->surfaceData[tri->mat_idx].exit != 0;

            Color c;
            if (isSel)
                c = (Color){ 255, 230, 40, 255 };
            else if (isExit)
                c = (Color){ 255, 140, 30, 255 };
            else if (cv->colorMode == COLVIEW_COLOR_SURFACE)
                c = SurfaceColor(tri->mat_idx);
            else if (cv->colorMode == COLVIEW_COLOR_TYPE)
                c = TypeColor(Vector3Normalize(Vector3CrossProduct(Vector3Subtract(v[1], v[0]),
                                                                   Vector3Subtract(v[2], v[0]))));
            else
                c = LIGHTGRAY;

            if (pass == 0)
            {
                float a = isSel ? 0.7f : (isExit ? 0.6f : cv->opacity);
                for (int k = 0; k < 3; k++)
                    v[k] = TowardEye(v[k], eye, 0.002f);
                DrawTriangle3D(v[0], v[1], v[2], Fade(c, a));
            }
            else
            {
                for (int k = 0; k < 3; k++)
                    v[k] = TowardEye(v[k], eye, 0.003f);
                Color e = isSel ? (Color){ 255, 250, 180, 255 } : Fade(ColorBrightness(c, -0.45f), 0.8f);
                DrawLine3D(v[0], v[1], e);
                DrawLine3D(v[1], v[2], e);
                DrawLine3D(v[2], v[0], e);
            }
        }
        rlDrawRenderBatchActive();
        if (pass == 0)
            rlEnableDepthMask();
    }

    if (cv->xray)
        rlEnableDepthTest();
    rlEnableBackfaceCulling();
}

void CollisionView_DrawSettings(Inspector* inspector)
{
    (void)inspector;
    if (!ImGui::CollapsingHeader("View", ImGuiTreeNodeFlags_DefaultOpen))
        return;
    CollisionView* cv = &gCollisionView;

    ImGui::TextDisabled("Scene");
    ImGui::Checkbox("Meshes", &cv->showScene);
    ImGui::SameLine();
    ImGui::Checkbox("Actors", &cv->showActors);

    ImGui::TextDisabled("Collision");
    ImGui::Checkbox("Faces", &cv->fill);
    ImGui::SameLine();
    ImGui::Checkbox("Edges", &cv->wire);
    ImGui::SameLine();
    ImGui::Checkbox("X-ray", &cv->xray);
    ImGui::SetItemTooltip("Collision through walls and floors.");

    static const char* kColors[] = { "By surface", "Floor / wall / ceiling", "Plain" };
    ImGui::Combo("Color", &cv->colorMode, kColors, IM_ARRAYSIZE(kColors));
    if (cv->colorMode == COLVIEW_COLOR_TYPE)
    {
        ImGui::TextColored(ImVec4(0.31f, 0.59f, 1, 1), "floor");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.86f, 0.47f, 1), "wall");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.9f, 0.35f, 0.78f, 1), "ceiling");
    }
    ImGui::SliderFloat("Opacity", &cv->opacity, 0.0f, 1.0f, "%.2f");
    ImGui::Checkbox("Exits in orange", &cv->showExits);
    ImGui::Checkbox("Show in all tabs", &cv->always);
}
