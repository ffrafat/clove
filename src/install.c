/* The installer. It changes GarlicOS files only when it knows them exactly, keeps the originals in CFW/garlic-backup, writes every new file
   next to the old one, reads it back, and only then swaps them. CFW/start, which decides what the console shows first, comes last on
   installing and first on removing, so an interrupted run leaves a console that still starts. */
#include "install.h"
#include "ui.h"
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <zlib.h>
#ifdef __ANDROID__
#include <sys/mount.h>
#else
#define sync()            /* tests on a computer: fsync is enough */
#endif

#define START_ORIGINAL   "2c63197fbc8001de144e593610c19905"          /* GarlicOS 1.4.9, April 2023, both official downloads */
#define RAMDISK_ORIGINAL "9ab21d30851813aab3a13225ea76d6f5"
#define RAMDISK_OURS     "603d7573f88470b82a1935fc35423ba5"
#define RAMDISK_OLDER    "6fc67680b4313945892d0aa6f671992b"      /* with the pictures of Clove 0.1 */
static const struct { const char *name, *original, *early; } ICONS[2] = {      /* early: what our test version painted, before Clove had a name */
    { "ic-retroarch-n.png", "a01477305b022cf5d10cb2d02e921da4", "97c5f55f315dbed628028c933bb2c910" }, { "ic-retroarch-f.png", "0dc522438869508a9c7c465407f1542f", "c1503d4c44e104d98fe1941a4c2996d1" } };

/* ---------- our own files ---------- */
static const char HOME_SH[] = "#!/bin/sh\n# Runs Clove's home screen. Exit codes: 10 = GarlicOS menu wanted, 0 = shutting down, anything else = it failed.\n"
    "cd \"${0%/*}\" && exec ./clove home /mnt/mmc/Books /mnt/mmc/Roms/APPS/reader/state fonts --apps /mnt/mmc/Roms/APPS > log.txt 2>&1\n";
static const struct { const char *name, *text, *mark; } SCRIPTS[] = {          /* mark: a file with this in it is ours and may be replaced */
    { "Reader.sh", "#!/bin/sh\ncd \"${0%/*}/reader\" && /mnt/mmc/CFW/clove/clove reader /mnt/mmc/Books state fonts \"$@\" > log.txt 2>&1\n", "reader /mnt/mmc/Books state fonts" },
    { "Music.sh", "#!/bin/sh\ncd \"${0%/*}/music\" && HOME_STATE=../reader/state /mnt/mmc/CFW/clove/clove music /mnt/mmc/Music state fonts \"$@\" > log.txt 2>&1\n", "music /mnt/mmc/Music state fonts" },
    { "RetroArch.sh", "#!/bin/sh\n/mnt/mmc/CFW/retroarch/retroarch\n", "/mnt/mmc/CFW/retroarch/retroarch" },
};
enum { NSCRIPTS = 3, NBMPS = 7, NPNGS = 8 };
#define PIC(name) extern const unsigned char name[], name##_end[];
PIC(bmp_0) PIC(bmp_1) PIC(bmp_2) PIC(bmp_3) PIC(bmp_4) PIC(bmp_5) PIC(bmp_low) PIC(png_0) PIC(png_1) PIC(png_2) PIC(png_3) PIC(png_4) PIC(png_5) PIC(png_charge) PIC(png_fail) PIC(clove_sh)
typedef struct { const char *name; const unsigned char *data, *end; } Pic;
#define P(n, v) { n, v, v##_end }
static const Pic BMPS[NBMPS] = { P("0_charger_frame.bmp.gz", bmp_0), P("1_charger_frame.bmp.gz", bmp_1), P("2_charger_frame.bmp.gz", bmp_2), P("3_charger_frame.bmp.gz", bmp_3), P("4_charger_frame.bmp.gz", bmp_4), P("5_charger_frame.bmp.gz", bmp_5), P("battery_low.bmp.gz", bmp_low) };
static const Pic PNGS[NPNGS] = { P("0", png_0), P("1", png_1), P("2", png_2), P("3", png_3), P("4", png_4), P("5", png_5), P("charge", png_charge), P("fail", png_fail) };

/* ---------- files ---------- */
static Paths at_; void install_paths(Paths p) { at_ = p; }
static char problem[400];
static const char *say(const char *f, ...) { va_list v; va_start(v, f); vsnprintf(problem, sizeof problem, f, v); va_end(v); printf("problem: %s\n", problem); return problem; }
/* Paths are short-lived: a few are in use at a time. */
static const char *path(const char *f, ...) { static char b[8][1200]; static int i; char *p = b[i++ & 7]; va_list v; va_start(v, f); vsnprintf(p, sizeof b[0], f, v); va_end(v); return p; }
#define CARD(...) path("%s/" __VA_ARGS__)
typedef struct { unsigned char *p; size_t n; } Data;
static Data load(const char *name) {
    Data d = { NULL, 0 }; struct stat s; FILE *f = fopen(name, "rb"); if (!f) return d;
    if (!fstat(fileno(f), &s) && S_ISREG(s.st_mode) && (d.p = malloc(s.st_size + 1))) { d.n = fread(d.p, 1, s.st_size, f); d.p[d.n] = 0; if (d.n != (size_t)s.st_size) { free(d.p); d.p = NULL; } }
    fclose(f); return d;
}
static const char *sum(const void *p, size_t n) {
    static char out[4][33]; static int i; char *o = out[i++ & 3]; unsigned char h[16]; fz_md5 m; fz_md5_init(&m); fz_md5_update(&m, p, n); fz_md5_final(&m, h);
    for (int k = 0; k < 16; k++) snprintf(o + k * 2, 3, "%02x", h[k]);
    return o;
}
static int is(const char *name, const char *want) { Data d = load(name); int r = d.p && !strcmp(sum(d.p, d.n), want); free(d.p); return r; }
static int same(const char *name, const void *p, size_t n) { Data d = load(name); int r = d.p && d.n == n && !memcmp(d.p, p, n); free(d.p); return r; }
static int there(const char *name) { return !access(name, F_OK); }
static void forget_cache(void) { FILE *f = fopen("/proc/sys/vm/drop_caches", "w"); if (f) { fputs("3", f); fclose(f); } }   /* so that reading back really reads the card */
/* Writes NAME.new, reads it back from the card and puts it in place of NAME. */
static const char *put(const char *name, const void *p, size_t n) {
    if (same(name, p, n)) return NULL;
    const char *t = path("%s.new", name), *file = strrchr(name, '/') + 1; FILE *f = fopen(t, "wb"); int ok = f != NULL; if (f) { ok = fwrite(p, 1, n, f) == n && !fflush(f) && !fsync(fileno(f)); ok &= !fclose(f); }
    if (ok) { sync(); forget_cache(); ok = same(t, p, n); }
    if (ok) ok = !move_file(t, name);
    if (!ok) { remove(t); return say("Could not write %s. The card may be full or damaged.", file); }
    sync(); return NULL;
}
static const char *put_text(const char *name, const char *s) { return put(name, s, strlen(s)); }
/* Copies the original to CFW/garlic-backup once. An existing copy is never replaced. */
static const char *keep(const char *from, const char *as) { const char *to = path("%s/CFW/garlic-backup/%s", at_.card, as); if (there(to)) return NULL; Data d = load(from); if (!d.p) return say("Could not read %s.", as); const char *e = put(to, d.p, d.n); free(d.p); return e; }
static char *swap(const char *s, const char *a, const char *b) {   /* replaces the only A in S by B; NULL if there isn't exactly one */
    const char *p = strstr(s, a); if (!p || strstr(p + 1, a)) return NULL;
    size_t n = strlen(s) + strlen(b) + 1; char *o = malloc(n); snprintf(o, n, "%.*s%s%s", (int)(p - s), s, b, p + strlen(a)); return o;
}

/* ---------- CFW/start: home screen first, GarlicOS menu when it is asked for, missing or failing ---------- */
static const char START_OLD[] = "\t\tcd $HOME\n\t\t./main\n\tfi\n", START_NEW[] =
    "\t\tcd $HOME\n"
    "\t\t# Clove home screen. If it is missing, fails, or Consoles is chosen, the GarlicOS menu opens as usual.\n"
    "\t\tif [ \"$CLOVE_MENU\" != garlic ] && [ -x /mnt/mmc/CFW/clove/clove ]\n\t\tthen\n\t\t\tsh /mnt/mmc/CFW/clove/home.sh\n\t\t\tCLOVE_MENU=garlic\n\t\t\tcd $HOME\n\t\tfi\n"
    "\t\tif [ ! -f /mnt/mmc/CFW/shutdown.flag ]\n\t\tthen\n\t\t\t./main\n"
    "\t\t\t# The menu's fourth button starts RetroArch without a game: use it as the way back to the home screen\n"
    "\t\t\tif [ ! -f /mnt/mmc/CFW/shutdown.flag ] && grep -qx /mnt/mmc/CFW/retroarch/retroarch /mnt/mmc/CFW/retroarch/command.sh 2>/dev/null\n"
    "\t\t\tthen\n\t\t\t\trm /mnt/mmc/CFW/retroarch/command.sh\n\t\t\t\tCLOVE_MENU=home\n\t\t\tfi\n\t\tfi\n\tfi\n";
static const char RUN_OLD[] = "\t/mnt/mmc/CFW/retroarch/command.sh\n", RUN_NEW[] = "\tif [ -f /mnt/mmc/CFW/retroarch/command.sh ]\n\tthen\n\t\t/mnt/mmc/CFW/retroarch/command.sh\n\tfi\n";
static const char OFF_OLD[] = "\t\tpoweroff -f\n", OFF_NEW[] = "\t\t# /dev is in memory, so this mark is gone after the restart\n\t\tif [ -f /dev/clove-restart ]\n\t\tthen\n\t\t\treboot -f\n\t\tfi\n\t\tpoweroff -f\n";
static int start_is_ours(void) { Data d = load(CARD("CFW/start", at_.card)); int r = d.p && (strstr((char *)d.p, "/mnt/mmc/CFW/clove/home.sh") || strstr((char *)d.p, "/mnt/mmc/CFW/home/run.sh")); free(d.p); return r; }
int installed(void) { Data d = load(CARD("CFW/start", at_.card)); int r = d.p && strstr((char *)d.p, "/mnt/mmc/CFW/clove/home.sh"); free(d.p); return r; }
static const char *original_start(Data *d) {
    const char *now = CARD("CFW/start", at_.card), *old = CARD("CFW/garlic-backup/start", at_.card);
    if (is(now, START_ORIGINAL)) { *d = load(now); return NULL; }
    if (!there(now)) return say("GarlicOS was not found on this card.");
    if (!start_is_ours()) return say("This is a different GarlicOS version, or another add-on changed its start file. Clove needs GarlicOS 1.4.9.");
    if (is(old, START_ORIGINAL)) { *d = load(old); return NULL; }
    return say("The saved GarlicOS start file is missing or damaged.");
}
static const char *start_on(void) {
    Data d; const char *e = original_start(&d); if (e) return e;
    char *a = swap((char *)d.p, START_OLD, START_NEW), *c = a ? swap(a, RUN_OLD, RUN_NEW) : NULL, *b = c ? swap(c, OFF_OLD, OFF_NEW) : NULL;
    if (!b) e = say("The GarlicOS start file is not as expected.");
    if (!e) e = put(CARD("CFW/garlic-backup/start", at_.card), d.p, d.n);
    if (!e) e = put(CARD("CFW/start.garlic", at_.card), d.p, d.n);       /* next to the real one, for repairs on a computer */
    if (!e) e = put_text(CARD("CFW/start", at_.card), b);
    free(a); free(b); free(c); free(d.p); return e;
}
static const char *start_off(void) { Data d; const char *e = original_start(&d); if (!e) { e = put(CARD("CFW/start", at_.card), d.p, d.n); free(d.p); } return e; }

/* ---------- the menu's fourth button: label and icon ---------- */
static const char *labels(int on) {
    static const char A[] = "\"retroarch-label\": \"RetroArch\"", B[] = "\"retroarch-label\": \"Home\""; const char *e = NULL;
    for (int k = 0; k < 2 && !e; k++) {
        char dir[1200]; snprintf(dir, sizeof dir, "%s/CFW/%s", at_.card, k ? "lang" : "skin"); DIR *d = opendir(dir); struct dirent *f;
        while (d && !e && (f = readdir(d))) if (has_ext(f->d_name, ".json")) {
            const char *n = path("%s/%s", dir, f->d_name); Data t = load(n); char *s = t.p ? swap((char *)t.p, on ? A : B, on ? B : A) : NULL;
            if (s && on) e = keep(n, f->d_name);
            if (s && !e) e = put_text(n, s);
            free(s); free(t.p);
        }
        if (d) closedir(d);
    }
    return e;
}
static int in_poly(const float (*p)[2], int n, float x, float y) { int in = 0; for (int i = 0, j = n - 1; i < n; j = i++) if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0]) in = !in; return in; }
/* Paints a house over the RetroArch sign on the user's own copy of the icon. */
static fz_buffer *paint_house(fz_context *ctx, const Data *d) {
    static const float SHADE[][2] = { {77.5,50}, {111,84}, {200,173}, {140,220}, {51,116} }, HOUSE[][2] = { {77.5,48}, {113,84}, {105,84}, {105,117}, {50,117}, {50,84}, {42,84} };
    fz_buffer *b = NULL, *out = NULL; fz_image *im = NULL; fz_pixmap *m = NULL; fz_var(b); fz_var(im); fz_var(m); fz_var(out);
    fz_try(ctx) {
        b = fz_new_buffer_from_copied_data(ctx, d->p, d->n); im = fz_new_image_from_buffer(ctx, b); m = fz_get_pixmap_from_image(ctx, im, NULL, NULL, NULL, NULL);
        if (m->w != 156 || m->h != 278 || m->n < 3) fz_throw(ctx, FZ_ERROR_GENERIC, "unexpected icon");
        for (int y = 25; y < 145; y++) for (int x = 18; x < 137; x++) {
            float v = 0; for (int i = 0; i < 16; i++) { float px = x + (i % 4 + .5f) / 4, py = y + (i / 4 + .5f) / 4; int house = in_poly(HOUSE, 7, px, py) || (px >= 94 && px < 103 && py >= 53 && py < 73), door = px >= 69 && px < 86 && py >= 92 && py < 117; v += door ? 50 : house ? 255 : in_poly(SHADE, 5, px, py) ? 41 : 50; }
            uint8_t *p = m->samples + y * m->stride + x * m->n; p[0] = p[1] = p[2] = (uint8_t)(v / 16 + .5f); if (m->n > 3) p[3] = 255;
        }
        out = fz_new_buffer_from_pixmap_as_png(ctx, m, fz_default_color_params);
    }
    fz_always(ctx) { fz_drop_pixmap(ctx, m); fz_drop_image(ctx, im); fz_drop_buffer(ctx, b); }
    fz_catch(ctx) fz_report_error(ctx);
    return out;
}
static const char *icons(int on) {
    const char *e = NULL; char note[200] = "", *was = read_file(CARD("CFW/clove", at_.card), "icons.txt");
    for (int i = 0; i < 2 && !e; i++) {
        const char *n = path("%s/CFW/skin/%s", at_.card, ICONS[i].name), *old = path("%s/CFW/garlic-backup/%s", at_.card, ICONS[i].name); Data d = load(n); if (!d.p) continue;
        const char *now = sum(d.p, d.n); char *mine = str(was, ICONS[i].name);
        if (on && !strcmp(now, ICONS[i].original)) {
            e = keep(n, ICONS[i].name); fz_context *ctx = e ? NULL : fz_new_context(NULL, NULL, FZ_STORE_DEFAULT); fz_buffer *b = ctx ? paint_house(ctx, &d) : NULL;
            if (b) { unsigned char *p; size_t l = fz_buffer_storage(ctx, b, &p); e = put(n, p, l); snprintf(note + strlen(note), sizeof note - strlen(note), "%s=%s\n", ICONS[i].name, sum(p, l)); }
            if (ctx) { fz_drop_buffer(ctx, b); fz_drop_context(ctx); }
        } else if (on && (!strcmp(now, mine) || !strcmp(now, ICONS[i].early))) snprintf(note + strlen(note), sizeof note - strlen(note), "%s=%s\n", ICONS[i].name, now);
        else if (!on && (!strcmp(now, mine) || !strcmp(now, ICONS[i].early)) && is(old, ICONS[i].original)) { Data o = load(old); e = put(n, o.p, o.n); free(o.p); }   /* a skin installed later stays as it is */
        free(mine); free(d.p);
    }
    free(was); if (on && !e) e = put_text(CARD("CFW/clove/icons.txt", at_.card), note);
    return e;
}

/* ---------- charging pictures, on the start-up partition ---------- */
int charging_state(void) { Data d = load(path("%s/ramdisk.img", at_.misc)); const char *s = d.p ? sum(d.p, d.n) : ""; int r = !strcmp(s, RAMDISK_ORIGINAL) ? PIC_ORIGINAL : !strcmp(s, RAMDISK_OURS) ? PIC_OURS : !strcmp(s, RAMDISK_OLDER) ? PIC_OLDER : PIC_UNKNOWN; free(d.p); return r; }
static int misc_writable(int on) {
#ifdef __ANDROID__
    if (strcmp(at_.misc, "/misc")) return 1;                         /* a test folder */
    sync(); return !mount("none", at_.misc, NULL, MS_REMOUNT | MS_NOATIME | MS_NODIRATIME | (on ? 0 : MS_RDONLY), "");
#else
    (void)on; return 1;
#endif
}
static unsigned hex(const unsigned char *p) { char b[9] = ""; memcpy(b, p, 8); return (unsigned)strtoul(b, NULL, 16); }
static void be32(unsigned char *p, uLong v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
/* ramdisk.img is a 64-byte U-Boot header and a cpio archive. Our pictures have the size of the originals, so only picture data and two checksums change. */
static int patch_ramdisk(Data d) {
    size_t o = 64; int done = 0;
    while (o + 110 < d.n && !memcmp(d.p + o, "070701", 6)) {
        size_t size = hex(d.p + o + 54), names = hex(d.p + o + 94), data = 64 + ((o - 64 + 110 + names + 3) & ~(size_t)3); if (data + size > d.n || !names || d.p[o + 109 + names]) return 0;
        const char *name = (char *)d.p + o + 110; if (!strcmp(name, "TRAILER!!!")) break;
        for (int i = 0; i < NPNGS; i++) if (!strcmp(name, path("res/images/charger/battery_%s.png", PNGS[i].name))) { if ((size_t)(PNGS[i].end - PNGS[i].data) != size) return 0; memcpy(d.p + data, PNGS[i].data, size); done++; }
        o = 64 + ((data - 64 + size + 3) & ~(size_t)3);
    }
    be32(d.p + 24, crc32(0, d.p + 64, (uInt)(d.n - 64))); memset(d.p + 4, 0, 4); be32(d.p + 4, crc32(0, d.p, 64));
    return done == NPNGS && !strcmp(sum(d.p, d.n), RAMDISK_OURS);
}
static const char *charging(int on) {
    int now = charging_state(); if (now == PIC_UNKNOWN || now == (on ? PIC_OURS : PIC_ORIGINAL)) return NULL;
    const char *live = path("%s/ramdisk.img", at_.misc), *e = NULL; mkdir(CARD("CFW/garlic-backup/charging", at_.card), 0755); struct statvfs v;
    if (on || now == PIC_OLDER) e = keep(now == PIC_OLDER ? path("%s/ramdisk.old", at_.misc) : live, "charging/ramdisk.img");      /* does nothing if there is a copy already */
    char old[1200]; snprintf(old, sizeof old, "%s/CFW/garlic-backup/charging/ramdisk.img", at_.card);
    if (!e && !is(old, RAMDISK_ORIGINAL)) e = say("The saved copy of ramdisk.img is damaged. The charging pictures were left alone.");
    if (e) return e;
    Data d = load(old); if (on && !patch_ramdisk(d)) { free(d.p); return say("The charging pictures did not fit. They were left alone."); }
    if (!statvfs(at_.misc, &v) && (unsigned long long)v.f_bavail * v.f_frsize < 2 * d.n + 100000) { free(d.p); return say("The start-up partition is full. The charging pictures were left alone."); }
    if (!misc_writable(1)) { free(d.p); return say("The start-up partition could not be opened for writing. The charging pictures were left alone."); }
    if (on) { Data o = load(old); e = put(path("%s/ramdisk.old", at_.misc), o.p, o.n); free(o.p); }     /* for repairs on a computer */
    if (!e) e = put(path("%s/ramdisk.img", at_.misc), d.p, d.n);
    for (int i = 0; i < NBMPS && !e; i++) {
        const char *n = path("%s/%s", at_.misc, BMPS[i].name); char as[80]; snprintf(as, sizeof as, "charging/%s", BMPS[i].name); if (!there(n)) continue;
        if (on) { if (now != PIC_OLDER) e = keep(n, as); if (!e) e = put(n, BMPS[i].data, BMPS[i].end - BMPS[i].data); }
        else { Data o = load(path("%s/CFW/garlic-backup/%s", at_.card, as)); if (o.p) e = put(n, o.p, o.n); free(o.p); }
    }
    free(d.p); misc_writable(0); return e;
}

/* ---------- the steps ---------- */
const char *install_check(void) {
    Data d; const char *e = original_start(&d); if (e) return e;
    free(d.p); struct statvfs v; char md5name[1200]; snprintf(md5name, sizeof md5name, "%s.md5", at_.self);
    for (int i = 0; i < NSCRIPTS; i++) { Data t = load(CARD("Roms/APPS/%s", at_.card, SCRIPTS[i].name)); int other = t.p && !strstr((char *)t.p, SCRIPTS[i].mark); free(t.p); if (other) return say("Roms/APPS/%s belongs to another app. Rename it, then try again.", SCRIPTS[i].name); }
    if (!statvfs(at_.card, &v) && (unsigned long long)v.f_bavail * v.f_frsize < 40000000) return say("The card needs 40 MB of free space.");
    Data self = load(at_.self), want = load(md5name); if (!self.p) e = say("Clove could not read its own program file."); else if (want.p && strncmp((char *)want.p, sum(self.p, self.n), 32)) e = say("The Clove download was damaged while copying. Copy it to the card again.");
    free(self.p); free(want.p); return e;
}
static const char *programs_on(void) {
    static const char *DIRS[] = { "CFW/garlic-backup", "CFW/clove", "Roms/APPS", "Roms/APPS/reader", "Roms/APPS/reader/state", "Roms/APPS/reader/fonts", "Roms/APPS/music", "Roms/APPS/music/state", "Books", "Music" };
    for (int i = 0; i < 10; i++) { const char *p = CARD("%s", at_.card, DIRS[i]); if (mkdir(p, 0755) && errno != EEXIST) return say("Could not make the folder %s.", DIRS[i]); }
    Data d = load(at_.self); const char *e = d.p ? put(CARD("CFW/clove/clove", at_.card), d.p, d.n) : say("Clove could not read its own program file."); free(d.p);
    if (!e) chmod(CARD("CFW/clove/clove", at_.card), 0755);
    if (!e) e = put_text(CARD("CFW/clove/home.sh", at_.card), HOME_SH);
    for (int i = 0; i < NSCRIPTS && !e; i++) e = put_text(CARD("Roms/APPS/%s", at_.card, SCRIPTS[i].name), SCRIPTS[i].text);
    return e ? e : put(CARD("Roms/APPS/Clove.sh", at_.card), clove_sh, clove_sh_end - clove_sh);
}
static void drop(const char *const *names, int n) { for (int i = 0; i < n; i++) remove(CARD("%s", at_.card, names[i])); }
static const char *tidy(void) {   /* the test version's separate programs, and the unpacked download */
    static const char *const OLD[] = { "CFW/home/home", "CFW/home/run.sh", "CFW/home/log.txt", "CFW/home", "Roms/APPS/reader/reader", "Roms/APPS/music/music" }; drop(OLD, 6);
    static const char *const NEW[] = { "Roms/APPS/clove/clove", "Roms/APPS/clove/clove.md5", "Roms/APPS/clove/._clove", "Roms/APPS/clove/._clove.md5", "Roms/APPS/clove/.DS_Store", "Roms/APPS/clove/log.txt", "Roms/APPS/clove", "Roms/APPS/._Clove.sh", "Roms/APPS/._clove" };
    if (there(CARD("CFW/clove/clove", at_.card))) drop(NEW, 9);
    sync(); return NULL;
}
static const char *programs_off(void) {
    static const char *const A[] = { "CFW/clove/clove", "CFW/clove/home.sh", "CFW/clove/icons.txt", "CFW/clove/log.txt", "CFW/clove/setup.txt", "CFW/clove", "Roms/APPS/Reader.sh", "Roms/APPS/Music.sh", "Roms/APPS/RetroArch.sh", "Roms/APPS/Clove.sh", "Roms/APPS/reader/log.txt", "Roms/APPS/music/log.txt" };
    tidy(); drop(A, 12); sync(); return NULL;
}
static const char *const NAMES[2][6] = { { "Checking the card", "Copying Clove", "Charging pictures", "Setting the home screen", "Home button in the menu", "Tidying up" }, { "Restoring the start file", "Restoring the menu", "Charging pictures", "Removing the apps" } };
int install_steps(int removing) { return removing ? 4 : 6; }
const char *install_name(int removing, int s) { return NAMES[removing][s]; }
const char *install_step(int removing, int s, int pictures) {
    const char *e; printf("step: %s\n", NAMES[removing][s]); fflush(stdout);
    if (removing) switch (s) { case 0: return start_off(); case 1: e = labels(0); return e ? e : icons(0); case 2: return charging(0); default: return programs_off(); }
    switch (s) { case 0: return install_check(); case 1: return programs_on(); case 2: return charging(pictures); case 3: return start_on(); case 4: e = labels(1); return e ? e : icons(1); default: return tidy(); }
}
