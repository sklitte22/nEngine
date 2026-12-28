PLATFORM ?= pc
PLATFORMS = 3ds wii pc

ifeq ($(PLATFORM),pc)
    PLATFORM_FLAG = -D__PC__
else ifeq ($(PLATFORM),wii)
    PLATFORM_FLAG = -D__WII__
else ifeq ($(PLATFORM),3ds)
    PLATFORM_FLAG = -D__3DS__
endif

export TOPDIR := $(CURDIR)

# Every core: the platform makefiles get -j from here (make -j1 p to turn it off)
NPROC := $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
ifeq ($(filter -j%,$(MAKEFLAGS)),)
    MAKEFLAGS += -j$(NPROC)
endif
BUILD       :=  build

# ---------------------------------------------------------------------------
# The game project: its tables, actors, config and assets.
#   make game GAME=~/Desktop/MyGame   picks it (kept in .nengine_game)
#   make p GAME=~/Desktop/Other       builds another one, this once
# ---------------------------------------------------------------------------
GAME_FILE := $(TOPDIR)/.nengine_game
GAME ?= $(shell cat "$(GAME_FILE)" 2>/dev/null)
# No project picked yet (a new copy of the engine), or the picked one is gone:
# the editor (make e) still starts, built for the stand-in template/none, and
# shows its start screen (New Project, Open Project). The game builds need one.
STAND_IN := $(TOPDIR)/template/none
# Windows (MSYS2): the editor saves C:/Users/...; make needs /c/Users/... (no colon)
ifeq ($(OS),Windows_NT)
    ifneq ($(strip $(GAME)),)
        override GAME := $(shell cygpath -u "$(GAME)")
    endif
endif
ifneq ($(strip $(GAME)),)
    override GAME := $(abspath $(patsubst ~%,$(HOME)%,$(GAME)))
endif
ifeq ($(wildcard $(GAME)/tables/scene_table.h),)
    ifeq ($(filter-out e editor-build,$(MAKECMDGOALS)),)
        ifneq ($(MAKECMDGOALS),)
            $(info $(if $(strip $(GAME)),$(GAME) is not a game project,No game project yet): the editor opens its start screen)
            override GAME := $(STAND_IN)
        endif
    endif
endif
ifeq ($(strip $(GAME)),)
    $(error No game project. Make one in the editor (make e, then New Project), or pick one: make game GAME=/path/to/MyGame)
endif
ifeq ($(wildcard $(GAME)/tables/scene_table.h),)
    $(error $(GAME) is not a game project (no tables/scene_table.h). Pick one: make game GAME=/path/to/MyGame)
endif
export GAME
# its name (project.json): the folder on the SD card, NENGINE_APP_NAME in the code
include $(TOPDIR)/platform/game_name.mk

# Debug build (default: F1 tools, stats overlay, debug text and buttons) or
# release build: make p RELEASE=1 (also w, 3). RELEASE reaches the platform
# makefiles by itself (a command-line variable), which add -DNE_RELEASE.
BUILD_MODE := $(if $(filter 1,$(RELEASE)),release,debug)

# A platform's objects belong to one game and one build mode: another rebuilds them.
define USE_GAME
	@if [ "$$(cat platform/$(1)/build/.game 2>/dev/null)" != "$(GAME) $(BUILD_MODE) $(GAME_NAME)" ]; then \
		echo "Game project: $(GAME), $(BUILD_MODE) build (rebuilding $(1))"; \
		$(MAKE) -C platform/$(1) clean >/dev/null; \
		mkdir -p platform/$(1)/build; echo "$(GAME) $(BUILD_MODE) $(GAME_NAME)" > platform/$(1)/build/.game; \
	fi
endef

.PHONY: all clean clean-all build-all rebuild-all run r r3 rw rp 3 3d 3c w wd wc cw p e textures deploy game editor-build app

all: textures
	$(call USE_GAME,$(PLATFORM))
	$(MAKE) -C platform/$(PLATFORM)

textures:
	cd "$(GAME)" && python3 "$(TOPDIR)/tex2c.py" && python3 "$(TOPDIR)/font2c.py" && python3 "$(TOPDIR)/anim_pack.py"
	@# a game audio pack's own converter (e.g. audio_mm/audio2bin.py), run in the game's folder
	cd "$(GAME)" && for p in audio_*/audio2bin.py; do if [ -f "$$p" ]; then python3 "$$p" || exit 1; fi; done
	python3 "$(TOPDIR)/font2c.py" --debug "$(TOPDIR)/src/boot/PressStart2P.ttf" 8 "$(TOPDIR)/src/boot/debug_font.inc"

# picks the game project for every build after this one
game:
	@echo "$(GAME)" > "$(GAME_FILE)"
	@echo "Game project: $(GAME)"
	@sed "s#@GAME@#$(GAME)#g" "$(TOPDIR)/compile_flags.in" > "$(TOPDIR)/compile_flags.txt"
	@# the same for the game's own files (clangd looks next to them), with the engine's paths made absolute
	@sed -e "s#@GAME@#$(GAME)#g" -e "s#^-I\([^/]\)#-I$(TOPDIR)/\1#" -e "s#^-idirafter\([^/]\)#-idirafter$(TOPDIR)/\1#" "$(TOPDIR)/compile_flags.in" > "$(GAME)/compile_flags.txt"

clean:
	$(call USE_GAME,$(PLATFORM))
	$(MAKE) -C platform/$(PLATFORM) clean
	rm -rf $(BUILD)

# clean every platform
clean-all:
	@for p in $(PLATFORMS); do \
		echo "Cleaning $$p..."; \
		$(MAKE) -C platform/$$p clean; \
	done
	rm -rf $(BUILD)

# build every platform
build-all: textures
	@for p in $(PLATFORMS); do \
		echo "Building $$p..."; \
		if [ "$$(cat platform/$$p/build/.game 2>/dev/null)" != "$(GAME)" ]; then $(MAKE) -C platform/$$p clean >/dev/null; mkdir -p platform/$$p/build; echo "$(GAME)" > platform/$$p/build/.game; fi; \
		$(MAKE) -C platform/$$p; \
	done

# clean and build every platform
rebuild-all: clean-all build-all

run r: all
	$(call USE_GAME,$(PLATFORM))
	$(MAKE) -C platform/$(PLATFORM) run

r3: textures
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds run

rw: textures
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii run

rp: textures
	$(call USE_GAME,pc)
	$(MAKE) -C platform/pc run

3: textures
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds

# Build and copy to the SD card: sd:/3ds/nengine/3ds.3dsx.
3d: textures
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds deploy SD_ROOT="$(SD_ROOT)"

# The same, from a clean build.
3c: textures
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds clean
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds
	$(call USE_GAME,3ds)
	$(MAKE) -C platform/3ds deploy SD_ROOT="$(SD_ROOT)"

# One boot.dol for both Dolphin and a real Wii (the asset folder is found at run time).
w: textures
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii

# Build and copy to the SD card (boot.dol + assets the game reads) in sd:/apps/nengine.
wd: textures
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii deploy SD_ROOT="$(SD_ROOT)"

# The same, from a clean build.
wc cw: textures
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii clean
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii deploy SD_ROOT="$(SD_ROOT)"

p: textures
	$(call USE_GAME,pc)
	$(MAKE) -C platform/pc

e: textures
	$(MAKE) -C editor run

# the editor built, not started (nengine.app starts it itself)
editor-build: textures
	$(MAKE) -C editor

# nengine.app: double-click to open the editor (tools/make_mac_app.py)
app:
	python3 tools/make_mac_app.py



# The Blender add-on as a zip for Blender's Install from Disk: build/nengine_blender.zip
blender:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/nengine_blender.zip
	cd tools/blender && zip -rq ../../$(BUILD)/nengine_blender.zip nengine -x '*__pycache__*' '*.pyc' '*.DS_Store'
	@echo "Blender add-on: $(BUILD)/nengine_blender.zip (Blender: Edit > Preferences > Add-ons > Install from Disk)"

.PHONY: deploy blender

SD_ROOT ?= $(shell find /Volumes -maxdepth 1 -type d -name "NO NAME" -print -quit)

deploy:
	$(call USE_GAME,wii)
	$(MAKE) -C platform/wii deploy SD_ROOT="$(SD_ROOT)"