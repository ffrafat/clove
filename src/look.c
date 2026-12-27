#include "look.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const Look LOOKS[2] = {
    { "Ink",   0x000000, 0xFFFFFF, 0x000000, 0xD8D8D8, 0x9A9A9A, 0x1A1A1A, 0x303030, 0xFF5A4A },
    { "Paper", 0xFFFFFF, 0x000000, 0xFFFFFF, 0x303030, 0x585858, 0xEAEAEA, 0xD0D0D0, 0xC62A1C },
};
const Look *look = &LOOKS[0]; int strip_shown = 1; static char dir_[1024];

void put_num(const char *dir, const char *file, const char *key, int value) {
    char *old = read_file(dir, file), out[8192]; size_t n = 0, k = strlen(key);
    for (char *p = old; p && *p; ) { size_t l = strcspn(p, "\n"); if ((strncmp(p, key, k) || p[k] != '=') && l && n + l + 40 < sizeof out) { memcpy(out + n, p, l); n += l; out[n++] = '\n'; } p += l + (p[l] == '\n'); }
    snprintf(out + n, sizeof out - n, "%s=%d\n", key, value); write_file(dir, file, out); free(old);
}
void look_open(const char *dir) {                      /* Clove 0.1 had three themes, of which number 2 was the light one */
    snprintf(dir_, sizeof dir_, "%s", dir ? dir : ""); char *s = dir ? read_file(dir, "home.txt") : NULL; look = &LOOKS[!!num(s, "paper", num(s, "theme", 0) == 2)]; strip_shown = !!num(s, "strip", 1); free(s);
}
void look_next(void) { look = &LOOKS[look == LOOKS]; if (*dir_) put_num(dir_, "home.txt", "paper", look != LOOKS); }
void strip_toggle(void) { strip_shown = !strip_shown; if (*dir_) put_num(dir_, "home.txt", "strip", strip_shown); }

/* Icons: outlines on a 24x24 grid. A tiny circle is a dot. */
#define P(d) "<path d='" d "'/>"
#define O(x, y, r) "<circle cx='" x "' cy='" y "' r='" r "'/>"
const char I_BOOK[] = P("M12 6.500C10 5 7 4.500 3 4.500v13.500c4 0 7 .5 9 2 2-1.500 5-2 9-2V4.500c-4 0-7 .5-9 2z") P("M12 6.500V20");
const char I_PAD[] = P("M7.500 6.500h9a5 5 0 0 1 4.900 4.200l.8 4.800a2.600 2.600 0 0 1-4.600 2l-1.800-2.300H8.200l-1.800 2.300a2.600 2.600 0 0 1-4.600-2l.8-4.800A5 5 0 0 1 7.500 6.500z") P("M8 9v3.800M6.100 10.900h3.800") O("14.800", "12.200", ".25") O("17.300", "9.700", ".25");
const char I_CLOVE[] = P("M12.600 2.500c.3 3 1.300 4.700 3.200 6.900 1.900 2.200 3.200 4 3.200 6.500 0 3.500-3 5.600-7 5.600s-7-2.100-7-5.600c0-3.700 3.700-6.100 5.300-9 .8-1.400 1.600-2.700 2.300-4.400z") P("M12.300 11c-.3 2.500-2.300 3.900-2.300 6.500");
const char I_NOTE[] = P("M9 17.500V5.500l11-2v12") O("6.200", "17.500", "2.800") O("17.200", "15.500", "2.800");
const char I_SLIDERS[] = P("M3.500 7.500h9M17.500 7.500h3M3.500 16.500h3M11.500 16.500h9") O("15", "7.500", "2.500") O("9", "16.500", "2.500");
const char I_STICK[] = P("M12 9.200v5.300") O("12", "6", "3.200") "<rect x='3.500' y='14.500' width='17' height='6' rx='2'/>";
const char I_CHAT[] = P("M5.500 4h13a3 3 0 0 1 3 3v7a3 3 0 0 1-3 3H12l-4.500 3.500V17h-2a3 3 0 0 1-3-3V7a3 3 0 0 1 3-3z") P("M8.500 11.600c1.900 2 5.100 2 7 0") O("9", "8.300", ".25") O("15", "8.300", ".25");
const char I_PLAY[] = P("M7.500 4.800v14.400L19 12z"), I_PAUSE[] = P("M8.500 5.500v13M15.500 5.500v13");
const char I_NEXT[] = P("M6 5.500v13L15.500 12zM18.500 5.500v13"), I_PREV[] = P("M18 5.500v13L8.500 12zM5.500 5.500v13");
const char I_MIX[] = P("M3 7h3.500c5 0 6 10 11 10H21M3 17h3.500c1.700 0 2.900-1.200 3.900-2.700M13.600 9.700C14.600 8.200 15.800 7 17.500 7H21M18.500 4.500 21 7l-2.500 2.500M18.500 14.500 21 17l-2.500 2.500");
#define LOOP "M17 3.500 20 6.500l-3 3M4 11.500v-1a4 4 0 0 1 4-4h12M7 20.500l-3-3 3-3M20 12.500v1a4 4 0 0 1-4 4H4"
const char I_LOOP[] = P(LOOP), I_ONE[] = P(LOOP) P("M11.300 10.600 12.500 10v4.200");
const char I_POWER[] = P("M12 3.500v8M7.200 6.600a7.500 7.500 0 1 0 9.600 0"), I_RESTART[] = P("M19.300 13.500a7.500 7.500 0 1 1-1.900-6.300l2.100 2.100M19.700 4.600v4.800h-4.800");
const char I_MOON[] = P("M19.800 14.300A8 8 0 0 1 9.700 4.200a8 8 0 1 0 10.100 10.100z"), I_HOUSE[] = P("M4 11l8-7 8 7v8a1.500 1.500 0 0 1-1.500 1.500h-4v-6h-5v6h-4A1.500 1.500 0 0 1 4 19z");

/* Drawing an outline takes a few milliseconds on the console, so each one is kept as a mask and only coloured when drawn. */
void icon(Ui *u, const char *paths, float fx, float fy, float fsize, int rgb) {
    static struct { const char *paths; int size; uint8_t *mask; } kept[48]; static int n; int x = (int)fx, y = (int)fy, size = (int)fsize, i = 0; fz_context *ctx = u->ctx;
    while (i < n && (kept[i].paths != paths || kept[i].size != size)) i++;
    if (i == n) {
        char s[1500]; snprintf(s, sizeof s, "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'><g fill='none' stroke='#000' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>%s</g></svg>", paths);
        Ui t = { .ctx = ctx }; fz_try(ctx) t.pix = fz_new_pixmap(ctx, fz_device_gray(ctx), size, size, NULL, 0); fz_catch(ctx) { fz_report_error(ctx); return; }
        fz_clear_pixmap_with_value(ctx, t.pix, 255); glyph(&t, s, 0, 0, size); uint8_t *m = malloc(size * size); for (int j = 0; j < size; j++) memcpy(m + j * size, t.pix->samples + j * t.pix->stride, size); fz_drop_pixmap(ctx, t.pix);
        if (n == 48) { free(kept[0].mask); i = 0; } else n++;
        kept[i].paths = paths; kept[i].size = size; kept[i].mask = m;
    }
    const uint8_t *m = kept[i].mask; for (int j = 0; j < size; j++) for (int k = 0; k < size; k++, m++) if (*m < 255 && x + k >= 0 && x + k < W && y + j >= 0 && y + j < H) blend(at(u, x + k, y + j), rgb >> 16, rgb >> 8 & 255, rgb & 255, 1 - *m / 255.f);
}
void ground(Ui *u) { fill(u, 0, 0, W, H, look->ground); }
void title(Ui *u, const char *s, const char *right) { text(u, s, MARGIN, 22, right ? 460 : W - 2 * MARGIN, TITLE, look->ink, LEFT | BOLD); if (right) text(u, right, 504, 32, 100, LABEL, look->dim, RIGHT); }
void title_battery(Ui *u, const char *s, int percent) { char b[16]; snprintf(b, sizeof b, "%d%%", percent); title(u, s, percent < 0 ? NULL : b); }
void pill(Ui *u, int y, int h) { round_fill(u, MARGIN - 16, y, W - 2 * MARGIN + 32, h, fz_min(h / 2.f, 28), look->ink); }
void row(Ui *u, int y, int h, int on, const char *mark, const char *name, const char *second, const char *value) {
    if (on) pill(u, y, h);
    int x = MARGIN, w = W - 2 * MARGIN - (value && *value ? 170 : 0), two = second && *second, top = y + (two ? 3 : (h - 30) / 2 + 2);
    if (mark) { icon(u, mark, x - 2, top + 5, 22, on ? look->on : look->ink); x += 28; w -= 28; }
    text(u, name, x, top, w, ROW, on ? look->on : look->ink, LEFT); if (two) text(u, second, x, y + 30, w, LABEL, on ? look->on : look->dim, LEFT);
    if (value && *value) text(u, value, W - MARGIN - 160, y + (h - 23) / 2 + 1, 160, LABEL, on ? look->on : look->dim, RIGHT);
}
/* ---------- the button strip ---------- */
#define CROSS "M9.300 3h5.400v6.300H21v5.400h-6.300V21H9.300v-6.300H3V9.300h6.300z"
static const char I_DPAD[] = P(CROSS), I_UPDOWN[] = P(CROSS) P("M12 6v2M12 16v2"), I_SIDES[] = P(CROSS) P("M6 12h2M16 12h2");
enum { KEY = 26 };
static int key_width(Ui *u, const char *name) { return strlen(name) == 1 ? KEY : text_width(u, name, 90, LABEL, LEFT | BOLD) + 16; }
static void key(Ui *u, const char *name, int x, int y, int c) {      /* a button: an outline with its name in it */
    int w = key_width(u, name);
    for (int j = 0; j < KEY; j++) for (int i = 0; i < w; i++) { float k = inside(i + .5f, j + .5f, w, KEY, KEY / 2.f) - inside(i - 1.3f, j - 1.3f, w - 3.6f, KEY - 3.6f, KEY / 2.f - 1.8f); if (k > 0) blend(at(u, x + i, y + j), c >> 16, c >> 8 & 255, c & 255, k); }
    text(u, name, x, y + 1, w, LABEL, c, CENTER | BOLD);
}
void strip(Ui *u) { fill(u, 0, STRIP, W, 1, look->line); }
void buttons(Ui *u, const char *items, const char *right) { buttons_in(u, items, right, look->icon, look->dim, look->line); }
void buttons_in(Ui *u, const char *items, const char *right, int kc, int label, int rule) {
    if (!strip_shown) { if (right) text(u, right, MARGIN, STRIP + 9, 160, LABEL, label, LEFT); return; }
    char b[300], *save; int x = MARGIN - 12, end = W - 24, y = STRIP + 8; snprintf(b, sizeof b, "%s", items); fill(u, 0, STRIP, W, 1, rule);
    if (right) { int w = text_width(u, right, 160, LABEL, LEFT); text(u, right, end - w, STRIP + 9, 160, LABEL, label, LEFT); end -= w + 16; }
    for (char *p = strtok_r(b, "|", &save); p; p = strtok_r(NULL, "|", &save)) {
        char *name = strchr(p, ' '); *name++ = 0; const char *N[8]; int n = 0, w = 0;
        for (; *p; p++) { const char *k = *p == 'A' ? "A" : *p == 'B' ? "B" : *p == 'X' ? "X" : *p == 'Y' ? "Y" : *p == 'L' ? "L1" : *p == 'R' ? "R1" : *p == 'l' ? "L2" : *p == 'r' ? "R2" : *p == 'S' ? "START" : *p == 'T' ? "SELECT" : *p == 'M' ? "MENU" : *p == '^' ? I_UPDOWN : *p == '<' ? I_SIDES : I_DPAD; N[n++] = k; w += (*k == '<' ? KEY : key_width(u, k)) + 5; }
        int t = text_width(u, name, 160, LABEL, LEFT); if (x + w + 1 + t > end) break;
        for (int i = 0; i < n; i++) { if (*N[i] == '<') { icon(u, N[i], x, y, KEY, kc); x += KEY + 5; } else { key(u, N[i], x, y, kc); x += key_width(u, N[i]) + 5; } }
        text(u, name, x + 1, STRIP + 9, 160, LABEL, label, LEFT); x += t + 17;
    }
}
void progress(Ui *u, int x, int y, int w, float k) { fill(u, x, y, w, 3, look->line); fill(u, x, y, (int)(w * fz_clamp(k, 0, 1)), 3, look->ink); }
void scroll_mark(Ui *u, int y, int h, int top, int rows, int n) { if (n <= rows) return; int k = h * rows / n; if (k < 24) k = 24; fill(u, W - 9, y + (h - k) * top / (n - rows), 3, k, look->line); }
void lines(Ui *u, const char *s, int y, int size, int rgb) {
    char b[600], *save; snprintf(b, sizeof b, "%s", s); for (char *p = strtok_r(b, "\n", &save); p; p = strtok_r(NULL, "\n", &save), y += size * 3 / 2) text(u, p, MARGIN, y, W - 2 * MARGIN, size, rgb, LEFT);
}
void empty(Ui *u, const char *paths, const char *name, const char *what) { icon(u, paths, W / 2 - 48, 120, 96, look->icon); text(u, name, MARGIN, 236, W - 2 * MARGIN, TITLE, look->ink, CENTER | BOLD); text(u, what, MARGIN, 284, W - 2 * MARGIN, LABEL, look->dim, CENTER); }
