import bpy
import os
import shutil

def texture_to_c_array(image, container_name, repeat_x='0', repeat_y='0', blend_mode='1'):
    """Raw RGBA data from Blender as a C array, named without the file extension."""
    if not image or not image.has_data:
        return "", ""

    # No dots or extension in the name (e.g. tex_grass.png -> tex_grass)
    clean_name = image.name.split('.')[0]
    name = "".join(c if c.isalnum() else "_" for c in clean_name)

    width = image.size[0]
    height = image.size[1]
    
    pixels = image.pixels[:]

    c_code = f""
    c_code += f"const unsigned char {container_name}{name}_data[] = {{\n"
    
    byte_count = 0
    row_str = "    "
    for i in range(0, len(pixels), 4):
        r = int(max(0.0, min(1.0, pixels[i])) * 255)
        g = int(max(0.0, min(1.0, pixels[i+1])) * 255)
        b = int(max(0.0, min(1.0, pixels[i+2])) * 255)
        a = int(max(0.0, min(1.0, pixels[i+3])) * 255)
        
        row_str += f"0x{r:02X}, 0x{g:02X}, 0x{b:02X}, 0x{a:02X}, "
        byte_count += 4
        
        if byte_count % 16 == 0:
            c_code += row_str.rstrip() + "\n"
            row_str = "    "

    if row_str.strip():
        c_code += row_str.rstrip() + "\n"
        
    c_code += "};\n\n"
    
    c_code += f"nTex {container_name}{name}_tex = {{\n"
    c_code += f"    .data = {container_name}{name}_data,\n"
    c_code += f"    .width = {width},\n"
    c_code += f"    .height = {height},\n"
    c_code += f"    .blendMode = {blend_mode},\n"
    c_code += f"    .repeatX = {repeat_x},\n"
    c_code += f"    .repeatY = {repeat_y},\n"
    c_code += "};\n\n"
    
    return name, c_code


classes = (
)

def register():
    for cls in classes:
        bpy.utils.register_class(cls)

def unregister():
    for cls in classes:
        bpy.utils.unregister_class(cls)