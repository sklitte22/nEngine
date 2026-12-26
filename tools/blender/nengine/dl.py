
import bpy
import os
import struct
import bmesh
import math
from mathutils import Matrix
from .texture import texture_to_c_array
from . import mesh_build
from . import presets
from . material import CC_MAP
from . material import TEV_STAGE_SRC_MAP
from . material import GPU_TEVOP_RGB_MAP
from . material import GPU_TEVOP_A_MAP
from . material import GPU_COMBINEFUNC_MAP
from . material import TEV_SCALE_MAP
import io  # Trengs for BytesIO





def write_object_header(base_name, processed_meshes, output_path):
    header_name = f"{base_name}.h"
    header_path = os.path.join(os.path.dirname(output_path), f"{base_name}.h")

    with open(header_path, "w", encoding="utf-8") as h:
        guard = f"{base_name.upper()}_H"

        h.write(f"#ifndef {guard}\n")
        h.write(f"#define {guard}\n\n")

        h.write("enum {\n")

        for mesh_idx, mesh in enumerate(processed_meshes):
            mesh_name = mesh["mesh_name"].replace("[", "_").replace("]", "_")

            h.write(f"    {mesh_name} = {mesh_idx},\n")

        h.write("};\n\n")
        h.write(f"#endif /* {guard} */\n")








def image_ready(img):
    """True if the image has pixels. Blender loads an image's pixels only when something
    uses it, so an image nobody has looked at yet reports has_data = False."""
    if img is None:
        return False
    if not img.has_data:
        try:
            img.pixels[0]  # loads the image
        except Exception:
            pass
    return bool(img.has_data) and img.size[0] > 0 and img.size[1] > 0


def write_material_data(mat, f):

        
    clr0 = getattr(mat, 'nengine_main_color', (1.0, 1.0, 1.0, 1.0))
    col_prim = (int(clr0[0]*255), int(clr0[1]*255), int(clr0[2]*255), int(clr0[3]*255))
    clr1 = getattr(mat, 'nengine_sub_color', (1.0, 1.0, 1.0, 1.0))
    col_env = (int(clr1[0]*255), int(clr1[1]*255), int(clr1[2]*255), int(clr1[3]*255))
    ALPHA_MAP = {'0': 0, '1': 1, '2': 2}
    blend_mode = int(ALPHA_MAP.get(str(getattr(mat, 'nengine_alpha', '0')), 0))



    if presets.is_simple(mat):
        # A recipe: its stages are made here (see presets.py).
        stages = presets.stages_for(mat)
        f.write(struct.pack("B", len(stages)))
        for st in stages:
            f.write(struct.pack("22B", *st))
        numb_tevstages = 0
    else:
        numb_tevstages = getattr(mat, 'nengine_tevStages', 1)
        f.write(struct.pack("B", numb_tevstages))
    for stage in range(numb_tevstages):
        ovrColor = 1 if getattr(mat, f"nengine_ovr_constant_{stage}", True) else 0
        sourceA = int(TEV_STAGE_SRC_MAP.get(str(getattr(mat, f"nengine_tev_a_{stage}", 'PRIMARY_COLOR')), 0))
        sourceB = int(TEV_STAGE_SRC_MAP.get(str(getattr(mat, f"nengine_tev_b_{stage}", 'PRIMARY_COLOR')), 0))
        sourceC = int(TEV_STAGE_SRC_MAP.get(str(getattr(mat, f"nengine_tev_c_{stage}", 'PRIMARY_COLOR')), 0))
        sourceA_a = int(TEV_STAGE_SRC_MAP.get(str(getattr(mat, f"nengine_tev_a_{stage}_a", 'PRIMARY_COLOR')), 0))
        sourceB_a = int(TEV_STAGE_SRC_MAP.get(str(getattr(mat, f"nengine_tev_b_{stage}_a", 'PRIMARY_COLOR')), 0))
        sourceC_a = int(TEV_STAGE_SRC_MAP.get(str(getattr(mat, f"nengine_tev_c_{stage}_a", 'PRIMARY_COLOR')), 0))
        
        opA = int(GPU_TEVOP_RGB_MAP.get(str(getattr(mat, f"nengine_tev_a_{stage}_operation", 'GPU_TEVOP_RGB_SRC_COLOR')), 0))
        opB = int(GPU_TEVOP_RGB_MAP.get(str(getattr(mat, f"nengine_tev_b_{stage}_operation", 'GPU_TEVOP_RGB_SRC_COLOR')), 0))
        opC = int(GPU_TEVOP_RGB_MAP.get(str(getattr(mat, f"nengine_tev_c_{stage}_operation", 'GPU_TEVOP_RGB_SRC_COLOR')), 0))
        opA_a = int(GPU_TEVOP_A_MAP.get(str(getattr(mat, f"nengine_tev_a_{stage}_a_operation", 'GPU_TEVOP_A_SRC_ALPHA')), 0))
        opB_a = int(GPU_TEVOP_A_MAP.get(str(getattr(mat, f"nengine_tev_b_{stage}_a_operation", 'GPU_TEVOP_A_SRC_ALPHA')), 0))
        opC_a = int(GPU_TEVOP_A_MAP.get(str(getattr(mat, f"nengine_tev_c_{stage}_a_operation", 'GPU_TEVOP_A_SRC_ALPHA')), 0))
        
        func_rgb = int(GPU_COMBINEFUNC_MAP.get(str(getattr(mat, f"nengine_tev_func_{stage}", 'GPU_REPLACE')), 0))
        func_a = int(GPU_COMBINEFUNC_MAP.get(str(getattr(mat, f"nengine_tev_func_{stage}_a", 'GPU_REPLACE')), 0))
        
        scale = int(TEV_SCALE_MAP.get(str(getattr(mat, f"nengine_tev_scale_{stage}", 'SCALE_1')), 0))
        scale_a = int(TEV_SCALE_MAP.get(str(getattr(mat, f"nengine_tev_scale_{stage}_a", 'SCALE_1')), 0))
        
        saveToBuffer = 1 if getattr(mat, f"nengine_tev_{stage}_save_buffer", True) else 0
        
        constant = getattr(mat, f"nengine_tev_color_{stage}", (1.0, 1.0, 1.0, 1.0))
        constant_val = (
            int(constant[0] * 255),
            int(constant[1] * 255),
            int(constant[2] * 255),
            int(constant[3] * 255)
        )
        f.write(struct.pack(
            "BBBBBB"
            "BBBBBB"
            "BB"
            "BB"
            "BB"
            "BBBB",
            sourceA,
            sourceB,
            sourceC,
            sourceA_a,
            sourceB_a,
            sourceC_a,
            opA,
            opB,
            opC,
            opA_a,
            opB_a,
            opC_a,
            func_rgb,
            func_a,
            scale,
            scale_a,
            saveToBuffer,
            ovrColor,
            constant_val[0],
            constant_val[1],
            constant_val[2],
            constant_val[3],
        ))



    f.write(struct.pack("BBBB", *col_prim))
    f.write(struct.pack("BBBB", *col_env))
    f.write(struct.pack("B", blend_mode))

    for texCood in range(3):
        scaleX = getattr(mat, f"nengine_scale_x_{texCood}", 1.0)
        scaleY = getattr(mat, f"nengine_scale_y_{texCood}", 1.0)
        tileX = getattr(mat, f"nengine_tile_x_{texCood}", 1.0)
        tileY = getattr(mat, f"nengine_tile_y_{texCood}", 1.0)
        scrollX = getattr(mat, f"nengine_scroll_x_{texCood}", 1.0)
        scrollY = getattr(mat, f"nengine_scroll_y_{texCood}", 1.0)
        f.write(struct.pack("<ffffff", scaleX, scaleY, tileX, tileY, scrollX, scrollY))









def export_object_mesh_binary(skeleton_obj, mesh_objects, base_name, output_filepath, size):
    """ Writes the skeleton, animations and mesh parts first,
        and ends the file with one shared texture section.
    """
    f = io.BytesIO()

    axis_fix = Matrix.Rotation(math.radians(-90.0), 4, 'X')
    ALPHA_MAP = {'0': 0, '1': 1, '2': 2}


    processed_meshes = []

    # 1. Gather every unique texture and its settings first
    unique_textures = {} # { img_name: data_dict }
    
    scene = bpy.context.scene
    apply_modifiers = bool(getattr(scene, "nengine_apply_modifiers", False))
    optimize = bool(getattr(scene, "nengine_optimize_meshes", True))

    for obj in mesh_objects:
        mesh_base_name = obj.name.replace(" ", "_").replace(".", "_")
        mesh_subsets = mesh_build.build_mesh_subsets(obj, skeleton_obj, apply_modifiers, optimize)

        # Textures used by the parts (once per .nmb, with the settings of the first user)
        for subset in mesh_subsets:
            mat = subset["material"]
            for tex_idx in range(3):
                img = getattr(mat, f"nengine_tex{tex_idx}", None) if mat else None
                if image_ready(img) and img.name not in unique_textures:
                    unique_textures[img.name] = {
                        "img": img,
                        "repeat_x": int(getattr(mat, f"nengine_repeat_x_{tex_idx}", "0")),
                        "repeat_y": int(getattr(mat, f"nengine_repeat_y_{tex_idx}", "0")),
                        "blend_mode": int(getattr(mat, f"nengine_blend_{tex_idx}", "1")),
                    }

        processed_meshes.append({
            "mesh_name": mesh_base_name,
            "subsets": mesh_subsets
        })

    write_object_header(base_name, processed_meshes, output_filepath)

    # --- WRITE THE SKELETON, ANIMATIONS AND MESH DATA FIRST ---
    f.write(b"NMBB")  
    f.write(struct.pack("<I", 2))  # version 2: material table, parts refer to it by index

    # Skeleton
    if skeleton_obj:
        bones = list(skeleton_obj.data.bones)
        bone_indices = {b.name: i for i, b in enumerate(bones)}
        f.write(struct.pack("<I", len(bones)))

        for bone in bones:
            parent = bone_indices[bone.parent.name] if bone.parent else -1
            local_matrix = bone.parent.matrix_local.inverted() @ bone.matrix_local if bone.parent else axis_fix @ bone.matrix_local
            bind_matrix = skeleton_obj.matrix_world @ bone.matrix_local if bone.parent else skeleton_obj.matrix_world @ axis_fix @ bone.matrix_local
            inverse_bind = bind_matrix.inverted()

            f.write(struct.pack("<i", parent))
            for row in range(4):
                for col in range(4):
                    f.write(struct.pack("<f", inverse_bind[row][col]))
            for row in range(4):
                for col in range(4):
                    f.write(struct.pack("<f", local_matrix[row][col]))
    else:
        f.write(struct.pack("<I", 0))

    # Animations
    f.write(struct.pack("<I", 0))  

    # Where the real texture offsets must be written in later
    texture_patch_positions = [] # (file position, texture name) tuples

    # Material table: each Blender material once (in the order they are used),
    # the parts point at it by index. The editor then changes every part that shares it.
    material_list = []   # [mat or None]
    material_index = {}  # mat.name (or None) -> index
    for m_data in processed_meshes:
        for subset in m_data["subsets"]:
            mat = subset["material"]
            key = mat.name if mat else None
            if key not in material_index:
                material_index[key] = len(material_list)
                material_list.append(mat)

    f.write(struct.pack("<I", len(material_list)))
    for mat in material_list:
        name_bytes = (mat.name if mat else "default").encode('utf-8')[:47].decode('utf-8', 'ignore').encode('utf-8')
        f.write(struct.pack("<H", len(name_bytes)))
        f.write(name_bytes)

        write_material_data(mat, f)

        # Texture slots: a placeholder (0), the real offset is filled in at the end
        for tex_idx in range(3):
            img = getattr(mat, f"nengine_tex{tex_idx}", None) if mat else None
            if not image_ready(img):
                f.write(struct.pack("<I", 0)) # No texture
            else:
                texture_patch_positions.append((f.tell(), img.name))
                f.write(struct.pack("<I", 0))

    # Mesh parts
    f.write(struct.pack("<I", len(processed_meshes)))

    for m_data in processed_meshes:
        mesh_name_bytes = m_data["mesh_name"].encode('utf-8')
        f.write(struct.pack("<H", len(mesh_name_bytes)))
        f.write(mesh_name_bytes)

        subsets = m_data["subsets"]
        f.write(struct.pack("<I", len(subsets)))

        for subset in subsets:
            mat = subset["material"]
            f.write(b"SUBS") 

            bone_palette = subset["bone_palette"]
            f.write(struct.pack("<H", len(bone_palette)))
            for bone_index in bone_palette:
                f.write(struct.pack("<H", bone_index))



            f.write(struct.pack("<H", material_index[mat.name if mat else None]))




    
            vertices = subset["vertices"]
            indices = subset["indices"]
            
            f.write(struct.pack("<I", len(vertices)))
            f.write(struct.pack("<I", len(indices)))

            for v in vertices:
                co, no, s, t, r, g, b, a, bones_v, weights_v = v
                f.write(struct.pack("<fff", co[0] * size, co[1] * size, co[2] * size))
                f.write(struct.pack("<fff", no[0], no[1], no[2]))
                f.write(struct.pack("<ff", s, t))
                f.write(struct.pack("BBBB", a, b, g, r))
                f.write(struct.pack("BBBB", bones_v[0], bones_v[1], bones_v[2], bones_v[3]))
                f.write(struct.pack("BBBB", weights_v[0], weights_v[1], weights_v[2], weights_v[3]))

            for idx in indices:
                f.write(struct.pack("<H", idx))


    # --- ALL THE TEXTURES LAST ---
    texture_offsets = {} # { img_name: ekte_byte_offset }
    
    # First the number of unique textures
# First the number of unique textures
    f.write(struct.pack("<I", len(unique_textures)))

    # Each unique texture, noting its position
    for img_name, data in unique_textures.items():

        # To the end of the file
        f.seek(0, io.SEEK_END)

        # The offset of the NTEX header itself
        ntex_offset = f.tell()
        texture_offsets[img_name] = ntex_offset

        img = data["img"]
        width, height = img.size
        if width > 65535 or height > 65535:
            raise ValueError(f"Texture too big: {img.name}")

        pixels = img.pixels[:]
        rgba = bytearray(
            int(max(0.0, min(1.0, value)) * 255)
            for value in pixels
        )

        expected_size = width * height * 4
        if len(rgba) != expected_size:
            raise ValueError(f"Ugyldig RGBA-data for tekstur: {img.name}")

        # Magic, header and pixels
        f.write(b"NTEX")  
        f.write(struct.pack(
            "<BHHBBBI",
            1, width, height, data["repeat_x"], data["repeat_y"], data["blend_mode"], len(rgba)
        ))
        f.write(rgba)


    # --- GO BACK AND FILL IN THE REAL OFFSETS (PATCHING) ---
    for patch_pos, img_name in texture_patch_positions:
        actual_offset = texture_offsets[img_name]
        f.seek(patch_pos) # Back to the placeholder
        f.write(struct.pack("<I", actual_offset)) # The real offset

    # To the end again before taking the bytes
    f.seek(0, io.SEEK_END)
    return f.getvalue()




















class NENGINE_Export_DL(bpy.types.Operator):
    bl_idname = "nengine.export_dl"
    bl_label = "Export DL"

    def execute(self, context):
        object_name = context.scene.nengine_object_name
        export_path = context.scene.nengine_export_path
        
        if not object_name or not export_path:
            self.report({'WARNING'}, "Fill in the name and the path!")
            return {'CANCELLED'}

        obj = context.active_object
        if not obj or obj.type != 'MESH':
            self.report({'WARNING'}, "Select an active Mesh object!")
            return {'CANCELLED'}
            
        abs_path = bpy.path.abspath(export_path)
        if not os.path.exists(abs_path):
            os.makedirs(abs_path)

        try:
            exported_file = export_mesh_data(obj, abs_path, 0)
            self.report({'INFO'}, f"Eksportert: {exported_file}")
        except Exception as e:
            self.report({'ERROR'}, f"Error: {str(e)}")
            return {'CANCELLED'}

        return {'FINISHED'}

classes = (
    NENGINE_Export_DL,
)

def register():
    for cls in classes:
        bpy.utils.register_class(cls)

def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)