#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
.SECONDARY:
#---------------------------------------------------------------------------------
ifeq ($(strip $(DEVKITPPC)),)
$(error "Please set DEVKITPPC in your environment. export DEVKITPPC=<path to>devkitPPC")
endif

include $(DEVKITPPC)/wii_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TOPDIR ?= $(CURDIR)/../..
ifeq ($(OS),Windows_NT)
    # MSYS2 hands Windows programs (the editor) C:/... paths in the environment
    override TOPDIR := $(shell cygpath -u "$(TOPDIR)")
endif
# The game project (tables, actors, config, assets): from the root makefile, or
# the one picked last (make game GAME=...).
GAME ?= $(shell cat "$(TOPDIR)/.nengine_game" 2>/dev/null)
export GAME
# GAME_NAME: the folder on the card (sd:/apps/<name>/)
-include $(TOPDIR)/platform/game_name.mk

SOURCES     :=  source $(TOPDIR)/source $(TOPDIR)/src/code $(GAME)/assets
INCLUDES    :=  include $(TOPDIR)/include $(TOPDIR)/src $(GAME) $(GAME)/assets
TARGET		:=	boot
BUILD		:=	build
DATA		:=
TEXTURES	:=	textures

SD_ROOT ?= /Volumes/SDCARD
WII_DIR := $(SD_ROOT)/apps/$(GAME_NAME)
DOL := $(OUTPUT).dol


#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

CFLAGS = -g -O2 -Wall $(MACHDEP) $(INCLUDE) -D__WII__ -DHW_RVL -DNENGINE_APP_NAME='"$(GAME_NAME)"'
CXXFLAGS	=	$(CFLAGS)

LDFLAGS	=	-g $(MACHDEP) -Wl,-Map,$(notdir $@).map

ifeq ($(WII_BUILD),1)
    CFLAGS += -D__WII_BUILD__
endif
ifeq ($(RELEASE),1)
    CFLAGS += -DNE_RELEASE
endif

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS    :=  -lfat -lwiiuse -lbte -logc -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:=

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
#---------------------------------------------------------------------------------
# automatically build a list of object files for our project
#---------------------------------------------------------------------------------
CFILES := $(notdir $(shell \
    find source $(TOPDIR)/source $(TOPDIR)/src $(GAME)/actors $(GAME)/cutscenes $(GAME)/cameras $(GAME)/assets $(wildcard $(GAME)/audio_*) \
    -type f -name "*.c" 2>/dev/null \
    | grep -v -E "(3ds_gfx|pc_gfx)\.c$$" \
))
CPPFILES    :=  $(notdir $(wildcard source/*.cpp $(TOPDIR)/source/*.cpp $(TOPDIR)/src/code/*.cpp))
sFILES      :=  $(notdir $(wildcard source/*.s $(TOPDIR)/source/*.s $(TOPDIR)/src/code/*.s))
SFILES      :=  $(notdir $(wildcard source/*.S $(TOPDIR)/source/*.S $(TOPDIR)/src/code/*.S))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))
SCFFILES	:=	$(foreach dir,$(TEXTURES),$(notdir $(wildcard $(dir)/*.scf)))
TPLFILES	:=	$(SCFFILES:.scf=.tpl)

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
	export LD	:=	$(CC)
else
	export LD	:=	$(CXX)
endif

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES)) $(addsuffix .o,$(TPLFILES))
export OFILES_SOURCES := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(sFILES:.s=.o) $(SFILES:.S=.o)
export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES := $(addsuffix .h,$(subst .,_,$(BINFILES))) $(addsuffix .h,$(subst .,_,$(TPLFILES)))

#---------------------------------------------------------------------------------
# build a list of include paths
#---------------------------------------------------------------------------------
export INCLUDE  :=  $(foreach dir,$(INCLUDES),-I$(dir)) \
                    $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                    -I$(CURDIR)/$(BUILD) \
                    -I$(LIBOGC_INC)

#---------------------------------------------------------------------------------
# build a list of library paths
#---------------------------------------------------------------------------------
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib) \
					-L$(LIBOGC_LIB)

export OUTPUT	:=	$(CURDIR)/$(TARGET)
.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).dol
#---------------------------------------------------------------------------------
# Dolphin's SD card (sd:/ in the game) is filled from a COPY of the game's
# assets in build/dolphin_sd, never from assets/ itself: Dolphin writes its SD
# image back into the sync folder when it stops, and pointed at assets/ that
# can wipe the project. -C sets it for this run only (not saved in Dolphin).
DOLPHIN_SD := $(CURDIR)/build/dolphin_sd
run:
	@if pgrep -x Dolphin >/dev/null 2>&1; then echo "Dolphin is running: close it first (two share one SD image)"; exit 1; fi
	make
	@$(TOPDIR)/platform/sync_assets.sh "$(GAME)/assets" "$(DOLPHIN_SD)" >/dev/null
	open -n -a Dolphin --args -e "$(abspath $(OUTPUT).dol)" \
		-C "Dolphin.Core.WiiSDCardEnableFolderSync=True" \
		-C "Dolphin.General.WiiSDCardSyncFolder=$(DOLPHIN_SD)"


#---------------------------------------------------------------------------------
.PHONY: deploy

deploy:
	@test -d "$(SD_ROOT)" || (echo "SD card not mounted at $(SD_ROOT)"; exit 1)
	@test -f "$(CURDIR)/boot.dol" || (echo "boot.dol not found"; exit 1)
	@mkdir -p "$(WII_DIR)"
	@cp -X "$(CURDIR)/boot.dol" "$(WII_DIR)/boot.dol"
	@# Only what the game reads: editor files (.nproj, .h/.c, hex) stay home.
	@# -rt + modify-window: FAT has no owners and 2 s timestamps, so unchanged files are skipped.
	@# --delete: files removed from assets/ are removed from the card's copy too (only in apps/<game name>/assets).
	@# platform/sync_assets.sh also leaves out loose .nanm where a .nanp pack was built.
	@$(TOPDIR)/platform/sync_assets.sh "$(GAME)/assets" "$(WII_DIR)/assets" --modify-window=2
	@rm -f "$(WII_DIR)/._boot.dol" "$(WII_DIR)/boot.elf"
	@echo "Nengine successfully deployed to Wii!"
	@# Written out and ejected: a card pulled before macOS has flushed it can hold a half-written boot file.
	@sync
	@diskutil eject "$(SD_ROOT)" >/dev/null 2>&1 && echo "SD card ejected: safe to take out." || echo "Eject the SD card before taking it out."
#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).dol: $(OUTPUT).elf
$(OUTPUT).elf: $(OFILES)

$(OFILES_SOURCES) : $(HFILES)

# The game's tables that exist: engine code includes some only if they do
# (__has_include), and a .d file never names a header that was missing. So
# when a table appears or goes, its users are built again (this stamp).
GAME_TABLES := $(notdir $(wildcard $(GAME)/tables/*.h))
ifneq ($(shell cat "$(DEPSDIR)/.tables" 2>/dev/null),$(GAME_TABLES))
$(shell mkdir -p "$(DEPSDIR)"; echo "$(GAME_TABLES)" > "$(DEPSDIR)/.tables")
endif
$(OFILES_SOURCES): $(DEPSDIR)/.tables

#---------------------------------------------------------------------------------
# This rule links in binary data with the .bin extension
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
%.tpl.o	%_tpl.h :	%.tpl
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)


-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------