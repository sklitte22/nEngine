#pragma once

/* Setup Check (Tools > Setup Check, and the start screen): are the tools the
 * builds need installed? A compiler and make, Python 3 with Pillow (textures),
 * devkitPro for Wii and 3DS, and the emulators and Blender, which are optional.
 * It opens by itself at start when something the editor itself needs is missing. */

void SetupCheck_Open(void);
void SetupCheck_Startup(void); // once at start: checks, and opens if a must-have is missing
void SetupCheck_Draw(void);    // inside the ImGui frame
