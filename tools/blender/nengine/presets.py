"""
Simple materials: pick textures and a recipe; the TEV stages are made at export.

A material with nengine_preset == 'ADVANCED' (every material made before this
existed) keeps its hand-made TEV stages exactly as before. Fine-tuning a recipe
is done in the engine editor's Material Editor (.nmat), which can override any
stage per platform.

The Blender preview of a recipe is a handful of nodes (prefix "NPV_"), rebuilt in
a few milliseconds; the old TEV node graph is left alone and comes back when the
material is switched to Advanced.
"""

import bpy

# TEV sources / ops / functions (3DS numbering, as in material.py)
PRIMARY, LIGHT, TEX0, TEX1, CONST, PREV = 0x00, 0x01, 0x03, 0x04, 0x0E, 0x0F
OP_COLOR, OP_ALPHA = 0, 2          # RGB ops: source color, source alpha
A_ALPHA = 0                        # alpha op: source alpha
REPLACE, MODULATE, ADD, INTERPOLATE = 0, 1, 2, 4

# id, name, description, uses: textures (0/1/2), color
PRESETS = [
    ('TEX_VTX', "Texture × Vertex color", "Texture 0 times the vertex colors (most models)", 1, False),
    ('TEX', "Texture", "Texture 0 as it is", 1, False),
    ('TEX_COLOR', "Texture × Color", "Texture 0 times one color the game can change", 1, True),
    ('TEX_VTX_COLOR', "Texture × Vertex color × Color", "Texture 0 times vertex colors times one color", 1, True),
    ('TWO_TEX', "Two textures (vertex alpha blends)", "Texture 0 where vertex alpha is 0, Texture 1 where it is 1 (terrain)", 2, False),
    ('TEX_ADD', "Texture + Texture 1 (glow)", "Texture 0 times vertex colors, plus Texture 1 added on top", 2, False),
    ('VTX', "Vertex color", "Only the vertex colors", 0, False),
    ('COLOR', "Color", "One color the game can change", 0, True),
    ('ADVANCED', "Advanced (TEV stages)", "Hand-made TEV stages (the old panel)", 3, True),
]
PRESET_ITEMS = [(p[0], p[1], p[2]) for p in PRESETS]
_INFO = {p[0]: p for p in PRESETS}


def is_simple(mat):
    return mat is not None and getattr(mat, "nengine_preset", 'ADVANCED') != 'ADVANCED'


def texture_slots_used(mat):
    return _INFO.get(getattr(mat, "nengine_preset", 'ADVANCED'), _INFO['ADVANCED'])[3]


def uses_color(mat):
    return _INFO.get(getattr(mat, "nengine_preset", 'ADVANCED'), _INFO['ADVANCED'])[4]


def _rgba255(c):
    return tuple(int(max(0.0, min(1.0, v)) * 255 + 0.5) for v in c)


def _stage(rgb, alpha, const=(255, 255, 255, 255), override=0, save=0):
    """rgb / alpha: (func, [(src, op), ...] up to 3). Returns the 22 bytes of one stage."""
    def three(srcs):
        srcs = list(srcs) + [(PRIMARY, 0)] * (3 - len(srcs))
        return srcs[:3]
    r = three(rgb[1])
    a = three(alpha[1])
    return (r[0][0], r[1][0], r[2][0], a[0][0], a[1][0], a[2][0],
            r[0][1], r[1][1], r[2][1], a[0][1], a[1][1], a[2][1],
            rgb[0], alpha[0], 0, 0, save, override) + tuple(const)


def stages_for(mat):
    """The TEV stages (22-byte tuples) of a simple material."""
    preset = mat.nengine_preset
    color = _rgba255(getattr(mat, "nengine_main_color", (1, 1, 1, 1)))
    st = []

    if preset == 'TEX':
        st.append(_stage((REPLACE, [(TEX0, OP_COLOR)]), (REPLACE, [(TEX0, A_ALPHA)])))
    elif preset == 'TEX_VTX':
        st.append(_stage((MODULATE, [(TEX0, OP_COLOR), (PRIMARY, OP_COLOR)]),
                         (MODULATE, [(TEX0, A_ALPHA), (PRIMARY, A_ALPHA)])))
    elif preset == 'TEX_COLOR':
        st.append(_stage((MODULATE, [(TEX0, OP_COLOR), (CONST, OP_COLOR)]),
                         (MODULATE, [(TEX0, A_ALPHA), (CONST, A_ALPHA)]), color, 1))
    elif preset == 'TEX_VTX_COLOR':
        st.append(_stage((MODULATE, [(TEX0, OP_COLOR), (PRIMARY, OP_COLOR)]),
                         (MODULATE, [(TEX0, A_ALPHA), (PRIMARY, A_ALPHA)])))
        st.append(_stage((MODULATE, [(PREV, OP_COLOR), (CONST, OP_COLOR)]),
                         (MODULATE, [(PREV, A_ALPHA), (CONST, A_ALPHA)]), color, 1))
    elif preset == 'TWO_TEX':
        # INTERPOLATE = A*C + B*(1-C): vertex alpha 1 -> Texture 1
        st.append(_stage((INTERPOLATE, [(TEX1, OP_COLOR), (TEX0, OP_COLOR), (PRIMARY, OP_ALPHA)]),
                         (REPLACE, [(TEX0, A_ALPHA)])))
        st.append(_stage((MODULATE, [(PREV, OP_COLOR), (PRIMARY, OP_COLOR)]),
                         (REPLACE, [(PREV, A_ALPHA)])))
    elif preset == 'TEX_ADD':
        st.append(_stage((MODULATE, [(TEX0, OP_COLOR), (PRIMARY, OP_COLOR)]),
                         (MODULATE, [(TEX0, A_ALPHA), (PRIMARY, A_ALPHA)])))
        st.append(_stage((ADD, [(PREV, OP_COLOR), (TEX1, OP_COLOR)]),
                         (REPLACE, [(PREV, A_ALPHA)])))
    elif preset == 'VTX':
        st.append(_stage((REPLACE, [(PRIMARY, OP_COLOR)]), (REPLACE, [(PRIMARY, A_ALPHA)])))
    elif preset == 'COLOR':
        st.append(_stage((REPLACE, [(CONST, OP_COLOR)]), (REPLACE, [(CONST, A_ALPHA)]), color, 1))

    if getattr(mat, "nengine_shaded", True):
        # Light: the last result times the scene lighting (ambient + lights).
        st.append(_stage((MODULATE, [(PREV, OP_COLOR), (LIGHT, OP_COLOR)]), (REPLACE, [(PREV, A_ALPHA)])))
    return st


# --------------------------------------------------------------------------- #
# Copy a recipe into the Advanced fields (to start hand-editing from it)
# --------------------------------------------------------------------------- #

def copy_to_advanced(mat):
    from . import material as M
    src_name = {v: k for k, v in M.TEV_STAGE_SRC_MAP.items()}
    op_rgb = {v: k for k, v in M.GPU_TEVOP_RGB_MAP.items()}
    op_a = {v: k for k, v in M.GPU_TEVOP_A_MAP.items()}
    func = {v: k for k, v in M.GPU_COMBINEFUNC_MAP.items()}

    stages = stages_for(mat)[:M.NUMB_TEV_STAGES]
    M.SUPPRESS_SYNC = True  # the old node graph may not exist: don't rebuild it per field
    try:
        mat.nengine_tevStages = max(1, len(stages))
        for i, s in enumerate(stages):
            for k, letter in enumerate("abc"):
                setattr(mat, f"nengine_tev_{letter}_{i}", src_name.get(s[k], 'PRIMARY_COLOR'))
                setattr(mat, f"nengine_tev_{letter}_{i}_a", src_name.get(s[3 + k], 'PRIMARY_COLOR'))
                setattr(mat, f"nengine_tev_{letter}_{i}_operation", op_rgb.get(s[6 + k], 'GPU_TEVOP_RGB_SRC_COLOR'))
                setattr(mat, f"nengine_tev_{letter}_{i}_a_operation", op_a.get(s[9 + k], 'GPU_TEVOP_A_SRC_ALPHA'))
            setattr(mat, f"nengine_tev_func_{i}", func.get(s[12], 'GPU_REPLACE'))
            setattr(mat, f"nengine_tev_func_{i}_a", func.get(s[13], 'GPU_REPLACE'))
            setattr(mat, f"nengine_tev_scale_{i}", 'SCALE_1')
            setattr(mat, f"nengine_tev_scale_{i}_a", 'SCALE_1')
            setattr(mat, f"nengine_tev_{i}_save_buffer", bool(s[16]))
            setattr(mat, f"nengine_ovr_constant_{i}", bool(s[17]))
            setattr(mat, f"nengine_tev_color_{i}", tuple(c / 255.0 for c in s[18:22]))
        mat.nengine_preset = 'ADVANCED'
    finally:
        M.SUPPRESS_SYNC = False


# --------------------------------------------------------------------------- #
# Preview nodes
# --------------------------------------------------------------------------- #

_PREFIX = "NPV_"


def _clear_preview(nodes):
    for n in [n for n in nodes if n.name.startswith(_PREFIX)]:
        nodes.remove(n)


def _output_node(nodes):
    for n in nodes:
        if n.type == 'OUTPUT_MATERIAL' and n.is_active_output:
            return n
    for n in nodes:
        if n.type == 'OUTPUT_MATERIAL':
            return n
    out = nodes.new('ShaderNodeOutputMaterial')
    out.name = _PREFIX + "Output"
    out.location = (600, 600)
    return out


def _new(nodes, kind, name, x, y):
    n = nodes.new(kind)
    n.name = _PREFIX + name
    n.label = name
    n.location = (x, y)
    return n


def _mix(nodes, links, name, mode, a, b, x, y, fac=None):
    m = _new(nodes, 'ShaderNodeMix', name, x, y)
    m.data_type = 'RGBA'
    m.blend_type = mode
    if fac is None:
        m.inputs[0].default_value = 1.0
    else:
        links.new(fac, m.inputs[0])
    links.new(a, m.inputs[6])
    links.new(b, m.inputs[7])
    return m.outputs[2]


def _math(nodes, links, name, op, a, b, x, y):
    m = _new(nodes, 'ShaderNodeMath', name, x, y)
    m.operation = op
    links.new(a, m.inputs[0])
    links.new(b, m.inputs[1])
    return m.outputs[0]


def _image(nodes, links, mat, slot, x, y):
    img = getattr(mat, f"nengine_tex{slot}", None)
    t = _new(nodes, 'ShaderNodeTexImage', f"Tex{slot}", x, y)
    t.image = img
    t.interpolation = 'Closest' if getattr(mat, f"nengine_blend_{slot}", '1') == '0' else 'Linear'
    rep = getattr(mat, f"nengine_repeat_x_{slot}", '0')
    t.extension = {'0': 'REPEAT', '1': 'MIRROR', '2': 'EXTEND'}.get(rep, 'REPEAT')
    return t


def build_preview(mat):
    """Rebuilds the recipe's preview nodes and connects them to the output."""
    if not mat or not is_simple(mat):
        return
    if not mat.use_nodes:
        mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    _clear_preview(nodes)

    preset = mat.nengine_preset
    x0, y0 = -600, 900
    white = _new(nodes, 'ShaderNodeRGB', "White", x0 - 300, y0 - 600)
    white.outputs[0].default_value = (1, 1, 1, 1)
    one = _new(nodes, 'ShaderNodeValue', "One", x0 - 300, y0 - 700)
    one.outputs[0].default_value = 1.0

    vtx = _new(nodes, 'ShaderNodeVertexColor', "VertexColor", x0 - 300, y0 - 300)
    col = _new(nodes, 'ShaderNodeRGB', "Color", x0 - 300, y0 - 450)
    col.outputs[0].default_value = tuple(mat.nengine_main_color)

    t0 = _image(nodes, links, mat, 0, x0 - 300, y0) if texture_slots_used(mat) >= 1 else None
    t1 = _image(nodes, links, mat, 1, x0 - 300, y0 - 150) if texture_slots_used(mat) >= 2 else None
    c0 = t0.outputs['Color'] if t0 else white.outputs[0]
    a0 = t0.outputs['Alpha'] if t0 else one.outputs[0]
    c1 = t1.outputs['Color'] if t1 else white.outputs[0]
    vc, va = vtx.outputs['Color'], vtx.outputs['Alpha']
    cc = col.outputs[0]
    ca_node = _new(nodes, 'ShaderNodeValue', "ColorAlpha", x0 - 300, y0 - 520)
    ca_node.outputs[0].default_value = mat.nengine_main_color[3]
    ca = ca_node.outputs[0]

    x = x0
    if preset == 'TEX':
        rgb, alpha = c0, a0
    elif preset == 'TEX_VTX':
        rgb = _mix(nodes, links, "Tex×Vtx", 'MULTIPLY', c0, vc, x, y0)
        alpha = _math(nodes, links, "Alpha", 'MULTIPLY', a0, va, x, y0 - 200)
    elif preset == 'TEX_COLOR':
        rgb = _mix(nodes, links, "Tex×Color", 'MULTIPLY', c0, cc, x, y0)
        alpha = _math(nodes, links, "Alpha", 'MULTIPLY', a0, ca, x, y0 - 200)
    elif preset == 'TEX_VTX_COLOR':
        m = _mix(nodes, links, "Tex×Vtx", 'MULTIPLY', c0, vc, x, y0)
        rgb = _mix(nodes, links, "×Color", 'MULTIPLY', m, cc, x + 200, y0)
        alpha = _math(nodes, links, "Alpha", 'MULTIPLY', _math(nodes, links, "AlphaVtx", 'MULTIPLY', a0, va, x, y0 - 200), ca, x + 200, y0 - 200)
    elif preset == 'TWO_TEX':
        m = _mix(nodes, links, "Blend", 'MIX', c0, c1, x, y0, fac=va)
        rgb = _mix(nodes, links, "×Vtx", 'MULTIPLY', m, vc, x + 200, y0)
        alpha = a0
    elif preset == 'TEX_ADD':
        m = _mix(nodes, links, "Tex×Vtx", 'MULTIPLY', c0, vc, x, y0)
        rgb = _mix(nodes, links, "+Tex1", 'ADD', m, c1, x + 200, y0)
        alpha = _math(nodes, links, "Alpha", 'MULTIPLY', a0, va, x, y0 - 200)
    elif preset == 'VTX':
        rgb, alpha = vc, va
    else:  # COLOR
        rgb, alpha = cc, ca

    bsdf = _new(nodes, 'ShaderNodeBsdfPrincipled', "Shader", x + 450, y0)
    bsdf.inputs['Roughness'].default_value = 1.0
    if 'Specular IOR Level' in bsdf.inputs:
        bsdf.inputs['Specular IOR Level'].default_value = 0.0
    if getattr(mat, "nengine_shaded", True):
        links.new(rgb, bsdf.inputs['Base Color'])
    else:
        # Unlit: the color is emitted as it is.
        bsdf.inputs['Base Color'].default_value = (0, 0, 0, 1)
        links.new(rgb, bsdf.inputs['Emission Color'])
        bsdf.inputs['Emission Strength'].default_value = 1.0
    if getattr(mat, "nengine_alpha", '0') != '0':
        links.new(alpha, bsdf.inputs['Alpha'])

    out = _output_node(nodes)
    links.new(bsdf.outputs['BSDF'], out.inputs['Surface'])

    if hasattr(mat, "surface_render_method"):
        mat.surface_render_method = 'BLENDED' if getattr(mat, "nengine_alpha", '0') == '1' else 'DITHERED'


def restore_advanced_preview(mat):
    """Back to the TEV node graph. A material made from a recipe has none yet:
    build it, so Advanced shows the stages instead of an unlinked (black) surface."""
    if not mat:
        return
    from . import material as M
    if not has_advanced_graph(mat):
        mat.use_nodes = True
        M.build_advanced_graph(mat)
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    _clear_preview(nodes)
    old = nodes.get("NengineOut")
    out = nodes.get("NengineOutput") or _output_node(nodes)
    if old and out:
        links.new(old.outputs['BSDF'], out.inputs['Surface'])
    sync_advanced_graph(mat)


def sync_advanced_graph(mat):
    """Puts the material's fields (textures, colors, TEV stages) into the graph."""
    from . import material as M
    nodes = mat.node_tree.nodes
    M.sync_nengine_material(mat)
    for name, color in (("NenginePrimaryColor", mat.nengine_main_color),
                        ("NengineSecondaryColor", mat.nengine_sub_color)):
        node = nodes.get(name)
        if node:
            node.color_ramp.elements[0].color = color
    M.sync_tev_data(mat)


def has_advanced_graph(mat):
    return bool(mat and mat.use_nodes and mat.node_tree.nodes.get("NengineOut"))


def on_preset_changed(self, context):
    if is_simple(self):
        build_preview(self)
    else:
        restore_advanced_preview(self)


def refresh(self, context):
    """Update callback for the fields a recipe uses."""
    if is_simple(self):
        build_preview(self)


# --------------------------------------------------------------------------- #
# Operators
# --------------------------------------------------------------------------- #

class NENGINE_OT_add_simple_material(bpy.types.Operator):
    bl_idname = "nengine.add_simple_material"
    bl_label = "New nEngine Material"
    bl_description = "New material with a recipe (pick textures, the TEV stages are made at export)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        obj = context.active_object
        if not obj or obj.type != 'MESH':
            self.report({'WARNING'}, "Select a mesh object first")
            return {'CANCELLED'}
        mat = bpy.data.materials.new(name="Mat_Nengine")
        mat["registered"] = True
        mat.use_nodes = True
        mat.node_tree.nodes.clear()
        mat.nengine_preset = 'TEX_VTX'  # builds the preview
        obj.data.materials.append(mat)
        obj.active_material_index = len(obj.data.materials) - 1
        return {'FINISHED'}


class NENGINE_OT_make_nengine(bpy.types.Operator):
    bl_idname = "nengine.make_nengine_material"
    bl_label = "Use as nEngine Material"
    bl_description = "Turn this material into a NEngine material with a recipe (its Blender image texture becomes Texture 0)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        mat = context.material
        if not mat:
            return {'CANCELLED'}
        img = None
        if mat.use_nodes:
            for n in mat.node_tree.nodes:
                if n.type == 'TEX_IMAGE' and n.image:
                    img = n.image
                    break
        mat["registered"] = True
        if img:
            mat.nengine_tex0 = img
        mat.nengine_preset = 'TEX_VTX' if img else 'VTX'
        return {'FINISHED'}


class NENGINE_OT_copy_to_advanced(bpy.types.Operator):
    bl_idname = "nengine.preset_to_advanced"
    bl_label = "Copy Recipe to Advanced"
    bl_description = "Switch to Advanced with this recipe's TEV stages filled in, to hand-edit them"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        mat = context.material
        if not mat or not is_simple(mat):
            return {'CANCELLED'}
        copy_to_advanced(mat)
        if not has_advanced_graph(mat):
            self.report({'INFO'}, "Advanced: no node preview for this material (export is exact)")
        return {'FINISHED'}


class NENGINE_OT_build_advanced_preview(bpy.types.Operator):
    bl_idname = "nengine.build_advanced_preview"
    bl_label = "Build Node Preview"
    bl_description = "Make the TEV node graph for this Advanced material, so the viewport shows its stages (replaces its nodes)"
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        mat = context.material
        if not mat or is_simple(mat):
            return {'CANCELLED'}
        restore_advanced_preview(mat)
        return {'FINISHED'}


classes = (NENGINE_OT_add_simple_material, NENGINE_OT_make_nengine, NENGINE_OT_copy_to_advanced,
           NENGINE_OT_build_advanced_preview)


def register():
    bpy.types.Material.nengine_preset = bpy.props.EnumProperty(
        name="Recipe", items=PRESET_ITEMS, default='ADVANCED', update=on_preset_changed,
        description="How the textures and colors are combined")
    for cls in classes:
        bpy.utils.register_class(cls)


def unregister():
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
    del bpy.types.Material.nengine_preset
