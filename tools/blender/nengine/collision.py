import os
import bmesh

def export_collision_data(obj, size=1, surface_map=None):
    """surface_map: {material name: surface index}, shared by all meshes of a
    scene, so one material is one surface (the editor's settings follow it by
    name). New materials get the next index. Without one, each mesh starts at 0."""
    mesh = obj.data
    name = obj.name.replace(" ", "_").replace(".", "_")

    ret_vtxData = ""
    ret_MatData = ""

    raw_triangles = []
    raw_surfaces = []

    SCALE_POS = 10 * size
    SCALE_NML = 1000

    # Bounds in collision-space
    min_x = float("inf")
    min_y = float("inf")
    min_z = float("inf")

    max_x = float("-inf")
    max_y = float("-inf")
    max_z = float("-inf")

    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])

    material_faces = {}

    for face in bm.faces:
        mat_idx = face.material_index

        if mat_idx not in material_faces:
            material_faces[mat_idx] = []

        material_faces[mat_idx].append(face)

    c_mat_index = 0

    for mat_idx, faces in material_faces.items():

        mat = (
            obj.material_slots[mat_idx].material
            if mat_idx < len(obj.material_slots)
            else None
        )

        ignore_col = getattr(
            mat,
            "nengine_ignore_collision",
            0
        ) if mat else 0

        if ignore_col:
            continue

        surface_mat = 0  # what a surface is (exit, ...) is set in the editor, by material name

        if surface_map is not None:
            surf_name = mat.name if mat else "(no material)"
            if surf_name not in surface_map:
                surface_map[surf_name] = len(surface_map)
                raw_surfaces.append(surface_mat)  # only the new ones: the scene's list grows by these
            c_mat_index = surface_map[surf_name]
        else:
            raw_surfaces.append(surface_mat)

        ret_MatData += f"    (CollisionSurface) {{"
        ret_MatData += f"        .surface = {surface_mat},"
        ret_MatData += "    },\n"

        for face in faces:

            loops = face.loops

            if len(loops) >= 3:

                v0 = loops[0].vert.co
                v1 = loops[1].vert.co
                v2 = loops[2].vert.co

                p0 = (
                    int(round(v0.x * SCALE_POS)),
                    int(round(v0.z * SCALE_POS)),
                    int(round(-v0.y * SCALE_POS))
                )

                p1 = (
                    int(round(v1.x * SCALE_POS)),
                    int(round(v1.z * SCALE_POS)),
                    int(round(-v1.y * SCALE_POS))
                )

                p2 = (
                    int(round(v2.x * SCALE_POS)),
                    int(round(v2.z * SCALE_POS)),
                    int(round(-v2.y * SCALE_POS))
                )

                # Into the game's coordinates (X=x, Y=-v.y, Z=v.z)
                for p in (p0, p1, p2):
                    min_x = min(min_x, p[0])
                    max_x = max(max_x, p[0])

                    # The game's Y axis is p[2] (-v.y)
                    min_y = min(min_y, p[2])
                    max_y = max(max_y, p[2])

                    # The game's Z axis is p[1] (v.z)
                    min_z = min(min_z, p[1])
                    max_z = max(max_z, p[1])

                fn = face.normal

                normal = (
                    int(round(fn.x * SCALE_NML)),
                    int(round(fn.z * SCALE_NML)),
                    int(round(-fn.y * SCALE_NML))
                )

                ret_vtxData += (
                    f"    {{{c_mat_index}, "
                    f"COL_TRI({p0[0]}, {p0[1]}, {p0[2]}), "
                    f"COL_TRI({p1[0]}, {p1[1]}, {p1[2]}), "
                    f"COL_TRI({p2[0]}, {p2[1]}, {p2[2]}), "
                    f"COL_NML({normal[0]}, {normal[1]}, {normal[2]})}},\n")


                raw_triangles.append({
                    "mat_idx": c_mat_index,
                    "p0": p0, "p1": p1, "p2": p2,
                    "normal": normal
                })

        if surface_map is None:
            c_mat_index += 1

    bm.free()

    min_bounds = (min_x, min_y, min_z)
    max_bounds = (max_x, max_y, max_z)

    return (
        ret_vtxData,
        ret_MatData,
        min_bounds,
        max_bounds,
        raw_triangles,
        raw_surfaces
    )


def register():
    pass


def unregister():
    pass