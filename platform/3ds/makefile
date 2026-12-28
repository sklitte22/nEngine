#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# GRAPHICS is a list of directories containing graphics files
# GFXBUILD is the directory where converted graphics files will be placed
#   If set to $(BUILD), it will statically link in the converted
#   files as if they were data files.
#
# NO_SMDH: if set to anything, no SMDH file is generated.
# ROMFS is the directory which contains the RomFS, relative to the Makefile (Optional)
# APP_TITLE is the name of the app stored in the SMDH file (Optional)
# APP_DESCRIPTION is the description of the app stored in the SMDH file (Optional)
# APP_AUTHOR is the author of the app stored in the SMDH file (Optional)
# ICON is the filename of the icon (.png), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.png
#     - icon.png
#     - <libctru folder>/default_icon.png
#---------------------------------------------------------------------------------
TOPDIR ?= $(CURDIR)/../..
ifeq ($(OS),Windows_NT)
    # MSYS2 hands Windows programs (the editor) C:/... paths in the environment
    override TOPDIR := $(shell cygpath -u "$(TOPDIR)")
endif
BLH ?= $(CURDIR)/../..
# The game project (tables, actors, config, assets): from the root makefile, or
# the one picked last (make game GAME=...).
GAME ?= $(shell cat "$(TOPDIR)/.nengine_game" 2>/dev/null)
export GAME
# GAME_NAME: the folder on the card (sd:/3ds/<name>/) and the title in the 3DS menu
-include $(TOPDIR)/platform/game_name.mk
APP_TITLE := $(GAME_NAME)

SOURCES     :=  source $(TOPDIR)/source $(TOPDIR)/src/code
INCLUDES    :=  include source $(TOPDIR)/include $(TOPDIR)/src $(GAME) $(GAME)/assets

TARGET		:=	$(notdir $(CURDIR))
BUILD		:=	build
DATA		:=	data
GRAPHICS	:=	gfx
GFXBUILD	:=	$(BUILD)
# romfs: a copy of what the game reads from $(GAME)/assets, made by
# platform/sync_assets.sh on every build (no editor files, no loose .nanm
# where a .nanp pack was built).
ROMFS 		:=	$(CURDIR)/romfs

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS	:=	-g -Wall -O2 -mword-relocations \
			-ffunction-sections \
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -D__3DS__ -DPLATFORM_3DS -DNENGINE_APP_NAME='"$(GAME_NAME)"'
ifeq ($(RELEASE),1)
    CFLAGS += -DNE_RELEASE
endif

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS	:= -lcitro3d -lctru -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(CTRULIB)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)

export VPATH := $(CURDIR)/source \
                $(TOPDIR)/source \
                $(shell find $(TOPDIR)/src -type d 2>/dev/null) \
                $(shell find $(GAME)/actors $(GAME)/cutscenes $(GAME)/cameras $(GAME)/assets $(wildcard $(GAME)/audio_*) -type d 2>/dev/null) \
                $(foreach dir,$(DATA),$(CURDIR)/$(dir)) \
                $(foreach dir,$(TEXTURES),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

# (not an audio pack's editor/ folder: those are the editor's)
SOURCES     := source $(TOPDIR)/source $(TOPDIR)/src/code $(TOPDIR)/src/gfx $(shell find $(GAME)/actors $(GAME)/cutscenes $(GAME)/cameras $(GAME)/assets $(wildcard $(GAME)/audio_*) -type d -not -path "*/editor*" 2>/dev/null)
CFILES := $(notdir $(shell \
    find source $(TOPDIR)/source $(TOPDIR)/src $(GAME)/actors $(GAME)/cutscenes $(GAME)/cameras $(GAME)/assets $(wildcard $(GAME)/audio_*) \
    -type f -name "*.c" 2>/dev/null \
    | grep -v -E "(wii_gfx|pc_gfx)\.c$$" \
))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHLISTFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
GFXFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
ifeq ($(GFXBUILD),$(BUILD))
#---------------------------------------------------------------------------------
export T3XFILES :=  $(GFXFILES:.t3s=.t3x)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
export ROMFS_T3XFILES	:=	$(patsubst %.t3s, $(GFXBUILD)/%.t3x, $(GFXFILES))
export T3XHFILES		:=	$(patsubst %.t3s, $(BUILD)/%.h, $(GFXFILES))
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES_SOURCES 	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES)) \
			$(PICAFILES:.v.pica=.shbin.o) $(SHLISTFILES:.shlist=.shbin.o) \
			$(addsuffix .o,$(T3XFILES))

export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES	:=	$(PICAFILES:.v.pica=_shbin.h) $(SHLISTFILES:.shlist=_shbin.h) \
			$(addsuffix .h,$(subst .,_,$(BINFILES))) \
			$(GFXFILES:.t3s=.h)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(if $(filter /%,$(dir)),$(dir),$(CURDIR)/$(dir))) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(if $(NO_SMDH),,$(OUTPUT).smdh) $(CURDIR)/$(BUILD)/romfs.stamp

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.png)
	ifneq (,$(findstring $(TARGET).png,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).png
	else
		ifneq (,$(findstring icon.png,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.png
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_SMDH)),)
	export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
endif

ifneq ($(ROMFS),)
	export _3DSXFLAGS += --romfs=$(ROMFS)
endif

.PHONY: all clean

#---------------------------------------------------------------------------------
all: $(BUILD) $(GFXBUILD) $(DEPSDIR) $(ROMFS_T3XFILES) $(T3XHFILES) romfs
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

$(BUILD):
	@mkdir -p $@

# The .3dsx holds the romfs, so it is made again when romfs.stamp is newer:
# the stamp is touched only when the sync changed something.
.PHONY: romfs
romfs: $(BUILD)
	@$(TOPDIR)/platform/sync_assets.sh "$(GAME)/assets" "$(ROMFS)" > $(BUILD)/romfs.changes
	@if [ -s $(BUILD)/romfs.changes ] || [ ! -f $(BUILD)/romfs.stamp ]; then \
		echo "romfs: $$(wc -l < $(BUILD)/romfs.changes | tr -d ' ') files changed"; touch $(BUILD)/romfs.stamp; fi

ifneq ($(GFXBUILD),$(BUILD))
$(GFXBUILD):
	@mkdir -p $@
endif

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf $(GFXBUILD)

run: 
	make && open -a Azahar $(OUTPUT).3dsx

#---------------------------------------------------------------------------------
# Copy to the SD card: sd:/3ds/<game name>/<game name>.3dsx (the assets are inside it, in romfs).
# The Homebrew Launcher lists it from there.
SD_ROOT ?= /Volumes/SDCARD
N3DS_DIR := $(SD_ROOT)/3ds/$(GAME_NAME)

.PHONY: deploy

deploy:
	@test -d "$(SD_ROOT)" || (echo "SD card not mounted at $(SD_ROOT)"; exit 1)
	@test -f "$(OUTPUT).3dsx" || (echo "$(TARGET).3dsx not found"; exit 1)
	@mkdir -p "$(N3DS_DIR)"
	@cp -X "$(OUTPUT).3dsx" "$(N3DS_DIR)/$(GAME_NAME).3dsx"
	@rm -f "$(N3DS_DIR)/._$(GAME_NAME).3dsx"
	@test -f "$(SD_ROOT)/3ds/dspfirm.cdc" || echo "Note: no sd:/3ds/dspfirm.cdc - the game will be silent (run DSP1 once on the 3DS)"
	@echo "Nengine successfully deployed to 3DS! ($(N3DS_DIR))"
	@# Written out and ejected: a card pulled before macOS has flushed it can hold a half-written boot file.
	@sync
	@diskutil eject "$(SD_ROOT)" >/dev/null 2>&1 && echo "SD card ejected: safe to take out." || echo "Eject the SD card before taking it out."
#---------------------------------------------------------------------------------
$(GFXBUILD)/%.t3x	$(BUILD)/%.h	:	%.t3s
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@tex3ds -i $< -H $(BUILD)/$*.h -d $(DEPSDIR)/$*.d -o $(GFXBUILD)/$*.t3x

#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)

$(OFILES_SOURCES) : $(HFILES)

# The game's tables that exist: engine code includes some only if they do
# (__has_include), and a .d file never names a header that was missing. So
# when a table appears or goes, its users are built again (this stamp).
GAME_TABLES := $(notdir $(wildcard $(GAME)/tables/*.h))
ifneq ($(shell cat "$(DEPSDIR)/.tables" 2>/dev/null),$(GAME_TABLES))
$(shell mkdir -p "$(DEPSDIR)"; echo "$(GAME_TABLES)" > "$(DEPSDIR)/.tables")
endif
$(OFILES_SOURCES): $(DEPSDIR)/.tables

$(OUTPUT).elf	:	$(OFILES)

#---------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
.PRECIOUS	:	%.t3x %.shbin
#---------------------------------------------------------------------------------
%.t3x.o	%_t3x.h :	%.t3x
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

#---------------------------------------------------------------------------------
%.shbin.o %_shbin.h : %.shbin
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------