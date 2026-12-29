#pragma once
/* Rooms, as in MM: each actor belongs to a room (or to all of them), and each
 * room has an object list: the objects of its actors, by themselves, and the
 * extra ones added here (what code spawns). The game loads a room's objects
 * and spawns its actors only while the room is loaded. src/rooms.cpp. */
#include <vector>
#include "editor_inspector.hpp"

/* The room whose floor (or ceiling) is under (above) pos, else the room whose
 * box holds it; -1 if none. */
int Rooms_At(Inspector* inspector, Vector3 pos);

/* An actor's room as the game gets it: a room number or ROOM_ALL. ROOM_AUTO
 * becomes the room it stands in (ROOM_ALL for a player, or where no room is). */
int Rooms_ActorRoom(Inspector* inspector, int index);

/* A room's objects in a header: its actors' (in that header) and its extra
 * ones, each once; none that is always loaded (DEFINE_OBJECT_KEEP). */
std::vector<s16> Rooms_Objects(Inspector* inspector, int header, int room);

// The actor inspector's Room field.
void Rooms_DrawActorRoom(Inspector* inspector, int index);
// The Scene tab's rooms: each one's actors and objects, and its extra objects.
void Rooms_DrawRoomsUI(Inspector* inspector);
