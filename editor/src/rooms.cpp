/* Rooms: which room an actor is in, and each room's objects. See editor_rooms.hpp. */
#include "editor_rooms.hpp"
#include "imgui.h"
#include <raymath.h>
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <string>

#define this _this
extern "C"
{
#include "actor.h"
#include "object.h"
#include "scene.h"
}
#undef this

/* ---------- where things are ---------- */

// each room's box, made again when the map changes
static const nMap* sBoxMap = nullptr;
static std::vector<BoundingBox> sBoxes;

static Vector3 VtxPos(const nSubMesh* sub, int i)
{
    const nVtxSkinned* v = &((const nVtxSkinned*)sub->vertices)[i];
    return (Vector3){ v->vtx.x, v->vtx.y, v->vtx.z };
}

static void MakeBoxes(const nMap* map)
{
    sBoxMap = map;
    sBoxes.assign(map ? map->roomCount : 0, BoundingBox{ { FLT_MAX, FLT_MAX, FLT_MAX }, { -FLT_MAX, -FLT_MAX, -FLT_MAX } });
    if (!map || !map->roomNmb)
        return;
    for (u32 r = 0; r < map->roomCount; r++)
    {
        const Nmb* nmb = map->roomNmb[r];
        if (!nmb)
            continue;
        BoundingBox& b = sBoxes[r];
        for (int m = 0; m < nmb->meshCount; m++)
        {
            const nMesh* mesh = nmb->mesh[m];
            if (!mesh)
                continue;
            for (int s = 0; s < mesh->submesh_count; s++)
            {
                const nSubMesh* sub = &mesh->submeshes[s];
                if (!sub->vertices)
                    continue;
                for (int i = 0; i < sub->index_count; i++)
                {
                    Vector3 p = VtxPos(sub, sub->indices[i]);
                    b.min = Vector3Min(b.min, p);
                    b.max = Vector3Max(b.max, p);
                }
            }
        }
    }
}

// the nearest room triangle along the ray (its distance in *dist), or -1
static int RayRoom(const nMap* map, Ray ray, float maxDist, float* dist)
{
    int best = -1;
    float bestDist = maxDist;
    for (u32 r = 0; r < map->roomCount; r++)
    {
        const Nmb* nmb = map->roomNmb[r];
        if (!nmb || r >= sBoxes.size())
            continue;
        const BoundingBox& b = sBoxes[r];
        // straight down or up: only a room over (under) the point can be hit
        if (ray.position.x < b.min.x || ray.position.x > b.max.x || ray.position.z < b.min.z || ray.position.z > b.max.z)
            continue;
        for (int m = 0; m < nmb->meshCount; m++)
        {
            const nMesh* mesh = nmb->mesh[m];
            if (!mesh)
                continue;
            for (int s = 0; s < mesh->submesh_count; s++)
            {
                const nSubMesh* sub = &mesh->submeshes[s];
                if (!sub->vertices)
                    continue;
                for (int i = 0; i + 2 < sub->index_count; i += 3)
                {
                    Vector3 p0 = VtxPos(sub, sub->indices[i]);
                    Vector3 p1 = VtxPos(sub, sub->indices[i + 1]);
                    Vector3 p2 = VtxPos(sub, sub->indices[i + 2]);
                    RayCollision c = GetRayCollisionTriangle(ray, p0, p1, p2);
                    if (!c.hit)
                        c = GetRayCollisionTriangle(ray, p0, p2, p1);
                    if (c.hit && c.distance < bestDist)
                    {
                        bestDist = c.distance;
                        best = (int)r;
                    }
                }
            }
        }
    }
    if (dist)
        *dist = bestDist;
    return best;
}

int Rooms_At(Inspector* inspector, Vector3 pos)
{
    const nMap* map = inspector->currentMap;
    if (!map || !map->roomNmb || map->roomCount == 0)
        return -1;
    if (map != sBoxMap || sBoxes.size() != map->roomCount)
        MakeBoxes(map);

    // the floor it stands on (from a little above its feet), else the ceiling over it
    Vector3 from = { pos.x, pos.y + 10.0f, pos.z };
    int room = RayRoom(map, Ray{ from, { 0, -1, 0 } }, 100000.0f, nullptr);
    if (room >= 0)
        return room;
    room = RayRoom(map, Ray{ pos, { 0, 1, 0 } }, 100000.0f, nullptr);
    if (room >= 0)
        return room;

    // the smallest room box it is in
    float bestVolume = FLT_MAX;
    for (size_t r = 0; r < sBoxes.size(); r++)
    {
        const BoundingBox& b = sBoxes[r];
        if (pos.x < b.min.x || pos.y < b.min.y || pos.z < b.min.z || pos.x > b.max.x || pos.y > b.max.y || pos.z > b.max.z)
            continue;
        float v = (b.max.x - b.min.x) * (b.max.y - b.min.y) * (b.max.z - b.min.z);
        if (v < bestVolume)
        {
            bestVolume = v;
            room = (int)r;
        }
    }
    return room;
}

static bool IsPlayer(int actorId)
{
    if (actorId < 0 || actorId >= ACTOR_ID_MAX)
        return false;
    const ActorProfile* p = gActorTable[actorId].profile;
    return p && p->type == ACTOR_CATEGORY_PLAYER;
}

/* Rooms_At for an actor, kept while it stays where it is (the inspector asks
 * every frame) */
struct RoomCache
{
    Vector3 pos;
    int room;
    bool valid;
};
static RoomCache sCache[512];
static const nMap* sCacheMap = nullptr;

int Rooms_ActorRoom(Inspector* inspector, int index)
{
    if (index < 0 || index >= inspector->actorInfo.count || index >= 512)
        return ROOM_ALL;
    const EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[index];
    if (a->room >= 0)
        return a->room < (int)ROOM_MAX ? a->room : ROOM_ALL;
    if (a->room != ROOM_AUTO || IsPlayer(a->actorId))
        return ROOM_ALL;

    if (sCacheMap != inspector->currentMap)
    {
        memset(sCache, 0, sizeof(sCache));
        sCacheMap = inspector->currentMap;
    }
    RoomCache* c = &sCache[index];
    if (!c->valid || !Vector3Equals(c->pos, a->pos))
    {
        c->pos = a->pos;
        c->room = Rooms_At(inspector, a->pos);
        c->valid = true;
    }
    return c->room >= 0 ? c->room : ROOM_ALL;
}

/* ---------- objects ---------- */

static bool LoadedByRoom(s16 id)
{
    return id >= 0 && id < OBJECT_ID_MAX && !gObjectTable[id].keep;
}

static s16 ActorObject(int actorId)
{
    if (actorId < 0 || actorId >= ACTOR_ID_MAX)
        return OBJECT_NONE;
    const ActorProfile* p = gActorTable[actorId].profile;
    return p ? p->objectId : (s16)OBJECT_NONE;
}

static bool InHeader(const EngineActorSpawn* a, int header)
{
    return a->visibleInAllHeaders || (header >= 0 && header < 16 && a->visibleInHeader[header]);
}

std::vector<s16> Rooms_Objects(Inspector* inspector, int header, int room)
{
    std::vector<s16> out;
    auto add = [&](s16 id) {
        if (LoadedByRoom(id) && std::find(out.begin(), out.end(), id) == out.end())
            out.push_back(id);
    };
    for (int i = 0; i < inspector->actorInfo.count; i++)
    {
        const EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[i];
        if (InHeader(a, header) && Rooms_ActorRoom(inspector, i) == room)
            add(ActorObject(a->actorId));
    }
    if (room >= 0 && room < ROOM_MAX)
    {
        const RoomObjects* ro = &inspector->roomObjects[room];
        for (int i = 0; i < ro->count && i < ROOM_EXTRA_OBJECTS; i++)
            add(ro->ids[i]);
    }
    return out;
}

/* ---------- the editor's fields ---------- */

static std::string RoomName(int room)
{
    return room == ROOM_ALL ? std::string("All rooms") : "Room " + std::to_string(room);
}

void Rooms_DrawActorRoom(Inspector* inspector, int index)
{
    if (index < 0 || index >= inspector->actorInfo.count)
        return;
    EngineActorSpawn* a = &inspector->actorInfo.actorSpawn[index];
    int rooms = inspector->currentMap ? (int)inspector->currentMap->roomCount : 0;
    if (rooms > ROOM_MAX)
        rooms = ROOM_MAX;

    std::string preview;
    if (a->room == ROOM_AUTO)
        preview = "Auto: " + RoomName(Rooms_ActorRoom(inspector, index));
    else
        preview = RoomName(a->room);

    if (ImGui::BeginCombo("Room", preview.c_str()))
    {
        if (ImGui::Selectable("Auto (the room it stands in)", a->room == ROOM_AUTO))
            a->room = ROOM_AUTO;
        if (ImGui::Selectable("All rooms (always there)", a->room == ROOM_ALL))
            a->room = ROOM_ALL;
        for (int r = 0; r < rooms; r++)
        {
            std::string label = RoomName(r);
            if (ImGui::Selectable(label.c_str(), a->room == r))
                a->room = r;
        }
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("The game spawns it only while its room is loaded (as in MM),\n"
                          "and loads its object with the room's objects.\n"
                          "Auto: the room it stands in (a player: all rooms).\n"
                          "All rooms: always there (the player, managers, things between rooms).");
}

static const char* ObjectName(s16 id)
{
    if (id < 0 || id >= OBJECT_ID_MAX)
        return "?";
    const char* n = gObjectTable[id].name;
    return n && n[0] ? n : objectNames[id];
}

void Rooms_DrawRoomsUI(Inspector* inspector)
{
    int rooms = inspector->currentMap ? (int)inspector->currentMap->roomCount : 0;
    if (rooms > ROOM_MAX)
        rooms = ROOM_MAX;
    int header = inspector->curHeader;

    // the actors with no room of their own
    int always = 0;
    for (int i = 0; i < inspector->actorInfo.count; i++)
        if (InHeader(&inspector->actorInfo.actorSpawn[i], header) && Rooms_ActorRoom(inspector, i) == ROOM_ALL)
            always++;
    ImGui::TextDisabled("%d actor(s) in all rooms (always there).", always);

    for (int r = 0; r < rooms; r++)
    {
        int actors = 0;
        for (int i = 0; i < inspector->actorInfo.count; i++)
            if (InHeader(&inspector->actorInfo.actorSpawn[i], header) && Rooms_ActorRoom(inspector, i) == r)
                actors++;
        std::vector<s16> objects = Rooms_Objects(inspector, header, r);

        ImGui::PushID(r);
        char label[96];
        snprintf(label, sizeof(label), "Room %d: %d actor(s), %d object(s)###room", r, actors, (int)objects.size());
        if (ImGui::TreeNode(label))
        {
            RoomObjects* ro = &inspector->roomObjects[r];
            ImGui::TextDisabled("Objects (loaded with the room, header %d):", header);
            for (s16 id : objects)
            {
                bool extra = std::find(ro->ids, ro->ids + ro->count, id) != ro->ids + ro->count;
                ImGui::BulletText("%s%s", ObjectName(id), extra ? "" : "  (its actors)");
            }
            if (objects.empty())
                ImGui::TextDisabled("  (none)");

            ImGui::Separator();
            ImGui::TextDisabled("Added here (for what code spawns, e.g. a bomb):");
            int remove = -1;
            for (int i = 0; i < ro->count; i++)
            {
                ImGui::PushID(i);
                if (ImGui::SmallButton("x"))
                    remove = i;
                ImGui::SameLine();
                ImGui::TextUnformatted(ObjectName(ro->ids[i]));
                ImGui::PopID();
            }
            if (remove >= 0)
            {
                memmove(&ro->ids[remove], &ro->ids[remove + 1], sizeof(s16) * (ro->count - remove - 1));
                ro->count--;
            }
            ImGui::BeginDisabled(ro->count >= ROOM_EXTRA_OBJECTS);
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::BeginCombo("##add", "Add an object..."))
            {
                for (int id = 0; id < OBJECT_ID_MAX; id++)
                {
                    if (!LoadedByRoom((s16)id) || !gObjectTable[id].filepath || !gObjectTable[id].filepath[0])
                        continue;
                    if (std::find(ro->ids, ro->ids + ro->count, (s16)id) != ro->ids + ro->count)
                        continue;
                    if (ImGui::Selectable(ObjectName((s16)id)))
                        ro->ids[ro->count++] = (s16)id;
                }
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::TextDisabled("Always loaded, so in no room's list: the KEEP objects (object_table.h).");
}
