# HUD

The HUD is what is drawn on top of the game: hearts, a counter, a map, the
text box. You lay it out in the **HUD Editor**, and your code changes it while
the game runs.

## The two HUDs

Every game has two, loaded when it starts:

- **top**: drawn over the game, on every platform.
- **bottom**: the 3DS bottom screen (320x240). The Wii and PC do not show it.
  While it is empty, the 3DS shows the debug console there instead.

They can be renamed but not deleted. Their names are in `config/game.h`
(`GAME_HUD_TOP`, `GAME_HUD_BOTTOM`), and in code they are always `HUD_TOP` and
`HUD_BOTTOM`. Make more HUDs with **New** (a pause menu, say) and show them
from code with `HUD_Open`.

## The HUD Editor

**Tools > HUD Editor**

- **The top bar:** pick a HUD, then **New**, **Rename**, **Delete** (extra HUDs only),
  **Save**, **Undo** and **Redo** (Cmd+Z, Shift+Cmd+Z), and the preview screen
  (Wii, Wii widescreen, 3DS top, 3DS bottom, PC).
- **+ Image**, **+ Text**, **+ Message box:** add an item. The message box is
  where the game's text box is drawn, one per HUD.
- **The canvas:** drag an item to move it, and drag its corner to resize it.
  The arrow keys nudge it (Shift for 8 units), and Delete removes it.
- **The right panel:** the item's name (code uses it), anchor, position, size,
  colour, and the part of the image it shows.

Positions are in units of a 640x480 screen, measured from the item's
**anchor**: a corner, an edge or the centre. Anchor a heart to **Top left**
and it stays in that corner on every screen shape.

## Images

- **Import image...** (in the image picker, or in the Atlas Editor) copies a
  PNG or JPG into `assets/textures/hud/`. Keep images small: they go into the
  game's memory on the Wii and 3DS. It warns above 256x256.
- **Right-click** an image in the picker to **rename** or **delete** it. A
  rename updates every HUD that uses it. Your code is not changed, but the
  editor lists the files that still use the old name.

## Atlases: many sprites in one image

**Tools > Atlas Editor** cuts one image into named parts, called sprites.
Use it for a sheet of hearts, the digits 0-9, or button icons.

1. Pick or import an image. **Rename...** gives it a short name such as `hud/hearts`.
2. Drag a rectangle around each part. With **Snap to grid** (such as 16x16), one
   click makes one cell. **Slice by grid** makes a sprite of every cell that is not empty.
3. Name each sprite in the list on the right: `full`, `half`, `empty`.
4. **Save** (it also saves when you switch images or close the window).
   **Clear all** starts over, and **Undo** brings the sprites back.

A sprite's name is `<image>:<sprite>`, such as `hud/hearts:half`. It works
everywhere: in the HUD Editor's image picker, in any HUD, and in code. Move a
sprite in the atlas later and every HUD item that uses it follows.

## From code (hud_tools.h)

```c
HUD_Text_Set(play, HUD_TOP, "coins", "%03d", this->coins);   // like printf
HUD_Image_Set(play, HUD_TOP, "heart0", "hud/hearts:half");      // an image or a sprite
HUD_Item_Show(play, HUD_TOP, "key_icon", this->hasKey);
HUD_Item_SetPos(play, HUD_TOP, "arrow", 20.0f, 40.0f);
HUD_Item_SetScale(play, HUD_TOP, "title", 2.0f);
HUD_Item_SetColor(play, HUD_TOP, "hp_bar", 255, 60, 60, 255);
HUD_Item_SetAlpha(play, HUD_TOP, "hint", 128);

HUD_Show(play, HUD_TOP, false);    // the whole HUD
HUD_Open(play, "pause_menu");      // another HUD: load and show it
HUD_Close(play, "pause_menu");
```

The names are the HUD's name and the item's name from the editor. A name that
is not found is reported once in the log, and the game goes on.

A full example, with hearts from a sheet:

```c
for (int i = 0; i < 3; i++)
{
    char item[8];
    snprintf(item, sizeof(item), "heart%d", i);
    s32 left = this->health - i * 2; // 2 = a full heart
    HUD_Image_Set(play, HUD_TOP, item, left >= 2 ? "hud/hearts:full" : left == 1 ? "hud/hearts:half" : "hud/hearts:empty");
}
```

## The text box

Messages are in `assets/text/message_data.c`. Open one with
`Message_Open(play, textId)` and check `Message_IsOpen(play)`. It is drawn
where the HUD's **message box** item is.
