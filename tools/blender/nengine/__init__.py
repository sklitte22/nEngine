bl_info = {
    "name": "Nengine",
    "author": "Sklitte22",
    "version": (1, 0),
    "blender": (4, 0, 0),
    "location": "File > Export",
    "description": "Exports models, animations and maps to nengine (Wii, 3DS, PC)",
    "category": "Import-Export",
}

import bpy
import importlib
from . import ui
from . import dl
from . import material
from . import texture
from . import scene
from . import empty
from . import room
from . import animation
from . import collision
from . import object
from . import presets
from . import mesh_build
from . import overview
from . import project


importlib.reload(ui)
importlib.reload(dl)
importlib.reload(material)
importlib.reload(texture)
importlib.reload(scene)
importlib.reload(empty)
importlib.reload(room)
importlib.reload(animation)
importlib.reload(collision)
importlib.reload(object)
importlib.reload(presets)
importlib.reload(mesh_build)
importlib.reload(overview)
importlib.reload(project)

scripts = (
    ui,
    dl,
    material,
    texture,
    scene,
    empty,
    room,
    animation,
    collision,
    object,
    presets,
    overview,
)

def register():
    for script in scripts:
        script.register()

def unregister():
    # Unregister runs in the reverse order (the usual Blender practice)
    for script in reversed(scripts):
        script.unregister()

if __name__ == "__main__":
    register()