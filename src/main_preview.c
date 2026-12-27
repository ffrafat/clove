/* Mac test version: clove-preview home|reader|music|setup BOOKS STATE FONTS KEYS OUTDIR [APPS [OPEN]]   (keys are explained in script.c) */
#include "app.h"
#include "power.h"
#include <stdio.h>
#include <string.h>
static uint8_t last[W*H*3];
static void present(const uint8_t *p, int st) { for (int y = 0; y < H; y++) memcpy(last + y*W*3, p + y*st, W*3); }
static void bright(int l) { printf("brightness %d\n", l); }
static int battery(void) { return 98; }
static time_t t0 = 1798115400;   /* 24 December 2026, 12:30 */
static time_t clock_now(void) { return t0; }
static void set_clock(time_t t) { t0 = t; printf("clock %ld\n", (long)t); }
static void run(const char *s, const char *a, const char *b) { printf("run %s %s %s\n", s, a ? a : "", b ? b : ""); }
static void off(void) { puts("shutdown"); }
int main(int c, char **v) {
    if (c < 7 || !choose_program(v[1])) return 2;
    c--; v++;
    Host h = { v[1], v[2], v[3], c > 6 ? v[6] : NULL, c > 7 ? v[7] : NULL, screen_present, bright, battery, run, clock_now, set_clock, off }; power_init(present, battery, !strcmp(v[0], "home")); App *a = app_new(&h); if (!a) return 1;
    int r = run_script(a, v[4], v[5], last); printf("exit code %d\n", app_exit_code(a)); app_save(a); app_free(a); puts("closed"); return r < 0;
}
