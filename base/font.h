#pragma once

#include <stdbool.h>

struct Glyph
{
    int w;
    int h;
    char data[2048];
};

typedef struct Glyph Glyph;

void set_font_size(int s);
int  get_font_size(void);
// True if `s` is a font size with glyph data (0 = BIOS font, 4/5/6/10 = stroked).
bool font_has_size(int s);
int  font_line_height(void);
void font_init();

Glyph* getglyph(int c);
void print(Glyph *g);

