/* Clove's own app: install, update, charging pictures, remove. The work is in install.c. Folders: Host.books is the games partition,
   Host.state the start-up partition; the running program's path comes in $CLOVE_SELF. */
#include "app.h"
#include "install.h"
#include "power.h"
#include "look.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { S_MENU, S_CONFIRM, S_WORK, S_DONE, S_FAILED };
enum { R_INSTALL, R_PICTURES, R_REMOVE, R_CLOSE, ROWS };
struct App { Host host; Ui ui; int screen, sel, sure, removing, step, pictures, state, was; char error[400], note[400]; };
#define U (&a->ui)
static void wrap(char *s, size_t width) {   /* breaks a sentence into lines */
    size_t col = 0; char *space = NULL; for (char *p = s; *p; p++) { if (*p == ' ') space = p; if (++col > width && space) { *space = '\n'; col = p - space; space = NULL; } }
}
static void draw(App *a) {
    char b[200]; ground(U); int bat = a->host.battery();
    if (a->screen == S_MENU) {
        title(U, "Clove", CLOVE_VERSION); text(U, a->was ? "Installed on this console" : "Home screen, books and music for GarlicOS", MARGIN, 62, W - 2 * MARGIN, LABEL, look->dim, LEFT);
        row(U, 104, ROW_1, a->sel == R_INSTALL, NULL, a->was ? "Update or repair" : "Install", NULL, NULL);
        row(U, 160, ROW_1, a->sel == R_PICTURES, NULL, "New charging pictures", NULL, a->state == PIC_UNKNOWN ? "Not for this version" : a->pictures ? "Yes" : "No");
        row(U, 216, ROW_1, a->sel == R_REMOVE, NULL, "Remove Clove", NULL, a->was ? NULL : "Not installed"); row(U, 272, ROW_1, a->sel == R_CLOSE, NULL, "Close", NULL, NULL);
        lines(U, a->sel == R_PICTURES ? "Changes ramdisk.img, which the console needs to start.\nThe original is kept. Leave this at No if you are unsure." : a->sel == R_REMOVE ? "Puts GarlicOS back as it was.\nBooks, music, games and saves stay." : a->sel == R_INSTALL ? "Games, saves and settings are not touched.\nDo not turn the console off while it works." : "", 372, LABEL, look->dim);
        buttons(U, a->sel == R_INSTALL ? a->was ? "^ Choose|A Update|B Close|T Hide" : "^ Choose|A Install|B Close|T Hide" : a->sel == R_PICTURES && a->state != PIC_UNKNOWN ? "^ Choose|<A Change|B Close|T Hide" : a->sel == R_REMOVE && a->was ? "^ Choose|A Remove|B Close|T Hide" : a->sel == R_CLOSE ? "^ Choose|AB Close|T Hide" : "^ Choose|B Close|T Hide", NULL);
    } else if (a->screen == S_CONFIRM) {
        title_battery(U, a->removing ? "Remove Clove?" : "Change the charging pictures?", bat);
        lines(U, a->removing ? "GarlicOS will start as it did before.\nYour books, music and reading positions stay on the card." : "This changes ramdisk.img, which the console needs to start.\nThe original stays on the card as ramdisk.old.", 78, LABEL, look->dim);
        row(U, 160, ROW_1, !a->sure, NULL, "Go back", NULL, NULL); if (a->sure) pill(U, 216, ROW_1);
        text(U, a->removing ? "Remove Clove" : "Install with new pictures", MARGIN, 228, W - 2 * MARGIN, ROW, a->sure ? look->on : a->removing ? look->alert : look->ink, LEFT);
        buttons(U, a->sure ? a->removing ? "^ Choose|A Remove|B Back|T Hide" : "^ Choose|A Install|B Back|T Hide" : "^ Choose|AB Back|T Hide", NULL);
    } else if (a->screen == S_WORK) {
        int n = install_steps(a->removing); title_battery(U, a->removing ? "Removing Clove" : "Installing Clove", bat);
        text(U, a->step < n ? install_name(a->removing, a->step) : "", MARGIN, 196, W - 2 * MARGIN, ROW, look->ink, LEFT); progress(U, MARGIN, 240, W - 2 * MARGIN, (float)a->step / n); text(U, "Do not turn the console off", MARGIN, 256, W - 2 * MARGIN, LABEL, look->dim, LEFT);
    } else {
        int ok = a->screen == S_DONE; title_battery(U, ok ? a->removing ? "Clove is removed" : "Clove is installed" : "Clove stopped", bat);
        if (ok) { lines(U, a->removing ? "Turn the console off and on again.\nGarlicOS will start as before." : "Turn the console off and on again to see the new home screen.\nHold START while it starts to open GarlicOS instead.", 84, LABEL, look->ink); lines(U, a->note, 160, LABEL, look->alert); }
        else { lines(U, a->error, 84, ROW, look->alert); snprintf(b, sizeof b, a->step ? "Stopped at: %s. The console still starts." : "Nothing was changed.", install_name(a->removing, a->step)); text(U, b, MARGIN, 230, W - 2 * MARGIN, LABEL, look->dim, LEFT); }
        buttons(U, ok ? "A Turn off now|B Close|T Hide" : "B Close|T Hide", NULL);
    }
    power_locked = a->screen == S_WORK; a->host.present(a->ui.pix->samples, a->ui.pix->stride);
}
static fz_font *load_font(fz_context *ctx, const char *name, int bold, int italic, int exact) { (void)italic; (void)exact; return ui_font(ctx, name, bold); }
App *app_new(const Host *host) {
    App *a = calloc(1, sizeof *a); a->host = *host; a->ui.ctx = fz_new_context(NULL, NULL, 32 << 20); if (!a->ui.ctx) { free(a); return NULL; }
    fz_context *ctx = a->ui.ctx; fz_try(ctx) { fz_register_document_handlers(ctx); fz_install_load_system_font_funcs(ctx, load_font, NULL, load_fallback); a->ui.pix = fz_new_pixmap(ctx, fz_device_rgb(ctx), W, H, NULL, 0); }
    fz_catch(ctx) { fz_report_error(ctx); fz_drop_context(ctx); free(a); return NULL; }
    const char *self = getenv("CLOVE_SELF"); install_paths((Paths){ host->books, host->state, self ? self : "/proc/self/exe" });
    a->was = installed(); a->state = charging_state(); a->pictures = a->state == PIC_OURS || a->state == PIC_OLDER; look_open(getenv("HOME_STATE")); draw(a); return a;
}
static void begin(App *a) {
    int b = a->host.battery(); a->step = 0; a->error[0] = a->note[0] = 0; a->screen = S_WORK;
    if (b >= 0 && b < 20) { snprintf(a->error, sizeof a->error, "The battery is at %d%%.\nCharge it to at least 20%% first.", b); a->screen = S_FAILED; }
}
int app_key(App *a, unsigned k) {
    if (a->screen == S_WORK) return 1;
    if (k == K_SELECT) { strip_toggle(); draw(a); return 1; }
    if (a->screen == S_MENU) {
        if (k == K_UP || k == K_DOWN) a->sel = (a->sel + (k == K_UP ? ROWS - 1 : 1)) % ROWS;
        else if (k == K_B || k == K_MENU || (k == K_A && a->sel == R_CLOSE)) return 0;
        else if (a->sel == R_PICTURES && (k == K_A || k == K_LEFT || k == K_RIGHT) && a->state != PIC_UNKNOWN) a->pictures = !a->pictures;
        else if (k == K_A && a->sel == R_INSTALL) { a->removing = 0; if (a->pictures && (a->state == PIC_ORIGINAL || a->state == PIC_OLDER)) { a->screen = S_CONFIRM; a->sure = 0; } else begin(a); }
        else if (k == K_A && a->sel == R_REMOVE && a->was) { a->removing = 1; a->screen = S_CONFIRM; a->sure = 0; }
    } else if (a->screen == S_CONFIRM) { if (k == K_UP || k == K_DOWN) a->sure = !a->sure; else if (k == K_A && a->sure) begin(a); else if (k == K_A || k == K_B) a->screen = S_MENU; }
    else { if (k == K_A && a->screen == S_DONE) { a->host.shutdown(); return 0; } if (k == K_B || k == K_MENU) return 0; }
    draw(a); return 1;
}
int app_idle(App *a) {
    if (a->screen != S_WORK) return 0;
    if (a->step >= install_steps(a->removing)) { a->screen = S_DONE; draw(a); return 0; }
    const char *e = install_step(a->removing, a->step, a->pictures);
    if (e && !strcmp(install_name(a->removing, a->step), "Charging pictures")) { snprintf(a->note, sizeof a->note, "%s", e); wrap(a->note, 60); e = NULL; }   /* everything else works without them */
    if (e) { snprintf(a->error, sizeof a->error, "%s", e); wrap(a->error, 48); a->screen = S_FAILED; } else a->step++;
    draw(a); return a->screen == S_WORK;
}
void app_save(App *a) { (void)a; }
int app_exit_code(App *a) { return a->screen == S_FAILED; }
void app_free(App *a) { fz_context *ctx = a->ui.ctx; ui_free(&a->ui); fz_drop_context(ctx); free(a); }
