#pragma once

/* HUD Editor: lay out HUD images on a preview of the Wii, 3DS or PC screen and
 * save them as assets/hud/<name>.nhud (see include/hud_layout.h). Every game
 * has two, loaded at start: the top one (the screen) and the bottom one (the
 * 3DS bottom screen); they can be renamed, not deleted. Others are made with
 * New. The game can change every item at runtime. */

void HudEditor_Toggle(void);
bool HudEditor_IsOpen(void);
bool HudEditor_WantsKeys(void); // focused: Cmd/Ctrl+Z, X and the like are the HUD Editor's
void HudEditor_Draw(void); // inside the ImGui frame

#include <string>
void HudEditor_RescanTextures(void);    // the images and atlas sprites again (the Atlas Editor saved)
std::string HudEditor_ImportImage(void); // Import image...: the new texture's name, or ""
void HudEditor_RenameTexture(const std::string& from, const std::string& to); // an image was renamed: the open HUD follows
