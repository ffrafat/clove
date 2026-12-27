#pragma once
#include "app.h"
#include <mupdf/fitz.h>
enum { NTHEMES = 4, LINES = 96 };
enum { LEFT, RIGHT, CENTER, BOLD = 8 };                /* text(): alignment, plus BOLD */
typedef struct { const char *name; int bg, ink, dim, panel, accent; } Theme;
typedef struct { char *text, id[40]; fz_pixmap *mask; unsigned used; int wide; } Line;
typedef struct { fz_context *ctx; fz_pixmap *pix; Line lines[LINES]; unsigned tick; } Ui;
extern const Theme THEMES[NTHEMES];
unsigned hash(const char *s, unsigned h);            /* start with HASH */
#define HASH 2166136261u
int clamp(int v, int lo, int hi);
int has_ext(const char *name, const char *ext);
void fill(Ui *u, int x, int y, int w, int h, int rgb);
void round_fill(Ui *u, float x, float y, float w, float h, float r, int rgb);
void text(Ui *u, const char *s, int x, int y, int w, int size, int rgb, int align);
int text_width(Ui *u, const char *s, int w, int size, int align);      /* of a left-aligned line, drawn in a box of w */
void glyph(Ui *u, const char *svg, float x, float y, float size);       /* a small SVG picture */
float inside(float x, float y, float w, float h, float r);              /* how much of a pixel is in a rounded box, 0..1 */
void blend(uint8_t *d, int r, int g, int b, float k);
int dither(float v, int x, int y, int bits);
uint8_t *at(Ui *u, int x, int y);
enum { CW = 82, CH = 116 };                          /* cover size */
void draw_cover(Ui *u, const uint8_t *px, int x, int y);
void ui_free(Ui *u);                                 /* the context itself is the caller's */
void write_file(const char *dir, const char *name, const char *data);   /* replaces the file in one step */
int move_file(const char *from, const char *to);
char *read_file(const char *dir, const char *name);
int num(const char *s, const char *key, int def);    /* values from "key=value" lines */
char *str(const char *s, const char *key);
fz_font *ui_font(fz_context *ctx, const char *name, int bold);          /* the interface font, or NULL for other names */
fz_font *load_fallback(fz_context *ctx, int script, int language, int serif, int bold, int italic);
