#ifndef DEBUG_H
#define DEBUG_H

#define MAX_DEBUG_TEXT 256

#include "gfx.h"
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
// #include <malloc.h>

typedef struct DebugTextEntry
{
    float x;
    float y;
    float r;
    float g;
    float b;
    char text[256];
} DebugTextEntry;


void Debug_TextRender(void);

#endif