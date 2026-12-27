/* Clove's own app: install, update, charging pictures, remove. The work is in install.c. Folders: Host.books is the games partition,
   Host.state the start-up partition; the running program's path comes in $CLOVE_SELF. */
#include "app.h"
#include "install.h"
#include "power.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { S_MENU, S_CONFIRM, S_WORK, S_DONE, S_FAILED };
enum { R_INSTALL, R_PICTURES, R_REMOVE, R_CLOSE, ROWS };
struct App { Host host; Ui ui; int screen, sel, removing, step, pictures, state, was; char error[400], note[400]; };
static const Theme T = { "Dark", 0x101216, 0xF3F4F6, 0x9AA0AB, 0x23262E, 0x74B4FF };
#define U (&a->ui)
static void row(App *a, int y, int on, const char *name, const char *value) {
    if (on) round_fill(U, 20, y, W - 40, 50, 10, T.panel);
    text(U, name, 36, y + 10, 300, 22, T.ink, LEFT); if (value) text(U, value, 324, y + 13, 280, 17, on ? T.accent : T.dim, RIGHT);
}
/* Longer texts: one line per '\n'. */
static void lines(App *a, const char *s, int y, int size, int color) {
    char b[600]; snprintf(b, sizeof b, "%s", s);
    for (char *p = strtok(b, "\n"); p; p = strtok(NULL, "\n"), y += size * 3 / 2) text(U, p, 30, y, W - 60, size, color, CENTER);
}
static void wrap(char *s, size_t width) {   /* breaks a sentence into lines */
    size_t col = 0; char *space = NULL; for (char *p = s; *p; p++) { if (*p == ' ') space = p; if (++col > width && space) { *space = '\n'; col = p - space; space = NULL; } }
}
static void draw(App *a) {
    char b[200]; fill(U, 0, 0, W, H, T.bg);
    if (a->screen == S_MENU || a->screen == S_CONFIRM) { text(U, "Clove", 36, 22, 300, 30, T.ink, LEFT | BOLD); text(U, CLOVE_VERSION, 444, 32, 160, 17, T.dim, RIGHT); }
    if (a->screen == S_MENU) {
        text(U, a->was ? "Installed on this console" : "Home screen, books and music for GarlicOS", 36, 66, 560, 17, T.dim, LEFT);
        row(a, 112, a->sel == R_INSTALL, a->was ? "Update or repair" : "Install", NULL);
        row(a, 170, a->sel == R_PICTURES, "New charging pictures", a->state == PIC_UNKNOWN ? "Not for this version" : a->pictures ? "Yes" : "No");
        row(a, 228, a->sel == R_REMOVE, "Remove Clove", a->was ? NULL : "Not installed"); row(a, 286, a->sel == R_CLOSE, "Close", NULL);
        lines(a, a->sel == R_PICTURES ? "Changes ramdisk.img, which the console needs to start.\nThe original is kept. Leave this at No if you are unsure." : a->sel == R_REMOVE ? "Puts GarlicOS back as it was.\nBooks, music, games and saves stay." : a->sel == R_INSTALL ? "Games, saves and settings are not touched.\nDo not turn the console off while it works." : "", 386, 17, T.dim);
    } else if (a->screen == S_CONFIRM) {
        lines(a, a->removing ? "Remove Clove?" : "Install with new charging pictures?", 150, 28, T.ink);
        lines(a, a->removing ? "GarlicOS will start as it did before.\nYour books, music and reading positions stay on the card." : "This changes ramdisk.img, which the console needs to start.\nThe original stays on the card as ramdisk.old.", 210, 17, T.dim);
        text(U, "A continues \xC2\xB7 B goes back", 30, 330, W - 60, 20, T.accent, CENTER);
    } else if (a->screen == S_WORK) {
        int n = install_steps(a->removing); text(U, a->removing ? "Removing Clove" : "Installing Clove", 30, 150, W - 60, 28, T.ink, CENTER | BOLD);
        round_fill(U, 120, 220, 400, 10, 5, T.panel); round_fill(U, 120, 220, fz_max(400.f * a->step / n, 10), 10, 5, T.accent);
        text(U, a->step < n ? install_name(a->removing, a->step) : "", 30, 250, W - 60, 19, T.dim, CENTER); text(U, "Do not turn the console off", 30, 400, W - 60, 17, T.dim, CENTER);
    } else {
        int ok = a->screen == S_DONE; text(U, ok ? a->removing ? "Clove is removed" : "Clove is installed" : "Clove stopped", 30, 130, W - 60, 30, T.ink, CENTER | BOLD);
        if (ok) { lines(a, a->removing ? "Turn the console off and on again.\nGarlicOS will start as before." : "Turn the console off and on again to see the new home screen.\nHold START while it starts to open GarlicOS instead.", 195, 18, T.dim); lines(a, a->note, 270, 17, 0xF7C64B); }
        else { lines(a, a->error, 195, 19, T.dim); snprintf(b, sizeof b, a->step ? "Stopped at: %s. The console still starts." : "Nothing was changed.", install_name(a->removing, a->step)); text(U, b, 30, 330, W - 60, 17, T.dim, CENTER); }
        text(U, ok ? "A turns it off now \xC2\xB7 B closes" : "B closes", 30, 400, W - 60, 20, T.accent, CENTER);
    }
    power_locked = a->screen == S_WORK; a->host.present(a->ui.pix->samples, a->ui.pix->stride);
}
static fz_font *load_font(fz_context *ctx, const char *name, int bold, int italic, int exact) { (void)italic; (void)exact; return ui_font(ctx, name, bold); }
App *app_new(const Host *host) {
    App *a = calloc(1, sizeof *a); a->host = *host; a->ui.ctx = fz_new_context(NULL, NULL, 32 << 20); if (!a->ui.ctx) { free(a); return NULL; }
    fz_context *ctx = a->ui.ctx; fz_try(ctx) { fz_register_document_handlers(ctx); fz_install_load_system_font_funcs(ctx, load_font, NULL, load_fallback); a->ui.pix = fz_new_pixmap(ctx, fz_device_rgb(ctx), W, H, NULL, 0); }
    fz_catch(ctx) { fz_report_error(ctx); fz_drop_context(ctx); free(a); return NULL; }
    const char *self = getenv("CLOVE_SELF"); install_paths((Paths){ host->books, host->state, self ? self : "/proc/self/exe" });
    a->was = installed(); a->state = charging_state(); a->pictures = a->state == PIC_OURS; draw(a); return a;
}
static void begin(App *a) {
    int b = a->host.battery(); a->step = 0; a->error[0] = a->note[0] = 0; a->screen = S_WORK;
    if (b >= 0 && b < 20) { snprintf(a->error, sizeof a->error, "The battery is at %d%%.\nCharge it to at least 20%% first.", b); a->screen = S_FAILED; }
}
int app_key(App *a, unsigned k) {
    if (a->screen == S_WORK) return 1;
    if (a->screen == S_MENU) {
        if (k == K_UP || k == K_DOWN) a->sel = (a->sel + (k == K_UP ? ROWS - 1 : 1)) % ROWS;
        else if (k == K_B || k == K_MENU || (k == K_A && a->sel == R_CLOSE)) return 0;
        else if (a->sel == R_PICTURES && (k == K_A || k == K_LEFT || k == K_RIGHT) && a->state != PIC_UNKNOWN) a->pictures = !a->pictures;
        else if (k == K_A && a->sel == R_INSTALL) { a->removing = 0; if (a->pictures && a->state == PIC_ORIGINAL) a->screen = S_CONFIRM; else begin(a); }
        else if (k == K_A && a->sel == R_REMOVE && a->was) { a->removing = 1; a->screen = S_CONFIRM; }
    } else if (a->screen == S_CONFIRM) { if (k == K_A) begin(a); else if (k == K_B) a->screen = S_MENU; }
    else { if (k == K_A && a->screen == S_DONE) { a->host.shutdown(); return 0; } if (k == K_B || k == K_MENU) return 0; }
    draw(a); return 1;
}
int app_idle(App *a) {
    if (a->screen != S_WORK) return 0;
    if (a->step >= install_steps(a->removing)) { a->screen = S_DONE; draw(a); return 0; }
    const char *e = install_step(a->removing, a->step, a->pictures);
    if (e && !strcmp(install_name(a->removing, a->step), "Charging pictures")) { snprintf(a->note, sizeof a->note, "%s", e); wrap(a->note, 60); e = NULL; }   /* everything else works without them */
    if (e) { snprintf(a->error, sizeof a->error, "%s", e); wrap(a->error, 54); a->screen = S_FAILED; } else a->step++;
    draw(a); return a->screen == S_WORK;
}
void app_save(App *a) { (void)a; }
int app_exit_code(App *a) { return a->screen == S_FAILED; }
void app_free(App *a) { fz_context *ctx = a->ui.ctx; ui_free(&a->ui); fz_drop_context(ctx); free(a); }
