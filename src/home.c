/* Home screen: a status bar and a grid of app icons. What an app shows is the app's own business. Implements the same interface as the reader. */
#include "app.h"
#include "ui.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

enum { S_HOME, S_SETTINGS, S_CLOCK, MAX_APPS = 64, COLS = 4, PER_PAGE = 12, ICON = 90, LEFT_X = 53, TOP_Y = 62, STEP_X = 148, STEP_Y = 134 };
typedef struct { char *name, *script; const char *glyph; int top, bottom; fz_pixmap *own; } Tile;   /* script NULL: Consoles or Settings */
enum { C_THEME, C_LIGHT, C_FORMAT, C_CLOCK, C_OFF, C_COUNT };
struct App {
    Host host; Ui ui; int theme, light, h12, screen, set, code;
    Tile tiles[MAX_APPS]; int ntiles, sel; fz_pixmap *still;
    int field, part[5];                /* day, month, year, hour, minute */
    long drawn; int drawn_battery;
};
#define U (&a->ui)
/* The home screen has its own themes, so changing it doesn't change the pages in Books. */
enum { DARK, BLACK, LIGHT, HOME_THEMES };
static const Theme LOOKS[HOME_THEMES] = {
    { "Dark",  0x101216, 0xF3F4F6, 0x9AA0AB, 0x23262E, 0x74B4FF },
    { "Black", 0x000000, 0xC9CBD0, 0x7D828C, 0x1A1C21, 0x5C93D6 },
    { "Light", 0xF7F8FA, 0x16181D, 0x6E7480, 0xE6E8EE, 0x2F78E0 },
};
static const Theme *theme(App *a) { return &LOOKS[a->theme]; }

/* ---------- saved settings: brightness is shared with the reader ---------- */
static void put(const char *dir, const char *file, const char *key, int value) {
    char *old = read_file(dir, file), out[8192]; size_t n = 0, k = strlen(key);
    for (char *p = old; p && *p; ) { size_t l = strcspn(p, "\n"); if ((strncmp(p, key, k) || p[k] != '=') && l && n + l + 40 < sizeof out) { memcpy(out + n, p, l); n += l; out[n++] = '\n'; } p += l + (p[l] == '\n'); }
    snprintf(out + n, sizeof out - n, "%s=%d\n", key, value); write_file(dir, file, out); free(old);
}
static void load(App *a) {
    const char *dir = a->host.state; char *s = read_file(dir, "settings.txt"), *h = read_file(dir, "home.txt");
    a->theme = clamp(num(h, "theme", DARK), 0, HOME_THEMES - 1); a->light = clamp(num(s, "light", 5), 1, 10); a->h12 = num(h, "h12", 1); free(s); free(h);
}

/* ---------- icons: white glyphs (24x24 SVG) on coloured tiles. An app can bring its own Roms/APPS/<name>/icon.png ---------- */
#define SVG(x) "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='#fff'>" x "</svg>"
#define INK(c) " fill='none' stroke='" c "' stroke-width='1.7' stroke-linecap='round'"
static const char BOOK[] = SVG("<path d='M11.3 6.4C9.3 4.9 6.6 4.4 3.6 4.5a1 1 0 0 0-1 1v11.8a1 1 0 0 0 1 1c3 0 5.700.4 7.700 1.900z'/><path d='M12.700 6.400c2-1.500 4.700-2 7.700-1.900a1 1 0 0 1 1 1v11.800a1 1 0 0 1-1 1c-3 0-5.700.4-7.700 1.900z'/>");
static const char PAD[] = SVG("<path d='M7.500 6.500h9c2.500 0 4.500 1.700 4.900 4.100l.9 5.300c.300 1.700-.9 2.900-2.400 2.900-.9 0-1.600-.4-2.200-1.100L15.900 15.700H8.100L6.300 17.700c-.6.700-1.300 1.100-2.200 1.100-1.500 0-2.700-1.200-2.400-2.900l.9-5.300c.4-2.400 2.400-4.100 4.900-4.100z'/><path d='M8 9v4M6 11h4'" INK("#3c5fd8") "/><circle cx='15' cy='12.300' r='1.200' fill='#3c5fd8'/><circle cx='17.500' cy='9.900' r='1.200' fill='#3c5fd8'/>");
static const char NOTE[] = SVG("<path d='M9 4.200 20 2v13.500h-1.900V6.600L10.900 8v10H9z'/><ellipse cx='7.600' cy='18.200' rx='3.300' ry='2.700'/><ellipse cx='16.700' cy='15.700' rx='3.300' ry='2.700'/>");
static const char CLOVE[] = SVG("<path d='M12.600 2.500c.3 3 1.300 4.700 3.200 6.900 1.900 2.200 3.200 4.200 3.200 6.700 0 3.600-3 5.900-7 5.900s-7-2.300-7-5.900c0-3.900 3.700-6.300 5.300-9.200.700-1.300 1.100-2.700 1.200-4.400z'/><path d='M12.300 8.500c-.4 3.300-2.700 5.300-2.700 8.600'" INK("#22a06b") "/>");
#define TOOTH(x, y, a) "<rect x='10.400' y='1.800' width='3.200' height='5' rx='1' transform='rotate(" a " 12 12)'/>"
static const char GEAR[] = SVG(TOOTH(,, "0") TOOTH(,, "45") TOOTH(,, "90") TOOTH(,, "135") TOOTH(,, "180") TOOTH(,, "225") TOOTH(,, "270") TOOTH(,, "315") "<circle cx='12' cy='12' r='5.300' fill='none' stroke='#fff' stroke-width='3.800'/>");
static const char STICK[] = SVG("<circle cx='12' cy='6' r='3.600'/><rect x='10.900' y='8' width='2.200' height='7'/><rect x='3.500' y='14.200' width='17' height='6' rx='2'/><circle cx='17' cy='12.300' r='1.300'/>");
static const char CHAT[] = SVG("<path d='M5.500 4h13A3 3 0 0 1 21.500 7v7a3 3 0 0 1-3 3H12l-4.600 3.800V17H5.500a3 3 0 0 1-3-3V7a3 3 0 0 1 3-3z'/><path d='M8.300 11.300c1.900 2.300 5.500 2.300 7.400 0'" INK("#22a06b") "/><circle cx='9' cy='8.200' r='1' fill='#22a06b'/><circle cx='15' cy='8.200' r='1' fill='#22a06b'/>");

static void add(App *a, const char *name, const char *script, const char *glyph, int top, int bottom) {
    if (a->ntiles < MAX_APPS) a->tiles[a->ntiles++] = (Tile){ strdup(name), script ? strdup(script) : NULL, glyph, top, bottom, NULL };
}
static int by_name(const void *x, const void *y) { return strcasecmp(((const Tile *)x)->name, ((const Tile *)y)->name); }
static void find_apps(App *a) {
    static const int PALETTE[][2] = { { 0x2FC4C9, 0x1488A6 }, { 0xF471A5, 0xD23B7C }, { 0xF7C64B, 0xE0932A }, { 0x7C83F5, 0x5250C9 }, { 0x62C35A, 0x2F9444 } };
    add(a, "Books", "Reader.sh", BOOK, 0xFFA24D, 0xE8552D); add(a, "Consoles", NULL, PAD, 0x6A9BFF, 0x3C5FD8); int first = a->ntiles;
    DIR *d = a->host.apps ? opendir(a->host.apps) : NULL; struct dirent *e;
    while (d && (e = readdir(d))) if (has_ext(e->d_name, ".sh") && strcasecmp(e->d_name, "Reader.sh") && strcasecmp(e->d_name, "Home.sh")) {
        char n[300]; snprintf(n, sizeof n, "%s", e->d_name); n[strlen(n) - 3] = 0;
        if (!strcasecmp(n, "RetroArch")) add(a, n, e->d_name, STICK, 0xB07BEA, 0x6E43C0); else if (!strcasecmp(n, "Music")) add(a, n, e->d_name, NOTE, 0xF471A5, 0xD23B7C); else if (!strcasecmp(n, "Clove")) add(a, n, e->d_name, CLOVE, 0x55D198, 0x22A06B); else if (!strcasecmp(n, "Hello")) add(a, n, e->d_name, CHAT, 0x55D198, 0x22A06B);
        else { const int *c = PALETTE[hash(n, HASH) % 5]; add(a, n, e->d_name, NULL, c[0], c[1]); }
    }
    if (d) closedir(d);
    qsort(a->tiles + first, a->ntiles - first, sizeof(Tile), by_name); add(a, "Settings", NULL, GEAR, 0x98A1B3, 0x5E6678);
    for (int i = first; i < a->ntiles - 1; i++) {
        char p[1400]; snprintf(p, sizeof p, "%s/%s/icon.png", a->host.apps, a->tiles[i].name); for (char *q = p + strlen(a->host.apps); *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 32;
        fz_context *ctx = a->ui.ctx; fz_image *im = NULL; fz_pixmap *raw = NULL; fz_var(im); fz_var(raw); if (access(p, R_OK)) continue;
        fz_try(ctx) { im = fz_new_image_from_file(ctx, p); raw = fz_get_pixmap_from_image(ctx, im, NULL, NULL, NULL, NULL); if (raw->n == 3 + raw->alpha) a->tiles[i].own = fz_scale_pixmap(ctx, raw, 0, 0, ICON, ICON, NULL); }
        fz_always(ctx) { fz_drop_image(ctx, im); fz_drop_pixmap(ctx, raw); }
        fz_catch(ctx) fz_report_error(ctx);
    }
}
static void draw_tile(App *a, Tile *t, int x, int y) {
    float dim = a->theme == BLACK ? .82f : 1; int r0 = t->top >> 16, g0 = t->top >> 8 & 255, b0 = t->top & 255, r1 = t->bottom >> 16, g1 = t->bottom >> 8 & 255, b1 = t->bottom & 255;
    for (int j = 0; j < ICON; j++) for (int i = 0; i < ICON; i++) {
        float k = inside(i + .5f, j + .5f, ICON, ICON, 23), f = (j + i * .35f) / (ICON * 1.35f); if (k <= 0) continue;
        float r = r0 + (r1 - r0) * f, g = g0 + (g1 - g0) * f, b = b0 + (b1 - b0) * f;
        if (t->own) { const uint8_t *s = t->own->samples + j * t->own->stride + i * t->own->n; if (t->own->alpha) k *= s[3] / 255.f, r = s[3] ? s[0] * 255.f / s[3] : 0, g = s[3] ? s[1] * 255.f / s[3] : 0, b = s[3] ? s[2] * 255.f / s[3] : 0; else r = s[0], g = s[1], b = s[2]; }
        blend(at(U, x + i, y + j), dither(r * dim, i, j, 5), dither(g * dim, i, j, 6), dither(b * dim, i, j, 5), k);
    }
    if (t->own) return;
    if (!t->glyph) { char l[8] = ""; int n = (unsigned char)t->name[0] < 128 ? 1 : (unsigned char)t->name[0] < 0xE0 ? 2 : 3; memcpy(l, t->name, n); if (n == 1 && l[0] >= 'a' && l[0] <= 'z') l[0] -= 32; text(U, l, x, y + 16, ICON, 42, 0xFFFFFF, CENTER | BOLD); return; }
    fz_context *ctx = a->ui.ctx; fz_buffer *b = NULL; fz_display_list *l = NULL; fz_device *dev = NULL; float w, h; fz_var(b); fz_var(l); fz_var(dev);
    fz_try(ctx) {
        b = fz_new_buffer_from_copied_data(ctx, (const unsigned char *)t->glyph, strlen(t->glyph) + 1); b->len--; l = fz_new_display_list_from_svg(ctx, b, NULL, NULL, &w, &h);
        float s = 56 / w; dev = fz_new_draw_device(ctx, fz_make_matrix(s, 0, 0, s, x + (ICON - 56) / 2.f, y + (ICON - 56) / 2.f), a->ui.pix); fz_run_display_list(ctx, l, dev, fz_identity, fz_infinite_rect, NULL); fz_close_device(ctx, dev);
    }
    fz_always(ctx) { fz_drop_device(ctx, dev); fz_drop_display_list(ctx, l); fz_drop_buffer(ctx, b); }
    fz_catch(ctx) fz_report_error(ctx);
}

/* ---------- screens ---------- */
static void clock_text(App *a, int hour, int min, char *b, size_t n) {
    if (a->h12) snprintf(b, n, "%d:%02d %s", hour % 12 ? hour % 12 : 12, min, hour < 12 ? "AM" : "PM"); else snprintf(b, n, "%02d:%02d", hour, min);
}
static void top_bar(App *a, const char *title) {
    const Theme *t = theme(a); char b[40]; time_t now = a->host.clock(); struct tm m; gmtime_r(&now, &m);
    text(U, title, 36, 22, 360, 30, t->ink, LEFT | BOLD); clock_text(a, m.tm_hour, m.tm_min, b, sizeof b); if (m.tm_year >= 125) text(U, b, 444, 32, 160, 17, t->dim, RIGHT);
}
static void row(App *a, int y, int on, const char *name, const char *value) {
    const Theme *t = theme(a); if (on) round_fill(U, 20, y, W - 40, 50, 10, t->panel);
    text(U, name, 36, y + 10, 340, 22, t->ink, LEFT); if (value && *value) text(U, value, 344, y + 13, 260, 17, on ? t->accent : t->dim, RIGHT);
}
typedef struct { float x, y, w, h, r; } Box;
static Box target(App *a) {   /* where the highlight ring goes */
    int n = a->sel % PER_PAGE; return (Box){ LEFT_X + n % COLS * STEP_X - 6, TOP_Y + n / COLS * STEP_Y - 6, ICON + 12, ICON + 12, 28 };
}
static void ring(App *a, Box b) {
    int c = theme(a)->accent;
    for (int y = clamp((int)b.y, 0, H - 1); y < b.y + b.h + 1 && y < H; y++) for (int x = clamp((int)b.x, 0, W - 1); x < b.x + b.w + 1 && x < W; x++) {
        float px = x + .5f - b.x, py = y + .5f - b.y; if (px > b.r && px < b.w - b.r && py > 5 && py < b.h - 5) { x = (int)(b.x + b.w - b.r); continue; }
        float k = inside(px, py, b.w, b.h, b.r) - inside(px - 3, py - 3, b.w - 6, b.h - 6, b.r - 3); if (k > 0) blend(at(U, x, y), c >> 16, c >> 8 & 255, c & 255, k);
    }
}
static void draw_status(App *a) {
    const Theme *t = theme(a); char b[64]; time_t now = a->host.clock(); struct tm m; gmtime_r(&now, &m); int bat = a->host.battery();
    if (m.tm_year >= 125) { clock_text(a, m.tm_hour, m.tm_min, b, sizeof b); text(U, b, 28, 12, 130, 19, t->ink, LEFT | BOLD); strftime(b, sizeof b, "%a %e %b", &m); text(U, b, 220, 13, 200, 17, t->dim, CENTER); }
    if (bat < 0) return;
    snprintf(b, sizeof b, "%d%%", bat); text(U, b, 460, 13, 108, 17, t->dim, RIGHT); round_fill(U, 576, 17, 32, 17, 5, t->dim); round_fill(U, 578, 19, 28, 13, 3.5f, t->bg);
    round_fill(U, 580, 21, fz_max(24 * bat / 100.f, 4), 9, 2, bat <= 15 ? 0xD9503F : t->ink); round_fill(U, 609, 22, 3, 7, 1.5f, t->dim);
}
static void draw_home(App *a) {
    const Theme *t = theme(a); int page = a->sel / PER_PAGE, pages = (a->ntiles + PER_PAGE - 1) / PER_PAGE; draw_status(a);
    for (int i = page * PER_PAGE; i < a->ntiles && i < (page + 1) * PER_PAGE; i++) {
        int n = i % PER_PAGE, x = LEFT_X + n % COLS * STEP_X, y = TOP_Y + n / COLS * STEP_Y, on = i == a->sel; draw_tile(a, &a->tiles[i], x, y);
        text(U, a->tiles[i].name, x - 26, y + ICON + 9, ICON + 52, 16, on ? t->ink : t->dim, CENTER | (on ? BOLD : 0));
    }
    if (pages > 1) for (int i = 0; i < pages; i++) round_fill(U, W / 2 - pages * 8 + i * 16 + 4, 464, 8, 8, 4, i == page ? t->accent : t->panel);
}
static void draw_settings(App *a) {
    static const char *N[] = { "Theme", "Brightness", "Clock", "Set date and time", "Turn off" }; char b[32]; top_bar(a, "Settings");
    for (int i = 0; i < C_COUNT; i++) { b[0] = 0; if (i == C_THEME) snprintf(b, sizeof b, "%s", theme(a)->name); if (i == C_LIGHT) snprintf(b, sizeof b, "%d", a->light); if (i == C_FORMAT) snprintf(b, sizeof b, a->h12 ? "12-hour" : "24-hour"); row(a, 86 + i * 58, a->set == i, N[i], b); }
}
static const char *MONTHS[] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
static int month_days(int m, int y) { static const int D[] = { 31,28,31,30,31,30,31,31,30,31,30,31 }; return m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0) ? 29 : D[m-1]; }
static void draw_clock(App *a) {
    static const char *N[] = { "Day", "Month", "Year", "Hour", "Minute" }; const Theme *t = theme(a); char b[16]; top_bar(a, "Date and time");
    for (int i = 0; i < 5; i++) {
        int x = 36 + i * 116; if (i == a->field) round_fill(U, x, 180, 104, 104, 12, t->panel);
        if (i == 1) snprintf(b, sizeof b, "%s", MONTHS[a->part[1]-1]); else snprintf(b, sizeof b, i == 3 || i == 4 ? "%02d" : "%d", a->part[i]);
        text(U, b, x, 206, 104, 32, i == a->field ? t->accent : t->ink, CENTER); text(U, N[i], x, 254, 104, 14, t->dim, CENTER);
    }
    text(U, "Up and down change it. A saves, B cancels.", 40, 340, W - 80, 17, t->dim, CENTER);
}
static void draw_home_frame(App *a) { fill(U, 0, 0, W, H, theme(a)->bg); draw_home(a); fz_copy_pixmap_rect(a->ui.ctx, a->still, a->ui.pix, fz_make_irect(0, 0, W, H), NULL); a->drawn = (long)(a->host.clock() / 60); a->drawn_battery = a->host.battery(); }
static void draw(App *a) {
    fill(U, 0, 0, W, H, theme(a)->bg);
    if (a->screen == S_HOME) { draw_home(a); fz_copy_pixmap_rect(a->ui.ctx, a->still, a->ui.pix, fz_make_irect(0, 0, W, H), NULL); ring(a, target(a)); } else if (a->screen == S_SETTINGS) draw_settings(a); else draw_clock(a);
    a->drawn = (long)(a->host.clock() / 60); a->drawn_battery = a->host.battery(); a->host.present(a->ui.pix->samples, a->ui.pix->stride);
}

/* ---------- actions ---------- */
static void launch(App *a, const char *script) {
    char p[1400]; snprintf(p, sizeof p, "%s/%s", a->host.apps, script); a->host.run(p, NULL, NULL); load(a);
}
static void change(App *a, int d) {
    if (a->set == C_THEME) { a->theme = (a->theme + d + HOME_THEMES) % HOME_THEMES; put(a->host.state, "home.txt", "theme", a->theme); }
    if (a->set == C_LIGHT) { a->light = clamp(a->light + d, 1, 10); a->host.brightness(a->light); put(a->host.state, "settings.txt", "light", a->light); }
    if (a->set == C_FORMAT) { a->h12 = !a->h12; put(a->host.state, "home.txt", "h12", a->h12); }
}
static void open_clock(App *a) {
    time_t now = a->host.clock(); struct tm m; gmtime_r(&now, &m); a->part[0] = m.tm_mday; a->part[1] = m.tm_mon + 1; a->part[2] = m.tm_year + 1900; a->part[3] = m.tm_hour; a->part[4] = m.tm_min;
    if (a->part[2] < 2025) a->part[2] = 2026;
    a->field = 0; a->screen = S_CLOCK;
}
static void turn(App *a, int d) {
    static const int LO[] = { 1, 1, 2025, 0, 0 }; int hi[] = { month_days(a->part[1], a->part[2]), 12, 2099, 23, 59 }, f = a->field, n = hi[f] - LO[f] + 1;
    a->part[f] = (a->part[f] - LO[f] + d + n) % n + LO[f]; a->part[0] = clamp(a->part[0], 1, month_days(a->part[1], a->part[2]));
}
/* The highlight glides to its new place in a few frames. */
static void glide(App *a, Box from) {
    Box to = target(a); draw_home_frame(a);
    for (int i = 1; i <= 6; i++) {
        float k = i / 6.f; k = 1 - (1 - k) * (1 - k) * (1 - k); Box b = { from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k, from.w + (to.w - from.w) * k, from.h + (to.h - from.h) * k, from.r + (to.r - from.r) * k };
        fz_copy_pixmap_rect(a->ui.ctx, a->ui.pix, a->still, fz_make_irect(0, 0, W, H), NULL); ring(a, b); a->host.present(a->ui.pix->samples, a->ui.pix->stride); if (i < 6) usleep(6000);
    }
}
static int key_home(App *a, unsigned k, int *stay) {   /* 1 when the screen is already up to date */
    int s = a->sel, n = a->ntiles, page = s / PER_PAGE; Box from = target(a);
    if (k == K_A) {
        Tile *t = &a->tiles[s]; if (t->script) launch(a, t->script); else if (t->glyph == PAD) { a->code = EXIT_MENU; *stay = 0; } else { a->screen = S_SETTINGS; a->set = 0; }
        return 0;
    }
    if (k == K_RIGHT) s = (s + 1) % n;
    if (k == K_LEFT) s = (s + n - 1) % n;
    if (k == K_UP && s % PER_PAGE >= COLS) s -= COLS;
    if (k == K_DOWN) { int last = (page + 1) * PER_PAGE < n ? (page + 1) * PER_PAGE - 1 : n - 1; if (s + COLS <= last) s += COLS; else if (s / COLS < last / COLS) s = last; }
    if (k == K_R && (page + 1) * PER_PAGE < n) s = (page + 1) * PER_PAGE;
    if (k == K_L && page) s = (page - 1) * PER_PAGE;
    if (s == a->sel) return 1;
    a->sel = s; if (s / PER_PAGE != page) return 0;
    glide(a, from); return 1;
}
int app_key(App *a, unsigned k) {
    int stay = 1; if (k == K_SELECT) { int s = a->set; a->set = C_THEME; change(a, 1); a->set = s; }
    else if (a->screen == S_HOME) { if (key_home(a, k, &stay)) return stay; }
    else if (a->screen == S_SETTINGS) {
        if (k == K_B) a->screen = S_HOME;
        if (k == K_UP) a->set = (a->set + C_COUNT - 1) % C_COUNT;
        if (k == K_DOWN) a->set = (a->set + 1) % C_COUNT;
        if (k == K_LEFT) change(a, -1);
        if (k == K_RIGHT) change(a, 1);
        if (k == K_A) { if (a->set == C_CLOCK) open_clock(a); else if (a->set == C_OFF) { a->host.shutdown(); return 0; } else change(a, 1); }
    } else {
        if (k == K_B) a->screen = S_SETTINGS;
        if (k == K_LEFT) a->field = (a->field + 4) % 5;
        if (k == K_RIGHT) a->field = (a->field + 1) % 5;
        if (k == K_UP) turn(a, 1);
        if (k == K_DOWN) turn(a, -1);
        if (k == K_A) { struct tm m = { 0 }; m.tm_mday = a->part[0]; m.tm_mon = a->part[1] - 1; m.tm_year = a->part[2] - 1900; m.tm_hour = a->part[3]; m.tm_min = a->part[4]; a->host.set_clock(timegm(&m)); a->screen = S_HOME; }
    }
    if (stay) draw(a);
    return stay;
}
int app_idle(App *a) { if (a->drawn != (long)(a->host.clock() / 60) || a->drawn_battery != a->host.battery()) draw(a); return 0; }
void app_save(App *a) { (void)a; }
int app_exit_code(App *a) { return a->code; }
static fz_font *load_font(fz_context *ctx, const char *name, int bold, int italic, int exact) { (void)italic; (void)exact; return ui_font(ctx, name, bold); }
App *app_new(const Host *host) {
    App *a = calloc(1, sizeof *a); a->host = *host; mkdir(host->state, 0755); a->ui.ctx = fz_new_context(NULL, NULL, 8 << 20); if (!a->ui.ctx) { free(a); return NULL; }
    fz_try(a->ui.ctx) { fz_install_load_system_font_funcs(a->ui.ctx, load_font, NULL, load_fallback); a->ui.pix = fz_new_pixmap(a->ui.ctx, fz_device_rgb(a->ui.ctx), W, H, NULL, 0); a->still = fz_new_pixmap(a->ui.ctx, fz_device_rgb(a->ui.ctx), W, H, NULL, 0); }
    fz_catch(a->ui.ctx) { fz_drop_context(a->ui.ctx); free(a); return NULL; }
    load(a); find_apps(a); char *s = read_file(host->state, "settings.txt"); if (s) host->brightness(a->light); free(s); draw(a); return a;
}
void app_free(App *a) {
    for (int i = 0; i < a->ntiles; i++) { free(a->tiles[i].name); free(a->tiles[i].script); fz_drop_pixmap(a->ui.ctx, a->tiles[i].own); }
    fz_drop_pixmap(a->ui.ctx, a->still);
    fz_context *ctx = a->ui.ctx; ui_free(&a->ui); fz_drop_context(ctx); free(a);
}
