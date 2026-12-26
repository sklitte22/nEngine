"""
Builds the vertex/index data of one Blender mesh object for the .nmb format.

Same output format as before (see dl.py), only built better:
  * Blender's own corner normals (flat shading, sharp edges, custom normals)
    instead of always-smooth vertex normals.
  * Bone weights looked up once per vertex instead of once per corner.
  * Degenerate triangles are dropped.
  * Triangles are reordered for the GPU's vertex cache (Forsyth), and the
    vertices follow the order they are first used in.
  * A material part with more than 65535 vertices is split (indices are u16).
"""

import bpy
from mathutils import Vector

MAX_VERTS_PER_PART = 65535
# Bones per part: 3DS GPU skinning holds this many 3x4 matrices (N3DS_SKIN_MAX_BONES).
MAX_BONES_PER_PART = 24


# --------------------------------------------------------------------------- #
# Vertex cache optimization (Tom Forsyth, "Linear-Speed Vertex Cache Optimisation")
# --------------------------------------------------------------------------- #

_CACHE_SIZE = 32
_CACHE_DECAY = 1.5
_LAST_TRI_SCORE = 0.75
_VALENCE_SCALE = 2.0
_VALENCE_POWER = 0.5


def _vertex_score(cache_pos, remaining):
    if remaining == 0:
        return -1.0
    score = 0.0
    if cache_pos >= 0:
        if cache_pos < 3:
            score = _LAST_TRI_SCORE
        else:
            score = (1.0 - (cache_pos - 3) / (_CACHE_SIZE - 3)) ** _CACHE_DECAY
    return score + _VALENCE_SCALE * (remaining ** -_VALENCE_POWER)


def optimize_vertex_cache(indices, vertex_count):
    """Returns the triangles of `indices` (flat list) in a cache-friendly order."""
    tri_count = len(indices) // 3
    if tri_count < 3:
        return list(indices)

    vert_tris = [[] for _ in range(vertex_count)]
    for t in range(tri_count):
        for k in range(3):
            vert_tris[indices[3 * t + k]].append(t)

    remaining = [len(l) for l in vert_tris]
    cache_pos = [-1] * vertex_count
    vscore = [_vertex_score(-1, remaining[v]) for v in range(vertex_count)]
    tscore = [vscore[indices[3 * t]] + vscore[indices[3 * t + 1]] + vscore[indices[3 * t + 2]] for t in range(tri_count)]
    added = [False] * tri_count

    out = []
    cache = []
    best = max(range(tri_count), key=lambda t: tscore[t])
    scan = 0  # fallback: next triangle not yet added, in input order

    for _ in range(tri_count):
        if best < 0:
            while added[scan]:
                scan += 1
            best = scan

        added[best] = True
        tv = indices[3 * best:3 * best + 3]
        out.extend(tv)

        for v in tv:
            remaining[v] -= 1
            vert_tris[v].remove(best)

        # The triangle's vertices go to the front of the cache.
        cache = list(tv) + [v for v in cache if v not in tv]
        dropped = cache[_CACHE_SIZE:]
        cache = cache[:_CACHE_SIZE]
        for v in dropped:
            cache_pos[v] = -1

        touched = set(cache) | set(dropped)
        for i, v in enumerate(cache):
            cache_pos[v] = i
        for v in touched:
            new = _vertex_score(cache_pos[v], remaining[v])
            diff = new - vscore[v]
            if diff != 0.0:
                vscore[v] = new
                for t in vert_tris[v]:
                    tscore[t] += diff

        best = -1
        best_score = -1.0
        for v in cache:
            for t in vert_tris[v]:
                if tscore[t] > best_score:
                    best_score = tscore[t]
                    best = t

    return out


def reorder_by_first_use(vertices, indices):
    """Vertices in the order the (optimized) triangles first use them."""
    remap = {}
    new_vertices = []
    new_indices = []
    for i in indices:
        n = remap.get(i)
        if n is None:
            n = len(new_vertices)
            remap[i] = n
            new_vertices.append(vertices[i])
        new_indices.append(n)
    return new_vertices, new_indices


# --------------------------------------------------------------------------- #
# Gathering
# --------------------------------------------------------------------------- #

def _color_reader(mesh):
    """A function (loop_index, vertex_index) -> (r, g, b, a) bytes, or None."""
    attr = mesh.color_attributes.active_color if hasattr(mesh, "color_attributes") else None
    if attr is None:
        return None
    data = attr.data
    corner = attr.domain == 'CORNER'

    def read(li, vi):
        c = data[li if corner else vi].color_srgb  # as painted, like the old bmesh export
        return (int(c[0] * 255 + 0.5), int(c[1] * 255 + 0.5), int(c[2] * 255 + 0.5), int(c[3] * 255 + 0.5))
    return read


def _vertex_weights(obj, mesh, skeleton_obj):
    """Per vertex: ((b0..b3), (w0..w3)) with skeleton bone indices and weights summing to 255."""
    empty = ((0, 0, 0, 0), (0, 0, 0, 0))
    if not skeleton_obj:
        return None

    bone_index = {b.name: i for i, b in enumerate(skeleton_obj.data.bones)}
    group_bone = {g.index: bone_index[g.name] for g in obj.vertex_groups if g.name in bone_index}
    if not group_bone:
        return [empty] * len(mesh.vertices)

    result = []
    for v in mesh.vertices:
        wl = [(group_bone[g.group], g.weight) for g in v.groups if g.weight > 0.0 and g.group in group_bone]
        if not wl:
            result.append(empty)
            continue
        wl.sort(key=lambda x: x[1], reverse=True)
        wl = wl[:4]
        tot = sum(w for _, w in wl)
        b_arr, w_arr = [0, 0, 0, 0], [0, 0, 0, 0]
        for i, (b, w) in enumerate(wl):
            b_arr[i] = b
            w_arr[i] = int(round(w * 255.0 / tot))
        result.append((tuple(b_arr), tuple(w_arr)))
    return result


def _evaluated_mesh(obj, apply_modifiers):
    """The mesh to export and a cleanup function. Armature modifiers are never applied
    (the engine skins the mesh itself)."""
    if not apply_modifiers or not any(m.type != 'ARMATURE' and m.show_viewport for m in obj.modifiers):
        return obj.data, (lambda: None)

    hidden = []
    for m in obj.modifiers:
        if m.type == 'ARMATURE' and m.show_viewport:
            m.show_viewport = False
            hidden.append(m)
    depsgraph = bpy.context.evaluated_depsgraph_get()
    depsgraph.update()
    eval_obj = obj.evaluated_get(depsgraph)
    mesh = eval_obj.to_mesh()

    def cleanup():
        eval_obj.to_mesh_clear()
        for m in hidden:
            m.show_viewport = True
    return mesh, cleanup


def build_mesh_subsets(obj, skeleton_obj, apply_modifiers=False, optimize=True, stats=None):
    """Returns the list of subsets for dl.py: one per material (split if too big), each
    {"material", "vertices", "indices", "bone_palette"} with vertices
    (co, no, s, t, r, g, b, a, bones, weights) in the same layout as before."""
    mesh, cleanup = _evaluated_mesh(obj, apply_modifiers)
    try:
        return _build(obj, mesh, skeleton_obj, optimize, stats)
    finally:
        cleanup()


def _build(obj, mesh, skeleton_obj, optimize, stats):
    mesh.calc_loop_triangles()
    corner_normals = mesh.corner_normals if hasattr(mesh, "corner_normals") else None
    if corner_normals is None:  # Blender < 4.1
        mesh.calc_normals_split()

    uv_layer = mesh.uv_layers.active
    uv_data = uv_layer.data if uv_layer else None
    color_of = _color_reader(mesh)
    weights = _vertex_weights(obj, mesh, skeleton_obj)
    verts = mesh.vertices
    loops = mesh.loops

    by_material = {}
    degenerate = 0
    for tri in mesh.loop_triangles:
        v0, v1, v2 = tri.vertices
        if v0 == v1 or v1 == v2 or v0 == v2 or tri.area <= 1e-12:
            degenerate += 1
            continue
        by_material.setdefault(tri.material_index, []).append(tri)

    subsets = []
    # Same order as the old export (first use in the mesh): .nmat overrides match parts by index.
    for mat_idx in by_material:
        mat = obj.material_slots[mat_idx].material if mat_idx < len(obj.material_slots) else None
        if mat and getattr(mat, "nengine_ignore_render", 0):
            continue

        unique = []
        lookup = {}
        indices = []
        for tri in by_material[mat_idx]:
            for li in tri.loops:
                vi = loops[li].vertex_index
                p = verts[vi].co
                n = corner_normals[li].vector if corner_normals is not None else loops[li].normal
                co = (p.x, p.z, -p.y)
                no = (n.x, n.z, -n.y)
                if uv_data:
                    uv = uv_data[li].uv
                    s, t = round(uv.x, 4), round(1.0 - uv.y, 4)
                else:
                    s, t = 0, 0
                r, g, b, a = color_of(li, vi) if color_of else (255, 255, 255, 255)
                bones, wts = weights[vi] if weights else ((0, 0, 0, 0), (0, 0, 0, 0))

                key = (round(co[0], 4), round(co[1], 4), round(co[2], 4),
                       round(no[0], 3), round(no[1], 3), round(no[2], 3),
                       s, t, r, g, b, a, bones, wts)
                idx = lookup.get(key)
                if idx is None:
                    idx = len(unique)
                    lookup[key] = idx
                    unique.append((co, no, s, t, r, g, b, a, bones, wts))
                indices.append(idx)

        for part_vertices, part_indices in _split(unique, indices):
            if optimize:
                part_indices = optimize_vertex_cache(part_indices, len(part_vertices))
            part_vertices, part_indices = reorder_by_first_use(part_vertices, part_indices)
            subsets.append(_with_bone_palette(mat, part_vertices, part_indices))

    if stats is not None:
        stats["degenerate"] = stats.get("degenerate", 0) + degenerate
    return subsets


def _used_bones(v):
    """Skeleton bones a vertex is weighted to."""
    return {b for b, w in zip(v[8], v[9]) if w}


def _split(vertices, indices):
    """Parts of at most MAX_VERTS_PER_PART vertices and MAX_BONES_PER_PART bones
    (whole triangles). The bone limit is what the 3DS vertex shader holds in its
    uniforms at once (N3DS_SKIN_MAX_BONES); a bigger part is skinned on the CPU."""
    all_bones = set()
    for v in vertices:
        all_bones |= _used_bones(v)
    if len(vertices) <= MAX_VERTS_PER_PART and len(all_bones) <= MAX_BONES_PER_PART:
        yield vertices, indices
        return
    part_v, part_i, remap, part_bones = [], [], {}, set()
    for t in range(0, len(indices), 3):
        tri = indices[t:t + 3]
        new = [i for i in tri if i not in remap]
        tri_bones = set()
        for i in tri:
            tri_bones |= _used_bones(vertices[i])
        if part_i and (len(part_v) + len(new) > MAX_VERTS_PER_PART or
                       len(part_bones | tri_bones) > MAX_BONES_PER_PART):
            yield part_v, part_i
            part_v, part_i, remap, part_bones = [], [], {}, set()
        part_bones |= tri_bones
        for i in tri:
            if i not in remap:
                remap[i] = len(part_v)
                part_v.append(vertices[i])
            part_i.append(remap[i])
    if part_i:
        yield part_v, part_i


def _with_bone_palette(mat, vertices, indices):
    """Bone indices per part: local palette indices, as the engine expects."""
    palette, lookup = [], {}
    for v in vertices:
        for b, w in zip(v[8], v[9]):
            if w and b not in lookup:
                lookup[b] = len(palette)
                palette.append(b)
    remapped = []
    for co, no, s, t, r, g, b, a, bones, wts in vertices:
        local = tuple(lookup[bi] if w else 0 for bi, w in zip(bones, wts))
        remapped.append((co, no, s, t, r, g, b, a, local, wts))
    return {"material": mat, "vertices": remapped, "indices": indices, "bone_palette": palette}
