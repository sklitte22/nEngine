#pragma once

/* Build to SD: builds the game for the 3DS or the Wii and copies it to an SD
 * card (make 3d / wd, or 3c / wc for a clean build), with the card's folder
 * picked in the editor instead of SD_ROOT on the command line.
 *
 * The folders are this machine's, kept in nengine/.editor_state/sd_cards.txt,
 * not in the project. The build runs in the background: the status bar says
 * when it is done, and the full output is in .editor_state/sd_build.log. */

// In the main menu bar, after the platform combo. platform: 0 PC, 1 3DS, 2 Wii.
void SdDeploy_DrawMenuBar(int platform);
