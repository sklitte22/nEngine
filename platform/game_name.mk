# The game's name, for its folder on the SD card (sd:/3ds/<name>/<name>.3dsx,
# sd:/apps/<name>/), the 3DS menu title, and NENGINE_APP_NAME in the code (the
# Wii's asset folder, the save folders).
#
# From "name" in $(GAME)/project.json, else the game folder's name. Only
# letters, digits, _ and - are kept (the rest become _): it is a folder name on
# a FAT card and a C string.
#
# Included by the root makefile and the platform makefiles, after GAME is set.
ifeq ($(strip $(GAME_NAME)),)
GAME_NAME := $(shell sed -n 's/.*"name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$(GAME)/project.json" 2>/dev/null | head -n 1 | sed 's/[^A-Za-z0-9_-]/_/g')
ifeq ($(strip $(GAME_NAME)),)
GAME_NAME := $(shell basename "$(GAME)" 2>/dev/null | sed 's/[^A-Za-z0-9_-]/_/g')
endif
ifeq ($(strip $(GAME_NAME)),)
GAME_NAME := nengine
endif
endif
export GAME_NAME
