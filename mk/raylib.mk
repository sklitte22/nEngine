# raylib (PC game and editor), built from the git submodule external/raylib
# into build/raylib/libraylib.a: nothing to install. Included by
# platform/pc/makefile and editor/makefile, which set TOPDIR first.
#   RAYLIB_INC     the compile flag for raylib.h (searched last: raylib's
#                  config.h and utils.h must not hide the engine's)
#   RAYLIB_LIB     the library: a link prerequisite (built when missing)
#   RAYLIB_LDLIBS  the library and what it needs from the system

RAYLIB_SRC := $(TOPDIR)/external/raylib/src
RAYLIB_OUT := $(TOPDIR)/build/raylib
RAYLIB_LIB := $(RAYLIB_OUT)/libraylib.a
RAYLIB_INC := -idirafter $(RAYLIB_SRC)

RAYLIB_MODULES := rcore rshapes rtextures rtext rmodels utils raudio rglfw
RAYLIB_OBJS := $(RAYLIB_MODULES:%=$(RAYLIB_OUT)/%.o)
RAYLIB_CFLAGS := -O2 -std=gnu99 -w -D_GNU_SOURCE -DPLATFORM_DESKTOP_GLFW -DGRAPHICS_API_OPENGL_33 \
                 -fno-strict-aliasing -I$(RAYLIB_SRC) -I$(RAYLIB_SRC)/external/glfw/include

ifeq ($(shell uname -s),Darwin)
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
	ar rcs $@ $^

$(RAYLIB_SRC)/%.c:
	@echo "raylib is missing: run  git submodule update --init"; exit 1
