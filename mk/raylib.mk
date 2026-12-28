# raylib (PC game and editor), built from the git submodule external/raylib
# into build/raylib/libraylib.a: nothing to install. Included by
# platform/pc/makefile and editor/makefile, which set TOPDIR first.
#   RAYLIB_INC     the compile flag for raylib.h (searched last: raylib's
#                  config.h and utils.h must not hide the engine's)
#   RAYLIB_LIB     the library: a link prerequisite (built when missing)
#   RAYLIB_LDLIBS  the library and what it needs from the system (and SDL, below)
#   RAYLIB_LIB_ALL raylib and SDL: the link prerequisites

RAYLIB_SRC := $(TOPDIR)/external/raylib/src
RAYLIB_OUT := $(TOPDIR)/build/raylib$(HOST_SUFFIX)
RAYLIB_LIB := $(RAYLIB_OUT)/libraylib.a
RAYLIB_INC := -idirafter $(RAYLIB_SRC)

RAYLIB_MODULES := rcore rshapes rtextures rtext rmodels utils raudio rglfw
RAYLIB_OBJS := $(RAYLIB_MODULES:%=$(RAYLIB_OUT)/%.o)
RAYLIB_CFLAGS := -O2 -std=gnu99 -w -D_GNU_SOURCE -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 \
                 -fno-strict-aliasing -I$(RAYLIB_SRC) -I$(RAYLIB_SRC)/external/glfw/include

ifeq ($(WINDOWS),1)
    RAYLIB_GLFW_LANG :=
    # -static: the game needs no MinGW DLLs next to it
    RAYLIB_LDLIBS := $(RAYLIB_LIB) -lopengl32 -lgdi32 -lwinmm -lpsapi -static
else ifeq ($(shell uname -s),Darwin)
    RAYLIB_GLFW_LANG := -x objective-c
    RAYLIB_LDLIBS := $(RAYLIB_LIB) -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
else
    RAYLIB_GLFW_LANG :=
    RAYLIB_LDLIBS := $(RAYLIB_LIB) -lGL -lm -lpthread -ldl -lrt -lX11
endif

$(RAYLIB_OUT)/rglfw.o: $(RAYLIB_SRC)/rglfw.c
	@test -f "$(RAYLIB_SRC)/raylib.h" || { echo "raylib is missing: run  git submodule update --init"; exit 1; }
	@mkdir -p $(RAYLIB_OUT)
	$(CC) $(RAYLIB_GLFW_LANG) $(RAYLIB_CFLAGS) -c $< -o $@

$(RAYLIB_OUT)/%.o: $(RAYLIB_SRC)/%.c
	@mkdir -p $(RAYLIB_OUT)
	$(CC) $(RAYLIB_CFLAGS) -c $< -o $@

$(RAYLIB_LIB): $(RAYLIB_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

$(RAYLIB_SRC)/%.c:
	@echo "raylib is missing: run  git submodule update --init"; exit 1

# SDL3 (git submodule external/SDL), for the gamepad only (src/code/pc_gamepad.c):
# raylib keeps the window, keyboard and mouse. Built once with CMake into
# build/sdl/lib/libSDL3.a, without SDL's window, sound and drawing parts.
SDL_SRC := $(TOPDIR)/external/SDL
SDL_OUT := $(TOPDIR)/build/sdl$(HOST_SUFFIX)
SDL_LIB := $(SDL_OUT)/lib/libSDL3.a
RAYLIB_INC += -idirafter $(SDL_SRC)/include
SDL_CMAKE_FLAGS := -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=OFF -DSDL_STATIC=ON \
    -DSDL_TEST_LIBRARY=OFF -DSDL_EXAMPLES=OFF -DSDL_AUDIO=OFF -DSDL_VIDEO=OFF -DSDL_RENDER=OFF \
    -DSDL_GPU=OFF -DSDL_CAMERA=OFF -DSDL_DIALOG=OFF -DSDL_TRAY=OFF -DSDL_SENSOR=OFF -DSDL_POWER=OFF \
    -DSDL_JOYSTICK=ON -DSDL_HAPTIC=ON -DSDL_HIDAPI=ON -DCMAKE_INSTALL_PREFIX=$(SDL_OUT)

ifeq ($(WINDOWS),1)
    ifeq ($(WINDOWS_CROSS),1)
        SDL_CMAKE_FLAGS += -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=$(CC) -DCMAKE_CXX_COMPILER=$(CXX) \
                           -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres
    else
        SDL_CMAKE_FLAGS += -G "MSYS Makefiles"
    endif
    RAYLIB_LDLIBS += $(SDL_LIB) -lkernel32 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lversion -luuid \
                     -ladvapi32 -lsetupapi -lshell32 -lcfgmgr32
else ifeq ($(shell uname -s),Darwin)
    SDL_CMAKE_FLAGS += -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
    RAYLIB_LDLIBS += $(SDL_LIB) -framework GameController -framework ForceFeedback -framework Carbon \
                     -framework CoreMedia -framework Foundation -weak_framework CoreHaptics
else
    RAYLIB_LDLIBS += $(SDL_LIB)
endif

# a link prerequisite next to RAYLIB_LIB
RAYLIB_LIB_ALL := $(RAYLIB_LIB) $(SDL_LIB)

$(SDL_LIB):
	@test -f "$(SDL_SRC)/CMakeLists.txt" || { echo "SDL is missing: run  git submodule update --init"; exit 1; }
	@command -v cmake >/dev/null || { echo "SDL needs CMake once: brew install cmake"; exit 1; }
	@echo "Building SDL (the gamepad part, only once)..."
	cmake -S $(SDL_SRC) -B $(SDL_OUT)/cmake $(SDL_CMAKE_FLAGS) > /dev/null
	cmake --build $(SDL_OUT)/cmake -j8
	cmake --install $(SDL_OUT)/cmake > /dev/null
