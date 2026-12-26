import bpy
import math
from mathutils import Matrix, Quaternion
import re
import os
import struct


def clean_name(name):
    return re.sub(r'[^a-zA-Z0-9_]', '_', name)


def get_clean_action_name(action_name):
    if '|' in action_name:
        action_name = action_name.split('|')[-1]
    return clean_name(action_name)


def split_name_parts(name):
    parts = [p.strip() for p in name.replace("\\", "/").split("/") if p.strip()]
    clean_parts = [clean_name(p) for p in parts]
    rel_path = "/".join(clean_parts)
    c_ident = "_".join(clean_parts)
    return rel_path, c_ident


def build_asset_rel_prefix(base_folder, rel_obj_path, sub_dir="anim"):
    normalized_base = os.path.normpath(base_folder).replace("\\", "/")
    parts = [p for p in normalized_base.split("/") if p and p != "."]
    if "objects" in parts:
        root_rel = "/".join(parts[parts.index("objects"):])
    elif parts:
        root_rel = parts[-1]
    else:
        root_rel = "objects"
    return f"{root_rel}/{rel_obj_path}/{sub_dir}".strip("/")


def write_c_clip_tables(exported_clips, out_dir, c_obj_name, asset_rel_prefix):
    base_sym = clean_name(c_obj_name).lower()
    guard = f"{base_sym.upper()}_ANIMS_H"
    h_filename = f"{base_sym}_anims.h"
    c_filename = f"{base_sym}_anims.c"

    h_path = os.path.join(out_dir, h_filename)
    c_path = os.path.join(out_dir, c_filename)
    count = len(exported_clips)

    with open(h_path, "w", encoding="utf-8") as h:
        h.write(f"#ifndef {guard}\n#define {guard}\n\n#include <stddef.h>\n")
        h.write('#include "animation.h"\n\n')
        for sym, _ in exported_clips:
            h.write(f"extern AnimClip* {sym};\n")
        h.write(f"\nextern AnimClip* g_{base_sym}_anims[];\n")
        h.write(f"extern const size_t g_{base_sym}_anim_count;\n\n")
        h.write(f"void {clean_name(c_obj_name)}_InitAnims(void);\n")
        h.write(f"void {clean_name(c_obj_name)}_FreeAnims(void);\n\n#endif\n")

    with open(c_path, "w", encoding="utf-8") as c:
        c.write(f'#include "{h_filename}"\n\n')
        for sym, _ in exported_clips:
            c.write(f"AnimClip* {sym} = NULL;\n")
        c.write(f"AnimClip* g_{base_sym}_anims[{count}] = {{0}};\n")
        c.write(f"const size_t g_{base_sym}_anim_count = {count};\n\n")
        c.write("extern AnimClip* Anim_Load(const char* path);\n")
        c.write("extern void Anim_Free(AnimClip* clip);\n\n")
        c.write(f"void {clean_name(c_obj_name)}_InitAnims(void) {{\n")
        for i, (sym, filename) in enumerate(exported_clips):
            rel = f"{asset_rel_prefix.rstrip('/')}/{filename}"
            c.write(f'    {sym} = Anim_Load("{rel}");\n')
            c.write(f"    g_{base_sym}_anims[{i}] = {sym};\n")
        c.write("}\n\n")
        c.write(f"void {clean_name(c_obj_name)}_FreeAnims(void) {{\n")
        c.write(f"    for (size_t i = 0; i < g_{base_sym}_anim_count; i++) {{\n")
        c.write(f"        if (g_{base_sym}_anims[i]) {{\n")
        c.write(f"            Anim_Free(g_{base_sym}_anims[i]);\n")
        c.write(f"            g_{base_sym}_anims[i] = NULL;\n")
        c.write("        }\n    }\n")
        for sym, _ in exported_clips:
            c.write(f"    {sym} = NULL;\n")
        c.write("}\n")


def reset_armature_pose(armature_obj):
    for pb in armature_obj.pose.bones:
        pb.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()


def export_individual_animation_clips(armature_obj, base_folder, object_name):
    if not armature_obj or armature_obj.type != 'ARMATURE':
        raise Exception("Select an armature object first!")

    actions = list(bpy.data.actions)
    if not actions:
        raise Exception("No actions (animations) in the Blender file!")

    raw_name = (object_name or "").strip() or armature_obj.name
    rel_obj_path, c_obj_name = split_name_parts(raw_name)

    obj_dir = os.path.join(base_folder, *rel_obj_path.split("/"))
    anim_dir = os.path.join(obj_dir, "anim")
    os.makedirs(anim_dir, exist_ok=True)

    bones = list(armature_obj.data.bones)
    bone_indices = {bone.name: i for i, bone in enumerate(bones)}

    original_action = armature_obj.animation_data.action if armature_obj.animation_data else None
    original_frame = bpy.context.scene.frame_current

    axis_fix = Matrix.Rotation(math.radians(-90.0), 4, 'X')
    flip_correction = Quaternion((0.0, 1.0, 0.0), math.radians(180.0))

    exported_clips = []
    seen_symbols = set()

    try:
        for action in actions:
            safe_action_name = get_clean_action_name(action.name)
            symbol_name = f"{c_obj_name.lower()}_{safe_action_name}"
            if symbol_name in seen_symbols:
                raise Exception(f"Duplicate animation symbol '{symbol_name}' from action '{action.name}'!")
            seen_symbols.add(symbol_name)

            filename = f"{safe_action_name}.nanm"
            file_path = os.path.join(anim_dir, filename)
            exported_clips.append((symbol_name, filename))

            reset_armature_pose(armature_obj)

            if not armature_obj.animation_data:
                armature_obj.animation_data_create()
            armature_obj.animation_data.action = action

            frame_start = int(action.frame_range[0])
            frame_end = int(action.frame_range[1])
            kf_count = (frame_end - frame_start) + 1

            with open(file_path, "wb") as f:
                f.write(b'NANM')
                f.write(struct.pack('<I', 1))

                action_name_bytes = action.name.encode('utf-8')[:63].ljust(64, b'\0')
                f.write(action_name_bytes)
                f.write(struct.pack('<II', kf_count, len(bones)))

                for bone in bones:
                    pose_bone = armature_obj.pose.bones.get(bone.name)
                    b_idx = bone_indices[bone.name]

                    f.write(struct.pack('<II', b_idx, kf_count))

                    keyframes_data = bytearray()
                    for i, frame in enumerate(range(frame_start, frame_end + 1)):
                        bpy.context.scene.frame_set(frame)
                        if pose_bone and pose_bone.parent:
                            local_mat = pose_bone.parent.matrix.inverted() @ pose_bone.matrix
                        elif pose_bone:
                            local_mat = axis_fix @ pose_bone.matrix
                        else:
                            local_mat = Matrix.Identity(4)

                        loc = local_mat.to_translation()
                        rot = local_mat.to_quaternion()
                        scale = local_mat.to_scale()

                        keyframes_data += struct.pack(
                            '<I10f', i,
                            loc.x, loc.y, loc.z,
                            rot.x, rot.y, rot.z, rot.w,
                            scale.x, scale.y, scale.z
                        )

                    f.write(keyframes_data)

        rel_prefix = build_asset_rel_prefix(base_folder, rel_obj_path, sub_dir="anim")
        write_c_clip_tables(exported_clips, obj_dir, c_obj_name, rel_prefix)
    finally:
        if armature_obj.animation_data:
            armature_obj.animation_data.action = original_action
        bpy.context.scene.frame_set(original_frame)


# --- OPERATOR ---

class NENGINE_Export_ANIM(bpy.types.Operator):
    bl_idname = "nengine.export_anim"
    bl_label = "Export ANIM"

    def execute(self, context):
        scene = context.scene
        obj = context.active_object

        if not obj or obj.type != 'ARMATURE':
            self.report({'WARNING'}, "Select an active Armature (skeleton) object first!")
            return {'CANCELLED'}

        export_path = bpy.path.abspath(scene.nengine_anim_export_path)
        object_name = getattr(scene, "nengine_object_name", "") or obj.name

        try:
            if not export_path:
                raise Exception("Please pick an export folder!")

            rel_obj_path, _ = split_name_parts(object_name)
            export_individual_animation_clips(obj, export_path, object_name)
            out_dir = os.path.join(export_path, *rel_obj_path.split("/"))
            self.report({'INFO'}, f"Exported the animations to: {out_dir}")
        except Exception as e:
            self.report({'ERROR'}, f"Export failed: {str(e)}")
            return {'CANCELLED'}

        return {'FINISHED'}


classes = (
    NENGINE_Export_ANIM,
)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)


def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)