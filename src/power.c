#include "power.h"
#include "look.h"
#include <stdio.h>
#include <string.h>
static const struct { int action; const char *name, *icon; } ITEMS[] = { { P_OFF, "Turn off", I_POWER }, { P_RESTART, "Restart", I_RESTART }, { P_SCREEN, "Screen off", I_MOON }, { P_HOME, "Home", I_HOUSE } };
enum { TOP = 272 };
static void (*show_)(const uint8_t *, int); static int (*battery_)(void); static int count, open_, sel; static uint8_t below[W*H*3]; static Ui ui; int power_locked;

static fz_font *load_font(fz_context *ctx, const char *name, int bold, int italic, int exact) { (void)italic; (void)exact; return ui_font(ctx, name, bold); }
void power_init(void (*show)(const uint8_t *, int), int (*battery)(void), int in_home) { show_ = show; battery_ = battery; count = in_home ? 3 : 4; }
void screen_present(const uint8_t *p, int stride) { for (int y = 0; y < H; y++) memcpy(below + y * W * 3, p + y * stride, W * 3); if (!open_) show_(p, stride); }
int power_is_open(void) { return open_; }
static int ready(void) {   /* made on first use and kept */
    if (ui.pix) return 1;
    fz_context *ctx = ui.ctx = fz_new_context(NULL, NULL, 4 << 20); if (!ctx) return 0;
    fz_try(ctx) { fz_register_document_handlers(ctx); fz_install_load_system_font_funcs(ctx, load_font, NULL, load_fallback); ui.pix = fz_new_pixmap(ctx, fz_device_rgb(ctx), W, H, NULL, 0); }
    fz_catch(ctx) { fz_report_error(ctx); fz_drop_context(ctx); ui.ctx = NULL; return 0; }
    return 1;
}
static void draw(void) {
    for (int y = 0; y < H; y++) { uint8_t *d = at(&ui, 0, y); const uint8_t *s = below + y * W * 3; for (int x = 0; x < W * 3; x++) d[x] = s[x] * 5 / 16; }   /* the app, dimmed */
    char b[40]; int bat = battery_(); fill(&ui, 0, TOP, W, H - TOP, look->panel);
    for (int i = 0; i < count; i++) {      /* in the columns of the home screen */
        int x = 56 + i * 148, y = TOP + 24, on = i == sel; if (on) round_fill(&ui, x, y, CIRCLE, CIRCLE, CIRCLE / 2.f, look->ink);
        icon(&ui, ITEMS[i].icon, x + (CIRCLE - GLYPH) / 2.f, y + (CIRCLE - GLYPH) / 2.f, GLYPH, on ? look->on : look->icon);
        text(&ui, ITEMS[i].name, x - 28, y + CIRCLE + 8, CIRCLE + 56, LABEL, on ? look->ink : look->dim, CENTER | (on ? BOLD : 0));
    }
    if (bat >= 0) snprintf(b, sizeof b, "Battery %d%% \xC2\xB7 B closes", bat); else snprintf(b, sizeof b, "B closes");
    hint(&ui, b);
    show_(ui.pix->samples, ui.pix->stride);
}
void power_open(void) { if (open_ || !ready()) return; sel = 0; open_ = 1; draw(); }
void power_close(void) { if (open_) { open_ = 0; show_(below, W * 3); } }
int power_key(unsigned k) {
    if (k == K_LEFT || k == K_UP || k == K_L) sel = (sel + count - 1) % count; else if (k == K_RIGHT || k == K_DOWN || k == K_R) sel = (sel + 1) % count;
    else if (k == K_A) { int r = ITEMS[sel].action; if (r == P_SCREEN) power_close(); else open_ = 0; return r; }
    else if (k == K_B || k == K_MENU) { power_close(); return P_CANCEL; }
    else return P_STAY;
    draw(); return P_STAY;
}
