/* Shared by all of Clove's apps: themes, drawing, text and small saved files. */
#include "look.h"
#include <mupdf/ucdn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef __ANDROID__
#include <sys/syscall.h>
#endif
#include <unistd.h>

/* For book pages. The apps themselves use look.c. */
const Theme THEMES[NTHEMES] = {
    { "Light", 0xFBFAF7, 0x1C1C1E, 0x8A8983, 0xEDEBE5, 0x9A6A3A },
    { "Sepia", 0xF3E7D0, 0x46372A, 0x9A866B, 0xE7D7BA, 0x9C5F2E },
    { "Dark",  0x121316, 0xC9C7C1, 0x74746F, 0x22242A, 0xC79A62 },
    { "Black", 0x000000, 0xA9A7A2, 0x62615E, 0x1B1B1D, 0xA97F4C },
};

unsigned hash(const char *s, unsigned h) { for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u; return h; }
int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
int has_ext(const char *n, const char *e) { size_t l = strlen(n), m = strlen(e); return n[0] != '.' && l > m && !strcasecmp(n + l - m, e); }

void fill(Ui *u, int x, int y, int w, int h, int rgb) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < H; j++) {
        uint8_t *p = u->pix->samples + j * u->pix->stride;
        for (int i = x < 0 ? 0 : x; i < x + w && i < W; i++) { p[i*3] = rgb >> 16; p[i*3+1] = rgb >> 8; p[i*3+2] = rgb; }
    }
}
void round_fill(Ui *u, float x, float y, float w, float h, float r, int rgb) {
    fz_context *ctx = u->ctx; fz_path *path = NULL; fz_device *dev = NULL; fz_var(path); fz_var(dev);
    float c[3] = { (rgb >> 16) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f }, k = r * 0.4477f;
    fz_try(ctx) {
        path = fz_new_path(ctx);
        fz_moveto(ctx, path, x + r, y); fz_lineto(ctx, path, x + w - r, y); fz_curveto(ctx, path, x + w - k, y, x + w, y + k, x + w, y + r);
        fz_lineto(ctx, path, x + w, y + h - r); fz_curveto(ctx, path, x + w, y + h - k, x + w - k, y + h, x + w - r, y + h);
        fz_lineto(ctx, path, x + r, y + h); fz_curveto(ctx, path, x + k, y + h, x, y + h - k, x, y + h - r);
        fz_lineto(ctx, path, x, y + r); fz_curveto(ctx, path, x, y + k, x + k, y, x + r, y); fz_closepath(ctx, path);
        dev = fz_new_draw_device(ctx, fz_identity, u->pix);
        fz_fill_path(ctx, dev, path, 0, fz_identity, fz_device_rgb(ctx), c, 1, fz_default_color_params);
        fz_close_device(ctx, dev);
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); fz_drop_path(ctx, path); }
    fz_catch(ctx) fz_report_error(ctx);
}
/* One line of interface text. Stories give us Bengali shaping and font fallback for free, but take a few
   milliseconds on the console, so finished lines are kept as greyscale masks and only tinted when drawn. */
static fz_pixmap *text_mask(Ui *u, const char *s, int w, int size, int align) {
    fz_context *ctx = u->ctx; fz_buffer *b = NULL; fz_story *st = NULL; fz_device *dev = NULL; fz_pixmap *m = NULL; char css[200], line[600]; int h = size * 14 / 10 + 1;
    fz_var(b); fz_var(st); fz_var(dev); fz_var(m);
    snprintf(css, sizeof css, "@page{margin:0}body{margin:0;font-family:Interface,sans-serif;font-weight:%s;line-height:1.35;text-align:%s}",
        align & BOLD ? "bold" : "normal", (align & 7) == RIGHT ? "right" : (align & 7) == CENTER ? "center" : "left");
    fz_rect box = { 0, 0, w, h }, got; snprintf(line, sizeof line - 4, "%s", s);
    fz_try(ctx) {
        m = fz_new_pixmap(ctx, fz_device_gray(ctx), w, h, NULL, 0); fz_clear_pixmap_with_value(ctx, m, 255);
        for (;;) {   /* too long: drop words from the end until it fits with an ellipsis */
            b = fz_new_buffer(ctx, 256); fz_append_string(ctx, b, "<body>");
            for (const char *p = line; *p; p++) {
                if (*p == '<') fz_append_string(ctx, b, "&lt;"); else if (*p == '&') fz_append_string(ctx, b, "&amp;"); else fz_append_byte(ctx, b, *p);
            }
            st = fz_new_story(ctx, b, css, size, NULL); int more = fz_place_story(ctx, st, box, &got); char *cut = strrchr(line, ' ');
            if (!more || !cut) { dev = fz_new_draw_device(ctx, fz_identity, m); fz_draw_story(ctx, st, dev, fz_identity); fz_close_device(ctx, dev); break; }
            while (cut > line && strchr(" -:,", cut[-1])) cut--;
            strcpy(cut, "\xE2\x80\xA6"); fz_drop_story(ctx, st); st = NULL; fz_drop_buffer(ctx, b); b = NULL;
        }
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); fz_drop_story(ctx, st); fz_drop_buffer(ctx, b); }
    fz_catch(ctx) { fz_report_error(ctx); fz_drop_pixmap(ctx, m); m = NULL; }
    return m;
}
static Line *line(Ui *u, const char *s, int w, int size, int align) {
    char id[40]; snprintf(id, sizeof id, "|%d|%d|%d", w, size, align); Line *l = &u->lines[0];
    for (int i = 0; i < LINES; i++) { Line *k = &u->lines[i]; if (k->text && !strcmp(k->id, id) && !strcmp(k->text, s)) { k->used = ++u->tick; return k; } if (k->used < l->used) l = k; }
    free(l->text); fz_drop_pixmap(u->ctx, l->mask); l->text = strdup(s); strcpy(l->id, id); l->mask = text_mask(u, s, w, size, align); l->used = ++u->tick; l->wide = 0;
    for (int j = 0; l->mask && j < l->mask->h; j++) { const uint8_t *m = l->mask->samples + j * l->mask->stride; for (int i = w - 1; i >= l->wide; i--) if (m[i] < 200) { l->wide = i + 1; break; } }
    return l;
}
void text(Ui *u, const char *s, int x, int y, int w, int size, int rgb, int align) {
    Line *l = line(u, s, w, size, align); if (!l->mask) return;
    int c[3] = { rgb >> 16, (rgb >> 8) & 255, rgb & 255 };
    for (int j = 0; j < l->mask->h && y + j < H; j++) {
        const uint8_t *m = l->mask->samples + j * l->mask->stride; uint8_t *d = u->pix->samples + (y + j) * u->pix->stride + x * 3;
        for (int i = 0; i < w && x + i < W; i++, d += 3) if (m[i] < 255) for (int k = 0; k < 3; k++) d[k] = (uint8_t)(c[k] + (d[k] - c[k]) * m[i] / 255);
    }
}
int text_width(Ui *u, const char *s, int w, int size, int align) { return line(u, s, w, size, align)->wide; }
void glyph(Ui *u, const char *svg, float x, float y, float size) {
    fz_context *ctx = u->ctx; fz_buffer *b = NULL; fz_display_list *l = NULL; fz_device *dev = NULL; float w, h; fz_var(b); fz_var(l); fz_var(dev);
    fz_try(ctx) {
        b = fz_new_buffer_from_copied_data(ctx, (const unsigned char *)svg, strlen(svg) + 1); b->len--; l = fz_new_display_list_from_svg(ctx, b, NULL, NULL, &w, &h);
        dev = fz_new_draw_device(ctx, fz_make_matrix(size / w, 0, 0, size / w, x, y), u->pix); fz_run_display_list(ctx, l, dev, fz_identity, fz_infinite_rect, NULL); fz_close_device(ctx, dev);
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); fz_drop_display_list(ctx, l); fz_drop_buffer(ctx, b); }
    fz_catch(ctx) fz_report_error(ctx);
}
/* How much of a pixel lies inside a rounded box, 0..1. Used for tiles, covers and the highlight ring. */
float inside(float x, float y, float w, float h, float r) {
    float dx = fz_max(fz_max(r - x, x - (w - r)), 0), dy = fz_max(fz_max(r - y, y - (h - r)), 0); float edge = fz_min(fz_min(x, w - x), fz_min(y, h - y));
    float d = dx > 0 && dy > 0 ? r - sqrtf(dx * dx + dy * dy) : edge; return d <= -.5f ? 0 : d >= .5f ? 1 : d + .5f;
}
void blend(uint8_t *d, int r, int g, int b, float k) { d[0] = (uint8_t)(d[0] + (r - d[0]) * k); d[1] = (uint8_t)(d[1] + (g - d[1]) * k); d[2] = (uint8_t)(d[2] + (b - d[2]) * k); }
/* The screen has 16-bit colour: spread the rounding so gradients and covers don't show bands. */
int dither(float v, int x, int y, int bits) {
    static const int M[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } }; int step = 1 << (8 - bits); return clamp((int)(v + (M[y & 3][x & 3] / 16.f) * step), 0, 255) & ~(step - 1);
}
uint8_t *at(Ui *u, int x, int y) { return u->pix->samples + y * u->pix->stride + x * 3; }
/* A book cover, or an empty one when px is NULL. */
void draw_cover(Ui *u, const uint8_t *px, int x, int y) {
    if (!px) { fill(u, x, y, CW, CH, look->panel); return; }
    for (int j = 0; j < CH; j++) for (int i = 0; i < CW; i++) { const uint8_t *s = px + (j * CW + i) * 3; blend(at(u, x + i, y + j), dither(s[0], i, j, 5), dither(s[1], i, j, 6), dither(s[2], i, j, 5), 1); }
}
void ui_free(Ui *u) { for (int i = 0; i < LINES; i++) { free(u->lines[i].text); fz_drop_pixmap(u->ctx, u->lines[i].mask); } fz_drop_pixmap(u->ctx, u->pix); }

/* Android's rename() needs Linux 3.15 and the console has 3.10, so call the old one directly. */
int move_file(const char *from, const char *to) {
#ifdef __ANDROID__
    return (int)syscall(__NR_rename, from, to);
#else
    return rename(from, to);
#endif
}
void write_file(const char *dir, const char *name, const char *data) {
    char p[1100], t[1110]; snprintf(p, sizeof p, "%s/%s", dir, name); snprintf(t, sizeof t, "%s.tmp", p);
    FILE *f = fopen(t, "wb"); if (!f) return;
    int ok = fputs(data, f) >= 0 && !fflush(f) && !fsync(fileno(f)); ok &= !fclose(f);
    if (ok && move_file(t, p)) ok = 0;
    if (!ok) { fprintf(stderr, "could not save %s\n", p); remove(t); }
}
char *read_file(const char *dir, const char *name) {
    char p[1100]; snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    char *b = calloc(1, 65536); size_t n = fread(b, 1, 65535, f); (void)n; fclose(f); return b;
}
int num(const char *s, const char *k, int def) {
    size_t n = strlen(k);
    for (const char *p = s; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : p) if (!strncmp(p, k, n) && p[n] == '=') return (int)strtoul(p + n + 1, NULL, 10);
    return def;
}
char *str(const char *s, const char *k) {
    size_t n = strlen(k);
    for (const char *p = s; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : p) if (!strncmp(p, k, n) && p[n] == '=') {
        p += n + 1; size_t l = strcspn(p, "\n"); char *d = malloc(l + 1); memcpy(d, p, l); d[l] = 0; return d;
    }
    return strdup("");
}

/* The interface fonts are built into the program (see fonts/). */
#define STR2(x) #x
#define STR(x) STR2(x)
#ifdef __APPLE__
#define DATA ".const_data\n"
#else
#define DATA ".section .rodata\n"
#endif
#define EMBED(name, file) __asm__(DATA ".globl " STR(__USER_LABEL_PREFIX__) #name "\n.balign 16\n" STR(__USER_LABEL_PREFIX__) #name ":\n.incbin \"fonts/" file "\"\n" \
    ".globl " STR(__USER_LABEL_PREFIX__) #name "_end\n" STR(__USER_LABEL_PREFIX__) #name "_end:\n.byte 0\n.text\n"); extern const unsigned char name[], name##_end[]
EMBED(font_medium, "PlusJakartaSans-Medium.ttf");
EMBED(font_bold, "PlusJakartaSans-Bold.ttf");
EMBED(font_bangla, "AnekBangla.ttf");
fz_font *ui_font(fz_context *ctx, const char *name, int bold) {
    if (strcmp(name, "Interface")) return NULL;
    fz_font *f = NULL; const unsigned char *d = bold ? font_bold : font_medium, *end = bold ? font_bold_end : font_medium_end;
    fz_try(ctx) { f = fz_new_font_from_memory(ctx, NULL, d, (int)(end - d), 0, 0); fz_font_flags(f)->is_serif = 0; fz_font_flags(f)->is_bold = !!bold; }
    fz_catch(ctx) fz_report_error(ctx);
    return f;
}
/* Bengali: Anek Bangla goes with sans-serif text and MuPDF's Noto Serif Bengali with serif. Both have one weight here,
   so embolden or slant them when asked. */
fz_font *load_fallback(fz_context *ctx, int script, int language, int serif, int bold, int italic) {
    if (script != UCDN_SCRIPT_BENGALI || (serif && !bold && !italic)) return NULL;
    fz_font *f = NULL; int len = 0, sub = 0;
    fz_try(ctx) {
        const unsigned char *d = font_bangla; if (serif) d = fz_lookup_noto_font(ctx, script, language, &len, &sub); else len = (int)(font_bangla_end - font_bangla);
        if (d) { f = fz_new_font_from_memory(ctx, NULL, d, len, sub, 0); fz_font_flags(f)->fake_bold = !!bold; fz_font_flags(f)->fake_italic = !!italic; }
    }
    fz_catch(ctx) fz_report_error(ctx);
    return f;
}
