import bpy
import os

# 1. The operator that writes the file to the chosen path
class NENGINE_OT_make_object(bpy.types.Operator):
    bl_idname = "nengine.make_object"
    bl_label = "Make New Object"

    def execute(self, context):
        object_name = context.scene.nengine_object_name
        export_path = context.scene.nengine_export_path
        export_scene_path = context.scene.nengine_scene_export_path
        export_animtion_path = context.scene.nengine_anim_export_path
        scene_name = context.scene.nengine_scene_name
        
        if not object_name:
            self.report({'WARNING'}, "Please type a name!")
            return {'CANCELLED'}
            
        if not export_path:
            self.report({'WARNING'}, "Please pick an export path!")
            return {'CANCELLED'}

        abs_path = bpy.path.abspath(export_path)
        if not os.path.exists(abs_path):
            os.makedirs(abs_path)

        file_path_c = os.path.join(abs_path, f"{object_name}.c")
        file_path_h = os.path.join(abs_path, f"{object_name}.h")
        
        with open(file_path_c, "w") as f:
            f.write(f"#include \"{object_name}.h\"")

        with open(file_path_h, "w") as f:
            f.write(f"#ifndef {object_name.upper()}_H\n")
            f.write(f"#define {object_name.upper()}_H\n\n")
            f.write(f"#endif")

        self.report({'INFO'}, f"Saved: {file_path_c}")
        self.report({'INFO'}, f"Saved: {file_path_h}")
        return {'FINISHED'}

# 2. Object panel
class WII_PT_ObjectPanel(bpy.types.Panel):
    bl_label = "Object"
    bl_idname = "NENGINE_PT_object_panel"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Nengine"

    def draw(self, context):
        layout = self.layout
        scene = context.scene
        
        layout.label(text="Object Handling:")
        layout.prop(scene, "nengine_object_name", text="Name")
        layout.prop(scene, "nengine_export_path", text="Folder")
        layout.prop(scene, "nengine_object_empty", text="Object Empty Target")
        layout.operator("nengine.export_object", text="Make New Object")

# 3. Export panel
class WII_PT_ExportPanel(bpy.types.Panel):
    bl_label = "DL"
    bl_idname = "NENGINE_PT_export_panel"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Nengine"

    def draw(self, context):
        layout = self.layout
        scene = context.scene
        
        layout.label(text="Models:")
        layout.prop(scene, "nengine_object_name", text="Name")
        layout.prop(scene, "nengine_export_path", text="Folder")


class WII_PT_ExportAnimPanel(bpy.types.Panel):
    bl_label = "Animation"
    bl_idname = "NENGINE_PT_export_anim_panel"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Nengine"

    def draw(self, context):
        layout = self.layout
        scene = context.scene
        
        layout.label(text="Animations:")
        layout.prop(scene, "nengine_object_name", text="Name")
        layout.prop(scene, "nengine_anim_export_path", text="Folder")
        layout.operator("nengine.export_anim", text="Export Anim")

class WII_PT_ScenePanel(bpy.types.Panel):
    bl_label = "Scene"
    bl_idname = "NENGINE_PT_export_scene_panel"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Nengine"

    def draw(self, context):
        layout = self.layout
        scene = context.scene
        
        layout.label(text="Scene Data:")
        layout.prop(scene, "nengine_scene_name", text="Scene Name")
        layout.prop(scene, "nengine_export_path", text="Project")
        
        layout.prop(scene, "nengine_scene_empty", text="Target Empty")
        
        layout.operator("nengine.export_scene", text="Export Scene")

# 4. Settings panel
class WII_PT_SettingsPanel(bpy.types.Panel):
    bl_label = "Settings"
    bl_idname = "NENGINE_PT_settings_panel"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Nengine"
    bl_options = {'DEFAULT_CLOSED'}

    def draw(self, context):
        layout = self.layout
        layout.label(text="More settings later.")

        

classes = (
    NENGINE_OT_make_object,
    WII_PT_SettingsPanel,
    # WII_PT_ObjectPanel: replaced by "Object Contents" (overview.py)
#WII_PT_ExportPanel,
    WII_PT_ExportAnimPanel,
    WII_PT_ScenePanel,
)

def register():
    for cls in classes:
        bpy.utils.register_class(cls)
        
    bpy.types.Scene.nengine_object_name = bpy.props.StringProperty(
        name="Object Name",
        description="Name of the object",
        default="my_object"
    )
    
    bpy.types.Scene.nengine_export_path = bpy.props.StringProperty(
        name="Project",
        description="The game project folder (with tables/ and assets/). Scenes go to "
                    "assets/scenes/<name>/, objects to assets/objects/<name>/, and both are "
                    "added to their table in tables/",
        default="//",
        subtype='DIR_PATH'
    )

    bpy.types.Scene.nengine_anim_export_path = bpy.props.StringProperty(
        name="Animation Export Path",
        description="Choose the folder to export animations",
        default="//",
        subtype='DIR_PATH'
    )


    bpy.types.Scene.nengine_scene_export_path = bpy.props.StringProperty(
        name="Scene Export Path",
        description="Choose the Scene path",
        default="//",
        subtype='DIR_PATH'
    )
    bpy.types.Scene.nengine_scene_name = bpy.props.StringProperty(
        name="Scene Name",
        description="Name of the Scene",
        default="New_Scene"
    )

    bpy.types.Scene.nengine_scene_empty = bpy.props.PointerProperty(
        type=bpy.types.Object,
        name="Target Empty",
        poll=lambda self, obj: obj.type == 'EMPTY' and obj.emptyType == 'SCENE'
        )
    bpy.types.Scene.nengine_object_empty = bpy.props.PointerProperty(
        type=bpy.types.Object,
        name="Target Empty Object",
        poll=lambda self, obj: obj.type == 'EMPTY' and obj.emptyType == 'OBJECT'
        )

def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)
        
    del bpy.types.Scene.nengine_object_name
    del bpy.types.Scene.nengine_export_path
    del bpy.types.Scene.nengine_scene_export_path
    del bpy.types.Scene.nengine_scene_empty
    del bpy.types.Scene.nengine_scene_name