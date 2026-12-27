/* Home screen: a status bar and a grid of app icons. What an app shows is the app's own business. Implements the same interface as the reader. */
#include "app.h"
#include "look.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { S_HOME, S_SETTINGS, S_CLOCK, MAX_APPS = 64, COLS = 4, PER_PAGE = 12, LEFT_X = 56, TOP_Y = 50, STEP_X = 148, STEP_Y = 126, OWN = 56 };
typedef struct { char *name, *script; const char *icon; fz_pixmap *own; } Tile;   /* script NULL: Consoles or Settings; icon NULL: its own picture or first letter */
enum { C_THEME, C_LIGHT, C_FORMAT, C_CLOCK, C_OFF, C_COUNT };
struct App {
    Host host; Ui ui; int light, h12, screen, set, code;
    Tile tiles[MAX_APPS]; int ntiles, sel; fz_pixmap *still;
    int field, part[5];                /* day, month, year, hour, minute */
    long drawn; int drawn_battery;
};
#define U (&a->ui)
/* ---------- saved settings: brightness is shared with the reader ---------- */
static void load(App *a) {
    const char *dir = a->host.state; char *s = read_file(dir, "settings.txt"), *h = read_file(dir, "home.txt");
    look_open(dir); a->light = clamp(num(s, "light", 5), 1, 10); a->h12 = num(h, "h12", 1); free(s); free(h);
}

/* ---------- apps. One of its own can bring Roms/APPS/<name>/icon.png ---------- */
static void add(App *a, const char *name, const char *script, const char *icon) { if (a->ntiles < MAX_APPS) a->tiles[a->ntiles++] = (Tile){ strdup(name), script ? strdup(script) : NULL, icon, NULL }; }
static int by_name(const void *x, const void *y) { return strcasecmp(((const Tile *)x)->name, ((const Tile *)y)->name); }
static void find_apps(App *a) {
    static const struct { const char *name, *icon; } KNOWN[] = { { "RetroArch", I_STICK }, { "Music", I_NOTE }, { "Clove", I_CLOVE }, { "Hello", I_CHAT } };
    add(a, "Books", "Reader.sh", I_BOOK); add(a, "Consoles", NULL, I_PAD); int first = a->ntiles;
    DIR *d = a->host.apps ? opendir(a->host.apps) : NULL; struct dirent *e;
    while (d && (e = readdir(d))) if (has_ext(e->d_name, ".sh") && strcasecmp(e->d_name, "Reader.sh") && strcasecmp(e->d_name, "Home.sh")) {
        char n[300]; snprintf(n, sizeof n, "%s", e->d_name); n[strlen(n) - 3] = 0;
        const char *pic = NULL; for (int i = 0; i < 4; i++) if (!strcasecmp(n, KNOWN[i].name)) pic = KNOWN[i].icon;
        add(a, n, e->d_name, pic);
    }
    if (d) closedir(d);
    qsort(a->tiles + first, a->ntiles - first, sizeof(Tile), by_name); add(a, "Settings", NULL, I_SLIDERS);
    for (int i = first; i < a->ntiles - 1; i++) {
        char p[1400]; snprintf(p, sizeof p, "%s/%s/icon.png", a->host.apps, a->tiles[i].name); for (char *q = p + strlen(a->host.apps); *q; q++) if (*q >= 'A' && *q <= 'Z') *q += 32;
        fz_context *ctx = a->ui.ctx; fz_image *im = NULL; fz_pixmap *raw = NULL; fz_var(im); fz_var(raw); if (access(p, R_OK)) continue;
        fz_try(ctx) { im = fz_new_image_from_file(ctx, p); raw = fz_get_pixmap_from_image(ctx, im, NULL, NULL, NULL, NULL); if (raw->n == 3 + raw->alpha) a->tiles[i].own = fz_scale_pixmap(ctx, raw, 0, 0, OWN, OWN, NULL); }
        fz_always(ctx) { fz_drop_image(ctx, im); fz_drop_pixmap(ctx, raw); }
        fz_catch(ctx) fz_report_error(ctx);
    }
}
static void draw_own(App *a, Tile *t, int x, int y) {      /* somebody else's icon, in its own colours */
    for (int j = 0; j < OWN && j < t->own->h; j++) for (int i = 0; i < OWN && i < t->own->w; i++) {
        const uint8_t *s = t->own->samples + j * t->own->stride + i * t->own->n; float k = inside(i + .5f, j + .5f, OWN, OWN, 12), m = 1;
        if (t->own->alpha) { if (!s[3]) continue; k *= s[3] / 255.f; m = 255.f / s[3]; }
        blend(at(U, x + (CIRCLE - OWN) / 2 + i, y + (CIRCLE - OWN) / 2 + j), dither(s[0] * m, i, j, 5), dither(s[1] * m, i, j, 6), dither(s[2] * m, i, j, 5), k);
    }
}
static void draw_tile(App *a, Tile *t, int x, int y) {
    if (t->own) { draw_own(a, t, x, y); return; }
    if (t->icon) { icon(U, t->icon, x + (CIRCLE - GLYPH) / 2.f, y + (CIRCLE - GLYPH) / 2.f, GLYPH, look->icon); return; }
    char l[8] = ""; int n = (unsigned char)t->name[0] < 128 ? 1 : (unsigned char)t->name[0] < 0xE0 ? 2 : 3; memcpy(l, t->name, n); if (n == 1 && l[0] >= 'a' && l[0] <= 'z') l[0] -= 32;
    text(U, l, x, y + 21, CIRCLE, TITLE, look->icon, CENTER | BOLD);
}

/* ---------- screens ---------- */
static void clock_text(App *a, int hour, int min, char *b, size_t n) {
    if (a->h12) snprintf(b, n, "%d:%02d %s", hour % 12 ? hour % 12 : 12, min, hour < 12 ? "AM" : "PM"); else snprintf(b, n, "%02d:%02d", hour, min);
}
/* The filled circle on the selected icon. What it covers changes colour with it, so an icon turns dark while the circle glides over it. */
typedef struct { float x, y; } Spot;
static Spot target(App *a) { int n = a->sel % PER_PAGE; return (Spot){ LEFT_X + n % COLS * STEP_X, TOP_Y + n / COLS * STEP_Y }; }
static void circle(App *a, Spot b) {
    int g = look->ground & 255, d = (look->icon & 255) - g, in = look->ink & 255, on = look->on & 255, x0 = (int)(b.x + .5f), y0 = (int)(b.y + .5f); uint8_t to[256];
    for (int v = 0; v < 256; v++) to[v] = (uint8_t)(in + (on - in) * fz_clamp((float)(v - g) / d, 0, 1));
    for (int j = 0; j < CIRCLE; j++) {
        int i = 0; float k; while (i < CIRCLE / 2 && (k = inside(i + .5f, j + .5f, CIRCLE, CIRCLE, CIRCLE / 2.f)) < 1) {       /* the edge, on both sides */
            if (k > 0) for (int s = 0; s < 2; s++) { uint8_t *p = at(U, x0 + (s ? CIRCLE - 1 - i : i), y0 + j); int v = to[p[1]]; blend(p, v, v, v, k); }
            i++;
        }
        uint8_t *p = at(U, x0 + i, y0 + j); for (int n = CIRCLE - 2 * i; n > 0; n--, p += 3) p[0] = p[2] = p[1] = to[p[1]];
    }
}
static void select_tile(App *a) { Spot b = target(a); circle(a, b); if (a->tiles[a->sel].own) { Ui *u = U; round_fill(u, b.x + 6, b.y + 6, CIRCLE - 12, CIRCLE - 12, (CIRCLE - 12) / 2.f, look->ink); draw_own(a, &a->tiles[a->sel], (int)b.x, (int)b.y); } }
static void draw_status(App *a) {
    char b[64]; time_t now = a->host.clock(); struct tm m; gmtime_r(&now, &m); int bat = a->host.battery(), low = bat <= 15;
    if (m.tm_year >= 125) { clock_text(a, m.tm_hour, m.tm_min, b, sizeof b); text(U, b, MARGIN, 14, 140, LABEL, look->ink, LEFT | BOLD); strftime(b, sizeof b, "%a %e %b", &m); text(U, b, 220, 14, 200, LABEL, look->dim, CENTER); }
    if (bat < 0) return;
    snprintf(b, sizeof b, "%d%%", bat); text(U, b, 456, 14, 106, LABEL, look->dim, RIGHT); round_fill(U, 570, 18, 31, 17, 5, look->icon); round_fill(U, 572, 20, 27, 13, 3.5f, look->ground);
    round_fill(U, 574, 22, fz_max(23 * bat / 100.f, 4), 9, 2, low ? look->alert : look->ink); round_fill(U, 602, 23, 2, 7, 1, look->icon);
}
static void draw_home(App *a) {
    int page = a->sel / PER_PAGE, pages = (a->ntiles + PER_PAGE - 1) / PER_PAGE; draw_status(a);
    for (int i = page * PER_PAGE; i < a->ntiles && i < (page + 1) * PER_PAGE; i++) {
        int n = i % PER_PAGE, x = LEFT_X + n % COLS * STEP_X, y = TOP_Y + n / COLS * STEP_Y, on = i == a->sel; draw_tile(a, &a->tiles[i], x, y);
        text(U, a->tiles[i].name, x - 28, y + CIRCLE + 8, CIRCLE + 56, LABEL, on ? look->ink : look->dim, CENTER | (on ? BOLD : 0));
    }
    if (pages > 1) for (int i = 0; i < pages; i++) round_fill(U, W / 2 - pages * 8 + i * 16 + 4, 425, 8, 8, 4, i == page ? look->ink : look->line);
    buttons(U, pages > 1 ? "+ Move|A Open|LR Page|T Hide" : "+ Move|A Open|T Hide", NULL);
}
static void draw_settings(App *a) {
    static const char *N[] = { "Theme", "Brightness", "Clock", "Set date and time", "Turn off" }; char b[32]; title_battery(U, "Settings", a->host.battery());
    for (int i = 0; i < C_COUNT; i++) { b[0] = 0; if (i == C_THEME) snprintf(b, sizeof b, "%s", look->name); if (i == C_LIGHT) snprintf(b, sizeof b, "%d", a->light); if (i == C_FORMAT) snprintf(b, sizeof b, a->h12 ? "12-hour" : "24-hour"); row(U, 84 + i * 56, ROW_1, a->set == i, NULL, N[i], NULL, b); }
    buttons(U, a->set <= C_FORMAT ? "^ Choose|<A Change|B Home|T Hide" : a->set == C_CLOCK ? "^ Choose|A Open|B Home|T Hide" : "^ Choose|A Turn off|B Home|T Hide", NULL);
}
static const char *MONTHS[] = { "Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec" };
static int month_days(int m, int y) { static const int D[] = { 31,28,31,30,31,30,31,31,30,31,30,31 }; return m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0) ? 29 : D[m-1]; }
static void draw_clock(App *a) {
    static const char *N[] = { "Day", "Month", "Year", "Hour", "Minute" }; char b[16]; title_battery(U, "Date and time", a->host.battery());
    for (int i = 0; i < 5; i++) {
        int x = 20 + i * 122, on = i == a->field; if (on) round_fill(U, x, 160, 112, 112, 28, look->ink);
        if (i == 1) snprintf(b, sizeof b, "%s", MONTHS[a->part[1]-1]); else snprintf(b, sizeof b, i == 3 || i == 4 ? "%02d" : "%d", a->part[i]);
        text(U, b, x, 180, 112, TITLE, on ? look->on : look->ink, CENTER | BOLD); text(U, N[i], x, 226, 112, LABEL, on ? look->on : look->dim, CENTER);
    }
    buttons(U, "< Choose|^ Change|A Save|B Cancel|T Hide", NULL);
}
static void draw_home_frame(App *a) { ground(U); draw_home(a); fz_copy_pixmap_rect(a->ui.ctx, a->still, a->ui.pix, fz_make_irect(0, 0, W, H), NULL); a->drawn = (long)(a->host.clock() / 60); a->drawn_battery = a->host.battery(); }
static void draw(App *a) {
    ground(U);
    if (a->screen == S_HOME) { draw_home(a); fz_copy_pixmap_rect(a->ui.ctx, a->still, a->ui.pix, fz_make_irect(0, 0, W, H), NULL); select_tile(a); } else if (a->screen == S_SETTINGS) draw_settings(a); else draw_clock(a);
    a->drawn = (long)(a->host.clock() / 60); a->drawn_battery = a->host.battery(); a->host.present(a->ui.pix->samples, a->ui.pix->stride);
}

/* ---------- actions ---------- */
static void launch(App *a, const char *script) {
    char p[1400]; snprintf(p, sizeof p, "%s/%s", a->host.apps, script); a->host.run(p, NULL, NULL); load(a);
}
static void change(App *a, int d) {
    if (a->set == C_THEME) look_next();
    if (a->set == C_LIGHT) { a->light = clamp(a->light + d, 1, 10); a->host.brightness(a->light); put_num(a->host.state, "settings.txt", "light", a->light); }
    if (a->set == C_FORMAT) { a->h12 = !a->h12; put_num(a->host.state, "home.txt", "h12", a->h12); }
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
static double seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
/* The highlight glides to its new place in a few frames. */
static void glide(App *a, Spot from) {
    Spot to = target(a); draw_home_frame(a);
    for (double t0 = seconds(), k = .25; ; ) {             /* as many pictures as fit into 60 ms */
        int last = k >= 1; float e = last ? 1 : 1 - (1 - k) * (1 - k) * (1 - k); fz_copy_pixmap_rect(a->ui.ctx, a->ui.pix, a->still, fz_make_irect(0, 0, W, H), NULL);
        if (last) select_tile(a); else circle(a, (Spot){ from.x + (to.x - from.x) * e, from.y + (to.y - from.y) * e });
        a->host.present(a->ui.pix->samples, a->ui.pix->stride); if (last) break;
        usleep(4000); k = (seconds() - t0) / .05; if (k > .9) k = 1;
    }
}
static int key_home(App *a, unsigned k, int *stay) {   /* 1 when the screen is already up to date */
    int s = a->sel, n = a->ntiles, page = s / PER_PAGE; Spot from = target(a);
    if (k == K_A) {
        Tile *t = &a->tiles[s]; if (t->script) launch(a, t->script); else if (t->icon == I_PAD) { a->code = EXIT_MENU; *stay = 0; } else { a->screen = S_SETTINGS; a->set = 0; }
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
    int stay = 1; if (k == K_SELECT) strip_toggle();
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
