"""The nengine game project: where the exports go, and the tables they are
registered in. Pick the game's folder (the one with tables/ and assets/); a
folder inside it works too, the root is found from there. (The older layout,
everything in the engine with include/tables/, still works.)

  scene  -> <root>/assets/scenes/<name>/<name>.nmap
            (the scene itself, and its DEFINE_SCENE line, come from the
            editor: File > New Scene)
  object -> <root>/assets/objects/<name>/<name>.nobj
            + DEFINE_OBJECT(OBJECT_<NAME>, <name>) in tables/object_table.h

A name already in its table (any DEFINE_ line of it) is left as it is. New
lines go at the end, so the ids of the others never move."""
import os
import re

TABLE_DIRS = (os.path.join("tables"), os.path.join("include", "tables"))  # game project, old layout
OBJECT_TABLE = os.path.join("tables", "object_table.h")


def _tables(root):
    """the folder with object_table.h, or None"""
    for d in TABLE_DIRS:
        if os.path.isfile(os.path.join(root, d, "object_table.h")):
            return os.path.join(root, d)
    return None


def _is_root(path):
    # a game project: its project.json, or (older ones) its tables
    return os.path.isfile(os.path.join(path, "project.json")) or _tables(path) is not None


def find_root(path):
    """the project root at or above `path`, or None"""
    path = os.path.abspath(path)
    while True:
        if _is_root(path):
            return path
        parent = os.path.dirname(path)
        if parent == path:
            return None
        path = parent


def asset_name(text):
    """a file and C name: lower case, letters, digits and _"""
    out = re.sub(r"[^a-z0-9_]", "_", text.strip().lower())
    out = re.sub(r"_+", "_", out).strip("_")
    if out[:1].isdigit():
        out = "_" + out
    return out


def _enum_name(prefix, name):
    """scene_rivertown -> SCENE_RIVERTOWN, flame -> OBJECT_FLAME"""
    base = name.upper()
    if base.startswith(prefix + "_"):
        base = base[len(prefix) + 1:]
    return f"{prefix}_{base}" if base else prefix


def _register(table_path, macro, prefix, name):
    """adds `macro(PREFIX_NAME, name)` unless the name is in the table.
    Returns (added, enum)."""
    with open(table_path, "r", encoding="utf-8") as f:
        text = f.read()

    for m in re.finditer(r"^\s*DEFINE_\w+\(\s*(\w+)\s*,\s*(\w+)\s*\)", text, re.MULTILINE):
        if m.group(2) == name:
            return False, m.group(1)

    taken = set(re.findall(r"^\s*DEFINE_\w+\(\s*(\w+)", text, re.MULTILINE))
    enum = _enum_name(prefix, name)
    if enum in taken:
        enum = f"{prefix}_{name.upper()}"  # SCENE_SCENE_X rather than two the same
        n = 2
        while enum in taken:
            enum = f"{prefix}_{name.upper()}_{n}"
            n += 1

    line = f"{macro}({enum}, {name})"
    if text and not text.endswith("\n"):
        text += "\n"
    text += line + "\n"
    with open(table_path, "w", encoding="utf-8") as f:
        f.write(text)
    return True, enum


def register_object(root, name):
    tables = _tables(root)
    if tables is None:
        raise FileNotFoundError(f"{os.path.join(root, OBJECT_TABLE)} is missing")
    return _register(os.path.join(tables, "object_table.h"), "DEFINE_OBJECT", "OBJECT", name)


def resolve(context, operator):
    """the project root from the Project folder setting, or None (reported)"""
    import bpy
    setting = context.scene.nengine_export_path
    if not setting:
        operator.report({'ERROR'}, "Choose the game project folder first (Project).")
        return None
    root = find_root(bpy.path.abspath(setting))
    if root is None:
        operator.report({'ERROR'}, f"No game project at or above '{bpy.path.abspath(setting)}' "
                                   f"(looking for project.json or {OBJECT_TABLE}).")
    return root
