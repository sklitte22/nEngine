#pragma once

#include <string>
#include <vector>

/* Atlas Editor (Tools > Atlas Editor): named parts of an image, its sprites.
 * An atlas is a text file next to its image (assets/textures/hud/hearts.png +
 * hearts.atlas), one sprite a line: "name x y w h" in pixels. A sprite is used
 * by "<image>:<sprite>", e.g. "hud/hearts:half": in the HUD Editor's picker, in
 * HUD_Image_Set, and by tex2c.py, which builds the atlases into the game. */

struct AtlasSprite
{
    std::string name;
    int x = 0, y = 0, w = 0, h = 0;
};

bool Atlas_Read(const std::string& file, std::vector<AtlasSprite>& out); // false: no such file
bool Atlas_Write(const std::string& file, const std::string& image, const std::vector<AtlasSprite>& sprites);
std::string Atlas_PathFor(const std::string& imageFile); // hearts.png -> hearts.atlas

/* Deleting an image (the Atlas Editor and the HUD Editor's picker): its file
 * and its atlas go to the Trash (macOS), or are removed where there is none. */
std::vector<std::string> Atlas_ImageUsers(const std::string& image); // "top: heart0, heart1", per saved HUD
std::string Atlas_DeleteImage(const std::string& image, const std::string& file); // what happened, for a status line
// The confirm window (BeginPopupModal(id)); open it with ImGui::OpenPopup(id). *status (may be null) gets the result.
void Atlas_DeleteImagePopup(const char* id, const std::string& image, const std::string& file,
                            const std::vector<std::string>& users, std::string* status);

/* Renaming an image (a short name: "hud/tex_0927..." -> "hud/tex0"): the file,
 * its atlas and every saved HUD item that uses it follow; the game's code is
 * only reported. Returns a status line; *newImageOut gets the new name ("" =
 * not renamed: the status says why). */
std::string Atlas_RenameImage(const std::string& image, const std::string& file, const std::string& wanted,
                              std::string* newImageOut);
void Atlas_RenameImagePopup(const char* id, const std::string& image, const std::string& file, std::string* status);

void AtlasEditor_Toggle(void);
bool AtlasEditor_IsOpen(void);
bool AtlasEditor_WantsKeys(void); // focused: Cmd/Ctrl+Z, X and the like are the Atlas Editor's
void AtlasEditor_Draw(void); // inside the ImGui frame
