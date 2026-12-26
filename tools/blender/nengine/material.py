import bpy
import os
from . import presets

SUPPRESS_SYNC = False  # set while presets.copy_to_advanced fills the fields

CC_INPUTS = [
    ('TEX0', "Tex0", "Texture 0"),
    ('TEX1', "Tex1", "Texture 1"),
    ('TEX2', "Tex2", "Texture 2"),
    ('TEX0a', "Tex 0 alpha", "Texture 0 alpha"),
    ('TEX1a', "Tex 1 alpha", "Texture 1 alpha"),
    ('TEX2a', "Tex 2 alpha", "Texture 2 alpha"),
    ('CLR0', "Color0", "Color 0"),
    ('CLR1', "Color1", "Color 1"),
    ('CLR0a', "Color 0 alpha", "Color 0 alpha"),
    ('CLR1a', "Color 1 alpha", "Color 1 alpha"),
    ('PREV_RESULT', "prev combiner result", "prev combiner result"),
    ('VTXa', "vertex alpha", "vertex alpha"),
    ('0', "0", "Null / Svart"),
    ('1', "1", "One / One")
]

CC_MAP = {
    '0': 0,
    'ZERO': 0,

    'TEX0': 1,
    'TEX1': 2,
    'TEX2': 3,

    'CLR0': 4,
    'PRIMITIVE': 4,

    'CLR1': 5,
    'ENV': 5,

    '1': 6,
    'ONE': 6,

    'TEX0a' : 7,
    'TEX1a' : 8,
    'TEX2a' : 9,
    'VTXa' : 10,

    'CLR0a': 11,
    'CLR1a': 12,
}

CULL_INPUTS = [
    ('0', "Back", "Cull Back"),
    ('1', "Front", "Cull Front"),
    ('2', "None", "Cull None"),
    ('4', "All", "Cull All"),
]

ALPHA_INPUTS = [
    ('0', "Opague", "Opague"),
    ('1', "Transparent", "Transparent"),
    ('2', "Cutout", "Cutout"),
]

TXD_BLEND_MODE = [
    ('0', "Nearest", "Nearest"),
    ('1', "Linear", "Linear"),
]

TXD_REPEAT_MODE = [
    ('0', "Repeat", "Repeat"),
    ('1', "Mirror", "Mirror"),
    ('2', "Clamp", "Clamp"),
]

COL_SURFACE_MATERIAL = [
    ('0', "Dirt", "Dirt"),
    ('1', "Grass", "Grass"),
    ('2', "Concrete", "Concrete"),
    ('3', "Wood", "Wood"),
]

TEV_STAGE_SRC = [
    ('PRIMARY_COLOR',   "Primary Color",   "GPU_PRIMARY_COLOR"),
    ('FRAG_PRIMARY',    "Fragment Primary", "GPU_FRAGMENT_PRIMARY_COLOR"),
    ('FRAG_SECONDARY',  "Fragment Secondary", "GPU_FRAGMENT_SECONDARY_COLOR"),

    ('TEX0',            "Tex0",             "GPU_TEXTURE0"),
    ('TEX1',            "Tex1",             "GPU_TEXTURE1"),
    ('TEX2',            "Tex2",             "GPU_TEXTURE2"),
    ('TEX3',            "Tex3",             "GPU_TEXTURE3"),

    ('PREVIOUS_BUFFER', "Previous Buffer",  "GPU_PREVIOUS_BUFFER"),
    ('CONSTANT',        "Constant",         "GPU_CONSTANT"),
    ('PREVIOUS',        "Previous",         "GPU_PREVIOUS"),
]

TEV_STAGE_SRC_MAP = {
    'PRIMARY_COLOR':   0x00,
    'FRAG_PRIMARY':    0x01,
    'FRAG_SECONDARY':  0x02,

    'TEX0':             0x03,
    'TEX1':             0x04,
    'TEX2':             0x05,
    'TEX3':             0x06,

    'PREVIOUS_BUFFER':  0x0D,
    'CONSTANT':         0x0E,
    'PREVIOUS':         0x0F,
}

TEV_SCALE = [
    ('SCALE_1', 'scale 1', 'SCALE_1'),
    ('SCALE_2', 'scale 2', 'SCALE_2'),
    ('SCALE_4', 'scale 4', 'SCALE_4'),
]

TEV_SCALE_MAP = {
    'SCALE_1': 0,
    'SCALE_2': 1,
    'SCALE_4': 2,
}

#typedef enum
#{
#	GPU_TEVOP_RGB_SRC_COLOR           = 0x00, ///< Source color.
#	GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR = 0x01, ///< Source color - 1.
#	GPU_TEVOP_RGB_SRC_ALPHA           = 0x02, ///< Source alpha.
#	GPU_TEVOP_RGB_ONE_MINUS_SRC_ALPHA = 0x03, ///< Source alpha - 1.
#	GPU_TEVOP_RGB_SRC_R               = 0x04, ///< Source red.
#	GPU_TEVOP_RGB_ONE_MINUS_SRC_R     = 0x05, ///< Source red - 1.
#	GPU_TEVOP_RGB_0x06                = 0x06, ///< Unknown.
#	GPU_TEVOP_RGB_0x07                = 0x07, ///< Unknown.
#	GPU_TEVOP_RGB_SRC_G               = 0x08, ///< Source green.
#	GPU_TEVOP_RGB_ONE_MINUS_SRC_G     = 0x09, ///< Source green - 1.
#	GPU_TEVOP_RGB_0x0A                = 0x0A, ///< Unknown.
#	GPU_TEVOP_RGB_0x0B                = 0x0B, ///< Unknown.
#	GPU_TEVOP_RGB_SRC_B               = 0x0C, ///< Source blue.
#	GPU_TEVOP_RGB_ONE_MINUS_SRC_B     = 0x0D, ///< Source blue - 1.
#	GPU_TEVOP_RGB_0x0E                = 0x0E, ///< Unknown.
#	GPU_TEVOP_RGB_0x0F                = 0x0F, ///< Unknown.
#} GPU_TEVOP_RGB;


GPU_TEVOP_RGB = [
    ('GPU_TEVOP_RGB_SRC_COLOR', 'Source color', 'GPU_TEVOP_RGB_SRC_COLOR'),
    ('GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR', 'Source color - 1', 'GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR'),
    ('GPU_TEVOP_RGB_SRC_ALPHA', 'Source Alpha', 'GPU_TEVOP_RGB_SRC_ALPHA'),
    ('GPU_TEVOP_RGB_ONE_MINUS_SRC_ALPHA', 'Source Alpha - 1', 'GPU_TEVOP_RGB_ONE_MINUS_SRC_ALPHA'),
    ('GPU_TEVOP_RGB_SRC_R', 'Source red', 'GPU_TEVOP_RGB_SRC_R'),
    ('GPU_TEVOP_RGB_ONE_MINUS_SRC_R', 'Source red - 1', 'GPU_TEVOP_RGB_ONE_MINUS_SRC_R'),
    ('GPU_TEVOP_RGB_0x06', 'Unknown 0x06', 'GPU_TEVOP_RGB_0x06'),
    ('GPU_TEVOP_RGB_0x07', 'Unknown 0x07', 'GPU_TEVOP_RGB_0x07'),
    ('GPU_TEVOP_RGB_SRC_G', 'Source green', 'GPU_TEVOP_RGB_SRC_G'),
    ('GPU_TEVOP_RGB_ONE_MINUS_SRC_G', 'Source green - 1', 'GPU_TEVOP_RGB_ONE_MINUS_SRC_G'),
    ('GPU_TEVOP_RGB_0x0A', 'Unknown 0x0A', 'GPU_TEVOP_RGB_0x0A'),
    ('GPU_TEVOP_RGB_0x0B', 'Unknown 0x0B', 'GPU_TEVOP_RGB_0x0B'),
    ('GPU_TEVOP_RGB_SRC_B', 'Source blue', 'GPU_TEVOP_RGB_SRC_B'),
    ('GPU_TEVOP_RGB_ONE_MINUS_SRC_B', 'Source blue - 1', 'GPU_TEVOP_RGB_ONE_MINUS_SRC_B'),
    ('GPU_TEVOP_RGB_0x0E', 'Unknown 0x0E', 'GPU_TEVOP_RGB_0x0E'),
    ('GPU_TEVOP_RGB_0x0F', 'Unknown 0x0F', 'GPU_TEVOP_RGB_0x0F'),
]

#typedef enum
#{
#	GPU_TEVOP_A_SRC_ALPHA           = 0x00, ///< Source alpha.
#	GPU_TEVOP_A_ONE_MINUS_SRC_ALPHA = 0x01, ///< Source alpha - 1.
#	GPU_TEVOP_A_SRC_R               = 0x02, ///< Source red.
#	GPU_TEVOP_A_ONE_MINUS_SRC_R     = 0x03, ///< Source red - 1.
#	GPU_TEVOP_A_SRC_G               = 0x04, ///< Source green.
#	GPU_TEVOP_A_ONE_MINUS_SRC_G     = 0x05, ///< Source green - 1.
#	GPU_TEVOP_A_SRC_B               = 0x06, ///< Source blue.
#	GPU_TEVOP_A_ONE_MINUS_SRC_B     = 0x07, ///< Source blue - 1.
#} GPU_TEVOP_A;

GPU_TEVOP_A = [
    ('GPU_TEVOP_A_SRC_ALPHA', 'Source alpha', 'GPU_TEVOP_A_SRC_ALPHA'),
    ('GPU_TEVOP_A_ONE_MINUS_SRC_ALPHA', 'Source alpha - 1', 'GPU_TEVOP_A_ONE_MINUS_SRC_ALPHA'),
    ('GPU_TEVOP_A_SRC_R', 'Source red', 'GPU_TEVOP_A_SRC_R'),
    ('GPU_TEVOP_A_ONE_MINUS_SRC_R', 'Source red - 1', 'GPU_TEVOP_A_ONE_MINUS_SRC_R'),
    ('GPU_TEVOP_A_SRC_G', 'Source green', 'GPU_TEVOP_A_SRC_G'),
    ('GPU_TEVOP_A_ONE_MINUS_SRC_G', 'Source green - 1', 'GPU_TEVOP_A_ONE_MINUS_SRC_G'),
    ('GPU_TEVOP_A_SRC_B', 'Source blue', 'GPU_TEVOP_A_SRC_B'),
    ('GPU_TEVOP_A_ONE_MINUS_SRC_B', 'Source blue - 1', 'GPU_TEVOP_A_ONE_MINUS_SRC_B'),
]

#typedef enum
#{
#	GPU_REPLACE      = 0x00, ///< Replace.
#	GPU_MODULATE     = 0x01, ///< Modulate.
#	GPU_ADD          = 0x02, ///< Add.
#	GPU_ADD_SIGNED   = 0x03, ///< Signed add.
#	GPU_INTERPOLATE  = 0x04, ///< Interpolate.
#	GPU_SUBTRACT     = 0x05, ///< Subtract.
#	GPU_DOT3_RGB     = 0x06, ///< Dot3. Scalar result is written to RGB only.
#	GPU_DOT3_RGBA    = 0x07, ///< Dot3. Scalar result is written to RGBA.
#	GPU_MULTIPLY_ADD = 0x08, ///< Multiply then add.
#	GPU_ADD_MULTIPLY = 0x09, ///< Add then multiply.
#} GPU_COMBINEFUNC;

GPU_COMBINEFUNC_MAP = {
    'GPU_REPLACE':   0,
    'GPU_MODULATE':    1,
    'GPU_ADD':  2,
    'GPU_ADD_SIGNED':  3,
    'GPU_INTERPOLATE':  4,
    'GPU_SUBTRACT':  5,
    'GPU_DOT3_RGB':  6,
    'GPU_DOT3_RGBA':  7,
    'GPU_MULTIPLY_ADD':  8,
    'GPU_ADD_MULTIPLY':  9,
}

GPU_COMBINEFUNC = [
    ('GPU_REPLACE', 'Replace', 'GPU_REPLACE'),
    ('GPU_MODULATE', 'Modulate', 'GPU_MODULATE'),
    ('GPU_ADD', 'Add', 'GPU_ADD'),
    ('GPU_ADD_SIGNED', 'Signed add', 'GPU_ADD_SIGNED'),
    ('GPU_INTERPOLATE', 'Interpolate', 'GPU_INTERPOLATE'),
    ('GPU_SUBTRACT', 'Subtract', 'GPU_SUBTRACT'),
    ('GPU_DOT3_RGB', 'Dot3. Scalar result is written to RGB only', 'GPU_DOT3_RGB'),
    ('GPU_DOT3_RGBA', 'Dot3. Scalar result is written to RGBA', 'GPU_DOT3_RGBA'),
    ('GPU_MULTIPLY_ADD', 'Multiply then add', 'GPU_MULTIPLY_ADD'),
    ('GPU_ADD_MULTIPLY', 'Add then multiply', 'GPU_ADD_MULTIPLY'),
]

GPU_TEVOP_RGB_MAP = {
    'GPU_TEVOP_RGB_SRC_COLOR': 0,
    'GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR': 1,
    'GPU_TEVOP_RGB_SRC_ALPHA': 2,
    'GPU_TEVOP_RGB_ONE_MINUS_SRC_ALPHA': 3,
    'GPU_TEVOP_RGB_SRC_R': 4,
    'GPU_TEVOP_RGB_ONE_MINUS_SRC_R': 5,
    'GPU_TEVOP_RGB_0x06': 6,
    'GPU_TEVOP_RGB_0x07':7,
    'GPU_TEVOP_RGB_SRC_G': 8,
    'GPU_TEVOP_RGB_ONE_MINUS_SRC_G':9,
    'GPU_TEVOP_RGB_0x0A': 10,
    'GPU_TEVOP_RGB_0x0B': 11,
    'GPU_TEVOP_RGB_SRC_B':12,
    'GPU_TEVOP_RGB_ONE_MINUS_SRC_B': 13,
    'GPU_TEVOP_RGB_0x0E': 14,
    'GPU_TEVOP_RGB_0x0F': 15,
}


GPU_TEVOP_A_MAP = {
    'GPU_TEVOP_A_SRC_ALPHA':            0,
    'GPU_TEVOP_A_ONE_MINUS_SRC_ALPHA':  1, 
    'GPU_TEVOP_A_SRC_R':                2, 
    'GPU_TEVOP_A_ONE_MINUS_SRC_R':      3, 
    'GPU_TEVOP_A_SRC_G':                4, 
    'GPU_TEVOP_A_ONE_MINUS_SRC_G':      5,
    'GPU_TEVOP_A_SRC_B':                6,
    'GPU_TEVOP_A_ONE_MINUS_SRC_B':      7,
}

NUMB_TEXTURE_SLOTS = 3
NUMB_TEV_STAGES = 6


def clear_all_inputs_for_node(mat, node_or_name):
    if not mat or not mat.use_nodes:
        return
    
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    
    if isinstance(node_or_name, str):
        target_node = nodes.get(node_or_name)
    else:
        target_node = node_or_name
        
    if not target_node:
        return
        
    for n in nodes:
        n.select = False
    target_node.select = True
    mat.node_tree.nodes.active = target_node

    for link in list(links):
        if link.to_node == target_node:
            links.remove(link)


def update_combiner_node_connection(self, context=None):
    # 'self' is either the material or a window_manager object, depending on the caller.
    # Use it if it is a material, else take it from the context.
    mat = self if isinstance(self, bpy.types.Material) else getattr(context, "material", None)
    if not mat or not mat.use_nodes:
        return

    nodes = mat.node_tree.nodes
    links = mat.node_tree.links

    node_map = {
        'TEX0': nodes.get("NengineTex0"),
        'TEX1': nodes.get("NengineTex1"),
        'TEX2': nodes.get("NengineTex2"),
        'CLR0': nodes.get("NengineClr0"),
        'CLR1': nodes.get("NengineClr1"),
        'VTX': nodes.get("NengineVtxCol"),
    }

    # Links the right socket for a choice (e.g. TEX0 vs TEX0a)
    def resolve_socket(prop_value, target_socket):
        if prop_value == '0':
            target_socket.default_value = (0.0, 0.0, 0.0)
            return
        elif prop_value == '1':
            target_socket.default_value = (1.0, 1.0, 1.0)
            return

        # An alpha variant or a special field?
        if prop_value == 'VTXa':
            vtx_node = nodes.get("NengineVtxCol")
            if vtx_node:
                out_sock = vtx_node.outputs.get('Alpha') or vtx_node.outputs[1]
                if out_sock:
                    links.new(out_sock, target_socket)
            return

        is_alpha = prop_value.endswith('a')
        base_key = prop_value[:-1] if is_alpha else prop_value

        if base_key in node_map:
            from_node = node_map[base_key]
            if from_node:
                # The Alpha output if 'a' is given, else Color
                if is_alpha:
                    out_sock = from_node.outputs.get('Alpha') or from_node.outputs[1]
                else:
                    out_sock = from_node.outputs.get('Color') or from_node.outputs[0]
                
                if out_sock:
                    links.new(out_sock, target_socket)

    # --- 1. RGB COMBINER ---
    nodeAmB = nodes.get("nodeAmB")
    nodeMulC = nodes.get("nodeCpD")
    nodeAddD = nodes.get("nodeABxCD")

    if nodeAmB and nodeMulC and nodeAddD:
        clear_all_inputs_for_node(mat, nodeAmB)
        clear_all_inputs_for_node(mat, nodeMulC)
        clear_all_inputs_for_node(mat, nodeAddD)

        rgb_mappings = [
            (getattr(mat, "nengine_cc_a", '0'), nodeAmB.inputs[0]),
            (getattr(mat, "nengine_cc_b", '0'), nodeAmB.inputs[1]),
            (getattr(mat, "nengine_cc_c", '1'), nodeMulC.inputs[1]),
            (getattr(mat, "nengine_cc_d", '0'), nodeAddD.inputs[1]),
        ]

        for prop_value, target_socket in rgb_mappings:
            resolve_socket(prop_value, target_socket)

        links.new(nodeAmB.outputs['Vector'], nodeMulC.inputs[0])
        links.new(nodeMulC.outputs['Vector'], nodeAddD.inputs[0])

    # --- 2. ALPHA COMBINER ---
    nodeAmBa = nodes.get("nodeAmB_alpha")
    nodeMulCa = nodes.get("nodeCpD_alpha")
    nodeAddDa = nodes.get("nodeABxCD_alpha")

    if nodeAmBa and nodeMulCa and nodeAddDa:
        clear_all_inputs_for_node(mat, nodeAmBa)
        clear_all_inputs_for_node(mat, nodeMulCa)
        clear_all_inputs_for_node(mat, nodeAddDa)

        alpha_mappings = [
            (getattr(mat, "nengine_cc_a_a", '0'), nodeAmBa.inputs[0]),
            (getattr(mat, "nengine_cc_b_a", '0'), nodeAmBa.inputs[1]),
            (getattr(mat, "nengine_cc_c_a", '1'), nodeMulCa.inputs[1]),
            (getattr(mat, "nengine_cc_d_a", '0'), nodeAddDa.inputs[1]),
        ]

        for prop_value, target_socket in alpha_mappings:
            resolve_socket(prop_value, target_socket)

        links.new(nodeAmBa.outputs['Vector'], nodeMulCa.inputs[0])
        links.new(nodeMulCa.outputs['Vector'], nodeAddDa.inputs[0])


def build_advanced_graph(mat):
    """The TEV node graph of an Advanced material (also used to give a recipe
    material a graph when it is switched to Advanced). Replaces all nodes."""
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()

    

    output_node = nodes.new(type='ShaderNodeOutputMaterial')
    output_node.name = "NengineOutput"
    output_node.location = (5200, 0)

    shader_node = nodes.new(type='ShaderNodeBsdfPrincipled')
    shader_node.name = "NengineOut"
    shader_node.location = (5000, 0)
    shader_node.inputs['Roughness'].default_value = 1.0
    shader_node.inputs[13].default_value = 0.0

    links.new(shader_node.outputs['BSDF'], output_node.inputs['Surface'])

    sep_nodes = []
    comb_nodes = []
    coord_nodes = []
    map_nodes = []

    clamp_nodes_x = []
    clamp_nodes_y = []

    pingpong_nodes_x = []
    pingpong_nodes_y = []

    tex_nodes = []


    for i in range(NUMB_TEXTURE_SLOTS):

        coord_node = nodes.new(type='ShaderNodeTexCoord')
        coord_node.name = f"nengine_coord_{i}"
        coord_node.location = (-1400, i * -100) # Plasser dem pent under hverandre
        coord_node.hide = True
        coord_nodes.append(coord_node)

        map_node = nodes.new(type='ShaderNodeMapping')
        map_node.name = f"nengine_map_{i}"
        map_node.location = (-1200, i * -100) # Plasser dem pent under hverandre
        map_node.hide = True
        map_nodes.append(map_node)

        clamp_node_x = nodes.new(type='ShaderNodeClamp')
        clamp_node_x.name = f"nengine_clamp_{i}_x"
        clamp_node_x.location = (-800, (i * -100) - 40) # Plasser dem pent under hverandre
        clamp_node_x.hide = True
        clamp_nodes_x.append(clamp_node_x)

        clamp_node_y = nodes.new(type='ShaderNodeClamp')
        clamp_node_y.name = f"nengine_clamp_{i}_y"
        clamp_node_y.location = (-800, (i * -100) + 40) # Plasser dem pent under hverandre
        clamp_node_y.hide = True
        clamp_nodes_y.append(clamp_node_y)

        pingpong_node_x = nodes.new(type='ShaderNodeMath')
        pingpong_node_x.name = f"nengine_pingpong_{i}_x"
        pingpong_node_x.location = (-600, (i * -100) - 40) # Plasser dem pent under hverandre
        pingpong_node_x.hide = True
        pingpong_node_x.operation = 'PINGPONG' 
        pingpong_node_x.inputs[1].default_value = 1.0
        pingpong_nodes_x.append(pingpong_node_x)

        pingpong_node_y = nodes.new(type='ShaderNodeMath')
        pingpong_node_y.name = f"nengine_pingpong_{i}_y"
        pingpong_node_y.location = (-600, (i * -100) + 40) # Plasser dem pent under hverandre
        pingpong_node_y.hide = True
        pingpong_node_y.operation = 'PINGPONG' 
        pingpong_node_y.inputs[1].default_value = 1.0
        pingpong_nodes_y.append(pingpong_node_y)




        sep_node = nodes.new(type='ShaderNodeSeparateXYZ')
        sep_node.name = f"NengineSepXYZ_{i}"
        sep_node.location = (-1000, i * -100) # Plasser dem pent under hverandre
        sep_node.hide = True
        sep_nodes.append(sep_node)

        comb_node = nodes.new(type='ShaderNodeCombineXYZ')
        comb_node.name = f"NengineCombXYZ_{i}"
        comb_node.location = (-400, i * -100) # Plasser dem pent under hverandre
        comb_node.hide = True
        comb_nodes.append(comb_node)

        links.new(coord_node.outputs['UV'], map_node.inputs['Vector'])
        links.new(map_node.outputs['Vector'], sep_node.inputs['Vector'])

        links.new(sep_node.outputs['X'], comb_node.inputs['X'])
        links.new(sep_node.outputs['Y'], comb_node.inputs['Y'])

        tex_node = nodes.new(type='ShaderNodeTexImage')
        tex_node.name = f"NengineTex{i}"
        tex_node.location = (-200, i * -100)  # Plasserer dem pent under hverandre
        tex_node.hide = True
        tex_nodes.append(tex_node)

        # The matching Combine node, by the loop's index
        comb_node = nodes.get(f"NengineCombXYZ_{i}")

        # Combine's Vector to the texture node's Vector
        if comb_node:
            links.new(comb_node.outputs['Vector'], tex_node.inputs['Vector'])


    tev_constants = []
    tev_outputs = []
    tev_outputs_alpha = []
    frame_nodes = []
    tev_scales = []
    tev_scales_alpha = []

    tev_operations = []
    tev_operationsA = []

    tev_ops_A = []
    tev_ops_B = []
    tev_ops_C = []

    tev_opsA_A = []
    tev_opsA_B = []
    tev_opsA_C = []

    

    SPACE = 500
        
    for i in range(NUMB_TEV_STAGES):
        # 1. A frame for this stage
        stage_frame = nodes.new(type='NodeFrame')
        stage_frame.label = f"TEV Stage {1 + i}"
        stage_frame.name = f"NengineTevFrame_{i}"
        # Lokasjon for selve framen i nodetreet
        frame_nodes.append(stage_frame)

        # 2. The nodes, parented to stage_frame
        tev_constant = nodes.new(type='ShaderNodeValToRGB')
        tev_constant.name = f"NengineTevConstant_{i}"
        tev_constant.parent = stage_frame
        tev_constant.location = (200, 100)
        tev_constant.hide = True
        tev_constant.inputs['Fac'].default_value = 0.0
        tev_constants.append(tev_constant)

        tev_operation = nodes.new(type='ShaderNodeGroup')
        tev_operation.name = f"NengineTevOperation_{i}"
        tev_operation.label = "MODULATE"
        tev_operation.hide = True
        tev_operation.parent = stage_frame
        tev_operation.location = (1000, +100)

        # Find or make the operation group
        tev_operation.node_tree = create_tev_function_group()
        tev_operations.append(tev_operation)



        tev_operationA = nodes.new(type='ShaderNodeGroup')
        tev_operationA.name = f"NengineTevOperation_{i}_a"
        tev_operationA.label = "MODULATE A"
        tev_operationA.hide = True
        tev_operationA.parent = stage_frame
        tev_operationA.location = (1000, - 50)

        # Find or make the operation group
        tev_operationA.node_tree = create_tev_function_group()
        tev_operationsA.append(tev_operationA)

        ##src RGB
        tev_op_A = nodes.new(type='ShaderNodeGroup')
        tev_op_A.name = f"NengineTevOp_A_{i}"
        tev_op_A.label = "Operation A"
        tev_op_A.hide = True
        tev_op_A.parent = stage_frame
        tev_op_A.location = (700, +150)
        tev_op_A.node_tree = Create_tev_src_op()
        tev_ops_A.append(tev_op_A)

        tev_op_B = nodes.new(type='ShaderNodeGroup')
        tev_op_B.name = f"NengineTevOp_B_{i}"
        tev_op_B.label = "Operation B"
        tev_op_B.hide = True
        tev_op_B.parent = stage_frame
        tev_op_B.location = (700, +100)
        tev_op_B.node_tree = Create_tev_src_op()
        tev_ops_B.append(tev_op_B)

        tev_op_C = nodes.new(type='ShaderNodeGroup')
        tev_op_C.name = f"NengineTevOp_C_{i}"
        tev_op_C.label = "Operation C"
        tev_op_C.hide = True
        tev_op_C.parent = stage_frame
        tev_op_C.location = (700, +50)
        tev_op_C.node_tree = Create_tev_src_op()
        tev_ops_C.append(tev_op_C)

        ##src ALPHA

        tev_opA_A = nodes.new(type='ShaderNodeGroup')
        tev_opA_A.name = f"NengineTevOp_A_{i}_a"
        tev_opA_A.label = "Operation A alpha"
        tev_opA_A.hide = True
        tev_opA_A.parent = stage_frame
        tev_opA_A.location = (700, 0)
        tev_opA_A.node_tree = Create_tev_src_opA()
        tev_opsA_A.append(tev_opA_A)

        tev_opA_B = nodes.new(type='ShaderNodeGroup')
        tev_opA_B.name = f"NengineTevOp_B_{i}_a"
        tev_opA_B.label = "Operation B alpha"
        tev_opA_B.hide = True
        tev_opA_B.parent = stage_frame
        tev_opA_B.location = (700, - 50)
        tev_opA_B.node_tree = Create_tev_src_opA()
        tev_opsA_B.append(tev_opA_B)

        tev_opA_C = nodes.new(type='ShaderNodeGroup')
        tev_opA_C.name = f"NengineTevOp_C_{i}_a"
        tev_opA_C.label = "Operation C alpha"
        tev_opA_C.hide = True
        tev_opA_C.parent = stage_frame
        tev_opA_C.location = (700, - 100)
        tev_opA_C.node_tree = Create_tev_src_opA()
        tev_opsA_C.append(tev_opA_C)

        #routputs

        tev_scale = nodes.new(type='ShaderNodeVectorMath')
        tev_scale.name = f"NengineTevScale{i}"
        tev_scale.hide = True
        tev_scale.operation = 'MULTIPLY'
        tev_scale.parent = stage_frame
        tev_scale.location = (2000, 0)
        tev_scale.inputs[1].default_value[0] = 1
        tev_scale.inputs[1].default_value[1] = 1
        tev_scale.inputs[1].default_value[2] = 1
        tev_scales.append(tev_scale)


        tev_scale_alpha = nodes.new(type='ShaderNodeVectorMath')
        tev_scale_alpha.name = f"NengineTevScale{i}_a"
        tev_scale_alpha.hide = True
        tev_scale_alpha.operation = 'MULTIPLY'
        tev_scale_alpha.parent = stage_frame
        tev_scale_alpha.location = (2000, -240)
        tev_scale_alpha.inputs[1].default_value[0] = 1
        tev_scale_alpha.inputs[1].default_value[1] = 1
        tev_scale_alpha.inputs[1].default_value[2] = 1
        tev_scales_alpha.append(tev_scale_alpha)

        stage_frame.location = (500, 1000 - SPACE * i)

    for i in range(NUMB_TEV_STAGES):


        links.new(tex_nodes[0].outputs[0], tev_ops_A[i].inputs["RGB"])
        links.new(tex_nodes[0].outputs[0], tev_ops_B[i].inputs["RGB"])
        links.new(tex_nodes[0].outputs[0], tev_ops_C[i].inputs["RGB"])

        links.new(tex_nodes[0].outputs[1], tev_ops_A[i].inputs["Alpha"])
        links.new(tex_nodes[0].outputs[1], tev_ops_B[i].inputs["Alpha"])
        links.new(tex_nodes[0].outputs[1], tev_ops_C[i].inputs["Alpha"])

        links.new(tex_nodes[0].outputs[0], tev_opsA_A[i].inputs['RGB'])
        links.new(tex_nodes[0].outputs[0], tev_opsA_B[i].inputs['RGB'])
        links.new(tex_nodes[0].outputs[0], tev_opsA_C[i].inputs['RGB'])

        links.new(tex_nodes[0].outputs[1], tev_opsA_A[i].inputs['Alpha'])
        links.new(tex_nodes[0].outputs[1], tev_opsA_B[i].inputs['Alpha'])
        links.new(tex_nodes[0].outputs[1], tev_opsA_C[i].inputs['Alpha'])

        #to rgb function
        links.new(tev_ops_A[i].outputs[0], tev_operations[i].inputs["A"])
        links.new(tev_ops_B[i].outputs[0], tev_operations[i].inputs["B"])
        links.new(tev_ops_C[i].outputs[0], tev_operations[i].inputs["C"])
        #to alpha funtion
        links.new(tev_opsA_A[i].outputs[0], tev_operationsA[i].inputs["A"])
        links.new(tev_opsA_B[i].outputs[0], tev_operationsA[i].inputs["B"])
        links.new(tev_opsA_C[i].outputs[0], tev_operationsA[i].inputs["C"])


        links.new(tev_operations[i].outputs["Result"], tev_scales[i].inputs[0])
        links.new(tev_operationsA[i].outputs[0], tev_scales_alpha[i].inputs[0])

    links.new(tev_scales[0].outputs[0], shader_node.inputs['Base Color'])
    links.new(tev_scales_alpha[0].outputs[0], shader_node.inputs['Alpha'])


    


    vtx_node = nodes.new(type='ShaderNodeVertexColor')
    vtx_node.name = "NengineVtxCol"
    vtx_node.location = (-200, 120)
    vtx_node.layer_name = "Attribute"
    vtx_node.hide = True

    clr0_node = nodes.new(type='ShaderNodeValToRGB')
    clr0_node.name = "NenginePrimaryColor"
    clr0_node.location = (-200, 200)
    clr0_node.hide = True
    clr0_node.inputs['Fac'].default_value = 0.0  # Fac
    
    clr1_node = nodes.new(type='ShaderNodeValToRGB')
    clr1_node.name = "NengineSecondaryColor"
    clr1_node.location = (-200, 160)
    clr1_node.hide = True
    clr1_node.inputs['Fac'].default_value = 0.0  # Fac

    for node in (clr0_node, clr1_node):
        ramp = node.color_ramp
        ramp.elements[0].color = (1.0, 1.0, 1.0, 1.0)
        ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)


class NENGINE_OT_add_material(bpy.types.Operator):
    bl_idname = "nengine.add_material"
    bl_label = "New nEngine Material"
    bl_description = "Makes a new nengine material with a matte shader and adds it to the selected object"

    def execute(self, context):
        obj = context.active_object

        if not obj or obj.type != 'MESH':
            self.report({'WARNING'}, "Select a Mesh Object First!")
            return{'CANCELLED'}

        mat = bpy.data.materials.new(name="Mat_Nengine")

        mat["registered"] = True

        self.report({'INFO'}, f"Made {mat.name} and added it to {obj.name}")


        build_advanced_graph(mat)

        obj.data.materials.append(mat)
        obj.active_material_index = len(obj.data.materials) - 1
        self.report({'INFO'}, f"New material '{mat.name}' made with nodes!")
        return {'FINISHED'}


class NENGINE_OT_load_texture(bpy.types.Operator):
    bl_idname = "nengine.load_texture"
    bl_label = "Load from file"
    bl_options = {'REGISTER', 'UNDO'}

    filepath: bpy.props.StringProperty(subtype="FILE_PATH")
    slot_index: bpy.props.IntProperty()

    def execute(self, context):
        mat = context.material
        if not mat:
            return {'CANCELLED'}

        img = bpy.data.images.load(self.filepath, check_existing=True)
    
        setattr(mat, f"nengine_tex{self.slot_index}", img)

        sync_nengine_material(mat)
        return {'FINISHED'}

    def invoke(self, context, event):
        context.window_manager.fileselect_add(self)
        return {'RUNNING_MODAL'}


class NENGINE_PT_MaterialPanel(bpy.types.Panel):
    bl_label = "nEngine Material"
    bl_idname = "MATERIAL_PT_nengine"
    bl_space_type = 'PROPERTIES'
    bl_region_type = 'WINDOW'
    bl_context = "material"
    bl_order = -1  # above Blender's own panels

    def draw(self, context):
        layout = self.layout
        wm = context.window_manager
        mat = context.material

        row = layout.row(align=True)
        row.scale_y = 1.3
        row.operator("nengine.add_simple_material", text="New nEngine Material", icon='ADD')

        if not mat:
            layout.label(text="No material selected", icon='INFO')
            return
        if not mat.get("registered", False):
            box = layout.box()
            box.label(text="Not a NEngine material", icon='INFO')
            box.operator("nengine.make_nengine_material", icon='MATERIAL')
            return

        simple = presets.is_simple(mat)

        # --- Look: recipe, textures, color ---
        box = layout.box()
        box.prop(mat, "nengine_preset", text="Recipe")
        slots = presets.texture_slots_used(mat) if simple else NUMB_TEXTURE_SLOTS
        for i in range(slots):
            r = box.row(align=True)
            r.prop(mat, f"nengine_tex{i}", text=f"Texture {i}")
            op = r.operator("nengine.load_texture", text="", icon='FILE_FOLDER')
            op.slot_index = i
            img = getattr(mat, f"nengine_tex{i}", None)
            if img and img.size[0] and img.size[1]:
                w, h = img.size[0], img.size[1]
                pow2 = (w & (w - 1)) == 0 and (h & (h - 1)) == 0
                note = f"{w} x {h}, {w * h * 4 // 1024} KB"
                if not pow2:
                    note += "  - not a power of two!"
                elif w > 1024 or h > 1024:
                    note += "  - over 1024 (3DS/Wii max)!"
                box.label(text=note, icon='ERROR' if (not pow2 or w > 1024 or h > 1024) else 'IMAGE_DATA')
        if not simple or presets.uses_color(mat):
            box.prop(mat, "nengine_main_color", text="Color")
        if not simple:
            box.prop(mat, "nengine_sub_color", text="Color 1")
        r = box.row()
        r.prop(mat, "nengine_shaded", text="Lit")
        r.prop(mat, "nengine_alpha", text="")
        box.prop(mat, "nengine_cull", text="Culling")

        # --- Texture settings (foldable) ---
        tex_box = layout.box()
        icon = 'TRIA_DOWN' if wm.nengine_show_matprop else 'TRIA_RIGHT'
        tex_box.prop(wm, "nengine_show_matprop", text="Texture Settings", icon=icon, emboss=False)
        if wm.nengine_show_matprop:
            for i in range(slots):
                col = tex_box.column(align=True)
                col.label(text=f"Texture {i}")
                r = col.row(align=True)
                r.prop(mat, f"nengine_blend_{i}", text="")
                r.prop(mat, f"nengine_repeat_x_{i}", text="X")
                r.prop(mat, f"nengine_repeat_y_{i}", text="Y")
                r = col.row(align=True)
                r.prop(mat, f"nengine_scale_x_{i}", text="Scale X")
                r.prop(mat, f"nengine_scale_y_{i}", text="Y")
                r = col.row(align=True)
                r.prop(mat, f"nengine_tile_x_{i}", text="Tile X")
                r.prop(mat, f"nengine_tile_y_{i}", text="Y")
                r = col.row(align=True)
                r.prop(mat, f"nengine_scroll_x_{i}", text="Scroll X")
                r.prop(mat, f"nengine_scroll_y_{i}", text="Y")

        # --- Collision (foldable) ---
        col_box = layout.box()
        icon = 'TRIA_DOWN' if wm.nengine_show_collision else 'TRIA_RIGHT'
        col_box.prop(wm, "nengine_show_collision", text="Collision", icon=icon, emboss=False)
        if wm.nengine_show_collision:
            col_box.prop(mat, "nengine_ignore_collision", text="No Collision")
            col_box.prop(mat, "nengine_ignore_render", text="Collision Only (not drawn)")

        # --- Advanced (foldable) ---
        cc_box = layout.box()
        icon = 'TRIA_DOWN' if wm.nengine_show_cc else 'TRIA_RIGHT'
        cc_box.prop(wm, "nengine_show_cc", text="Advanced", icon=icon, emboss=False)
        if wm.nengine_show_cc:
            if simple:
                cc_box.label(text="The recipe makes the TEV stages at export.", icon='INFO')
                cc_box.label(text="Fine-tune per platform in the editor's Material Editor.")
                cc_box.operator("nengine.preset_to_advanced", icon='NODETREE')
            else:
                if not presets.has_advanced_graph(mat):
                    cc_box.label(text="No node preview: Blender shows it black (export is exact).", icon='INFO')
                    cc_box.operator("nengine.build_advanced_preview", icon='NODETREE')
                draw_advanced_combiner(cc_box, mat)


def draw_advanced_combiner(cc_box, mat):
    """The old TEV stage editor (Advanced recipe)."""
    row = cc_box.row(align=True)
    row.prop(mat, "nengine_tevStages", text="Total Stages")
    # Operators that change nengine_tevStages could go here, 
    # or the number is typed into the field above.

    num_stages = getattr(mat, 'nengine_tevStages', 1)
    
    if num_stages > 0:
        # --- 2. Which stage is shown now ---
        # (the material's IntProperty 'nengine_active_tev_stage')
        active_stage = getattr(mat, 'nengine_active_tev_stage', 0)
        
        # Keep it in range when stages are deleted
        if active_stage >= num_stages:
            active_stage = num_stages - 1
            setattr(mat, 'nengine_active_tev_stage', active_stage)

        cc_box.prop(mat, "nengine_active_tev_stage", text="Active Stage")
        
        cc_box.separator()



        # --- 3. Only the ACTIVE stage's settings ---
        stage_box = cc_box.box()
        stage_box.label(text=f"--- TEV Stage {active_stage} ---")
        stage_box.prop(
            mat,
            f"nengine_tev_color_{active_stage}",
            text="Constant"
        )
        stage_box.prop(mat, f"nengine_ovr_constant_{active_stage}", text="let game override color")
        stage_box.separator()
        columns = stage_box.row()

        rgb_col = columns.column()
        rgb_col.label(text="RGB")
        
        # By the active index:
        rgb_col.prop(mat, f"nengine_tev_a_{active_stage}", text="A Src")
        rgb_col.prop(mat, f"nengine_tev_b_{active_stage}", text="B Src")
        rgb_col.prop(mat, f"nengine_tev_c_{active_stage}", text="C Src")
        rgb_col.separator()
        rgb_col.prop(mat, f"nengine_tev_a_{active_stage}_operation", text="A Op")
        rgb_col.prop(mat, f"nengine_tev_b_{active_stage}_operation", text="B Op")
        rgb_col.prop(mat, f"nengine_tev_c_{active_stage}_operation", text="B Op")
        rgb_col.separator()
        rgb_col.prop(mat, f"nengine_tev_func_{active_stage}", text="Function")
        rgb_col.separator()
        rgb_col.prop(mat, f"nengine_tev_scale_{active_stage}", text="Scale")

        alpha_col = columns.column()
        alpha_col.label(text="Alpha")
        alpha_col.prop(mat, f"nengine_tev_a_{active_stage}_a", text="A Src alpha")
        alpha_col.prop(mat, f"nengine_tev_b_{active_stage}_a", text="B Src alpha")
        alpha_col.prop(mat, f"nengine_tev_c_{active_stage}_a", text="C Src alpha")
        alpha_col.separator()
        alpha_col.prop(mat, f"nengine_tev_a_{active_stage}_a_operation", text="A Op alpha")
        alpha_col.prop(mat, f"nengine_tev_b_{active_stage}_a_operation", text="B Op alpha")
        alpha_col.prop(mat, f"nengine_tev_c_{active_stage}_a_operation", text="C Op alpha")
        alpha_col.separator()
        alpha_col.prop(mat, f"nengine_tev_func_{active_stage}_a", text="Function Alpha")
        alpha_col.separator()
        alpha_col.prop(mat, f"nengine_tev_scale_{active_stage}_a", text="Scale Alpha")

        stage_box.separator()
        stage_box.prop(mat, f"nengine_tev_{active_stage}_save_buffer")


def sync_nengine_material(mat):
    if not mat or not mat.use_nodes:
        return
    
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links

    for i in range(NUMB_TEXTURE_SLOTS):
        tex_node = nodes.get(f"NengineTex{i}")
        img = getattr(mat, f"nengine_tex{i}", None)
        if tex_node:
            tex_node.image = img

    vtx_node = nodes.get("NengineVtxCol")
    vtx_mix_node = nodes.get("NengineVtxMix")
    
    if vtx_node and vtx_mix_node:
        target_socket = vtx_mix_node.inputs[2]
        
        if mat.nengine_use_vtx_color:
            link_exists = any(link.to_socket == target_socket and link.from_node == vtx_node for link in links)
            if not link_exists:
                links.new(vtx_node.outputs['Color'], target_socket)
        else:
            for link in list(links):
                if link.to_socket == target_socket:
                    links.remove(link)



    for i in range(NUMB_TEV_STAGES):
        constant_node = nodes.get(f"NengineTevConstant_{i}")
        if constant_node:
            color_val = getattr(mat, f"nengine_tev_color_{i}", (1.0, 1.0, 1.0, 1.0))
            constant_node.color_ramp.elements[0].color = color_val




    diffuse_node = nodes.get("NengineDiffuse")
    if diffuse_node:
        diffuse_node.inputs['Color'].default_value = mat.nengine_main_color

    multiply_node = nodes.get("nodeMultiply")
    if multiply_node:
        multiply_node.inputs[1].default_value = (mat.nengine_multiplier, mat.nengine_multiplier, mat.nengine_multiplier)



    for slot in range(NUMB_TEXTURE_SLOTS):
        # The values of each slot
        tile_x = getattr(mat, f"nengine_tile_x_{slot}")
        tile_y = getattr(mat, f"nengine_tile_y_{slot}")
        scale_x = getattr(mat, f"nengine_scale_x_{slot}")
        scale_y = getattr(mat, f"nengine_scale_y_{slot}")

        # The mapping node's Location (tile)
        node_map = nodes.get(f"nengine_map_{slot}")
        if node_map:
            node_map.inputs['Location'].default_value[0] = tile_x
            node_map.inputs['Location'].default_value[1] = tile_y
            node_map.inputs['Scale'].default_value[0] = scale_x
            node_map.inputs['Scale'].default_value[1] = scale_y

        # Repeat modes for X and Y
        for axis, val_attr in [('X', f"nengine_repeat_x_{slot}"), ('Y', f"nengine_repeat_y_{slot}")]:
            value = getattr(mat, val_attr)
            axis_lower = axis.lower()

            sep = nodes.get(f"NengineSepXYZ_{slot}")
            comb = nodes.get(f"NengineCombXYZ_{slot}")

            if not sep or not comb:
                continue

            if value == "0":
                links.new(sep.outputs[axis], comb.inputs[axis])
            elif value == "1":
                ping = nodes.get(f"nengine_pingpong_{slot}_{axis_lower}")
                if ping:
                    links.new(sep.outputs[axis], ping.inputs['Value'])
                    links.new(ping.outputs['Value'], comb.inputs[axis])
            elif value == "2":
                clamp = nodes.get(f"nengine_clamp_{slot}_{axis_lower}")
                if clamp:
                    links.new(sep.outputs[axis], clamp.inputs['Value'])
                    links.new(clamp.outputs['Result'], comb.inputs[axis])

def Create_tev_src_opA():
    group = bpy.data.node_groups.new(
        "Nengine_TEV_SOURCE_Alpha",
        "ShaderNodeTree"
    )

    nodes = group.nodes
    links = group.links

    # ---------------------------------------------------------
    # Interface
    # ---------------------------------------------------------

    group.interface.new_socket(
        name="RGB",
        in_out='INPUT',
        socket_type='NodeSocketColor'
    )

    group.interface.new_socket(
        name="Alpha",
        in_out='INPUT',
        socket_type='NodeSocketFloat'
    )

    group.interface.new_socket(
        name="Mode",
        in_out='INPUT',
        socket_type='NodeSocketInt'
    )

    group.interface.new_socket(
        name="Alpha Out",
        in_out='OUTPUT',
        socket_type='NodeSocketFloat'
    )

    # ---------------------------------------------------------
    # Nodes
    # ---------------------------------------------------------

    input_node = nodes.new("NodeGroupInput")
    output_node = nodes.new("NodeGroupOutput")

    sep_color = nodes.new("ShaderNodeSeparateColor")

    links.new(
        input_node.outputs["RGB"],
        sep_color.inputs["Color"]
    )

    # ---------------------------------------------------------
    # Results for every TEV alpha operation
    # ---------------------------------------------------------

    src_alpha = input_node.outputs["Alpha"]

    src_r = sep_color.outputs["Red"]
    src_g = sep_color.outputs["Green"]
    src_b = sep_color.outputs["Blue"]

    # 1 - Alpha
    one_minus_alpha = nodes.new("ShaderNodeMath")
    one_minus_alpha.operation = 'SUBTRACT'
    one_minus_alpha.inputs[0].default_value = 1.0

    links.new(
        src_alpha,
        one_minus_alpha.inputs[1]
    )

    # 1 - R
    one_minus_r = nodes.new("ShaderNodeMath")
    one_minus_r.operation = 'SUBTRACT'
    one_minus_r.inputs[0].default_value = 1.0

    links.new(
        src_r,
        one_minus_r.inputs[1]
    )

    # 1 - G
    one_minus_g = nodes.new("ShaderNodeMath")
    one_minus_g.operation = 'SUBTRACT'
    one_minus_g.inputs[0].default_value = 1.0

    links.new(
        src_g,
        one_minus_g.inputs[1]
    )

    # 1 - B
    one_minus_b = nodes.new("ShaderNodeMath")
    one_minus_b.operation = 'SUBTRACT'
    one_minus_b.inputs[0].default_value = 1.0

    links.new(
        src_b,
        one_minus_b.inputs[1]
    )

    # ---------------------------------------------------------
    # Mode comparisons
    #
    # GPU enum:
    #
    # 0 = SRC_ALPHA
    # 1 = ONE_MINUS_SRC_ALPHA
    # 2 = SRC_R
    # 3 = ONE_MINUS_SRC_R
    # 4 = SRC_G
    # 5 = ONE_MINUS_SRC_G
    # 6 = SRC_B
    # 7 = ONE_MINUS_SRC_B
    # ---------------------------------------------------------

    comparisons = []

    for value in range(8):
        compare = nodes.new("ShaderNodeMath")
        compare.operation = 'COMPARE'

        compare.inputs[1].default_value = value
        compare.inputs[2].default_value = 0.0

        links.new(
            input_node.outputs["Mode"],
            compare.inputs[0]
        )

        comparisons.append(compare)

    # ---------------------------------------------------------
    # Select result
    # ---------------------------------------------------------

    # Start with SRC_ALPHA
    result = src_alpha

    values = [
        src_alpha,
        one_minus_alpha.outputs["Value"],
        src_r,
        one_minus_r.outputs["Value"],
        src_g,
        one_minus_g.outputs["Value"],
        src_b,
        one_minus_b.outputs["Value"],
    ]

    # Chain Mix nodes.
    #
    # Each comparison controls whether its value replaces
    # the current result.
    #

    for i in range(1, 8):

        mix = nodes.new("ShaderNodeMix")
        mix.data_type = 'FLOAT'
        mix.clamp_factor = True

        # Factor
        links.new(
            comparisons[i].outputs["Value"],
            mix.inputs[0]
        )

        # A = previous result
        links.new(
            result,
            mix.inputs[2]
        )

        # B = this operation's result
        links.new(
            values[i],
            mix.inputs[3]
        )

        result = mix.outputs[0]

    # ---------------------------------------------------------
    # Output
    # ---------------------------------------------------------

    links.new(
        result,
        output_node.inputs["Alpha Out"]
    )

    return group

def Create_tev_src_op():
    group = bpy.data.node_groups.new(
        "Nengine_TEV_SOURCE",
        "ShaderNodeTree"
    )

    nodes = group.nodes
    links = group.links

    # ---------------------------------------------------------
    # Interface
    # ---------------------------------------------------------

    group.interface.new_socket(
        name="RGB",
        in_out='INPUT',
        socket_type='NodeSocketColor'
    )

    group.interface.new_socket(
        name="Alpha",
        in_out='INPUT',
        socket_type='NodeSocketFloat'
    )

    group.interface.new_socket(
        name="Mode",
        in_out='INPUT',
        socket_type='NodeSocketInt'
    )

    group.interface.new_socket(
        name="Result",
        in_out='OUTPUT',
        socket_type='NodeSocketColor'
    )

    # ---------------------------------------------------------
    # Nodes
    # ---------------------------------------------------------

    input_node = nodes.new("NodeGroupInput")
    input_node.name = "Input"

    output_node = nodes.new("NodeGroupOutput")
    output_node.name = "Output"

    sep_color = nodes.new("ShaderNodeSeparateColor")

    links.new(
        input_node.outputs["RGB"],
        sep_color.inputs["Color"]
    )

    # ---------------------------------------------------------
    # Source values
    # ---------------------------------------------------------

    src_color = input_node.outputs["RGB"]
    src_alpha = input_node.outputs["Alpha"]

    src_r = sep_color.outputs["Red"]
    src_g = sep_color.outputs["Green"]
    src_b = sep_color.outputs["Blue"]

    # ---------------------------------------------------------
    # Helper: scalar -> RGB
    # ---------------------------------------------------------

    def scalar_to_rgb(input_socket):
        combine = nodes.new("ShaderNodeCombineColor")

        links.new(
            input_socket,
            combine.inputs["Red"]
        )

        links.new(
            input_socket,
            combine.inputs["Green"]
        )

        links.new(
            input_socket,
            combine.inputs["Blue"]
        )

        return combine.outputs["Color"]

    # ---------------------------------------------------------
    # RGB operations
    #
    # GPU enum:
    #
    # 0x00 = SRC_COLOR
    # 0x01 = ONE_MINUS_SRC_COLOR
    # 0x02 = SRC_ALPHA
    # 0x03 = ONE_MINUS_SRC_ALPHA
    # 0x04 = SRC_R
    # 0x05 = ONE_MINUS_SRC_R
    # 0x06 = UNKNOWN
    # 0x07 = UNKNOWN
    # 0x08 = SRC_G
    # 0x09 = ONE_MINUS_SRC_G
    # 0x0A = UNKNOWN
    # 0x0B = UNKNOWN
    # 0x0C = SRC_B
    # 0x0D = ONE_MINUS_SRC_B
    # 0x0E = UNKNOWN
    # 0x0F = UNKNOWN
    # ---------------------------------------------------------

    one_minus_color = nodes.new("ShaderNodeVectorMath")
    one_minus_color.operation = 'SUBTRACT'
    one_minus_color.inputs[0].default_value = (
        1.0, 1.0, 1.0
    )

    links.new(
        src_color,
        one_minus_color.inputs[1]
    )

    one_minus_alpha = nodes.new("ShaderNodeMath")
    one_minus_alpha.operation = 'SUBTRACT'
    one_minus_alpha.inputs[0].default_value = 1.0

    links.new(
        src_alpha,
        one_minus_alpha.inputs[1]
    )

    one_minus_r = nodes.new("ShaderNodeMath")
    one_minus_r.operation = 'SUBTRACT'
    one_minus_r.inputs[0].default_value = 1.0

    links.new(
        src_r,
        one_minus_r.inputs[1]
    )

    one_minus_g = nodes.new("ShaderNodeMath")
    one_minus_g.operation = 'SUBTRACT'
    one_minus_g.inputs[0].default_value = 1.0

    links.new(
        src_g,
        one_minus_g.inputs[1]
    )

    one_minus_b = nodes.new("ShaderNodeMath")
    one_minus_b.operation = 'SUBTRACT'
    one_minus_b.inputs[0].default_value = 1.0

    links.new(
        src_b,
        one_minus_b.inputs[1]
    )

    # ---------------------------------------------------------
    # Convert scalar operations to RGB
    # ---------------------------------------------------------

    src_alpha_rgb = scalar_to_rgb(src_alpha)
    one_minus_alpha_rgb = scalar_to_rgb(
        one_minus_alpha.outputs["Value"]
    )

    src_r_rgb = scalar_to_rgb(src_r)
    one_minus_r_rgb = scalar_to_rgb(
        one_minus_r.outputs["Value"]
    )

    src_g_rgb = scalar_to_rgb(src_g)
    one_minus_g_rgb = scalar_to_rgb(
        one_minus_g.outputs["Value"]
    )

    src_b_rgb = scalar_to_rgb(src_b)
    one_minus_b_rgb = scalar_to_rgb(
        one_minus_b.outputs["Value"]
    )

    # ---------------------------------------------------------
    # Results
    #
    # We provide all 16 enum slots.
    #
    # Unknown operations currently fall back to SRC_COLOR.
    # ---------------------------------------------------------

    values = [
        src_color,                  # 0x00 SRC_COLOR
        one_minus_color.outputs[0], # 0x01 ONE_MINUS_SRC_COLOR

        src_alpha_rgb,              # 0x02 SRC_ALPHA
        one_minus_alpha_rgb,        # 0x03 ONE_MINUS_SRC_ALPHA

        src_r_rgb,                  # 0x04 SRC_R
        one_minus_r_rgb,            # 0x05 ONE_MINUS_SRC_R

        src_color,                  # 0x06 UNKNOWN
        src_color,                  # 0x07 UNKNOWN

        src_g_rgb,                  # 0x08 SRC_G
        one_minus_g_rgb,            # 0x09 ONE_MINUS_SRC_G

        src_color,                  # 0x0A UNKNOWN
        src_color,                  # 0x0B UNKNOWN

        src_b_rgb,                  # 0x0C SRC_B
        one_minus_b_rgb,            # 0x0D ONE_MINUS_SRC_B

        src_color,                  # 0x0E UNKNOWN
        src_color,                  # 0x0F UNKNOWN
    ]

    # ---------------------------------------------------------
    # Mode comparisons
    # ---------------------------------------------------------

    comparisons = []

    for value in range(16):

        compare = nodes.new("ShaderNodeMath")
        compare.operation = 'COMPARE'

        compare.inputs[1].default_value = value
        compare.inputs[2].default_value = 0.0

        links.new(
            input_node.outputs["Mode"],
            compare.inputs[0]
        )

        comparisons.append(compare)

    # ---------------------------------------------------------
    # Select result
    # ---------------------------------------------------------

    # Start with SRC_COLOR
    result = values[0]

    for i in range(1, 16):

        mix = nodes.new("ShaderNodeMix")
        mix.data_type = 'RGBA'
        mix.clamp_factor = True

        # Mode match
        links.new(
            comparisons[i].outputs["Value"],
            mix.inputs[0]
        )

        # A = previous result
        links.new(
            result,
            mix.inputs[6]
        )

        # B = selected operation
        links.new(
            values[i],
            mix.inputs[7]
        )

        result = mix.outputs[2]

    # ---------------------------------------------------------
    # Output
    # ---------------------------------------------------------

    links.new(
        result,
        output_node.inputs["Result"]
    )

    return group

def create_tev_function_group():
    group = bpy.data.node_groups.new(
        "Nengine_TEV_FUNCTION",
        "ShaderNodeTree"
    )

    nodes = group.nodes
    links = group.links

    # -------------------------------------------------
    # Interface
    # -------------------------------------------------

    group.interface.new_socket(
        name="A",
        in_out='INPUT',
        socket_type='NodeSocketColor'
    )

    group.interface.new_socket(
        name="B",
        in_out='INPUT',
        socket_type='NodeSocketColor'
    )

    group.interface.new_socket(
        name="C",
        in_out='INPUT',
        socket_type='NodeSocketColor'
    )

    group.interface.new_socket(
        name="Mode",
        in_out='INPUT',
        socket_type='NodeSocketInt'
    )

    group.interface.new_socket(
        name="Result",
        in_out='OUTPUT',
        socket_type='NodeSocketColor'
    )

    input_node = nodes.new("NodeGroupInput")
    output_node = nodes.new("NodeGroupOutput")

    # -------------------------------------------------
    # Functions
    # -------------------------------------------------

    functions = []

    # 0 - GPU_REPLACE
    functions.append(
        input_node.outputs["A"]
    )

    # 1 - GPU_MODULATE
    modulate = nodes.new("ShaderNodeMixRGB")
    modulate.blend_type = 'MULTIPLY'
    modulate.inputs[0].default_value = 1.0

    links.new(input_node.outputs["A"], modulate.inputs[1])
    links.new(input_node.outputs["B"], modulate.inputs[2])

    functions.append(modulate.outputs["Color"])

    # 2 - GPU_ADD
    add = nodes.new("ShaderNodeMixRGB")
    add.blend_type = 'ADD'
    add.inputs[0].default_value = 1.0

    links.new(input_node.outputs["A"], add.inputs[1])
    links.new(input_node.outputs["B"], add.inputs[2])

    functions.append(add.outputs["Color"])

    # 3 - GPU_ADD_SIGNED
    add_node = nodes.new("ShaderNodeMixRGB")
    add_node.blend_type = 'ADD'
    add_node.inputs[0].default_value = 1.0
    
    links.new(input_node.outputs["A"], add_node.inputs[1])
    links.new(input_node.outputs["B"], add_node.inputs[2])
    
    subtract_node = nodes.new("ShaderNodeVectorMath")
    subtract_node.operation = 'SUBTRACT'
    subtract_node.inputs[1].default_value = (0.5, 0.5, 0.5)
    
    links.new(add_node.outputs["Color"], subtract_node.inputs[0])
    
    functions.append(subtract_node.outputs["Vector"])



    # 4 - GPU_INTERPOLATE
    interpolate = nodes.new("ShaderNodeMix")
    interpolate.data_type = 'RGBA'

    links.new(input_node.outputs["C"], interpolate.inputs[0])
    links.new(input_node.outputs["B"], interpolate.inputs[6])
    links.new(input_node.outputs["A"], interpolate.inputs[7])

    functions.append(interpolate.outputs[2])

    # 5 - GPU_SUBTRACT
    subtract = nodes.new("ShaderNodeVectorMath")
    subtract.operation = 'SUBTRACT'

    links.new(input_node.outputs["A"], subtract.inputs[0])
    links.new(input_node.outputs["B"], subtract.inputs[1])

    functions.append(subtract.outputs["Vector"])

    # 6 - GPU_DOT3_RGB
    dot3_rgb = nodes.new("ShaderNodeVectorMath")
    dot3_rgb.operation = 'DOT_PRODUCT'

    links.new(input_node.outputs["A"], dot3_rgb.inputs[0])
    links.new(input_node.outputs["B"], dot3_rgb.inputs[1])

    functions.append(dot3_rgb.outputs["Value"])

    # 7 - GPU_DOT3_RGBA
    dot3_rgba = nodes.new("ShaderNodeVectorMath")
    dot3_rgba.operation = 'DOT_PRODUCT'

    links.new(input_node.outputs["A"], dot3_rgba.inputs[0])
    links.new(input_node.outputs["B"], dot3_rgba.inputs[1])

    functions.append(dot3_rgba.outputs["Value"])

    # 8 - GPU_MULTIPLY_ADD
    multiply_add = nodes.new("ShaderNodeVectorMath")
    multiply_add.operation = 'MULTIPLY_ADD'

    links.new(input_node.outputs["A"], multiply_add.inputs[0])
    links.new(input_node.outputs["B"], multiply_add.inputs[1])
    links.new(input_node.outputs["C"], multiply_add.inputs[2])

    functions.append(multiply_add.outputs["Vector"])

    # 9 - GPU_ADD_MULTIPLY
    add = nodes.new("ShaderNodeVectorMath")
    add.operation = 'ADD'

    links.new(
        input_node.outputs["A"],
        add.inputs[0]
    )

    links.new(
        input_node.outputs["B"],
        add.inputs[1]
    )

    multiply = nodes.new("ShaderNodeVectorMath")
    multiply.operation = 'MULTIPLY'

    links.new(
        add.outputs["Vector"],
        multiply.inputs[0]
    )

    links.new(
        input_node.outputs["C"],
        multiply.inputs[1]
    )

    functions.append(multiply.outputs["Vector"])

    # -------------------------------------------------
    # Select based on Mode
    # -------------------------------------------------

    result = functions[0]

    for i in range(1, len(functions)):

        compare = nodes.new("ShaderNodeMath")
        compare.operation = 'COMPARE'
        compare.inputs[1].default_value = i
        compare.inputs[2].default_value = 0.0

        links.new(
            input_node.outputs["Mode"],
            compare.inputs[0]
        )

        mix = nodes.new("ShaderNodeMix")
        mix.data_type = 'RGBA'
        mix.clamp_factor = True

        links.new(compare.outputs["Value"], mix.inputs[0])
        links.new(result, mix.inputs[6])
        links.new(functions[i], mix.inputs[7])

        result = mix.outputs[2]

    links.new(
        result,
        output_node.inputs["Result"]
    )

    return group

    

def generic_update(self, context):
    if presets.is_simple(self):
        presets.build_preview(self)
        return
    sync_nengine_material(self)
    


def find_previous_buffer_stage(mat, stage_index):
    for j in range(stage_index - 1, -1, -1):
        if getattr(mat, f"nengine_tev_{j}_save_buffer", False):
            return j

    return None


def sync_tev_data(mat):
    print("SYNC TEV:", mat.name)
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links



    input_sources = {
        0x00: nodes.get("NengineVtxCol"),
        0x01: nodes.get("NenginePrimaryColor"),
        0x02: nodes.get("NengineSecondaryColor"),
        0x03: nodes.get("NengineTex0"),
        0x04: nodes.get("NengineTex1"),
        0x05: nodes.get("NengineTex2"),
        0x06: nodes.get("NengineTex3"),
        0x0D: nodes.get("NenginePreviousBuffer"),
        0x0E: nodes.get("NengineConstant"),
    }

    for i in range(NUMB_TEV_STAGES):

        func_val = GPU_COMBINEFUNC_MAP[getattr(mat, f"nengine_tev_func_{i}")]
        func_val_a = GPU_COMBINEFUNC_MAP[getattr(mat, f"nengine_tev_func_{i}_a")]

        constant_node = nodes.get(f"NengineTevConstant_{i}")
        input_sources[0x0E] = constant_node

        color_val = getattr(mat, f"nengine_tev_color_{i}", (1.0, 1.0, 1.0, 1.0))
        constant_node.color_ramp.elements[0].color = color_val
    

        funcNode = nodes.get(f"NengineTevOperation_{i}")
        funcNodea = nodes.get(f"NengineTevOperation_{i}_a")

        if funcNode: funcNode.inputs['Mode'].default_value = func_val
        if funcNodea: funcNodea.inputs['Mode'].default_value = func_val_a


        scale = 1
        scale_a = 1
        scale_val = getattr(mat, f"nengine_tev_scale_{i}")
        scale_val_alpha = getattr(mat, f"nengine_tev_scale_{i}_a")
        if scale_val == 'SCALE_2': scale = 2
        if scale_val == 'SCALE_4': scale = 4
        if scale_val_alpha == 'SCALE_2': scale_a = 2
        if scale_val_alpha == 'SCALE_4': scale_a = 4
            
        scale_node = nodes.get(f"NengineTevScale{i}")
        if scale_node:
            scale_node.inputs[1].default_value[0:3] = (scale, scale, scale)
            
        scale_node_a = nodes.get(f"NengineTevScale{i}_a")
        if scale_node_a:
            scale_node_a.inputs[1].default_value[0:3] = (scale_a, scale_a, scale_a)

        # Removes old links and makes new ones (no lag)
        def connect_slot(node, src_key):
            if not node:
                return

            if src_key == 0x0F and i > 0:
                # PREVIOUS
                rgb_src = nodes.get(f"NengineTevScale{i - 1}")
                alpha_src = nodes.get(f"NengineTevScale{i - 1}_a")

                if rgb_src and "RGB" in node.inputs:
                    for link in list(node.inputs["RGB"].links):
                        links.remove(link)
                    links.new(rgb_src.outputs[0], node.inputs["RGB"])

                if alpha_src and "Alpha" in node.inputs:
                    for link in list(node.inputs["Alpha"].links):
                        links.remove(link)
                    links.new(alpha_src.outputs[0], node.inputs["Alpha"])

            elif src_key == 0x0D:
                # PREVIOUS_BUFFER
                buffer_stage = find_previous_buffer_stage(mat, i)

                if buffer_stage is not None:
                    rgb_src = nodes.get(f"NengineTevScale{buffer_stage}")
                    alpha_src = nodes.get(f"NengineTevScale{buffer_stage}_a")

                    if rgb_src and "RGB" in node.inputs:
                        for link in list(node.inputs["RGB"].links):
                            links.remove(link)
                        links.new(rgb_src.outputs[0], node.inputs["RGB"])

                    if alpha_src and "Alpha" in node.inputs:
                        for link in list(node.inputs["Alpha"].links):
                            links.remove(link)
                        links.new(alpha_src.outputs[0], node.inputs["Alpha"])

            else:
                source = input_sources.get(src_key)

                if source:
                    if "RGB" in node.inputs and len(source.outputs) > 0:
                        for link in list(node.inputs["RGB"].links):
                            links.remove(link)
                        links.new(source.outputs[0], node.inputs["RGB"])

                    if "Alpha" in node.inputs:
                        out_idx = 1 if len(source.outputs) > 1 else 0

                        for link in list(node.inputs["Alpha"].links):
                            links.remove(link)
                        links.new(source.outputs[out_idx], node.inputs["Alpha"])

        # -------------------------------------------------
        # RGB sources (A, B, C)
        # -------------------------------------------------
        connect_slot(nodes.get(f"NengineTevOp_A_{i}"), TEV_STAGE_SRC_MAP[getattr(mat, f"nengine_tev_a_{i}")])
        connect_slot(nodes.get(f"NengineTevOp_B_{i}"), TEV_STAGE_SRC_MAP[getattr(mat, f"nengine_tev_b_{i}")])
        connect_slot(nodes.get(f"NengineTevOp_C_{i}"), TEV_STAGE_SRC_MAP[getattr(mat, f"nengine_tev_c_{i}")])

        # -------------------------------------------------
        # Alpha sources (Aa, Ba, Ca)
        # -------------------------------------------------
        connect_slot(nodes.get(f"NengineTevOp_A_{i}_a"), TEV_STAGE_SRC_MAP[getattr(mat, f"nengine_tev_a_{i}_a")])
        connect_slot(nodes.get(f"NengineTevOp_B_{i}_a"), TEV_STAGE_SRC_MAP[getattr(mat, f"nengine_tev_b_{i}_a")])
        connect_slot(nodes.get(f"NengineTevOp_C_{i}_a"), TEV_STAGE_SRC_MAP[getattr(mat, f"nengine_tev_c_{i}_a")])

    # --- FINAL LINKS (the old ones removed first) ---
    tevCount = getattr(mat, "nengine_tevStages", 1) - 1
    outFromNode = nodes.get(f"NengineTevScale{tevCount}")
    outFromNodeAlpha = nodes.get(f"NengineTevScale{tevCount}_a")
    outNode = nodes.get("NengineOut")

    if outNode:
        if outFromNode and "Base Color" in outNode.inputs:
            for link in list(outNode.inputs["Base Color"].links):
                links.remove(link)
            links.new(outFromNode.outputs[0], outNode.inputs["Base Color"])
            
        if outFromNodeAlpha and "Alpha" in outNode.inputs:
            for link in list(outNode.inputs["Alpha"].links):
                links.remove(link)
            links.new(outFromNodeAlpha.outputs[0], outNode.inputs["Alpha"])


    print(
        "SYNC:",
        mat.name,
        "nodes =", len(nodes),
        "links =", len(links)
    )


def update_tev_inputs(self, context):
    if SUPPRESS_SYNC or presets.is_simple(self) or not presets.has_advanced_graph(self):
        return
    sync_tev_data(self)


def update_active_tev_stage(self, context):
    # 'self' is the material here (the property is on Material)
    # How many stages there are
    num_stages = getattr(self, "nengine_tevStages", 1) 
    
    # Not above the stage count minus 1 (they start at 0)
    if self.nengine_active_tev_stage >= num_stages:
        self.nengine_active_tev_stage = max(0, num_stages - 1)
    elif self.nengine_active_tev_stage < 0:
        self.nengine_active_tev_stage = 0
        
    # The node or view update could be called here when needed
    # f.eks. oppdater_shader_noder(self)



def update_tev_operations(self, context):
    if SUPPRESS_SYNC or presets.is_simple(self) or not presets.has_advanced_graph(self):
        return
    mat = self
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links

    for i in range(NUMB_TEV_STAGES):
        valA = GPU_TEVOP_RGB_MAP[getattr(mat, f"nengine_tev_a_{i}_operation")]
        valB = GPU_TEVOP_RGB_MAP[getattr(mat, f"nengine_tev_b_{i}_operation")]
        valC = GPU_TEVOP_RGB_MAP[getattr(mat, f"nengine_tev_c_{i}_operation")]
        valA_alpha = GPU_TEVOP_A_MAP[getattr(mat, f"nengine_tev_a_{i}_a_operation")]
        valB_alpha = GPU_TEVOP_A_MAP[getattr(mat, f"nengine_tev_b_{i}_a_operation")]
        valC_alpha = GPU_TEVOP_A_MAP[getattr(mat, f"nengine_tev_c_{i}_a_operation")]

        nodeA = nodes.get(f"NengineTevOp_A_{i}")
        nodeB = nodes.get(f"NengineTevOp_B_{i}")
        nodeC = nodes.get(f"NengineTevOp_C_{i}")

        nodeA_alpha = nodes.get(f"NengineTevOp_A_{i}_a")
        nodeB_alpha = nodes.get(f"NengineTevOp_B_{i}_a")
        nodeC_alpha = nodes.get(f"NengineTevOp_C_{i}_a")

        nodeA.inputs['Mode'].default_value = valA
        nodeB.inputs['Mode'].default_value = valB
        nodeC.inputs['Mode'].default_value = valC

        nodeA_alpha.inputs['Mode'].default_value = valA_alpha
        nodeB_alpha.inputs['Mode'].default_value = valB_alpha
        nodeC_alpha.inputs['Mode'].default_value = valC_alpha

def sync_tev_colors(self, context):
    if presets.is_simple(self):
        presets.build_preview(self)
        return
    if SUPPRESS_SYNC:
        return

    mat = context.material
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links

    node_prim = nodes.get("NenginePrimaryColor")
    node_secondary = nodes.get("NengineSecondaryColor")


    if node_prim:
        node_prim.color_ramp.elements[0].color = mat.nengine_main_color
    if node_secondary:
        node_secondary.color_ramp.elements[0].color = mat.nengine_sub_color


def register():
    bpy.types.WindowManager.nengine_show_cc = bpy.props.BoolProperty(default=False)
    bpy.types.WindowManager.nengine_show_matprop = bpy.props.BoolProperty(default=False)
    bpy.types.WindowManager.nengine_show_collision = bpy.props.BoolProperty(default=False)

    bpy.types.Material.registered = bpy.props.BoolProperty(default=False)

    bpy.types.Material.nengine_tevStages = bpy.props.IntProperty(default=1, min=1, max=NUMB_TEV_STAGES, update=update_tev_inputs)
    bpy.types.Material.nengine_active_tev_stage = bpy.props.IntProperty(
    name="Active Stage",
    default=0,
    min=0,
    update=update_active_tev_stage,

)

    bpy.types.Material.nengine_cull = bpy.props.EnumProperty(name="Culling", items=CULL_INPUTS, default='0')
    bpy.types.Material.nengine_alpha = bpy.props.EnumProperty(name="Alpha", items=ALPHA_INPUTS, default='0', update=generic_update)

    for i in range(NUMB_TEV_STAGES):
        setattr(bpy.types.Material, f"nengine_tev_{i}_save_buffer", bpy.props.BoolProperty(
            name=f"Save To Buffer", default= False
        ))
        setattr(bpy.types.Material, f"nengine_tev_a_{i}", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=TEV_STAGE_SRC, default='TEX0', update=update_tev_inputs
        ))
        setattr(bpy.types.Material, f"nengine_tev_b_{i}", bpy.props.EnumProperty(
            name=f"Tev Stage B {i}", items=TEV_STAGE_SRC, default='TEX0', update=update_tev_inputs
        ))
        setattr(bpy.types.Material, f"nengine_tev_c_{i}", bpy.props.EnumProperty(
            name=f"Tev Stage C {i}", items=TEV_STAGE_SRC, default='TEX0', update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_tev_a_{i}_a", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=TEV_STAGE_SRC, default='TEX0', update=update_tev_inputs
        ))
        setattr(bpy.types.Material, f"nengine_tev_b_{i}_a", bpy.props.EnumProperty(
            name=f"Tev Stage B {i}", items=TEV_STAGE_SRC, default='TEX0', update=update_tev_inputs
        ))
        setattr(bpy.types.Material, f"nengine_tev_c_{i}_a", bpy.props.EnumProperty(
            name=f"Tev Stage C {i}", items=TEV_STAGE_SRC, default='TEX0', update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_tev_a_{i}_operation", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_TEVOP_RGB, default='GPU_TEVOP_RGB_SRC_COLOR', update=update_tev_operations
        ))
        setattr(bpy.types.Material, f"nengine_tev_b_{i}_operation", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_TEVOP_RGB, default='GPU_TEVOP_RGB_SRC_COLOR', update=update_tev_operations
        ))
        setattr(bpy.types.Material, f"nengine_tev_c_{i}_operation", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_TEVOP_RGB, default='GPU_TEVOP_RGB_SRC_COLOR', update=update_tev_operations
        ))

        setattr(bpy.types.Material, f"nengine_tev_a_{i}_a_operation", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_TEVOP_A, default='GPU_TEVOP_A_SRC_ALPHA', update=update_tev_operations
        ))
        setattr(bpy.types.Material, f"nengine_tev_b_{i}_a_operation", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_TEVOP_A, default='GPU_TEVOP_A_SRC_ALPHA', update=update_tev_operations
        ))
        setattr(bpy.types.Material, f"nengine_tev_c_{i}_a_operation", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_TEVOP_A, default='GPU_TEVOP_A_SRC_ALPHA', update=update_tev_operations
        ))

        setattr(bpy.types.Material, f"nengine_tev_func_{i}", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_COMBINEFUNC, default='GPU_REPLACE', update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_tev_func_{i}_a", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=GPU_COMBINEFUNC, default='GPU_REPLACE', update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_tev_scale_{i}", bpy.props.EnumProperty(
            name=f"Tev Stage A {i}", items=TEV_SCALE, default='SCALE_1', update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_tev_scale_{i}_a", bpy.props.EnumProperty(
            name=f"Tev Stage A {i} alpha", items=TEV_SCALE, default='SCALE_1', update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_tev_color_{i}", bpy.props.FloatVectorProperty(
            name=f"TEV Stage {i} Constant",
            subtype='COLOR',
            size=4,
            min=0.0,
            max=1.0,
            default=(1.0, 1.0, 1.0, 1.0),
            update=update_tev_inputs
        ))

        setattr(bpy.types.Material, f"nengine_ovr_constant_{i}", bpy.props.BoolProperty(
            name=f"Game Override Constant {i}", default=False,
        ))

    for i in range(NUMB_TEXTURE_SLOTS):
        setattr(bpy.types.Material, f"nengine_blend_{i}", bpy.props.EnumProperty(
            name=f"Blend Mode {i}", items=TXD_BLEND_MODE, default='1', update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_repeat_x_{i}", bpy.props.EnumProperty(
            name=f"Repeat X {i}", items=TXD_REPEAT_MODE, default='0', update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_repeat_y_{i}", bpy.props.EnumProperty(
            name=f"Repeat Y {i}", items=TXD_REPEAT_MODE, default='0', update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_scale_x_{i}", bpy.props.FloatProperty(
            name=f"Scale x {i}", default=1.0, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_scale_y_{i}", bpy.props.FloatProperty(
            name=f"Scale y {i}", default=1.0, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_tile_x_{i}", bpy.props.FloatProperty(
            name=f"Tile x {i}", default=0.0, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_tile_y_{i}", bpy.props.FloatProperty(
            name=f"Tile y {i}", default=0.0, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_scroll_x_{i}", bpy.props.FloatProperty(
            name=f"Scroll x {i}", default=0.0, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_scroll_y_{i}", bpy.props.FloatProperty(
            name=f"Scroll y {i}", default=0.0, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_tex{i}", bpy.props.PointerProperty(
            name=f"Tex{i}", type=bpy.types.Image, update=generic_update
        ))
        setattr(bpy.types.Material, f"nengine_show_tex{i}", bpy.props.BoolProperty(
            name=f"Vis Tex {i}", default=False
        ))

    bpy.types.Material.nengine_use_vtx_color = bpy.props.BoolProperty(
        name="Use Vertex Color", description="Use the vertex colours and alpha", default=True, update=generic_update
    )
    bpy.types.Material.nengine_shaded = bpy.props.BoolProperty(
        name="Shaded", description="Sets if the material should be affected by light", default=True, update=generic_update
    )

    
    bpy.utils.register_class(NENGINE_OT_add_material)
    bpy.utils.register_class(NENGINE_OT_load_texture)
    bpy.utils.register_class(NENGINE_PT_MaterialPanel)

    bpy.types.Material.nengine_main_color = bpy.props.FloatVectorProperty(
        name="Main Color", description="Main Color", default=(1.0, 1.0, 1.0, 1.0), size=4, subtype='COLOR', min=0.0, max=1.0, update=sync_tev_colors
    )
    bpy.types.Material.nengine_sub_color = bpy.props.FloatVectorProperty(
        name="Sub Color", description="Sub Color", default=(1.0, 1.0, 1.0, 1.0), size=4, subtype='COLOR', min=0.0, max=1.0, update=sync_tev_colors
    )
    bpy.types.Material.nengine_multiplier = bpy.props.FloatProperty(
        name="Multiplier", 
        description="Multipliserer fargen", 
        default=1.0, 
        min=0.0, 
        max=1.0, 
        update=generic_update
    )

    bpy.types.Material.nengine_ignore_collision = bpy.props.BoolProperty(name="Ignore Collision", default=False)
    bpy.types.Material.nengine_ignore_render = bpy.props.BoolProperty(name="Ignore Render", default=False)


def _drop(owner, name):
    """Removes a property registered on owner; one that was never added is skipped."""
    if hasattr(owner, name):
        delattr(owner, name)


def unregister():
    bpy.utils.unregister_class(NENGINE_OT_add_material)
    bpy.utils.unregister_class(NENGINE_OT_load_texture)
    bpy.utils.unregister_class(NENGINE_PT_MaterialPanel)
    _drop(bpy.types.WindowManager, "nengine_show_cc")
    _drop(bpy.types.WindowManager, "nengine_show_matprop")
    _drop(bpy.types.WindowManager, "nengine_show_collision")
    _drop(bpy.types.Material, "registered")
    _drop(bpy.types.Material, "nengine_active_tev_stage")
    _drop(bpy.types.Material, "nengine_tevStages")
    _drop(bpy.types.Material, "nengine_use_vtx_color")
    _drop(bpy.types.Material, "nengine_cc_a")
    _drop(bpy.types.Material, "nengine_cc_b")
    _drop(bpy.types.Material, "nengine_cc_c")
    _drop(bpy.types.Material, "nengine_cc_d")
    _drop(bpy.types.Material, "nengine_cc_a_a")
    _drop(bpy.types.Material, "nengine_cc_b_a")
    _drop(bpy.types.Material, "nengine_cc_c_a")
    _drop(bpy.types.Material, "nengine_cc_d_a")
    _drop(bpy.types.Material, "nengine_cull")
    _drop(bpy.types.Material, "nengine_alpha")
    _drop(bpy.types.Material, "nengine_main_color")
    _drop(bpy.types.Material, "nengine_sub_color")
    _drop(bpy.types.Material, "nengine_shaded")
    _drop(bpy.types.Material, "nengine_multiplier")
    _drop(bpy.types.Material, "nengine_ignore_collision")
    _drop(bpy.types.Material, "nengine_ignore_render")
    for i in range(NUMB_TEXTURE_SLOTS):
        _drop(bpy.types.Material, f"nengine_blend_{i}")
        _drop(bpy.types.Material, f"nengine_repeat_x_{i}")
        _drop(bpy.types.Material, f"nengine_repeat_y_{i}")
        _drop(bpy.types.Material, f"nengine_scale_x_{i}")
        _drop(bpy.types.Material, f"nengine_scale_y_{i}")
        _drop(bpy.types.Material, f"nengine_tile_x_{i}")
        _drop(bpy.types.Material, f"nengine_tile_y_{i}")
        _drop(bpy.types.Material, f"nengine_scroll_x_{i}")
        _drop(bpy.types.Material, f"nengine_scroll_y_{i}")
        _drop(bpy.types.Material, f"nengine_tex{i}")
        _drop(bpy.types.Material, f"nengine_show_tex{i}")
    for i in range(NUMB_TEV_STAGES):
        _drop(bpy.types.Material, f"nengine_ovr_constant_{i}")
        _drop(bpy.types.Material, f"nengine_tev_a_{i}")
        _drop(bpy.types.Material, f"nengine_tev_b_{i}")
        _drop(bpy.types.Material, f"nengine_tev_c_{i}")
        _drop(bpy.types.Material, f"nengine_tev_a_{i}_a")
        _drop(bpy.types.Material, f"nengine_tev_b_{i}_a")
        _drop(bpy.types.Material, f"nengine_tev_c_{i}_a")
        _drop(bpy.types.Material, f"nengine_tev_a_{i}_operation")
        _drop(bpy.types.Material, f"nengine_tev_b_{i}_operation")
        _drop(bpy.types.Material, f"nengine_tev_c_{i}_operation")
        _drop(bpy.types.Material, f"nengine_tev_a_{i}_a_operation")
        _drop(bpy.types.Material, f"nengine_tev_b_{i}_a_operation")
        _drop(bpy.types.Material, f"nengine_tev_c_{i}_a_operation")
        _drop(bpy.types.Material, f"nengine_tev_func_{i}")
        _drop(bpy.types.Material, f"nengine_tev_func_{i}_a")
        _drop(bpy.types.Material, f"nengine_tev_color_{i}")
        _drop(bpy.types.Material, f"nengine_tev_scale_{i}")
        _drop(bpy.types.Material, f"nengine_tev_scale_{i}_a")

if __name__ == "__main__":
    register()