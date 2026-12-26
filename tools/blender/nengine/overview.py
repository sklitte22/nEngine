"""
Object overview: what the .nobj will hold, before exporting.

    Object Empty "items"                  ->  items.nobj
      ├─ Empty "bomb"    (+ its meshes)   ->  bomb.nmb      (one model)
      ├─ Armature "hero" (+ skinned)      ->  hero.nmb      (skeleton + meshes)
      └─ Mesh "arrow"                     ->  arrow.nmb

Each child of the Object Empty becomes one model (.nmb) in the .nobj, and each
mesh object in it becomes one entry in the generated .h enum, which the game
code uses to draw that part. "Scan" builds the models exactly like the export
(without writing anything) and lists sizes and problems.
"""

import bpy
from . import object as nobject
from . import mesh_build
from . import presets
from . import dl

_cache = {"container": None, "assets": [], "warnings": []}

VERTEX_BYTES = 44


def _enum_name(obj):
    return obj.name.replace(" ", "_").replace(".", "_").replace("[", "_").replace("]", "_")


def _scan(container, apply_modifiers):
    assets_out = []
    global_warnings = []
    owner = {}  # mesh object -> asset that took it

    for child, skel, meshes in nobject.collect_assets(container):
        kind = "Skeleton" if skel else ("Group" if child.type == 'EMPTY' else child.type.title())
        info = {"name": child.name.replace(" ", "_").replace(".", "_"), "kind": kind,
                "bones": len(skel.data.bones) if skel else 0, "meshes": [], "warnings": [],
                "verts": 0, "tris": 0, "tex_bytes": 0}
        textures = {}

        if not meshes:
            info["warnings"].append("No meshes: this child is skipped")

        for obj in meshes:
            if obj in owner:
                info["warnings"].append(f"'{obj.name}' is also in '{owner[obj]}' (exported twice)")
            owner[obj] = child.name

            stats = {}
            subsets = mesh_build.build_mesh_subsets(obj, skel, apply_modifiers, optimize=False, stats=stats)
            verts = sum(len(s["vertices"]) for s in subsets)
            tris = sum(len(s["indices"]) // 3 for s in subsets)
            mats = []
            for s in subsets:
                m = s["material"]
                if m is None:
                    mats.append("(no material)")
                    info["warnings"].append(f"{obj.name}: a part has no material")
                    continue
                if not m.get("registered", False):
                    info["warnings"].append(f"{obj.name}: '{m.name}' is not a NEngine material")
                recipe = dict((p[0], p[1]) for p in presets.PRESETS).get(getattr(m, "nengine_preset", 'ADVANCED'), "?")
                mats.append(f"{m.name} ({recipe})")
                slots = presets.texture_slots_used(m) if presets.is_simple(m) else 3
                for i in range(slots):
                    img = getattr(m, f"nengine_tex{i}", None)
                    if img is None:
                        if presets.is_simple(m) and i < slots:
                            info["warnings"].append(f"'{m.name}': Texture {i} is empty")
                        continue
                    if not dl.image_ready(img):
                        info["warnings"].append(f"'{m.name}': image '{img.name}' has no pixels (missing file?)")
                        continue
                    w, h = img.size
                    textures[img.name] = w * h * 4
                    if (w & (w - 1)) or (h & (h - 1)):
                        info["warnings"].append(f"'{img.name}' is {w}x{h}: not a power of two")
                    if w > 1024 or h > 1024:
                        info["warnings"].append(f"'{img.name}' is {w}x{h}: over 1024")

            if any(abs(v - 1.0) > 1e-4 for v in obj.scale) or any(abs(v) > 1e-4 for v in obj.rotation_euler):
                info["warnings"].append(f"{obj.name}: rotation/scale not applied (the export uses the mesh as it is)")
            if not apply_modifiers and any(m.type != 'ARMATURE' for m in obj.modifiers):
                info["warnings"].append(f"{obj.name}: has modifiers that are not exported (turn on Apply Modifiers)")
            if stats.get("degenerate"):
                info["warnings"].append(f"{obj.name}: {stats['degenerate']} zero-area triangles dropped")
            if skel and verts and not any(g.name in skel.data.bones for g in obj.vertex_groups):
                info["warnings"].append(f"{obj.name}: no vertex group matches a bone (not skinned)")

            info["meshes"].append({"enum": _enum_name(obj), "verts": verts, "tris": tris, "parts": len(subsets),
                                   "materials": mats})
            info["verts"] += verts
            info["tris"] += tris

        info["tex_bytes"] = sum(textures.values())
        info["textures"] = len(textures)
        info["bytes"] = info["verts"] * VERTEX_BYTES + info["tris"] * 6 + info["tex_bytes"] + info["bones"] * 132
        assets_out.append(info)

    if not assets_out:
        global_warnings.append("The Object Empty has no children: put one Empty/Armature/Mesh per model under it")
    return assets_out, global_warnings


class NENGINE_OT_scan_object(bpy.types.Operator):
    bl_idname = "nengine.scan_object"
    bl_label = "Scan"
    bl_description = "Build the models like the export does (nothing is written) and list sizes and problems"

    def execute(self, context):
        sc = context.scene
        container = sc.nengine_object_empty
        if container is None:
            self.report({'WARNING'}, "Pick the Object Empty first")
            return {'CANCELLED'}
        try:
            assets, warnings = _scan(container, sc.nengine_apply_modifiers)
        except Exception as e:
            self.report({'ERROR'}, f"Scan failed: {e}")
            return {'CANCELLED'}
        _cache.update(container=container.name, assets=assets, warnings=warnings)
        return {'FINISHED'}


class NENGINE_OT_use_selected_empty(bpy.types.Operator):
    bl_idname = "nengine.use_selected_empty"
    bl_label = "Use Selected Empty"
    bl_description = "Use the selected Empty as the Object Empty (and its name as the object name if none is set)"

    def execute(self, context):
        obj = context.active_object
        if not obj or obj.type != 'EMPTY':
            self.report({'WARNING'}, "Select an Empty")
            return {'CANCELLED'}
        if getattr(obj, "emptyType", 'NONE') not in ('NONE', 'OBJECT'):
            self.report({'WARNING'}, f"'{obj.name}' is a {obj.emptyType} empty, not an Object empty")
            return {'CANCELLED'}
        obj.emptyType = 'OBJECT'
        context.scene.nengine_object_empty = obj
        if not context.scene.nengine_object_name:
            context.scene.nengine_object_name = obj.name
        _cache.update(container=None, assets=[], warnings=[])
        return {'FINISHED'}


class NENGINE_PT_object_overview(bpy.types.Panel):
    bl_label = "Object Contents"
    bl_idname = "NENGINE_PT_object_overview"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "Nengine"

    def draw(self, context):
        layout = self.layout
        sc = context.scene

        col = layout.column(align=True)
        col.prop(sc, "nengine_object_name", text="Name")
        col.prop(sc, "nengine_export_path", text="Project")
        r = col.row(align=True)
        r.prop(sc, "nengine_object_empty", text="Object Empty")
        r.operator("nengine.use_selected_empty", text="", icon='EYEDROPPER')

        r = layout.row(align=True)
        r.prop(sc, "nengine_apply_modifiers", text="Apply Modifiers")
        r.prop(sc, "nengine_optimize_meshes", text="Optimize")

        r = layout.row(align=True)
        r.scale_y = 1.3
        r.operator("nengine.scan_object", icon='VIEWZOOM')
        r.operator("nengine.export_object", text="Export .nobj", icon='EXPORT')

        container = sc.nengine_object_empty
        if container is None:
            box = layout.box()
            box.label(text="Make an Empty for the object (e.g. items),", icon='INFO')
            box.label(text="put one child per model under it")
            box.label(text="(Empty + meshes, Armature + skinned meshes, or a Mesh).")
            return
        if _cache["container"] != container.name:
            layout.label(text="Press Scan to see what will be exported.", icon='INFO')
            return

        for w in _cache["warnings"]:
            layout.label(text=w, icon='ERROR')

        total = sum(a["bytes"] for a in _cache["assets"])
        layout.label(text=f"{sc.nengine_object_name or container.name}.nobj  ~{total / 1024:.0f} KB, "
                          f"{len(_cache['assets'])} model(s)", icon='PACKAGE')

        for a in _cache["assets"]:
            box = layout.box()
            head = f"{a['name']}.nmb  [{a['kind']}" + (f", {a['bones']} bones]" if a["bones"] else "]")
            box.label(text=head, icon='ARMATURE_DATA' if a["bones"] else 'MESH_DATA')
            box.label(text=f"{a['verts']} verts, {a['tris']} tris, {a['textures']} textures, ~{a['bytes'] / 1024:.0f} KB")
            for m in a["meshes"]:
                row = box.row()
                row.label(text=f"  {m['enum']}", icon='DOT')
                row.label(text=f"{m['tris']} tris, {m['parts']} part(s)")
                for name in m["materials"]:
                    box.label(text=f"      {name}")
            for w in a["warnings"]:
                box.label(text=w, icon='ERROR')


classes = (NENGINE_OT_scan_object, NENGINE_OT_use_selected_empty, NENGINE_PT_object_overview)


def register():
    bpy.types.Scene.nengine_apply_modifiers = bpy.props.BoolProperty(
        name="Apply Modifiers", default=False,
        description="Export meshes with their modifiers applied (Armature modifiers never are)")
    bpy.types.Scene.nengine_optimize_meshes = bpy.props.BoolProperty(
        name="Optimize", default=True,
        description="Reorder triangles and vertices for the GPU's vertex cache (same file format)")
    for cls in classes:
        bpy.utils.register_class(cls)


def unregister():
    for cls in reversed(classes):
        bpy.utils.unregister_class(cls)
    del bpy.types.Scene.nengine_apply_modifiers
    del bpy.types.Scene.nengine_optimize_meshes
