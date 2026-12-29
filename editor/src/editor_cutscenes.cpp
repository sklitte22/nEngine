
#include "editor_cutscenes.hpp"
#include "editor_inspector.hpp"
#include "editor_cam.hpp"
#include "editor_project.hpp"
#include "editor_cs_func.hpp"
#include "editor_selection.hpp"
#include "editor_status.hpp"
#include "imgui.h"

#include <cstring>
#include <cmath>
#include <algorithm>
#include <cstdlib>

#include "raymath.h"

#define this _this
extern "C"
{
#include "play.h"
#include "cs_func.h"
};
#undef this

float zoom = 1.0f;
float timelineOffset = 0.0f;

// The preview waits at a Dialog command's end until its text is closed: Enter turns the page.
static bool sWaitingForDialog = false;

void ResolveCamPointIds(Inspector* inspector)
{
    if (!inspector)
    {
        return;
    }

    if (inspector->nextCamPointId < 1)
    {
        inspector->nextCamPointId = 1;
    }

    // collect the ids in use first, so new ids never collide
    int maxId = inspector->nextCamPointId - 1;
    for (int c = 0; c < inspector->cutsceneCount; c++)
    {
        CutsceneData* cs = &inspector->cutscenes[c];
        if (!cs || !cs->camPoints)
        {
            continue;
        }

        for (int p = 0; p < cs->camPointsCount; p++)
        {
            if (cs->camPoints[p].id > maxId)
            {
                maxId = cs->camPoints[p].id;
            }
        }
    }

    int nextId = maxId + 1;

    for (int c = 0; c < inspector->cutsceneCount; c++)
    {
        CutsceneData* cs = &inspector->cutscenes[c];
        if (!cs || !cs->camPoints)
        {
            continue;
        }

        for (int p = 0; p < cs->camPointsCount; p++)
        {
            int curId = cs->camPoints[p].id;
            bool duplicate = (curId <= 0);

            if (!duplicate)
            {
                // the same id earlier in this or another cutscene?
                for (int pc = 0; pc <= c && !duplicate; pc++)
                {
                    CutsceneData* otherCs = &inspector->cutscenes[pc];
                    if (!otherCs || !otherCs->camPoints)
                    {
                        continue;
                    }

                    int limit = (pc == c) ? p : otherCs->camPointsCount;
                    for (int pp = 0; pp < limit; pp++)
                    {
                        if (otherCs->camPoints[pp].id == curId)
                        {
                            duplicate = true;
                            break;
                        }
                    }
                }
            }

            if (duplicate)
            {
                int oldId = cs->camPoints[p].id;
                int assignedId = nextId++;
                cs->camPoints[p].id = assignedId;

                if (inspector->selectedCamPoint == oldId && oldId != 0)
                {
                    inspector->selectedCamPoint = assignedId;
                }
            }
        }
    }

    inspector->nextCamPointId = nextId;
}

/* ---------- the view and the camera points ---------- */

/* Holding the timeline (or a point on it) shows the cutscene's camera, fov
 * too; let go, and the view has its own fov again (it stays where it is). */
static bool sHolding = false;
static bool sHoldingNow = false; // set while drawing the ruler, this frame
static float sFovBefore = 0.0f;
static float sPlayFov = 60.0f; // the view's fov when Play was pressed

bool Cutscene_IsShowing(const Inspector* inspector)
{
    return inspector->cutsceneState == 1 || sHolding;
}

// the view camera where the cutscene's camera is at this frame (as the game moves it)
static void Cutscene_ViewAtFrame(Inspector* inspector, CutsceneData* cutscene, float frame)
{
    int n = cutscene->camPointsCount;
    if (n <= 0 || !inspector->viewSettings)
        return;
    const CutsceneCamPoint* first = &cutscene->camPoints[0];
    const CutsceneCamPoint* last = &cutscene->camPoints[n - 1];
    Vec3f eye = first->eye, at = first->at;
    f32 fov = first->fov;
    bool hasFov = first->fov > 0.0f;
    if (frame >= last->frame)
    {
        eye = last->eye;
        at = last->at;
        fov = last->fov;
        hasFov = last->fov > 0.0f;
    }
    else if (frame > first->frame)
    {
        for (int i = 0; i < n - 1; i++)
        {
            const CutsceneCamPoint* a = &cutscene->camPoints[i];
            const CutsceneCamPoint* b = &cutscene->camPoints[i + 1];
            if (frame < a->frame || frame > b->frame)
                continue;
            if (b->mode == CAM_POINT_INSTANT && frame < b->frame) // a cut at b: until then, a
            {
                eye = a->eye;
                at = a->at;
                fov = a->fov;
                hasFov = a->fov > 0.0f;
            }
            else
            {
                f32 t = Cutscene_CamT(a, b, frame);
                eye = Vec3f_Lerp(a->eye, b->eye, t);
                at = Vec3f_Lerp(a->at, b->at, t);
                hasFov = Cutscene_CamFov(a, b, t, &fov);
            }
            break;
        }
    }
    EditorCamera* cam = &inspector->viewSettings->camera;
    if (!sHolding && inspector->cutsceneState != 1)
    {
        sHolding = true; // the fov to go back to when it is let go
        sFovBefore = cam->fov;
    }
    sHoldingNow = true;
    cam->pos = Vec3f_To_Vector3(eye);
    Vector3 rot = Vec3f_To_Vector3(Camera_GetRotationDegFromEyeAt(eye, at));
    cam->rot = (Vector3){ -rot.x, rot.y, rot.z };
    if (hasFov)
        cam->fov = fov;
}

// a camera point where the view is now (its eye, where it looks, and its fov if it has one)
static void CamPoint_FromView(Inspector* inspector, CutsceneCamPoint* point)
{
    Vector3 pPos = inspector->viewSettings->camera.pos;
    point->eye = (Vec3f){ pPos.x, pPos.y, pPos.z };
    Vec3f rot = Vector3_To_Vec3f(inspector->viewSettings->camera.rot);
    Vec3f rotAdjusted = (Vec3f){ -rot.x, rot.y, rot.z };
    point->at = Camera_GetForwardDegreeOffsetPos(point->eye, rotAdjusted, 10.0f);
    if (point->fov > 0.0f)
        point->fov = inspector->viewSettings->camera.fov;
}

static void CamPoint_Delete(Inspector* inspector, CutsceneData* cutscene, int id)
{
    for (int i = 0; i < cutscene->camPointsCount; i++)
    {
        if (cutscene->camPoints[i].id != id)
            continue;
        memmove(&cutscene->camPoints[i], &cutscene->camPoints[i + 1],
                sizeof(CutsceneCamPoint) * (cutscene->camPointsCount - i - 1));
        cutscene->camPointsCount--;
        if (inspector->selectedCamPoint == id)
            inspector->selectedCamPoint = -1;
        Status_Set(STATUS_INFO, "Camera point deleted.");
        return;
    }
}

void DrawRuler(CutsceneData* current, TimeLine* timeLine, Inspector* inspector)
{
    sHoldingNow = false;
    float verticalOffset = 40.0f;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 cursor = ImGui::GetCursorScreenPos();

    ImVec2 start(cursor.x, cursor.y + verticalOffset);
    float width = ImGui::GetContentRegionAvail().x;
    float height = 80.0f;

    ImGui::DragFloat("Zoom", &zoom, 0.1f);
    int startFrame = 0;
    int endFrame = current->frameDuration;
    float pixelsPerFrame = (width / (float)(endFrame - startFrame)) * zoom;

    // Bakgrunn (starter litt lavere)
    draw->AddRectFilled(
        start,
        ImVec2(start.x + width, start.y + height),
        IM_COL32(35, 35, 35, 100));

    float maxOffset = std::max(0.0f, endFrame * pixelsPerFrame - width);

    ImGui::SliderFloat(
        "##TimelineScroll",
        &timelineOffset,
        0.0f,
        maxOffset,
        "");

    // Frame markers
    for (int frame = startFrame; frame <= endFrame; frame += 10)
    {
        float x = start.x + (frame - startFrame) * pixelsPerFrame - timelineOffset;

        draw->AddLine(
            ImVec2(x, start.y + 15),
            ImVec2(x, start.y + 35),
            IM_COL32(180, 180, 180, 255));

        // Frame-nummer (sentrert litt bedre over streken)
        char text[16];
        snprintf(text, sizeof(text), "%d", frame);
        ImVec2 textSize = ImGui::CalcTextSize(text);

        draw->AddText(
            ImVec2(x - (textSize.x * 0.5f), start.y + 2),
            IM_COL32_WHITE,
            text);
    }

    float lineX = start.x + timeLine->curFrame * pixelsPerFrame - timelineOffset;

    bool sortPoints = false;

    for (int i = 0; i < current->camPointsCount; i++)
    {
        CutsceneCamPoint* point = &current->camPoints[i];

        float pos = start.x +
                    point->frame * pixelsPerFrame -
                    timelineOffset;

        ImVec2 center(pos, start.y + 20.0f);

        bool selected = point->id == inspector->selectedCamPoint;

        ImU32 color = selected
                          ? IM_COL32(255, 180, 0, 255)
                          : IM_COL32(0, 100, 255, 255);

        ImGui::PushID(point->id);

        ImGui::SetCursorScreenPos(
            ImVec2(center.x - 8.0f, center.y - 8.0f));

        ImGui::InvisibleButton("##CamPoint", ImVec2(16.0f, 16.0f));

        if (ImGui::IsItemClicked())
        {
            inspector->selectedCamPoint = point->id;
            timeLine->curFrame = point->frame;
            Cutscene_ViewAtFrame(inspector, current, (float)point->frame); // the view where this point is
        }
        else if (ImGui::IsItemActive() && inspector->cutsceneState != 1)
            Cutscene_ViewAtFrame(inspector, current, (float)point->frame); // held: still there
        ImGui::SetItemTooltip("Frame %d. Click: the view goes to it. Drag: move it. Right-click: delete.", point->frame);
        int deleteId = 0;
        if (ImGui::BeginPopupContextItem("##CamPointMenu"))
        {
            if (ImGui::MenuItem("Set to the view"))
            {
                CamPoint_FromView(inspector, point);
                Status_Set(STATUS_INFO, "Camera point at frame " + std::to_string(point->frame) + " set to the view.");
            }
            if (ImGui::MenuItem("Delete"))
                deleteId = point->id;
            ImGui::EndPopup();
        }

        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0))
        {
            float mouseX = ImGui::GetIO().MousePos.x;

            int newFrame = (int)std::round(
                (mouseX - start.x + timelineOffset) / pixelsPerFrame);

            newFrame = std::clamp(newFrame, 0, endFrame);

            if (point->frame != newFrame)
            {
                point->frame = newFrame;
                timeLine->curFrame = newFrame;
                sortPoints = true;
            }
        }

        draw->AddQuadFilled(
            ImVec2(center.x, center.y - 5),
            ImVec2(center.x + 5, center.y),
            ImVec2(center.x, center.y + 5),
            ImVec2(center.x - 5, center.y),
            color);

        ImGui::PopID();
        if (deleteId)
        {
            CamPoint_Delete(inspector, current, deleteId);
            break; // the points moved: drawn again next frame
        }
    }

    std::sort(
        current->camPoints,
        current->camPoints + current->camPointsCount,
        [](const CutsceneCamPoint& a, const CutsceneCamPoint& b)
        {
            return a.frame < b.frame;
        });

    ImGui::SetCursorScreenPos(start);
    ImGui::InvisibleButton("##TimelineDrag", ImVec2(width, height));

    if (ImGui::IsItemActive())
    {
        float mouseX = ImGui::GetIO().MousePos.x;

        float frame = (mouseX - start.x + timelineOffset) / pixelsPerFrame;

        timeLine->curFrame = (int)std::round(frame);

        if (timeLine->curFrame < 0)
        {
            timeLine->curFrame = 0;
        }

        if (timeLine->curFrame > endFrame)
        {
            timeLine->curFrame = endFrame;
        }
        // while it is held, the view is the cutscene's camera at that frame
        if (inspector->cutsceneState != 1)
            Cutscene_ViewAtFrame(inspector, current, (float)timeLine->curFrame);
    }
    ImGui::SetItemTooltip("Hold and slide: the view moves as the cutscene's camera does.");

    lineX = start.x + timeLine->curFrame * pixelsPerFrame - timelineOffset;

    draw->AddLine(
        ImVec2(lineX, start.y),
        ImVec2(lineX, start.y + 45),
        IM_COL32(255, 0, 0, 255));

    ImGui::Dummy(ImVec2(width, height + verticalOffset));

    if (sHolding && !sHoldingNow) // let go: the view's own fov again
    {
        sHolding = false;
        if (inspector->viewSettings)
            inspector->viewSettings->camera.fov = sFovBefore;
    }
}

static void SyncNextCamPointId(Inspector* inspector)
{
    if (!inspector)
    {
        return;
    }

    int maxId = 0;

    for (int c = 0; c < inspector->cutsceneCount; c++)
    {
        CutsceneData* cs = &inspector->cutscenes[c];
        if (!cs || !cs->camPoints)
        {
            continue;
        }

        for (int p = 0; p < cs->camPointsCount; p++)
        {
            if (cs->camPoints[p].id > maxId)
            {
                maxId = cs->camPoints[p].id;
            }
        }
    }

    if (inspector->nextCamPointId <= maxId)
    {
        inspector->nextCamPointId = maxId + 1;
    }
}

/* The headers' start cutscenes (Scene Header) name a cutscene by its number:
 * the deleted one's rows go, and the ones after it have moved down. */
static void StartCs_CutsceneRemoved(Inspector* inspector, int removed)
{
    for (int h = 0; h < inspector->headerCount; h++)
    {
        EditorSceneHeader* hd = &inspector->header[h];
        int kept = 0;
        for (int i = 0; i < hd->startCsCount; i++)
        {
            EditorStartCs row = hd->startCs[i];
            if (row.cutscene == removed)
                continue;
            if (row.cutscene > removed)
                row.cutscene--;
            hd->startCs[kept++] = row;
        }
        hd->startCsCount = kept;
    }
}

void DrawTimeline(Inspector* inspector)
{
    // contents only: the window is the bottom panel (layout.cpp)
    // does cutscene exist?
    if (inspector->cutscenes == NULL || inspector->cutsceneCount <= 0)
    {
        ImGui::Text("No Cutscenes!");

        if (ImGui::Button("Add Cutscene"))
        {
            inspector->cutsceneCount = 1;
            inspector->cutscenes = (CutsceneData*)calloc(1, sizeof(CutsceneData));

            if (inspector->cutscenes)
            {
                CutsceneData* cs = &inspector->cutscenes[0];

                cs->camPoints = NULL;
                cs->camPointsCount = 0;

                cs->csCmd = NULL;
                cs->cmdCount = 0;

                cs->frameDuration = 350;
                snprintf(cs->name, sizeof(cs->name), "Cutscene 1");

                inspector->curCutscene = 0;
            }
            else
            {
                inspector->cutsceneCount = 0;
            }
        }

        return;
    }
    // navigation
    if (ImGui::Button("< Prev"))
    {
        if (inspector->curCutscene > 0)
        {
            inspector->curCutscene--;
            inspector->timeLine.curFrame = 0;
        }
    }
    ImGui::SameLine();

    ImGui::Text("Cutscene %d / %d", inspector->curCutscene + 1, inspector->cutsceneCount);
    ImGui::SameLine();

    if (ImGui::Button("Next >"))
    {
        if (inspector->curCutscene < inspector->cutsceneCount - 1)
        {
            inspector->curCutscene++;
            inspector->timeLine.curFrame = 0;
        }
    }
    ImGui::SameLine();

    if (ImGui::Button("+ New"))
    {
        int oldCount = inspector->cutsceneCount;
        int newCount = oldCount + 1;

        CutsceneData* resized = (CutsceneData*)realloc(
            inspector->cutscenes,
            sizeof(CutsceneData) * newCount);

        if (resized)
        {
            inspector->cutscenes = resized;

            // clear only the new element
            CutsceneData* cs = &inspector->cutscenes[oldCount];
            memset(cs, 0, sizeof(CutsceneData));

            cs->camPoints = NULL;
            cs->camPointsCount = 0;

            cs->csCmd = NULL;
            cs->cmdCount = 0;

            cs->frameDuration = 350;

            snprintf(
                cs->name,
                sizeof(cs->name),
                "Cutscene %d",
                newCount);

            inspector->cutsceneCount = newCount;
            inspector->curCutscene = oldCount;
            inspector->timeLine.curFrame = 0;
        }
    }
    ImGui::SameLine();

// delete button
    // red: it deletes
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.8f, 0.2f, 0.2f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.9f, 0.3f, 0.3f, 1.0f));

    if (ImGui::Button("- Delete"))
    {
        if (Cutscene_IsShowing(inspector)) // it may be the one that plays: the view as it was
        {
            if (inspector->cutsceneState == 1)
            {
                inspector->viewSettings->camera.pos = inspector->viewSettings->camera.prevPos;
                inspector->viewSettings->camera.rot = inspector->viewSettings->camera.prevRot;
            }
            inspector->viewSettings->camera.fov = sHolding ? sFovBefore : sPlayFov;
            inspector->cutsceneState = 0;
            sHolding = false;
        }
        StartCs_CutsceneRemoved(inspector, inspector->curCutscene);
        inspector->timeLine.curFrame = 0;

        // free what the cutscene owns (camPoints)
        if (inspector->cutscenes[inspector->curCutscene].camPoints != NULL)
        {
            free(inspector->cutscenes[inspector->curCutscene].camPoints);
        }

        if (inspector->cutscenes[inspector->curCutscene].csCmd != NULL)
        {
            free(inspector->cutscenes[inspector->curCutscene].csCmd);
        }
        free(inspector->cutscenes[inspector->curCutscene].cuePoints);
        // move the ones after it down
        int idx = inspector->curCutscene;
        for (int i = idx; i < inspector->cutsceneCount - 1; i++)
        {
            inspector->cutscenes[i] = inspector->cutscenes[i + 1];
        }

        // 3. Reduser teller
        inspector->cutsceneCount--;

        if (inspector->cutsceneCount == 0)
        {
            // all gone: free the array
            free(inspector->cutscenes);
            inspector->cutscenes = NULL;
            inspector->curCutscene = 0;
        }
        else
        {
            inspector->cutscenes = (CutsceneData*)realloc(inspector->cutscenes, sizeof(CutsceneData) * inspector->cutsceneCount);

            // keep the index inside the array
            if (inspector->curCutscene >= inspector->cutsceneCount)
            {
                inspector->curCutscene = inspector->cutsceneCount - 1;
            }
        }
    }
    ImGui::PopStyleColor(2);

    if (inspector->cutsceneCount == 0)
    {
        return; // the last one was deleted: nothing more to draw
    }

    ImGui::Separator();

    CutsceneData* current = &inspector->cutscenes[inspector->curCutscene];
    ImGui::InputText("Name", current->name, sizeof(current->name));

    // Avspillingsknapper
    if (ImGui::Button("Play"))
    {
        if (current->camPointsCount > 0)
        {
            inspector->viewSettings->camera.prevPos = inspector->viewSettings->camera.pos;
            inspector->viewSettings->camera.prevRot = inspector->viewSettings->camera.rot;
            sPlayFov = inspector->viewSettings->camera.fov; // the view's own, back when it stops
            inspector->cutsceneState = 1;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Stop"))
    {
        inspector->viewSettings->camera.pos = inspector->viewSettings->camera.prevPos;
        inspector->viewSettings->camera.rot = inspector->viewSettings->camera.prevRot;
        if (inspector->cutsceneState == 1)
            inspector->viewSettings->camera.fov = sPlayFov;
        inspector->cutsceneState = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("<"))
    {
        if (inspector->timeLine.curFrame > 0)
        {
            inspector->timeLine.curFrame--;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(">"))
    {
        if (inspector->timeLine.curFrame < inspector->cutscenes[inspector->curCutscene].frameDuration)
        {
            inspector->timeLine.curFrame++;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("<|"))
    {
        inspector->timeLine.curFrame = 0;
    }
    ImGui::SameLine();

    ImGui::Text("frame:");
    ImGui::SameLine();

    ImGui::SetNextItemWidth(40.0f);

    char buf[32];
    snprintf(buf, sizeof(buf), "%d", (int)inspector->timeLine.curFrame);

    // a plain InputText (no +/- buttons)
    if (ImGui::InputText("##frame", buf, sizeof(buf), ImGuiInputTextFlags_CharsDecimal))
    {
        // the typed text back to an int
        inspector->timeLine.curFrame = atoi(buf);

        if (inspector->timeLine.curFrame > current->frameDuration)
        {
            inspector->timeLine.curFrame = current->frameDuration;
        }
    }

    ImGui::SameLine();
    ImGui::Text(" | ");
    ImGui::SameLine();
    int tempDuration = (int)current->frameDuration;
    ImGui::SetNextItemWidth(80.0f);
    if (ImGui::InputInt("##frameDuration", &tempDuration))
    {
        current->frameDuration = tempDuration;
    }

    ImGui::SameLine();
    bool occupied = false;

    for (int i = 0; i < current->camPointsCount; i++)
    {
        if (current->camPoints[i].frame == inspector->timeLine.curFrame)
        {
            occupied = true;
            break;
        }
    }
    if (sWaitingForDialog && inspector->cutsceneState == 1)
    {
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Waiting for the dialog: Enter = next page");
        ImGui::SameLine();
    }
    if (ImGui::Button(occupied ? "Set Camera Position" : "New Camera Position"))
    {
        int insertIndex = 0;

        // where it goes, by frame
        while (insertIndex < current->camPointsCount &&
               current->camPoints[insertIndex].frame < inspector->timeLine.curFrame)
        {
            insertIndex++;
        }

        // is the frame taken already?
        bool occupied = (insertIndex < current->camPointsCount &&
                         current->camPoints[insertIndex].frame == inspector->timeLine.curFrame);

        if (!occupied)
        {
            int oldCount = current->camPointsCount;

            CutsceneCamPoint* newPoints = (CutsceneCamPoint*)realloc(
                current->camPoints,
                sizeof(CutsceneCamPoint) * (oldCount + 1));

            if (newPoints)
            {
                current->camPoints = newPoints;

                // move the points after it up one place
                memmove(
                    &current->camPoints[insertIndex + 1],
                    &current->camPoints[insertIndex],
                    sizeof(CutsceneCamPoint) * (oldCount - insertIndex));

                CutsceneCamPoint* point = &current->camPoints[insertIndex];

                *point = { 0 };

                point->frame = inspector->timeLine.curFrame;
                CamPoint_FromView(inspector, point);

                current->camPointsCount++;
                SyncNextCamPointId(inspector);
                point->id = inspector->nextCamPointId++;
                inspector->selectedCamPoint = point->id;
            }
        }
        else
        {
            // this frame has a point: it gets the view (fine-tuning it)
            CamPoint_FromView(inspector, &current->camPoints[insertIndex]);
            inspector->selectedCamPoint = current->camPoints[insertIndex].id;
            Status_Set(STATUS_INFO, "Camera point at frame " + std::to_string(current->camPoints[insertIndex].frame) +
                                        " set to the view.");
        }
    }
    ImGui::SetItemTooltip(occupied ? "This frame has a camera point: it gets the view as it is now."
                                   : "A camera point here, where the view is now.");

    DrawRuler(current, &inspector->timeLine, inspector);
}

void CutsceneCommandUI(Inspector* insoector, CutsceneData* cutscene)
{

    if (ImGui::CollapsingHeader("Cutscene Commands"))
    {
        constexpr u16 MAX_CUTSCENE_COMMANDS = 256;

        // Validate existing data before using it.
        if (cutscene->cmdCount > MAX_CUTSCENE_COMMANDS ||
            (cutscene->cmdCount > 0 && cutscene->csCmd == nullptr))
        {
            ImGui::TextColored(
                ImVec4(1, 0, 0, 1),
                "Invalid cutscene command data!");
        }
        else
        {
            if (ImGui::Button("Add Command"))
            {
                if (cutscene->cmdCount < MAX_CUTSCENE_COMMANDS)
                {
                    u16 oldCount = cutscene->cmdCount;
                    u16 newCount = oldCount + 1;

                    CutsceneCommands* resized =
                        (CutsceneCommands*)realloc(
                            cutscene->csCmd,
                            sizeof(CutsceneCommands) * newCount);

                    if (resized != nullptr)
                    {
                        cutscene->csCmd = resized;

                        // Initialize the newly allocated command.
                        memset(
                            &cutscene->csCmd[oldCount],
                            0,
                            sizeof(CutsceneCommands));

                        cutscene->csCmd[oldCount].id = CS_CMD_NONE;

                        cutscene->cmdCount = newCount;
                    }
                }
            }

            const char* cmdNames[] = {
                "None",
                "(removed)", // CS_CMD_UNUSED_1: was Camera Shake
                "Fade In",
                "Fade Out",
                "Dialog",
                "(removed)", // CS_CMD_UNUSED_5: was Play SFX
                "Grayscale",
                "Set Flag",
                "Event",
                "Run Function"
            };
            static_assert(IM_ARRAYSIZE(cmdNames) == CS_CMD_MAX, "a name for each CutsceneCmdId");

            for (int i = 0; i < cutscene->cmdCount; i++)
            {
                CutsceneCommands* cmdItem = &cutscene->csCmd[i];

                ImGui::PushID(i);

                // AllowOverlap: the X on the same line gets its own clicks
                bool open = ImGui::CollapsingHeader(
                    "Command",
                    ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);

                ImGui::SameLine();

                if (cmdItem->name[0] != '\0')
                    ImGui::TextUnformatted(cmdItem->name);
                else
                    ImGui::Text("Cutscene Command %d", i);

                // delete (asks first: there is no undo for cutscenes)
                ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
                if (ImGui::SmallButton("X"))
                    ImGui::OpenPopup("Delete command?");
                ImGui::SetItemTooltip("Delete this command");
                bool deleted = false;
                if (ImGui::BeginPopup("Delete command?"))
                {
                    ImGui::Text("Delete \"%s\"?", cmdItem->name[0] ? cmdItem->name : cmdNames[(cmdItem->id >= 0 && cmdItem->id < CS_CMD_MAX) ? cmdItem->id : 0]);
                    if (ImGui::Button("Delete"))
                    {
                        int after = cutscene->cmdCount - i - 1;
                        if (after > 0)
                            memmove(&cutscene->csCmd[i], &cutscene->csCmd[i + 1], sizeof(CutsceneCommands) * after);
                        cutscene->cmdCount--;
                        if (cutscene->cmdCount == 0)
                        {
                            free(cutscene->csCmd);
                            cutscene->csCmd = nullptr;
                        }
                        deleted = true;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Cancel"))
                        ImGui::CloseCurrentPopup();
                    ImGui::EndPopup();
                }
                if (deleted)
                {
                    ImGui::PopID();
                    break; // the list changed: drawn again next frame
                }

                if (open)
                {
                    ImGui::InputText(
                        "Name",
                        cmdItem->name,
                        sizeof(cmdItem->name));

                    // Command type
                    int cmdId = (int)cmdItem->id;

                    if (cmdId < 0 || cmdId >= CS_CMD_MAX)
                    {
                        cmdId = CS_CMD_NONE;
                    }

                    if (ImGui::BeginCombo("Command Type", cmdNames[cmdId]))
                    {
                        for (int c = 0; c < CS_CMD_MAX; c++)
                        {
                            if (c == CS_CMD_UNUSED_1 || c == CS_CMD_UNUSED_5 || (c == CS_CMD_EVENT && cmdId != CS_CMD_EVENT))
                            {
                                continue; // removed / replaced by Run Function: not offered for new commands
                            }
                            if (ImGui::Selectable(cmdNames[c], c == cmdId) && c != cmdId)
                            {
                                cmdItem->id = (s16)c;
                                if (c == CS_CMD_RUN_FUNC)
                                    cmdItem->commands[0] = cmdItem->commands[1] = cmdItem->commands[2] = 0;
                            }
                        }
                        ImGui::EndCombo();
                    }

                    // Frame start
                    int frameStart = (int)cmdItem->frameStart;

                    if (ImGui::InputInt("Frame Start", &frameStart))
                    {
                        frameStart = frameStart < 0 ? 0 : frameStart;
                        frameStart = frameStart > 65535 ? 65535 : frameStart;

                        cmdItem->frameStart = (u16)frameStart;
                    }

                    // Frame end
                    bool onceFunc = cmdItem->id == CS_CMD_RUN_FUNC && cmdItem->commands[1] != CS_FUNC_EVERY_FRAME;
                    if (cmdItem->id != CS_CMD_NONE && !onceFunc)
                    {
                        int frameEnd = (int)cmdItem->frameEnd;

                        const char* frameLabel =
                            cmdItem->id == CS_CMD_DIALOG
                                ? "Halt Frame"
                                : "Frame End";

                        if (ImGui::InputInt(frameLabel, &frameEnd))
                        {
                            frameEnd = frameEnd < 0 ? 0 : frameEnd;
                            frameEnd = frameEnd > 65535 ? 65535 : frameEnd;

                            cmdItem->frameEnd = (u16)frameEnd;
                        }
                    }

                    // Command-specific arguments
                    switch (cmdItem->id)
                    {
                        case CS_CMD_DIALOG:
                        {
                            int id = cmdItem->commands[0];

                            if (ImGui::InputInt("Text ID", &id))
                                cmdItem->commands[0] = (s16)id;

                            break;
                        }

                        case CS_CMD_FADE_IN:
                        case CS_CMD_FADE_OUT:
                        {
                            float col[3] = { cmdItem->commands[0] / 255.0f, cmdItem->commands[1] / 255.0f,
                                             cmdItem->commands[2] / 255.0f };
                            if (ImGui::ColorEdit3("Fade Color", col))
                            {
                                for (int c = 0; c < 3; c++)
                                {
                                    int v = (int)(col[c] * 255.0f + 0.5f);
                                    cmdItem->commands[c] = (s16)(v < 0 ? 0 : (v > 255 ? 255 : v));
                                }
                            }
                            ImGui::SetItemTooltip("The colour it fades to (Fade Out) or from (Fade In). Black by default.");
                            break;
                        }

                        case CS_CMD_SET_FLAG:
                        {
                            int flag = cmdItem->commands[0];
                            if (ImGui::InputInt("Flag", &flag))
                                cmdItem->commands[0] = (s16)(flag < 0 ? 0 : (flag > 511 ? 511 : flag));
                            ImGui::TextDisabled("Set at Frame Start, also when the cutscene is skipped.");
                            ImGui::TextDisabled("Code reads it: Flags_GetEvent(%d)", cmdItem->commands[0]);
                            break;
                        }

                        case CS_CMD_EVENT:
                        {
                            int ev = cmdItem->commands[0];
                            int arg = cmdItem->commands[1];
                            if (ImGui::InputInt("Event", &ev))
                                cmdItem->commands[0] = (s16)ev;
                            if (ImGui::InputInt("Argument", &arg))
                                cmdItem->commands[1] = (s16)arg;
                            ImGui::TextDisabled("Calls the game's event function at Frame Start,");
                            ImGui::TextDisabled("also when skipped (Cutscene_SetEventFunc in cutscene.h).");
                            break;
                        }

                        case CS_CMD_RUN_FUNC:
                        {
                            CsFuncEditor_DrawCommand(insoector, cmdItem);
                            break;
                        }

                        case CS_CMD_GRAYSCALE:
                        {
                            // from -> to over the command's frames; it stays after, until another
                            // Grayscale command or the cutscene's end (back to none)
                            int from = cmdItem->commands[0];
                            int to = cmdItem->commands[1];
                            if (ImGui::SliderInt("From %", &from, 0, 100))
                                cmdItem->commands[0] = (s16)from;
                            if (ImGui::SliderInt("To %", &to, 0, 100))
                                cmdItem->commands[1] = (s16)to;
                            ImGui::TextDisabled("0 = color, 100 = all gray. Stays until the cutscene ends.");
                            break;
                        }
                    }
                }

                ImGui::PopID();
            }
        }
    }
}

/* ---------------------------------------------------------------- cues */

// editor degrees <-> an actor's rot (as export.cpp: y turns the other way)
static s16 DegToRot(float deg, bool y) { return (s16)(s32)(deg * (y ? -1.0f : 1.0f) * (32768.0f / 180.0f)); }
static float RotToDeg(s16 rot, bool y) { return rot * (y ? -1.0f : 1.0f) * (180.0f / 32768.0f); }

ImU32 Cutscene_CueColor(int channel)
{
    static const ImU32 kColors[CS_CUE_CHANNELS] = {
        IM_COL32(255, 90, 90, 255),  IM_COL32(90, 200, 255, 255), IM_COL32(120, 255, 120, 255),
        IM_COL32(255, 210, 80, 255), IM_COL32(220, 120, 255, 255), IM_COL32(255, 150, 60, 255),
        IM_COL32(80, 255, 220, 255), IM_COL32(230, 230, 230, 255),
    };
    return kColors[channel & (CS_CUE_CHANNELS - 1)];
}

static void CuePoint_FromSelectedActor(Inspector* inspector, CutsceneCuePoint* p)
{
    if (gSelected.type != SELECTION_ACTOR || gSelected.index < 0 || gSelected.index >= inspector->actorInfo.count)
        return;
    const EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[gSelected.index];
    p->pos = (Vec3f){ a->pos.x, a->pos.y, a->pos.z };
    p->rot = (Vec3s){ DegToRot(a->rot.x, false), DegToRot(a->rot.y, true), DegToRot(a->rot.z, false) };
}

static void AddCuePoint(Inspector* inspector, CutsceneData* cutscene, int channel)
{
    CutsceneCuePoint p = {};
    p.frame = (s16)inspector->timeLine.curFrame;
    p.channel = (u8)channel;
    p.mode = CAM_POINT_LERP;
    p.value = 1;
    // where the channel is now (its last point before this frame), else the selected actor
    CutsceneCue cues[CS_CUE_CHANNELS] = {};
    Cutscene_CuesAt(cutscene, (f32)p.frame, cues);
    bool hasPoint = false;
    for (int i = 0; i < cutscene->cuePointsCount; i++)
        hasPoint |= cutscene->cuePoints[i].channel == channel;
    if (hasPoint && cues[channel].value != 0)
    {
        p.pos = cues[channel].pos;
        p.rot = cues[channel].rot;
        p.value = cues[channel].value;
    }
    else if (gSelected.type == SELECTION_ACTOR)
    {
        CuePoint_FromSelectedActor(inspector, &p);
    }
    else
    {
        Vector3 c = inspector->viewSettings->camera.pos; // in front of the view, at least
        p.pos = (Vec3f){ c.x, c.y, c.z };
    }

    CutsceneCuePoint* grown =
        (CutsceneCuePoint*)realloc(cutscene->cuePoints, sizeof(CutsceneCuePoint) * (cutscene->cuePointsCount + 1));
    if (grown == nullptr)
        return;
    cutscene->cuePoints = grown;
    cutscene->cuePoints[cutscene->cuePointsCount++] = p;
    Cutscene_SortCuePoints(cutscene);
}

/* Placing a cue point with the mouse: it follows the mouse on the collision,
 * a left click puts it there, Esc puts it back. The camera still moves. */
bool Editor_RaycastCollision(const CollisionHeader* header, Ray ray, Vector3* hitPoint); // main.cpp

static int sPlaceCutscene = -1;
static int sPlacePoint = -1;
static Vec3f sPlaceOld;

static CutsceneCuePoint* PlacingPoint(Inspector* inspector)
{
    if (sPlaceCutscene < 0 || sPlaceCutscene >= inspector->cutsceneCount)
        return nullptr;
    CutsceneData* cs = &inspector->cutscenes[sPlaceCutscene];
    if (cs->cuePoints == nullptr || sPlacePoint < 0 || sPlacePoint >= cs->cuePointsCount)
        return nullptr;
    return &cs->cuePoints[sPlacePoint];
}

static void StopPlacing()
{
    sPlaceCutscene = -1;
    sPlacePoint = -1;
}

bool CueEditor_UpdatePlacing(Inspector* inspector)
{
    CutsceneCuePoint* p = PlacingPoint(inspector);
    if (p == nullptr || inspector->tab != TAB_CUTSCENES || inspector->curCutscene != sPlaceCutscene)
    {
        if (sPlacePoint >= 0 && p != nullptr)
            p->pos = sPlaceOld; // left the tab: as it was
        StopPlacing();
        return false;
    }
    if (IsKeyPressed(KEY_ESCAPE)) // (the right button turns the camera: it stays free)
    {
        p->pos = sPlaceOld;
        StopPlacing();
        Status_Set(STATUS_INFO, "Cue point not moved.");
        return true;
    }
    if (ImGui::GetIO().WantCaptureMouse)
        return true; // over a panel: it stays where it was last
    Ray ray = Viewport_MouseRay(GetMousePosition(), inspector->camera);
    Vector3 hit;
    if (Editor_RaycastCollision(inspector->collision.colHeader, ray, &hit))
        p->pos = (Vec3f){ hit.x, hit.y, hit.z };
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
    {
        StopPlacing();
        Status_Set(STATUS_INFO, "Cue point placed.");
    }
    return true;
}

static void CutsceneCueUI(Inspector* inspector, CutsceneData* cutscene)
{
    if (!ImGui::CollapsingHeader("Cues"))
        return;

    ImGui::TextDisabled("8 channels: your game decides what each is for.");
    ImGui::TextDisabled("An actor reads one: Cutscene_GetCue(play, 0)->value / pos / rot.");
    ImGui::TextDisabled("Value 0 = no cue (the actor does its own thing).");

    int removeAt = -1;
    for (int ch = 0; ch < CS_CUE_CHANNELS; ch++)
    {
        int count = 0;
        for (int i = 0; i < cutscene->cuePointsCount; i++)
            count += cutscene->cuePoints[i].channel == ch;

        ImGui::PushID(ch);
        ImGui::PushStyleColor(ImGuiCol_Text, Cutscene_CueColor(ch));
        bool open = ImGui::TreeNodeEx("##cue", ImGuiTreeNodeFlags_AllowOverlap, "Cue %d  (%d point%s)", ch, count, count == 1 ? "" : "s");
        ImGui::PopStyleColor();
        ImGui::SameLine(ImGui::GetContentRegionMax().x - 110);
        if (ImGui::SmallButton("+ Point here"))
            AddCuePoint(inspector, cutscene, ch);
        ImGui::SetItemTooltip("A point at the timeline's frame (%d): where the channel is now,\n"
                              "or the selected actor's place for its first point.",
                              (int)inspector->timeLine.curFrame);

        if (open)
        {
            for (int i = 0; i < cutscene->cuePointsCount; i++)
            {
                CutsceneCuePoint* p = &cutscene->cuePoints[i];
                if (p->channel != ch)
                    continue;
                ImGui::PushID(i);
                ImGui::Separator();

                int frame = p->frame;
                ImGui::SetNextItemWidth(90);
                if (ImGui::InputInt("Frame", &frame))
                    p->frame = (s16)(frame < 0 ? 0 : (frame > 32767 ? 32767 : frame));
                ImGui::SameLine();
                if (ImGui::SmallButton("Go"))
                    inspector->timeLine.curFrame = (f32)p->frame;
                ImGui::SetItemTooltip("Move the timeline to this point");
                ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
                if (ImGui::SmallButton("X"))
                    removeAt = i;
                ImGui::SetItemTooltip("Delete this point");

                int value = p->value;
                ImGui::SetNextItemWidth(90);
                if (ImGui::InputInt("Value", &value))
                    p->value = (u16)(value < 0 ? 0 : (value > 65535 ? 65535 : value));
                ImGui::SetItemTooltip("cue->value from this frame on. 0 = no cue: the actor goes back to its own code.");

                const char* modes[] = { "Lerp", "Lerp Smooth", "Instant" };
                int mode = p->mode;
                ImGui::SetNextItemWidth(120);
                if (ImGui::Combo("Move", &mode, modes, IM_ARRAYSIZE(modes)))
                    p->mode = (u8)mode;
                ImGui::SetItemTooltip("How pos/rot get here from the point before (like the camera points).");

                float pos[3] = { p->pos.x, p->pos.y, p->pos.z };
                if (ImGui::DragFloat3("Pos", pos, 1.0f))
                    p->pos = (Vec3f){ pos[0], pos[1], pos[2] };
                float rotY = RotToDeg(p->rot.y, true);
                if (ImGui::SliderFloat("Rot Y", &rotY, -180.0f, 180.0f, "%.0f deg"))
                    p->rot.y = DegToRot(rotY, true);

                bool placing = sPlaceCutscene == inspector->curCutscene && sPlacePoint == i;
                if (placing)
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Click in the viewport (Esc: cancel)");
                }
                else if (ImGui::SmallButton("Place with mouse"))
                {
                    sPlaceCutscene = inspector->curCutscene;
                    sPlacePoint = i;
                    sPlaceOld = p->pos;
                    inspector->timeLine.curFrame = (f32)p->frame; // see it where it is
                }
                ImGui::SetItemTooltip("The point follows the mouse on the ground and walls (the collision);\n"
                                      "a left click puts it there.");
                ImGui::SameLine();
                ImGui::BeginDisabled(gSelected.type != SELECTION_ACTOR);
                if (ImGui::SmallButton("From selected actor"))
                    CuePoint_FromSelectedActor(inspector, p);
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("Pos and rotation of the actor selected in the viewport:\n"
                                      "place an actor where it should be, then press this.");
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }

    if (removeAt >= 0)
    {
        StopPlacing(); // the points move up: never the wrong one
        int after = cutscene->cuePointsCount - removeAt - 1;
        if (after > 0)
            memmove(&cutscene->cuePoints[removeAt], &cutscene->cuePoints[removeAt + 1], sizeof(CutsceneCuePoint) * after);
        cutscene->cuePointsCount--;
        if (cutscene->cuePointsCount == 0)
        {
            free(cutscene->cuePoints);
            cutscene->cuePoints = nullptr;
        }
    }
}

void Scene_DrawCutsceneUI(Inspector* inspector)
{
    ImGui::Text("Cutscene Data");

    if (inspector->cutscenes == NULL || inspector->curCutscene < 0 || inspector->curCutscene >= inspector->cutsceneCount)
    {
        ImGui::TextDisabled("No cutscenes in this scene.");
        return;
    }

    CutsceneData* cutscene = &inspector->cutscenes[inspector->curCutscene];

    bool noSkip = (cutscene->flags & CS_FLAG_NO_SKIP) != 0;
    if (ImGui::Checkbox("Can't skip", &noSkip))
        cutscene->flags = (u8)(noSkip ? (cutscene->flags | CS_FLAG_NO_SKIP) : (cutscene->flags & ~CS_FLAG_NO_SKIP));
    ImGui::SetItemTooltip("Off: START skips it. Set Flag and Event commands are still done.");
    ImGui::SameLine();
    bool keepCam = (cutscene->flags & CS_FLAG_KEEP_CAMERA) != 0;
    if (ImGui::Checkbox("Keep camera at end", &keepCam))
        cutscene->flags = (u8)(keepCam ? (cutscene->flags | CS_FLAG_KEEP_CAMERA) : (cutscene->flags & ~CS_FLAG_KEEP_CAMERA));
    ImGui::SetItemTooltip("Off: when it ends, the camera goes back to where it was before the cutscene.\n"
                          "On: it stays at the last camera point (a follow camera moves on from there).");

    // test it in the game: this scene and header, as if by this spawn
    static int sPlaySpawn = -1;
    ImGui::SetNextItemWidth(80);
    ImGui::InputInt("Spawn##playSpawn", &sPlaySpawn);
    if (sPlaySpawn < -1)
        sPlaySpawn = -1;
    ImGui::SetItemTooltip("As if the player came in through an exit to this spawn: the game's player\n"
                          "actor stands at that spawn, and start cutscenes for it play.\n"
                          "-1: as if the game just started here (no exit): the player's own code picks where.");
    ImGui::SameLine();
    if (ImGui::Button("Play in game"))
        Project_PlayCutscene(inspector, inspector->curCutscene, sPlaySpawn);
    ImGui::SetItemTooltip("Saves, builds and starts the PC game in this scene and header, playing this cutscene.");

    if (ImGui::CollapsingHeader("Camera Point"))
    {

        if (inspector->selectedCamPoint > 0)
        {
            CutsceneCamPoint* point = nullptr;

            for (int i = 0; i < cutscene->camPointsCount; i++)
            {
                if (cutscene->camPoints[i].id == inspector->selectedCamPoint)
                {
                    point = &cutscene->camPoints[i];
                    break;
                }
            }

            if (point)
            {
                const char* modes[] = {
                    "Lerp",
                    "Lerp Smooth",
                    "Instant",
                };

                int mode = point->mode;
                if (ImGui::Combo("Camera Mode", &mode, modes, IM_ARRAYSIZE(modes)))
                    point->mode = (u8)mode;
                ImGui::SetItemTooltip("How the camera gets here from the point before:\n"
                                      "Lerp: even speed. Lerp Smooth: slows down at both ends. Instant: a cut.");

                bool hasFov = point->fov > 0.0f;
                if (ImGui::Checkbox("Fov", &hasFov))
                    point->fov = hasFov ? inspector->viewSettings->camera.fov : 0.0f;
                ImGui::SetItemTooltip("Off: the camera keeps its fov. On: it moves to this fov (zoom).");
                ImGui::SameLine();
                ImGui::BeginDisabled(!hasFov);
                float fov = hasFov ? point->fov : 60.0f;
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::SliderFloat("##fov", &fov, 10.0f, 120.0f, "%.0f deg") && hasFov)
                    point->fov = fov;
                ImGui::EndDisabled();

                if (ImGui::Button("Go to it"))
                {
                    inspector->timeLine.curFrame = point->frame;
                    Cutscene_ViewAtFrame(inspector, cutscene, (float)point->frame);
                }
                ImGui::SetItemTooltip("The view goes to this point (and the timeline to its frame).");
                ImGui::SameLine();
                if (ImGui::Button("Set to the view"))
                {
                    CamPoint_FromView(inspector, point);
                    Status_Set(STATUS_INFO, "Camera point at frame " + std::to_string(point->frame) + " set to the view.");
                }
                ImGui::SetItemTooltip("This point gets the view as it is now: go to it, move the view a little, set it.");
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 1.0f));
                bool del = ImGui::Button("Delete point");
                ImGui::PopStyleColor();
                if (del)
                    CamPoint_Delete(inspector, cutscene, point->id);
            }
        }
    }

    CutsceneCommandUI(inspector, cutscene);
    CutsceneCueUI(inspector, cutscene);
}

static void Cutscene_UpdateCamera(Inspector* inspector, CutsceneData* cutscene)
{
    int frame = inspector->timeLine.curFrame;

    for (int i = 0; i < cutscene->camPointsCount - 1; i++)
    {
        CutsceneCamPoint* a = &cutscene->camPoints[i];
        CutsceneCamPoint* b = &cutscene->camPoints[i + 1];

        if (b->mode != CAM_POINT_INSTANT)
        {
            if (frame >= a->frame && frame <= b->frame)
            {
                f32 t = Cutscene_CamT(a, b, (f32)frame); // as the game does
                Vec3f eye = Vec3f_Lerp(a->eye, b->eye, t);
                Vec3f at = Vec3f_Lerp(a->at, b->at, t);

                EditorCamera* cam = &inspector->viewSettings->camera;
                f32 fov;
                if (Cutscene_CamFov(a, b, t, &fov))
                    cam->fov = fov;

                cam->pos = Vec3f_To_Vector3(eye);

                Vector3 rot = Vec3f_To_Vector3(
                    Camera_GetRotationDegFromEyeAt(eye, at));

                cam->rot = (Vector3){ -rot.x, rot.y, rot.z };

                return;
            }
        }
    }
}

static void Cutscene_ExecCommand(Inspector* inspector, CutsceneData* cutscene, CutsceneCommands* cmd, float curFrame)
{
    (void)inspector;
    (void)cutscene;
    (void)curFrame;

    switch (cmd->id)
    {
        case CS_CMD_FADE_IN:
        {
            float t = Math_CalcT(curFrame, cmd->frameStart, cmd->frameEnd);
            float alphaFloat = 255.0f * (1.0f - t);
            inspector->fadeColor = (Color){ (u8)cmd->commands[0], (u8)cmd->commands[1], (u8)cmd->commands[2],
                                            (u8)(alphaFloat + 0.5f) };
            break;
        }

        case CS_CMD_FADE_OUT:
        {
            float t = Math_CalcT(curFrame, cmd->frameStart, cmd->frameEnd);
            float alphaFloat = 255.0f * t;
            inspector->fadeColor = (Color){ (u8)cmd->commands[0], (u8)cmd->commands[1], (u8)cmd->commands[2],
                                            (u8)(alphaFloat + 0.5f) };
            break;
        }

        case CS_CMD_DIALOG:
        {
            PlayState* play = inspector->editorPlayState;
            if (play != NULL)
            {
                if (play->message.state == MSG_STATE_NONE)
                {
                    Debug_Log("TEXT ID: %d", cmd->commands[0]);
                    play->message.state = MSG_STATE_INIT;
                }
            }
            break;
        }

        default:
            break;
    }
}

void Cutscene_Update(Inspector* inspector)
{
    if (!inspector || inspector->cutsceneState != 1)
    {
        return;
    }

    PlayState* play = inspector->editorPlayState;
    CutsceneData* cutscene = &inspector->cutscenes[inspector->curCutscene];
    float curFrame = inspector->timeLine.curFrame;

    bool haltedByDialog = false;
    float haltFrame = 0.0f;

    // the editor reads no game input: Enter is the dialog's Confirm while it waits
    if (play != NULL)
    {
        play->input.actPrev = play->input.actCur;
        play->input.actCur = 0;
        if (play->message.state != MSG_STATE_NONE && IsKeyPressed(KEY_ENTER) && !ImGui::GetIO().WantTextInput)
            play->input.actCur |= (u64)1 << INPUT_CONFIRM;
    }

    Message_Update(play);

    if (play != NULL && play->message.state != MSG_STATE_NONE &&
        cutscene->csCmd != NULL && cutscene->cmdCount > 0)
    {
        for (int i = 0; i < (int)cutscene->cmdCount; i++)
        {
            CutsceneCommands* cmd = &cutscene->csCmd[i];

            if (cmd->id == CS_CMD_DIALOG &&
                cmd->frameEnd > cmd->frameStart &&
                curFrame >= (float)cmd->frameStart &&
                curFrame <= (float)cmd->frameEnd)
            {
                haltedByDialog = true;
                haltFrame = (float)cmd->frameEnd;
                break;
            }
        }
    }

    sWaitingForDialog = haltedByDialog && inspector->timeLine.curFrame >= haltFrame;
    if (haltedByDialog)
    {
        if (inspector->timeLine.curFrame < haltFrame)
        {
            inspector->timeLine.curFrame += gDeltaTime * 30.0f;
            if (inspector->timeLine.curFrame > haltFrame)
            {
                inspector->timeLine.curFrame = haltFrame;
            }
        }
        else if (inspector->timeLine.curFrame > haltFrame)
        {
            inspector->timeLine.curFrame = haltFrame;
        }
    }
    else
    {
        inspector->timeLine.curFrame += gDeltaTime * 30.0f;

        if (inspector->timeLine.curFrame >= (float)cutscene->frameDuration)
        {
            inspector->timeLine.curFrame = (float)cutscene->frameDuration;
            inspector->cutsceneState = 0;
            if (inspector->viewSettings)
                inspector->viewSettings->camera.fov = sPlayFov; // the view's own fov again (it stays where it ended)
        }
    }

    curFrame = inspector->timeLine.curFrame;

    if (cutscene->csCmd != NULL && cutscene->cmdCount > 0)
    {
        for (int i = 0; i < (int)cutscene->cmdCount; i++)
        {
            CutsceneCommands* cmd = &cutscene->csCmd[i];

            if (curFrame >= (float)cmd->frameStart && curFrame <= (float)cmd->frameEnd)
            {
                Cutscene_ExecCommand(inspector, cutscene, cmd, curFrame);
            }
        }
    }

    Cutscene_UpdateCamera(inspector, cutscene);
}