CXX = clang++
CC = clang
# Absolute so the object files always land in the same place under build/
# (with a relative TOPDIR, build/../src/x.o ended up in editor/src/).
TOPDIR ?= $(abspath ..)
# The game project (tables, actors, config, assets): from the root makefile, or
# the one picked last (make game GAME=...). The editor is built for one game,
# like the game itself: its actors are compiled in.
GAME ?= $(shell cat "$(TOPDIR)/.nengine_game" 2>/dev/null)
# no project picked yet, or it is gone: the stand-in (the start screen only)
ifeq ($(wildcard $(GAME)/tables/scene_table.h),)
    override GAME := $(TOPDIR)/template/none
endif
GAME_FLAGS = -I$(GAME) -I$(GAME)/assets -DNENGINE_ASSET_DIR='"$(GAME)/assets/"' -DNENGINE_GAME_DIR='"$(GAME)"' -DNENGINE_TOP_DIR='"$(TOPDIR)"'

CXXFLAGS = -std=c++17 -MMD -MP -Wall -Wextra -fsanitize=address -g -D__PC__ -D__EDITOR__ -Ithird_party \
           -Ivendor/imgui \
           -Ivendor/rlImGui \
           $(RAYLIB_INC) \
           -Iexternal/nativefiledialog-extended/src/include \
           -I$(TOPDIR)/include \
           -I$(TOPDIR)/src \
           $(GAME_FLAGS) \
           -Iinclude 

CFLAGS = -MMD -MP -Wall -Wextra -std=gnu99 -fsanitize=address -g -D__PC__ -D__EDITOR__ \
         $(RAYLIB_INC) \
         -Iexternal/nativefiledialog-extended/src/include \
         -I$(TOPDIR)/include \
         -I$(TOPDIR)/src \
         $(GAME_FLAGS) \
         -Iinclude

LDFLAGS = -fsanitize=address -g $(RAYLIB_LDLIBS) -framework UniformTypeIdentifiers

BUILD_DIR = build
TARGET = $(BUILD_DIR)/editor

# Every core (make -j1 to turn it off)
NPROC := $(shell sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
ifeq ($(filter -j%,$(MAKEFLAGS)),)
    MAKEFLAGS += -j$(NPROC)
endif

# The objects belong to one game (its actors and tables are compiled in):
# another game starts the build over.
ifneq ($(shell cat $(BUILD_DIR)/.game 2>/dev/null),$(GAME))
$(shell rm -rf $(BUILD_DIR); mkdir -p $(BUILD_DIR); echo "$(GAME)" > $(BUILD_DIR)/.game)
endif

SRCS_OBJC = external/nativefiledialog-extended/src/nfd_cocoa.m src/window_mac.m

# ImGui's files by name (a search of vendor/ would pull in its FreeType parts)
SRCS_CPP = src/main.cpp \
           src/viewport.cpp \
           src/draw.cpp \
           src/lights.cpp \
           src/export.cpp \
           src/scene.cpp \
           src/model.cpp \
           src/actor.cpp \
           src/actor_preview.cpp \
           src/actor_create.cpp \
           src/hierarchy.cpp \
           src/select.cpp \
           src/cam.cpp \
           src/editor_cutscenes.cpp \
           src/cs_func_editor.cpp \
           src/camera_editor.cpp \
           src/sd_deploy.cpp \
           src/ui_state.cpp \
           src/music_editor.cpp \
           src/wav_editor.cpp \
           src/inspector.cpp \
           src/material_editor.cpp src/undo.cpp src/templates.cpp src/layout.cpp src/collision_view.cpp src/project.cpp src/hud_editor.cpp src/atlas_editor.cpp src/setup_check.cpp src/input_editor.cpp \
           src/sound_editor.cpp src/seq_song.cpp src/rooms.cpp \
           vendor/imgui/imgui.cpp \
           vendor/imgui/imgui_draw.cpp \
           vendor/imgui/imgui_tables.cpp \
           vendor/imgui/imgui_widgets.cpp \
           vendor/imgui/imgui_demo.cpp \
           vendor/rlImGui/rlImGui.cpp \

# every .c of the engine and the game (actors, cutscenes, assets, audio packs)
SRCS_C = $(shell find $(TOPDIR)/src $(GAME)/actors $(GAME)/cutscenes $(GAME)/cameras $(GAME)/assets $(wildcard $(GAME)/audio_*) \
         -name "*.c" 2>/dev/null \
         | grep -v -E "3ds_gfx\.c|wii_gfx\.c")

# a game's audio pack can bring editor tools: audio_*/editor/*.cpp
SRCS_CPP += $(shell find $(wildcard $(GAME)/audio_*) -path "*/editor/*.cpp" 2>/dev/null)

OBJS_CPP = $(patsubst %.cpp, $(BUILD_DIR)/%.o, $(SRCS_CPP))
OBJS_OBJC = $(patsubst %.m, $(BUILD_DIR)/%.o, $(SRCS_OBJC))
OBJS_C   = $(patsubst %.c, $(BUILD_DIR)/%.o, $(SRCS_C))
OBJS     = $(OBJS_CPP) $(OBJS_C) $(OBJS_OBJC)

all: $(TARGET)

include $(TOPDIR)/mk/raylib.mk

$(TARGET): $(OBJS) $(RAYLIB_LIB_ALL)
	@mkdir -p $(@D)
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.m
	@mkdir -p $(@D)
	$(CC) -ObjC $(CFLAGS) -c $< -o $@

run r: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean run r

# The game's tables that exist: engine code includes some only if they do
# (__has_include), and a .d file never names a header that was missing. So
# when a table appears or goes, its users are built again (this stamp).
GAME_TABLES := $(notdir $(wildcard $(GAME)/tables/*.h))
ifneq ($(shell cat "$(BUILD_DIR)/.tables" 2>/dev/null),$(GAME_TABLES))
$(shell mkdir -p "$(BUILD_DIR)"; echo "$(GAME_TABLES)" > "$(BUILD_DIR)/.tables")
endif
$(OBJS_C) $(OBJS_CPP): $(BUILD_DIR)/.tables

# Header dependencies (-MMD): a change in a .h rebuilds everything that uses it.
-include $(OBJS:.o=.d)
