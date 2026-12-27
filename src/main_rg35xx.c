/* RG35XX front end: framebuffer, buttons, backlight and power button. No libraries needed on the console.
   Used by all of Clove's apps: clove home|reader|music|setup FOLDER STATE FONTS [--apps DIR] [--open BOOK] [--keys KEYS OUTDIR]
   With --apps it is the home screen: START or MENU held at startup skips it, and a hang while starting ends it. */
#include "app.h"
#include "power.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/rtc.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define LIGHT "/sys/class/backlight/backlight.2/brightness"
#define SHUTDOWN shutdown_flag()
/* GarlicOS watches this file. */
static const char *shutdown_flag(void) { const char *p = getenv("SHUTDOWN_FLAG"); return p ? p : "/mnt/mmc/CFW/shutdown.flag"; }
enum { SLEEP_AFTER = 300 };   /* seconds without a button before the screen turns off */
/* Bionic refuses static ARM programs whose TLS segment is aligned below 32 bytes. */
__attribute__((used, aligned(32))) _Thread_local int tls_align = 1;
static volatile sig_atomic_t quit;
static uint8_t *mem, frame[W*H*3]; static struct fb_var_screeninfo var, old; static size_t mem_len; static int line_len, pages, page, fb = -1, light = 100, pad = -1, pwr = -1, resync;

/* MuPDF logs through Android's logger, which GarlicOS doesn't have: write to log.txt instead. */
int __android_log_print(int level, const char *tag, const char *fmt, ...) {
    (void)level; (void)tag; va_list ap; va_start(ap, fmt); int n = vfprintf(stderr, fmt, ap); va_end(ap); fputc('\n', stderr); return n;
}
static void on_sig(int s) { (void)s; quit = 1; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int read_int(const char *p) { FILE *f = fopen(p, "r"); int v = -1; if (f) { if (fscanf(f, "%d", &v) != 1) v = -1; fclose(f); } return v; }
static void write_int(const char *p, int v) { FILE *f = fopen(p, "w"); if (f) { fprintf(f, "%d", v); fclose(f); } }
static int battery(void) { return read_int("/sys/class/power_supply/battery/capacity"); }
static void brightness(int l) { static const int B[] = { 8, 18, 34, 60, 100, 170, 280, 450, 700, 1000 }; light = B[l < 1 ? 0 : l > 10 ? 9 : l - 1]; write_int(LIGHT, light); }

/* GarlicOS works in 32-bit colour between programs and we draw in 16-bit. A picture left on screen while the depth
   changes shows up in false colours, so clear it first: black is the same in both. */
static void clear_screen(void) { memset(mem, 0, mem_len); }
static int set_depth(struct fb_var_screeninfo *v) {
    struct fb_fix_screeninfo f; if (ioctl(fb, FBIOGET_VSCREENINFO, v)) return -1;
    if (v->bits_per_pixel != 16 || v->red.offset != 11 || v->xres_virtual != W || v->yres_virtual != H * 3) {
        clear_screen();
        v->bits_per_pixel = 16; v->xres_virtual = W; v->yres_virtual = H * 3; v->xoffset = v->yoffset = 0; v->activate = FB_ACTIVATE_NOW;
        v->red = (struct fb_bitfield){ 11, 5, 0 }; v->green = (struct fb_bitfield){ 5, 6, 0 }; v->blue = (struct fb_bitfield){ 0, 5, 0 }; v->transp = (struct fb_bitfield){ 0, 0, 0 };
        if (ioctl(fb, FBIOPUT_VSCREENINFO, v)) { v->yres_virtual = H; if (ioctl(fb, FBIOPUT_VSCREENINFO, v)) return -1; }
        if (ioctl(fb, FBIOGET_VSCREENINFO, v)) return -1;
    }   /* else one of our own programs was here: its last picture stays until we draw on the next page */
    if (v->bits_per_pixel != 16 || ioctl(fb, FBIOGET_FSCREENINFO, &f)) return -1;
    line_len = f.line_length; pages = v->yres_virtual / H; page = v->yoffset / H; return 0;
}
/* Hands the screen to the next program, or leaves it dark when the console is turning off. */
static void leave_screen(int light_before) {
    if (!access(SHUTDOWN, F_OK)) { write_int(LIGHT, 0); clear_screen(); return; }
    if (old.bits_per_pixel != 16) { clear_screen(); ioctl(fb, FBIOPUT_VSCREENINFO, &old); }
    if (light_before > 0) write_int(LIGHT, light_before);
}
static void present(const uint8_t *p, int st) {
    if (quit) return;   /* turning off: don't flash the home screen after an app */
    page = (page + 1) % pages;
    for (int y = 0; y < H; y++) {
        const uint8_t *s = p + y * st; uint16_t *d = (uint16_t *)(mem + (size_t)(page * H + y) * line_len); memcpy(frame + y * W * 3, s, W * 3);
        for (int x = 0; x < W; x++, s += 3) d[x] = (uint16_t)((s[0] >> 3) << 11 | (s[1] >> 2) << 5 | s[2] >> 3);
    }
    var.yoffset = page * H; ioctl(fb, FBIOPAN_DISPLAY, &var);
}
static int open_input(const char *want) {
    for (int i = 0; i < 8; i++) {
        char p[32], n[64] = ""; snprintf(p, sizeof p, "/dev/input/event%d", i); int f = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) continue;
        ioctl(f, EVIOCGNAME(sizeof n), n); if (strstr(n, want)) return f; close(f);
    }
    return -1;
}
static unsigned key(int c) {
    switch (c) { case 304: return K_A; case 305: return K_B; case 307: return K_X; case 308: return K_Y; case 310: return K_L; case 311: return K_R;
        case 314: return K_SELECT; case 315: return K_START; case 316: return K_MENU; case 317: return K_VOLUP; case 318: return K_VOLDOWN;
        /* The standard Linux button driver sends the D-pad and L2/R2 as keys; GarlicOS sends them as axes. */
        case KEY_UP: return K_UP; case KEY_DOWN: return K_DOWN; case KEY_LEFT: return K_LEFT; case KEY_RIGHT: return K_RIGHT; case 312: return K_L2; case 313: return K_R2; } return 0;
}
static unsigned axis(unsigned held, int code, int v) {
    unsigned neg = 0, pos = 0;
    if (code == ABS_HAT0X) neg = K_LEFT, pos = K_RIGHT; else if (code == ABS_HAT0Y) neg = K_UP, pos = K_DOWN; else if (code == ABS_Z) pos = K_L2; else if (code == ABS_RZ) pos = K_R2;
    held &= ~(neg | pos); return v < 0 ? held | neg : v > 0 ? held | pos : held;
}
static void drain(int f) { struct input_event e; while (f >= 0 && read(f, &e, sizeof e) == (ssize_t)sizeof e) {} }
static void run(const char *script, const char *x, const char *y) {
    pid_t p = fork();
    if (!p) {
        signal(SIGTERM, SIG_DFL); signal(SIGINT, SIG_DFL); signal(SIGHUP, SIG_DFL); setenv("HOME", "/mnt/mmc/CFW/retroarch", 1); if (chdir("/mnt/mmc/CFW/retroarch")) {}
        execl("/bin/sh", "sh", script, x, y, (char *)NULL); _exit(127);
    }
    int st = 0; if (p > 0) while (waitpid(p, &st, 0) < 0 && errno == EINTR) if (quit) kill(p, SIGTERM);
    printf("%s ended with %d\n", script, WIFEXITED(st) ? WEXITSTATUS(st) : -1); fflush(stdout);
    if (!access(SHUTDOWN, F_OK)) { quit = 1; return; }   /* the app asked for a shutdown */
    if (set_depth(&var)) perror("screen mode");
    drain(pad); drain(pwr); resync = 1; write_int(LIGHT, light);
}
static time_t clock_now(void) { return time(NULL); }
static void set_clock(time_t t) {
    struct timeval tv = { t, 0 }; settimeofday(&tv, NULL); struct tm m; gmtime_r(&t, &m); int f = open("/dev/rtc0", O_RDWR | O_CLOEXEC);
    struct rtc_time r = { m.tm_sec, m.tm_min, m.tm_hour, m.tm_mday, m.tm_mon, m.tm_year, m.tm_wday, m.tm_yday, 0 };
    if (f < 0 || ioctl(f, RTC_SET_TIME, &r)) perror("rtc");
    if (f >= 0) close(f);
}
static void shut_down(void) { FILE *f = fopen(SHUTDOWN, "w"); if (f) fclose(f); quit = 1; }
static void restart(void) { FILE *f = fopen("/dev/clove-restart", "w"); if (f) fclose(f); shut_down(); }   /* read by CFW/start, see install.c */
#define HOLD .7       /* seconds until the power menu opens */
#define HOLD_OFF 3.5  /* keep holding: turn off */
static void loop(App *a) {
    const unsigned REPEAT = K_UP | K_DOWN | K_LEFT | K_RIGHT | K_L | K_R | K_VOLUP | K_VOLDOWN; unsigned held = 0; int asleep = 0, busy = 1; int opened = 0; double next = 0, active = now(), power_at = 0;
    while (!quit) {
        if (resync) { resync = 0; held = 0; power_at = 0; active = now(); }
        struct pollfd p[2] = { { pad, POLLIN, 0 }, { pwr, POLLIN, 0 } }; double t = now(); int wait = busy ? 60 : 1000;
        if (held & REPEAT && !asleep) wait = next > t ? (int)((next - t) * 1000) + 1 : 0;
        if (power_at && wait > 100) wait = 100;
        if (poll(p, pwr >= 0 ? 2 : 1, wait) < 0 && errno != EINTR) break;
        struct input_event e; unsigned pressed = 0; ssize_t n;
        while ((n = read(pad, &e, sizeof e)) == (ssize_t)sizeof e) {
            unsigned was = held;
            if (e.type == EV_KEY) { unsigned k = key(e.code); held = e.value ? held | k : held & ~k; } else if (e.type == EV_ABS) held = axis(held, e.code, e.value);
            pressed |= held & ~was;
        }
        if (n < 0 && errno != EAGAIN && errno != EINTR) break;
        t = now(); int toggle = 0;
        while (pwr >= 0 && read(pwr, &e, sizeof e) == (ssize_t)sizeof e) if (e.type == EV_KEY) { if (e.value == 1) power_at = t, opened = 0; else if (!e.value) { toggle = power_at > 0 && !opened; power_at = 0; } }
        if (power_locked) { power_at = 0; toggle = 0; pressed = 0; active = t; }
        if (power_at && t - power_at > HOLD_OFF) { shut_down(); return; }   /* GarlicOS then turns off cleanly */
        if (power_at && !opened && t - power_at > HOLD) { opened = 1; if (asleep) { asleep = 0; write_int(LIGHT, light); } power_open(); active = t; continue; }
        if (toggle && power_is_open()) { power_close(); active = t; continue; }
        if (toggle || (!asleep && t - active > SLEEP_AFTER)) { power_close(); asleep = !asleep || !toggle; if (asleep) { app_save(a); write_int(LIGHT, 0); } else write_int(LIGHT, light); active = t; continue; }
        if (asleep) { if (pressed) { asleep = 0; write_int(LIGHT, light); active = t; } continue; }
        if (pressed && power_is_open()) {
            active = t; held &= ~REPEAT; int r = P_STAY; for (unsigned k = 1; k <= K_LAST && r == P_STAY; k <<= 1) if (pressed & k) r = power_key(k);
            if (r == P_OFF) { shut_down(); return; }
            if (r == P_RESTART) { restart(); return; }
            if (r == P_HOME) return;
            if (r == P_SCREEN) { asleep = 1; app_save(a); write_int(LIGHT, 0); }
            continue;
        }
        if (pressed) { active = t; next = t + .45; for (unsigned k = 1; k <= K_LAST; k <<= 1) if (pressed & k && !app_key(a, k)) return; if (now() + .2 > next) next = now() + .2; busy = 1; continue; }
        if (held & REPEAT) { if (t >= next) { active = t; for (unsigned k = 1; k <= K_LAST; k <<= 1) if (held & REPEAT & k && !app_key(a, k)) return; next = now() + .11; busy = 1; } continue; }
        busy = app_idle(a);
    }
}
int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "--version")) { puts("Clove " CLOVE_VERSION); return 0; }
    if (argc < 5 || !choose_program(argv[1])) { fprintf(stderr, "Clove " CLOVE_VERSION "\nusage: clove home|reader|music|setup FOLDER STATE FONTS\n"); return 2; }
    argc--; argv++;
    tls_align++; signal(SIGINT, on_sig); signal(SIGTERM, on_sig); signal(SIGHUP, on_sig);
    fb = open("/dev/fb0", O_RDWR | O_CLOEXEC); struct fb_fix_screeninfo f; if (fb < 0 || ioctl(fb, FBIOGET_VSCREENINFO, &var)) { perror("fb0"); return 1; }
    old = var; if (var.xres != W || var.yres != H) { fprintf(stderr, "unexpected screen %ux%u\n", var.xres, var.yres); return 1; }
    if (ioctl(fb, FBIOGET_FSCREENINFO, &f)) { perror("fb0"); return 1; }
    mem_len = f.smem_len; mem = mmap(NULL, mem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0); if (mem == MAP_FAILED) { perror("mmap"); return 1; }
    if (set_depth(&var)) { perror("screen mode"); return 1; }
    int before = read_int(LIGHT); if (before > 0) light = before;
    pad = open_input("RG35XX"); pwr = open_input("onoff"); int r = 0; if (pad < 0) { fprintf(stderr, "gamepad not found\n"); return 1; }
    const char *apps = NULL, *book = NULL, *keys = NULL, *out = NULL;
    for (int i = 4; i + 1 < argc; i += 2) { if (!strcmp(argv[i], "--apps")) apps = argv[i+1]; else if (!strcmp(argv[i], "--open")) book = argv[i+1]; else if (!strcmp(argv[i], "--keys") && i + 2 < argc) { keys = argv[i+1]; out = argv[i+2]; i++; } }
    if (!keys && getenv("CHILD_KEYS")) { keys = getenv("CHILD_KEYS"); out = "."; }   /* an app opened by a scripted home screen */
    if (apps) {
        unsigned char b[KEY_MAX / 8 + 1] = { 0 }; ioctl(pad, EVIOCGKEY(sizeof b), b);
        if ((b[315 / 8] >> 315 % 8 | b[316 / 8] >> 316 % 8) & 1) { leave_screen(before); puts("skipped: button held"); return EXIT_MENU; }
        signal(SIGALRM, SIG_DFL); alarm(20);
    }
    Host h = { argv[1], argv[2], argv[3], apps, book, screen_present, brightness, battery, run, clock_now, set_clock, shut_down }; power_init(present, battery, apps != NULL); double t = now(); App *a = app_new(&h);
    alarm(0);
    if (a) { printf("started in %.0f ms\n", (now() - t) * 1e3); fflush(stdout); if (keys) r = run_script(a, keys, out, frame) < 0 ? 2 : app_exit_code(a); else { loop(a); r = app_exit_code(a); } app_save(a); app_free(a); }
    leave_screen(before); return a ? r : 1;
}
