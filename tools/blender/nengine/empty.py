import bpy
import os



EMPTY_TYPES = [
    ('NONE', "None", "None"),
    ('SCENE', "Scene", "Scene"),
    ('ROOM', "Room", "Room"),
    ('ROOM_HEADER', "Room Header", "Room Header"),
    ('ACTOR', "Actor", "Actor"),
    ('ENTRANCE', "Entrance", "Entrance"),
    ('OBJECT', "Object", "Object"),
]



ACTOR_TYPE = [
    ('CUSTOM', "Custom", "Custom"),
    ('PLAYER', "Player", "Player"),
    ('BOX', "Chest", "chest"),
    ('DROP', "Drop", "fraa standing item"),
]

class RoomObjectNameItem(bpy.types.PropertyGroup):
    name: bpy.props.StringProperty(name="Object Name")

    # 2. Operator: add a field
class ROOM_OT_add_name(bpy.types.Operator):
    bl_idname = "room.add_name"
    bl_label = "Add Object"
    
    def execute(self, context):
        obj = context.active_object
        if len(obj.room_object_names) < 255:
            obj.room_object_names.add()
            obj.room_object_index = len(obj.room_object_names) - 1
        return {'FINISHED'}

# 3. Operator: delete the selected field
class ROOM_OT_remove_name(bpy.types.Operator):
    bl_idname = "room.remove_name"
    bl_label = "Remove Object"
    
    def execute(self, context):
        obj = context.active_object
        idx = obj.room_object_index
        if len(obj.room_object_names) > 0:
            obj.room_object_names.remove(idx)
            obj.room_object_index = max(0, idx - 1)
        return {'FINISHED'}


class NENGINE_PT_EmptyPanel(bpy.types.Panel):
    bl_label = "nEngine Empty"
    bl_idname = "EMPTY_PT_nengine"
    bl_space_type = 'PROPERTIES'
    bl_region_type = 'WINDOW'
    bl_context = "object"
    bl_order = -1  # above Blender's own panels

    @classmethod
    def poll(cls, context):
        obj = context.active_object
        return obj is not None and obj.type == 'EMPTY'

    def draw(self, context):
        layout = self.layout
        obj = context.active_object
        
        layout.prop(obj, "emptyType", text="Type")

        empty_type = getattr(obj, "emptyType")

        if empty_type == "SCENE":
            layout.separator()
            layout.label(text="Scene Settings")

        if empty_type == "ROOM":
            layout.separator()
            layout.label(text="Room Settings")
            layout.prop(obj, "RoomNumber", text="Room Number")

        if empty_type == "ROOM_HEADER":
            layout.separator()
            layout.label(text=f"Room Objects ({len(obj.room_object_names)}/255)")

            # A row for the list and the plus/minus buttons
            row = layout.row()
            row.template_list(
                "UI_UL_list", "", 
                obj, "room_object_names", 
                obj, "room_object_index", 
                rows=5
            )

            # Plus and minus buttons next to the list
            col = row.column(align=True)
            col.operator("room.add_name", icon='ADD', text="")
            col.operator("room.remove_name", icon='REMOVE', text="")

            # The text field of the item selected in the list
            if obj.room_object_names and len(obj.room_object_names) > 0:
                item = obj.room_object_names[obj.room_object_index]
                layout.prop(item, "name", text="Name")

        if empty_type == "ACTOR":
            layout.separator()
            layout.label(text="Actor Data")
            layout.prop(obj, "actorType", text="Actor ID")
            actor_type = getattr(obj, "actorType")
            if actor_type == "CUSTOM":
                layout.prop(obj, "customActorId", text="custom actor id")

            layout.prop(obj, "actorParam0", text="Param 0")
            layout.prop(obj, "actorParam1", text="Param 1")

            layout.prop(obj, "customRotData", text="Use custom rotational params")

            if getattr(obj, "customRotData") == True:
                layout.label(text="Custom Rotation Params")
                layout.prop(obj, "actorRot0", text="Rot 0")
                layout.prop(obj, "actorRot1", text="Rot 1")
                layout.prop(obj, "actorRot2", text="Rot 2")

        if empty_type == "ENTRANCE":
            layout.separator()
            layout.label(text="Entrance Data")
            layout.prop(obj, "actorParam0", text="Param 0")
            layout.prop(obj, "actorParam1", text="Param 1")
            layout.prop(obj, "actorParam2", text="Param 2")

        

classes = (
    NENGINE_PT_EmptyPanel,
    RoomObjectNameItem,
    ROOM_OT_add_name,
    ROOM_OT_remove_name,
)


def register():
    for cls in classes:
        bpy.utils.register_class(cls)

    # 1. Registered on Object (it is used on Empty objects) 
    # 2. 'SCENE' as the default, since it is in EMPTY_TYPES
    bpy.types.Object.emptyType = bpy.props.EnumProperty(
        name="Type", items=EMPTY_TYPES, default='NONE')
    bpy.types.Object.actorType = bpy.props.EnumProperty(
        name="Actor", items=ACTOR_TYPE, default='PLAYER')
    bpy.types.Object.actorParam0 = bpy.props.StringProperty(name="Param0", default="0x00000000")
    bpy.types.Object.actorParam1 = bpy.props.StringProperty(name="Param1", default="0x00000000")

    bpy.types.Object.actorRot0 = bpy.props.StringProperty(name="Rot0", default="0x0000")
    bpy.types.Object.actorRot1 = bpy.props.StringProperty(name="Rot1", default="0x0000")
    bpy.types.Object.actorRot2 = bpy.props.StringProperty(name="Rot2", default="0x0000")

    bpy.types.Object.customActorId = bpy.props.StringProperty(name="Custom Actor Id", default="0x0000")

    bpy.types.Object.customRotData = bpy.props.BoolProperty(name="useCustomRot", default=False)

    bpy.types.Object.RoomNumber = bpy.props.IntProperty(name="RoomNumber", default=0)
    bpy.types.Object.room_object_names = bpy.props.CollectionProperty(type=RoomObjectNameItem)
    bpy.types.Object.room_object_index = bpy.props.IntProperty()

def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)

    # Clean up Object on unregister
    del bpy.types.Object.emptyType
    del bpy.types.Object.RoomNumber
    del bpy.types.Object.actorType
    del bpy.types.Object.actorParam0
    del bpy.types.Object.actorParam1
    del bpy.types.Object.actorRot0
    del bpy.types.Object.actorRot1
    del bpy.types.Object.actorRot2
    del bpy.types.Object.customActorId
    del bpy.types.Object.customRotData
    del bpy.types.Object.room_object_names
    del bpy.types.Object.room_object_index