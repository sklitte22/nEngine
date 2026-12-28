# TOPDIR: from the root makefile, or found when make runs in platform/pc
TOPDIR ?= $(abspath ../..)
ifeq ($(OS),Windows_NT)
    # MSYS2 hands Windows programs (the editor) C:/... paths in the environment
    override TOPDIR := $(shell cygpath -u "$(TOPDIR)")
endif
# The game project (tables, actors, config, assets): from the root makefile, or
# the one picked last (make game GAME=...).
GAME ?= $(shell cat "$(TOPDIR)/.nengine_game" 2>/dev/null)

include $(TOPDIR)/mk/host.mk
override GAME := $(call UNIX_PATH,$(GAME))
IMGUI = $(TOPDIR)/editor/vendor/imgui
RLIMGUI = $(TOPDIR)/editor/vendor/rlImGui
CFLAGS = -MMD -MP -Wall -Wextra -std=gnu99 $(RAYLIB_INC) -I$(TOPDIR)/include -I$(TOPDIR)/src -Iinclude -I$(GAME) -I$(GAME)/assets -D__PC__ \
         -DNENGINE_ASSET_DIR='"$(call NATIVE_PATH,$(GAME))/assets/"' 
ifeq ($(RELEASE),1)
    CFLAGS += -DNE_RELEASE -O2
endif

BUILD_DIR = build$(HOST_SUFFIX)
TARGET = $(BUILD_DIR)/game$(EXE)

# sources: platform/pc and the shared folders
# the engine (src/) and the game (its actors and the C files among its assets)
SRCS = $(shell find source $(TOPDIR)/src $(GAME)/actors $(GAME)/cutscenes $(GAME)/cameras $(GAME)/assets $(wildcard $(GAME)/audio_*) -name "*.c" 2>/dev/null | grep -v -E "3ds_gfx\.c|wii_gfx\.c")

# F1 field lists, made from the actors' structs (only rewritten when they change)
GEN_DIR = $(BUILD_DIR)/gen
GEN_OUT := $(shell python3 gen_actor_fields.py "$(GAME)" "$(TOPDIR)" "$(GEN_DIR)" 1>&2; echo ok)
SRCS += $(wildcard $(GEN_DIR)/*_fields.c)

# Genererer objektfiler i build/-mappen lokalt i platform/pc/
OBJS = $(patsubst %.c, $(BUILD_DIR)/%.o, $(filter %.c, $(SRCS)))

# Dev tools (F1, pc_devtools.cpp): ImGui + rlImGui from the editor's vendor folder.
CXXFLAGS = -MMD -MP -std=c++17 -Wall -Wextra $(RAYLIB_INC) -I$(TOPDIR)/include -I$(TOPDIR)/src -Isource \
           -I$(GAME) -I$(GAME)/assets -I$(IMGUI) -I$(RLIMGUI) -D__PC__ -Wno-missing-field-initializers
ifeq ($(RELEASE),1)
    CXXFLAGS += -DNE_RELEASE -O2
endif
VENDOR_CPP = $(IMGUI)/imgui.cpp $(IMGUI)/imgui_draw.cpp $(IMGUI)/imgui_tables.cpp $(IMGUI)/imgui_widgets.cpp \
             $(RLIMGUI)/rlImGui.cpp
OBJS += $(patsubst %.cpp, $(BUILD_DIR)/%.o, $(shell find source -name "*.cpp"))
# C++ files of a game's audio pack (audio_*), if it has any
AUDIO_PACKS = $(wildcard $(GAME)/audio_*)
OBJS += $(if $(AUDIO_PACKS),$(patsubst %.cpp, $(BUILD_DIR)/%.o, $(shell find $(AUDIO_PACKS) -name "*.cpp" -not -path "*/editor/*" 2>/dev/null)))
OBJS += $(patsubst $(TOPDIR)/%.cpp, $(BUILD_DIR)/vendor/%.o, $(VENDOR_CPP))

all: $(TARGET)

include $(TOPDIR)/mk/raylib.mk

$(TARGET): $(OBJS) $(RAYLIB_LIB_ALL)
	@mkdir -p $(@D)
ifeq ($(WINDOWS),1)
	@# Windows cannot write over a program that runs, but can rename it: move it aside
	@[ ! -f $@ ] || mv -f $@ $@.old 2>/dev/null || true
endif
	$(CXX) $(OBJS) -o $(TARGET) $(RAYLIB_LDLIBS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/vendor/%.o: $(TOPDIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -w -c $< -o $@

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
$(OBJS): $(BUILD_DIR)/.tables

# Header dependencies (-MMD): a change in a .h rebuilds everything that uses it.
-include $(OBJS:.o=.d)