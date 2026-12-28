# The computer that builds the PC game and the editor: its compilers and paths.
# Included by platform/pc/makefile and editor/makefile, before the rest.
#
#   macOS               clang
#   Windows (MSYS2)     gcc from MSYS2's UCRT64 shell (OS is Windows_NT there)
#   WINDOWS=1 elsewhere a Windows build with mingw-w64 (x86_64-w64-mingw32-gcc),
#                       to check that it compiles without a Windows machine; its
#                       files go to their own folders (build-windows, ...)
#
#   WINDOWS        1 for a Windows build
#   EXE            .exe on Windows
#   NATIVE_PATH    $(call NATIVE_PATH,/c/Users/me) = C:/Users/me on Windows: a
#                  path compiled into a program must be one Windows can open

ifeq ($(OS),Windows_NT)
    WINDOWS := 1
endif

ifeq ($(WINDOWS),1)
    EXE := .exe
    ifeq ($(OS),Windows_NT)
        CC := gcc
        CXX := g++
        AR := ar
        NATIVE_PATH = $(shell cygpath -m "$(1)")
    else
        WINDOWS_CROSS := 1
        CC := x86_64-w64-mingw32-gcc
        CXX := x86_64-w64-mingw32-g++
        AR := x86_64-w64-mingw32-ar
        NATIVE_PATH = $(1)
    endif
else
    EXE :=
    CC := clang
    CXX := clang++
    AR := ar
    NATIVE_PATH = $(1)
endif

# UNIX_PATH: C:/Users/me (as the editor saves it) = /c/Users/me in MSYS2: make
# cannot have a colon in a file it builds ("multiple target patterns")
ifeq ($(OS),Windows_NT)
    UNIX_PATH = $(if $(strip $(1)),$(shell cygpath -u "$(1)"))
else
    UNIX_PATH = $(1)
endif

# where a Windows check from another computer puts its files
HOST_SUFFIX := $(if $(WINDOWS_CROSS),-windows)
