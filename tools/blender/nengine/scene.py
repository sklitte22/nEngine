import bpy
import os
import bmesh
from . import room
from . import collision
import struct
import os
from . import dl
from . import project

def export_scene_data_binary(scene_empty, scene_name, abs_path, rooms):
    file_path_bin = os.path.join(abs_path, f"{scene_name}.nmap")

    alle_scenens_triangler = []
    alle_scenens_surfaces = []
    surface_map = {}  # material name -> surface index, for the whole scene

    # Én NMB-container per rom.
    # Each container can hold several nMeshes.
    rooms_mesh_metadata = []

    colMinX, colMinY, colMinZ = float("inf"), float("inf"), float("inf")
    colMaxX, colMaxY, colMaxZ = float("-inf"), float("-inf"), float("-inf")

    # =========================================================
    # 1. EXPORT THE ROOMS AND GATHER THE COLLISION
    # =========================================================

    for i, room_data in enumerate(rooms):
        room_obj = room_data["object"]

        room_name = room_obj.name.replace(" ", "_").replace(".", "_")

        # -----------------------------------------------------
        # The room's mesh objects
        # -----------------------------------------------------

        mesh_objects = [
            child
            for child in room_obj.children
            if child.type == 'MESH'
        ]

        # -----------------------------------------------------
        # The whole room as ONE NMB container
        # -----------------------------------------------------

        room_bytes = b""

        if mesh_objects:
            room_bytes = dl.export_object_mesh_binary(
                None,
                mesh_objects,
                room_name,
                file_path_bin,
                10
            )

            if room_bytes is None:
                raise RuntimeError(
                    f"Could not export the NMB of the room '{room_name}'"
                )

        rooms_mesh_metadata.append({
            "name": room_name,
            "data": room_bytes
        })

        # -----------------------------------------------------
        # Collision from ALL the room's meshes
        # -----------------------------------------------------

        for child in mesh_objects:
            (
                _,
                _,
                minBounds,
                maxBounds,
                room_tris,
                room_surfs
            ) = collision.export_collision_data(child, 10.0, surface_map)

            alle_scenens_triangler.extend(room_tris)
            alle_scenens_surfaces.extend(room_surfs)

            if minBounds is not None and maxBounds is not None:
                colMinX = min(colMinX, minBounds[0])
                colMinY = min(colMinY, minBounds[1])
                colMinZ = min(colMinZ, minBounds[2])

                colMaxX = max(colMaxX, maxBounds[0])
                colMaxY = max(colMaxY, maxBounds[1])
                colMaxZ = max(colMaxZ, maxBounds[2])

    # =========================================================
    # 2. THE SCENE BOUNDS
    # =========================================================

    min_x = int(colMinX) if colMinX != float("inf") else 0
    min_y = int(colMinY) if colMinY != float("inf") else 0
    min_z = int(colMinZ) if colMinZ != float("inf") else 0

    max_x = int(colMaxX) if colMaxX != float("-inf") else 0
    max_y = int(colMaxY) if colMaxY != float("-inf") else 0
    max_z = int(colMaxZ) if colMaxZ != float("-inf") else 0

    room_count = len(rooms)

    # =========================================================
    # 3. WRITE THE WHOLE NMAP FILE
    # =========================================================

    with open(file_path_bin, "wb") as f:

        magic = 0x50414D4E  # "NMAP"

        # Room for the header.
        f.write(b'\x00' * 64)

        # -----------------------------------------------------
        # Collision triangles
        # -----------------------------------------------------

        collision_offset = f.tell()

        for tri in alle_scenens_triangler:
            f.write(struct.pack(
                '<Hiiiiiiiiiiii',
                int(tri["mat_idx"]),

                int(tri["p0"][0]),
                int(tri["p0"][1]),
                int(tri["p0"][2]),

                int(tri["p1"][0]),
                int(tri["p1"][1]),
                int(tri["p1"][2]),

                int(tri["p2"][0]),
                int(tri["p2"][1]),
                int(tri["p2"][2]),

                int(tri["normal"][0]),
                int(tri["normal"][1]),
                int(tri["normal"][2])
            ))

        # -----------------------------------------------------
        # Collision surfaces
        # -----------------------------------------------------

        surface_offset = f.tell()

        for surf in alle_scenens_surfaces:
            safe_surf = int(surf) if surf is not None else 0
            f.write(struct.pack('<I', safe_surf))

        # -----------------------------------------------------
        # Room table and NMB data
        # -----------------------------------------------------

        mesh_data_offset = f.tell()

        # The room count.
        f.write(struct.pack('<H', room_count))

        for room in rooms_mesh_metadata:
            room_bytes = room["data"]

            # Antall NMB-containere for dette rommet.
            # A room has at most one container here.
            nmb_count = 1 if room_bytes else 0

            if nmb_count:
                # The whole NMB container as one block.
                f.write(room_bytes)

        # -----------------------------------------------------
        # The surfaces' names (their materials), in surface order: the editor
        # keeps each surface's settings by name, so a new export keeps them.
        #   u32 count, then per surface: u8 length, the name (utf-8, max 63)
        # -----------------------------------------------------

        surface_names_offset = f.tell()
        names = sorted(surface_map, key=surface_map.get)
        f.write(struct.pack('<I', len(names)))
        for name in names:
            raw = name.encode("utf-8")[:63]
            f.write(struct.pack('<B', len(raw)))
            f.write(raw)

        # -----------------------------------------------------
        # The header again
        # -----------------------------------------------------

        f.seek(0)

        header_data = struct.pack(
            '<IIIIIII',
            magic,
            room_count,
            len(alle_scenens_triangler),
            len(alle_scenens_surfaces),
            collision_offset,
            surface_offset,
            mesh_data_offset
        )

        f.write(header_data)

        bounds_data = struct.pack(
            '<iiiiii',
            min_x, min_y, min_z,
            max_x, max_y, max_z
        )

        f.write(bounds_data)

        # byte 52: where the surface names are (0 in older files)
        f.write(struct.pack('<I', surface_names_offset))

    return file_path_bin



class NENGINE_Export_Scene(bpy.types.Operator):
    bl_idname = "nengine.export_scene"
    bl_label = "Export Scene"

    def execute(self, context):
        scene_data = context.scene.nengine_scene_empty
        scene_name = project.asset_name(context.scene.nengine_scene_name)

        if not scene_name:
            self.report({'ERROR'}, "No Scene Name!")
            return {'CANCELLED'}
        if scene_data is None:
            self.report({'ERROR'}, "No Scene Empty selected in the prompt!")
            return {'CANCELLED'}
        root = project.resolve(context, self)
        if root is None:
            return {'CANCELLED'}

        # <project>/assets/scenes/<name>/<name>.nmap
        abs_path = os.path.join(root, "assets", "scenes", scene_name)
        os.makedirs(abs_path, exist_ok=True)

        rooms = []
        seen_room_numbers = {}

        for child in scene_data.children:
            if getattr(child, "emptyType") == "ROOM":
                room_number = getattr(child, "RoomNumber", 0)
                room_name = child.name

                if room_number in seen_room_numbers:
                    other_room_name = seen_room_numbers[room_number]
                    self.report({'ERROR'}, f"Error: '{room_name}' & '{other_room_name}' Both have same room index {room_number}!")
                    return {'CANCELLED'}

                seen_room_numbers[room_number] = room_name

                rooms.append({
                    "object": child,
                    "room_number": room_number,
                    "name": child.name
                })

        room_count = len(rooms)
        if room_count == 0:
            self.report({'ERROR'}, f"'{scene_data.name}' has no Room empties under it: nothing to export.")
            return {'CANCELLED'}
        empty_rooms = [r["name"] for r in rooms
                       if not any(c.type == 'MESH' for c in r["object"].children)]
        if empty_rooms:
            # the game and the editor cannot load a room without a mesh
            names = ", ".join(empty_rooms)
            verb = "has" if len(empty_rooms) == 1 else "have"
            self.report({'ERROR'}, f"{names} {verb} no mesh (put its meshes under the Room empty as children)")
            return {'CANCELLED'}

        try:
            export_scene_data_binary(scene_data, scene_name, abs_path, rooms)
            # the scene table is the editor's (File > New Scene): the export only writes the map
            self.report({'INFO'}, f"Exported {scene_name}.nmap with {room_count} rooms")
        except Exception as e:
            self.report({'ERROR'}, f"Error: {str(e)}")
            return {'CANCELLED'}
        return {'FINISHED'}

classes = (
    NENGINE_Export_Scene,
)

def register():
    for cls in classes:
        bpy.utils.register_class(cls)

def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)

