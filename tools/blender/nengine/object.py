import bpy
import os
import bmesh
import struct
from . import dl
from . import project


def collect_assets(container_empty):
    """What goes into the .nobj: one entry per child of the container empty.
    Returns [(child, skeleton_obj or None, [mesh objects])]. Used by the export
    and by the overview panel, so both always agree."""
    assets = []
    for child in container_empty.children:
        mesh_objects = []
        skeleton_obj = None
        
        # 1. The entry is a skeleton (Armature)
        if child.type == 'ARMATURE':
            skeleton_obj = child
            bone_names = {bone.name for bone in skeleton_obj.data.bones}
            
            # Every mesh bound to this skeleton
            for candidate in bpy.data.objects:
                if candidate.type != 'MESH':
                    continue
                is_linked = False
                for mod in candidate.modifiers:
                    if mod.type == 'ARMATURE' and mod.object == skeleton_obj:
                        is_linked = True
                        break
                if not is_linked and candidate.parent == skeleton_obj:
                    is_linked = True
                if not is_linked and child.name.lower() in candidate.name.lower():
                    is_linked = True
                if not is_linked:
                    for vg in candidate.vertex_groups:
                        if vg.name in bone_names:
                            is_linked = True
                            break
                if is_linked:
                    mesh_objects.append(candidate)
                    
        # 2. The entry is an Empty (a group)
        elif child.type == 'EMPTY':
            # Every mesh that is a child of this Empty, or has its name
            for candidate in bpy.data.objects:
                if candidate.type != 'MESH':
                    continue
                if candidate.parent == child or child.name.lower() in candidate.name.lower():
                    mesh_objects.append(candidate)

        # 3. The entry is a mesh right under the container
        elif child.type == 'MESH':
            mesh_objects = [child]

        assets.append((child, skeleton_obj, mesh_objects))
    return assets


def export_object_container_binary(container_empty, output_filepath):
    asset_entries = []
    
    for child, skeleton_obj, mesh_objects in collect_assets(container_empty):
        # With meshes found, build the .nmb in memory
        if mesh_objects:
            asset_name = child.name.replace(" ", "_").replace(".", "_")
            
            # The bytes version of the exporter
            nmb_bytes = dl.export_object_mesh_binary(skeleton_obj, mesh_objects, asset_name, output_filepath, 1)
            
            asset_entries.append({
                "name": asset_name,
                "data": nmb_bytes
            })

    asset_count = len(asset_entries)
    if asset_count == 0:
        print(f"Advarsel: Fant ingen gyldige assets under {container_empty.name}!")
        return

    # --- WRITE THE .nobj CONTAINER WITH ITS TOC ---
    with open(output_filepath, "wb") as f:
        magic = 0x4A424F4E  # "NOBJ"
        
        header_size = 8
        toc_entry_size = 72  # 64 bytes name + 4 bytes offset + 4 bytes size
        data_offset = header_size + (asset_count * toc_entry_size)
        
        current_data_offset = data_offset
        for entry in asset_entries:
            entry["offset"] = current_data_offset
            current_data_offset += len(entry["data"])
            
        # 1. Header
        f.write(struct.pack('<II', magic, asset_count))
        
        # 2. Table of contents (TOC)
        for entry in asset_entries:
            name_bytes = entry['name'].encode('utf-8')[:63].ljust(64, b'\0')
            f.write(name_bytes)
            f.write(struct.pack('<I', entry['offset']))
            f.write(struct.pack('<I', len(entry['data'])))
            
        # 3. The .nmb blobs, one after another
        for entry in asset_entries:
            f.write(entry['data'])
            
    print(f"Pakket {asset_count} modeller inn i .nobj-beholderen: {output_filepath}!")

    write_container_header(output_filepath, [e["name"] for e in asset_entries])


def _c_ident(text):
    out = "".join(c if (c.isalnum() or c == "_") else "_" for c in text)
    return ("_" + out) if out[:1].isdigit() else out


def write_container_header(nobj_path, model_names):
    """<object>.h next to the .nobj: the index of each model (nmb) in the file,
    for Object_DrawObjectNmbFull / Object_Draw. Written on every export, so the
    numbers follow the order in Blender. It also includes every model's own
    header (<model>.h: its meshes), so an actor needs only this one include.

        #include "arrow.h"
        ...
        enum {
            ITEMS_arrow = 0,
            ...
            ITEMS_NMB_COUNT = 3,
        };
    """
    folder = os.path.dirname(nobj_path)
    object_name = os.path.splitext(os.path.basename(nobj_path))[0]

    # A model with the same name as the object already has <name>.h (its mesh enum).
    header_base = object_name
    if object_name in model_names:
        header_base = object_name + "_nmb"
        print(f"Model '{object_name}' has the object's name: model indices go to {header_base}.h")

    prefix = _c_ident(object_name).upper()
    guard = _c_ident(header_base).upper() + "_NMB_H"
    lines = [
        f"#ifndef {guard}",
        f"#define {guard}",
        "",
        f"/* Models (nmb) in {object_name}.nobj, in file order. Generated by the Blender export. */",
        "",
        "/* Each model's meshes (written by the same export). */",
    ]
    # the model headers dl.write_object_header writes next to the .nobj
    for name in model_names:
        if name != header_base and os.path.isfile(os.path.join(folder, name + ".h")):
            lines.append(f'#include "{name}.h"')
    lines += [
        "",
        "enum {",
    ]
    for i, name in enumerate(model_names):
        lines.append(f"    {prefix}_{_c_ident(name)} = {i},")
    lines.append(f"    {prefix}_NMB_COUNT = {len(model_names)},")
    lines += ["};", "", f"#endif /* {guard} */", ""]

    with open(os.path.join(folder, header_base + ".h"), "w", encoding="utf-8") as h:
        h.write("\n".join(lines))


class NENGINE_Export_Object(bpy.types.Operator):
    bl_idname = "nengine.export_object"
    bl_label = "Export Object"

    def execute(self, context):
        container_empty = context.scene.nengine_object_empty
        object_name = project.asset_name(context.scene.nengine_object_name)

        if not object_name:
            self.report({'ERROR'}, "No Object Name!")
            return {'CANCELLED'}
        if container_empty is None:
            self.report({'ERROR'}, "No Object Empty selected!")
            return {'CANCELLED'}
        root = project.resolve(context, self)
        if root is None:
            return {'CANCELLED'}

        # <project>/assets/objects/<name>/<name>.nobj
        abs_path = os.path.join(root, "assets", "objects", object_name)
        os.makedirs(abs_path, exist_ok=True)

        output_filepath = os.path.join(abs_path, f"{object_name}.nobj")

        try:
            export_object_container_binary(container_empty, output_filepath)
            added, enum = project.register_object(root, object_name)
            note = f", added {enum} to object_table.h (rebuild the game)" if added else ""
            self.report({'INFO'}, f"Exported {object_name}.nobj{note}")
        except Exception as e:
            self.report({'ERROR'}, f".nobj export failed: {str(e)}")
            return {'CANCELLED'}

        return {'FINISHED'}


classes = (
    NENGINE_Export_Object,
)

def register():
    for cls in classes:
        bpy.utils.register_class(cls)

def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)