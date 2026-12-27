#include "power.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>
#define SVG(x) "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='#fff'>" x "</svg>"
#define LINE " fill='none' stroke='#fff' stroke-width='2.2' stroke-linecap='round' stroke-linejoin='round'/>"
static const struct { int action; const char *name, *svg; int color; } ITEMS[] = {
    { P_OFF, "Turn off", SVG("<path d='M12 3.500v8'" LINE "<path d='M7.200 6.600a7.500 7.500 0 1 0 9.600 0'" LINE), 0xD9503F },
    { P_RESTART, "Restart", SVG("<path d='M19.300 13.500a7.500 7.500 0 1 1-1.900-6.300l2.100 2.100'" LINE "<path d='M19.700 4.600v4.800h-4.800'" LINE), 0x2F9F6E },
    { P_SCREEN, "Screen off", SVG("<path d='M19.800 14.300A8 8 0 0 1 9.700 4.200a8 8 0 1 0 10.100 10.100z'/>"), 0x5250C9 },
    { P_HOME, "Home", SVG("<path d='M12 3.600 3.300 11a.8.8 0 0 0 .5 1.400H5.500V19a1.300 1.300 0 0 0 1.300 1.300h3v-5.500h4.400v5.500h3A1.300 1.300 0 0 0 18.500 19v-6.600h1.700a.8.8 0 0 0 .5-1.400z'/>"), 0x3C5FD8 },
};
enum { SIZE = 84, STEP = 122, CARD_Y = 126, CARD_H = 222 };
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
    int w = count * STEP + 40, left = (W - w) / 2; char b[40]; int bat = battery_(); round_fill(&ui, left, CARD_Y, w, CARD_H, 28, 0x1B1D23);
    for (int i = 0; i < count; i++) {
        int x = left + 20 + i * STEP + (STEP - SIZE) / 2, y = CARD_Y + 34;
        if (i == sel) { round_fill(&ui, x - 7, y - 7, SIZE + 14, SIZE + 14, 29, 0x74B4FF); round_fill(&ui, x - 4, y - 4, SIZE + 8, SIZE + 8, 26, 0x1B1D23); }
        round_fill(&ui, x, y, SIZE, SIZE, 22, ITEMS[i].color); glyph(&ui, ITEMS[i].svg, x + 18, y + 18, SIZE - 36);
        text(&ui, ITEMS[i].name, x - 18, y + SIZE + 14, SIZE + 36, 16, i == sel ? 0xF3F4F6 : 0x9AA0AB, CENTER | (i == sel ? BOLD : 0));
    }
    if (bat >= 0) snprintf(b, sizeof b, "Battery %d%% \xC2\xB7 B closes", bat); else snprintf(b, sizeof b, "B closes");
    text(&ui, b, left, CARD_Y + CARD_H - 38, w, 14, 0x9AA0AB, CENTER);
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
