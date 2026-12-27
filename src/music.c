/* Music player: albums, artists, songs and a playing screen. Implements the same interface as the reader and the home screen.
   Folders: Host.books is the music folder. The theme is the home screen's, read from $HOME_STATE. Playback itself is in engine.c. */
#include "app.h"
#include "look.h"
#include "decode.h"
#include "engine.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { ALBUMS, ARTISTS, SONGS, TABS, ROWS = 5, LIST_Y = 76, STEP = 62, ART = 236, MAX_SONGS = 8000 };
typedef struct { char *path, *title, *artist, *album, *by; int disc, track, secs, known; long size, mtime; } Song;     /* by: who the album is filed under */
typedef struct { int first, n; } Group;
struct App {
    Host host; Ui ui;
    Song *songs; int nsongs, scanned, dirty;               /* in artist, album, track order once all are known */
    Group *groups[2]; int ngroups[2]; int *az;             /* albums and artists; all songs by title */
    int tab, open, sel[TABS], in, playing;                 /* open: group being looked into, or -1; in: row in it; playing: the big screen */
    int *queue, nqueue, shuffle, repeat, volume; double volume_shown;
    int art_for; fz_pixmap *art; int art_due;
    long drawn; char *resume; double resume_at; char note[80]; double note_until;
};
#define U (&a->ui)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

/* ---------- library ---------- */
static int cmp_song(const void *x, const void *y) {
    const Song *a = x, *b = y; int c; if ((c = strcasecmp(a->by, b->by)) || (c = strcasecmp(a->album, b->album)) || (c = a->disc - b->disc) || (c = a->track - b->track)) return c; return strcasecmp(a->path, b->path);
}
static Song *az_songs; static int cmp_title(const void *x, const void *y) { const Song *a = &az_songs[*(const int *)x], *b = &az_songs[*(const int *)y]; int c = strcasecmp(a->title, b->title); return c ? c : strcmp(a->path, b->path); }
static int cmp_path(const void *x, const void *y) { return strcmp(((const Song *)x)->path, ((const Song *)y)->path); }
static void free_song(Song *s) { free(s->path); free(s->title); free(s->artist); free(s->album); free(s->by); }
static void walk(App *a, const char *dir, int depth) {
    DIR *d = opendir(dir); struct dirent *e; if (!d) return;
    while ((e = readdir(d)) && a->nsongs < MAX_SONGS) {
        if (e->d_name[0] == '.') continue;
        char p[1024]; if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p) continue; struct stat st; if (stat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 8) walk(a, p, depth + 1); continue; }
        if (!is_music(e->d_name) || st.st_size < 256) continue;
        a->songs = realloc(a->songs, sizeof(Song) * (a->nsongs + 1)); a->songs[a->nsongs++] = (Song){ .path = strdup(p), .size = (long)st.st_size, .mtime = (long)st.st_mtime };
    }
    closedir(d);
}
/* What a file without tags is called: "03 - Name.mp3" is Name, in an album called like its folder. */
static char *name_of(const char *path) {
    const char *b = strrchr(path, '/') + 1, *p = b; while (*p >= '0' && *p <= '9') p++;
    if (p > b && p - b < 4) { const char *q = p; while (*q && strchr(" .-_", *q)) q++; if (q > p && *q) b = q; } char *s = strdup(b), *dot = strrchr(s, '.'); if (dot && dot > s) *dot = 0; return s;
}
static char *folder_of(App *a, const char *path) { const char *e = strrchr(path, '/'), *s = e; while (s > path && s[-1] != '/') s--; if ((size_t)(e - path) <= strlen(a->host.books)) return strdup("Unknown album"); return strndup(s, e - s); }
static void learn(App *a, Song *s) {
    Tags t; tags_read(s->path, &t); s->title = *t.title ? strdup(t.title) : name_of(s->path); s->artist = strdup(*t.artist ? t.artist : *t.album_artist ? t.album_artist : "Unknown artist");
    s->album = *t.album ? strdup(t.album) : folder_of(a, s->path); s->by = strdup(*t.album_artist ? t.album_artist : s->artist); s->disc = t.disc; s->track = t.track; s->secs = (int)(t.seconds + .5); s->known = 1; tags_free(&t);
}
/* library.txt remembers the tags, one song per line, so that only new files are read. */
static char *field(char **p) { char *s = *p, *e = strpbrk(s, "\t\n"); if (!e) return NULL; *p = e + 1; *e = 0; return s; }
static void load_library(App *a) {
    char p[1100]; snprintf(p, sizeof p, "%s/library.txt", a->host.state); FILE *f = fopen(p, "rb"); if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); char *b = malloc(n + 2), *q = b; n = (long)fread(b, 1, n, f); b[n] = '\n'; b[n+1] = 0; fclose(f); int kept = 0; field(&q);
    while (*q) {
        char *v[10]; int i = 0; for (; i < 10; i++) if (!(v[i] = field(&q))) break;
        if (i < 10) break;
        Song k = { .path = v[0] }, *s = bsearch(&k, a->songs, a->nsongs, sizeof(Song), cmp_path); kept++;
        if (s && !s->known && s->size == atol(v[1]) && s->mtime == atol(v[2])) { s->disc = atoi(v[3]); s->track = atoi(v[4]); s->secs = atoi(v[5]); s->title = strdup(v[6]); s->artist = strdup(v[7]); s->album = strdup(v[8]); s->by = strdup(v[9]); s->known = 1; }
    }
    free(b); if (kept != a->nsongs) a->dirty = 1;
}
static void save_library(App *a) {
    size_t cap = 1 << 16, n = 0; char *b = malloc(cap); n += snprintf(b, cap, "path size time disc track seconds title artist album filed-under\n");
    for (int i = 0; i < a->nsongs; i++) { Song *s = &a->songs[i]; size_t need = strlen(s->path) + strlen(s->title) + strlen(s->artist) + strlen(s->album) + strlen(s->by) + 120; if (n + need > cap) b = realloc(b, cap = (n + need) * 2); n += snprintf(b + n, cap - n, "%s\t%ld\t%ld\t%d\t%d\t%d\t%s\t%s\t%s\t%s\n", s->path, s->size, s->mtime, s->disc, s->track, s->secs, s->title, s->artist, s->album, s->by); }
    write_file(a->host.state, "library.txt", b); free(b); a->dirty = 0;
}
static void arrange(App *a) {
    qsort(a->songs, a->nsongs, sizeof(Song), cmp_song); a->az = malloc(sizeof(int) * (a->nsongs + 1)); az_songs = a->songs; for (int i = 0; i < a->nsongs; i++) a->az[i] = i;
    qsort(a->az, a->nsongs, sizeof(int), cmp_title);
    for (int g = 0; g < 2; g++) { a->groups[g] = malloc(sizeof(Group) * (a->nsongs + 1)); int n = 0; for (int i = 0; i < a->nsongs; i++) { Song *s = &a->songs[i], *q = s - 1; if (!i || strcasecmp(s->by, q->by) || (g == ALBUMS && strcasecmp(s->album, q->album))) a->groups[g][n++] = (Group){ i, 0 }; a->groups[g][n-1].n++; } a->ngroups[g] = n; }
}
static int ready(App *a) { return a->scanned >= a->nsongs; }

/* ---------- playing ---------- */
static Song *current(App *a) { EngineState e = engine_state(); return a->nqueue && e.at < a->nqueue ? &a->songs[a->queue[e.at]] : NULL; }
static char **paths(App *a) { char **p = malloc(sizeof *p * (a->nqueue + 1)); for (int i = 0; i < a->nqueue; i++) p[i] = a->songs[a->queue[i]].path; return p; }
static int mix(App *a, int keep) {        /* shuffles the queue with song `keep` first */
    for (int i = a->nqueue - 1; i > 0; i--) { int j = rand() % (i + 1), t = a->queue[i]; a->queue[i] = a->queue[j]; a->queue[j] = t; }
    for (int i = 0; i < a->nqueue; i++) if (a->queue[i] == keep) { a->queue[i] = a->queue[0]; a->queue[0] = keep; break; }
    return 0;
}
static int cmp_int(const void *x, const void *y) { return *(const int *)x - *(const int *)y; }
static void start(App *a, const int *list, int first, int n, int at, double from, int play) {      /* list NULL: n songs from `first` */
    int *q = malloc(sizeof(int) * (n + 1)); for (int i = 0; i < n; i++) q[i] = list ? list[i] : first + i;
    free(a->queue); a->queue = q; a->nqueue = n; if (a->shuffle) at = mix(a, q[at]);
    char **p = paths(a); engine_play(p, n, at, from, play); free(p); a->art_for = -1;
}
static void toggle_shuffle(App *a) {
    a->shuffle = !a->shuffle; if (!a->nqueue) return;
    EngineState e = engine_state(); int cur = a->queue[e.at], at = 0;
    if (a->shuffle) at = mix(a, cur); else { qsort(a->queue, a->nqueue, sizeof(int), cmp_int); while (a->queue[at] != cur) at++; }
    char **p = paths(a); engine_requeue(p, a->nqueue, at); free(p);
}
static void set_volume(App *a, int v) { a->volume = clamp(v, 0, VOLUME_MAX); engine_volume(a->volume); a->volume_shown = now() + 1.5; }
static void save_state(App *a) {
    char b[1400]; Song *s = ready(a) ? current(a) : NULL; EngineState e = engine_state();
    snprintf(b, sizeof b, "volume=%d\nshuffle=%d\nrepeat=%d\ntab=%d\nsong=%s\nat=%d\n", a->volume, a->shuffle, a->repeat, a->tab, s ? s->path : a->resume ? a->resume : "", s ? (int)e.pos : (int)a->resume_at); write_file(a->host.state, "player.txt", b);
}
static void restore(App *a) {             /* the last song, paused, with its album around it */
    for (int i = 0; a->resume && i < a->nsongs; i++) if (!strcmp(a->songs[i].path, a->resume)) for (int g = 0; g < a->ngroups[ALBUMS]; g++) { Group *k = &a->groups[ALBUMS][g]; if (i >= k->first && i < k->first + k->n) { start(a, NULL, k->first, k->n, i - k->first, a->resume_at, 0); a->sel[ALBUMS] = g; return; } }
}

/* ---------- cover: inside the file, or cover/folder/front.jpg or .png next to it ---------- */
static void load_art(App *a, Song *s) {
    fz_context *ctx = a->ui.ctx; fz_drop_pixmap(ctx, a->art); a->art = NULL; int n = 0; uint8_t *raw = picture_read(s->path, &n);
    if (!raw) {
        char dir[1024]; snprintf(dir, sizeof dir, "%s", s->path); *strrchr(dir, '/') = 0; DIR *d = opendir(dir); struct dirent *e; char best[1300] = "";
        while (d && (e = readdir(d))) if (has_ext(e->d_name, ".jpg") || has_ext(e->d_name, ".jpeg") || has_ext(e->d_name, ".png")) { int good = !strncasecmp(e->d_name, "cover", 5) || !strncasecmp(e->d_name, "folder", 6) || !strncasecmp(e->d_name, "front", 5) || !strncasecmp(e->d_name, "album", 5); if (good) snprintf(best, sizeof best, "%s/%s", dir, e->d_name); }
        if (d) closedir(d);
        FILE *f = *best ? fopen(best, "rb") : NULL; if (f) { fseek(f, 0, SEEK_END); n = (int)ftell(f); rewind(f); if (n > 0 && n < 16 << 20 && (raw = malloc(n))) n = (int)fread(raw, 1, n, f); fclose(f); }
    }
    if (!raw) return;
    fz_buffer *b = NULL; fz_image *im = NULL; fz_pixmap *p = NULL, *q = NULL; fz_var(b); fz_var(im); fz_var(p); fz_var(q);
    fz_try(ctx) {
        b = fz_new_buffer_from_copied_data(ctx, raw, n); im = fz_new_image_from_buffer(ctx, b); if ((int64_t)im->w * im->h > 40000000) fz_throw(ctx, FZ_ERROR_LIMIT, "cover too large");
        fz_matrix m = fz_scale(ART, ART); int w, h; p = fz_get_pixmap_from_image(ctx, im, NULL, &m, &w, &h); if (p->alpha || p->n != 3) { q = fz_convert_pixmap(ctx, p, fz_device_rgb(ctx), NULL, NULL, fz_default_color_params, 0); fz_drop_pixmap(ctx, p); p = q; q = NULL; }
        int W0 = p->w, H0 = p->h; float k = fz_max((float)ART / W0, (float)ART / H0); q = fz_scale_pixmap(ctx, p, 0, 0, ceilf(W0 * k), ceilf(H0 * k), NULL);      /* fill the square, trim the longer side */
        if (q && q->n == 3 && q->w >= ART && q->h >= ART) {
            a->art = fz_new_pixmap(ctx, fz_device_rgb(ctx), ART, ART, NULL, 0); int ox = (q->w - ART) / 2, oy = (q->h - ART) / 2;
            for (int y = 0; y < ART; y++) memcpy(a->art->samples + y * a->art->stride, q->samples + (y + oy) * q->stride + ox * 3, ART * 3);
        }
    }
    fz_always(ctx) { fz_drop_pixmap(ctx, p); fz_drop_pixmap(ctx, q); fz_drop_image(ctx, im); fz_drop_buffer(ctx, b); }
    fz_catch(ctx) fz_report_error(ctx);
    free(raw);
}

/* ---------- drawing ---------- */
static void length(int s, char *b, size_t n) { if (s >= 3600) snprintf(b, n, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else snprintf(b, n, "%d:%02d", s / 60, s % 60); }
static int rows(App *a) { return a->open >= 0 ? a->groups[a->tab][a->open].n : a->tab == SONGS ? a->nsongs : a->ngroups[a->tab]; }
static int song_at(App *a, int i) { return a->open >= 0 ? a->groups[a->tab][a->open].first + i : a->az[i]; }
static void draw_list(App *a) {
    static const char *N[] = { "Albums", "Artists", "Songs" }; static const int X[] = { 36, 170, 292 }; int n = rows(a), sel = a->open >= 0 ? a->in : a->sel[a->tab], bat = a->host.battery(); char b[600], c[32];
    if (a->open >= 0) { Song *s = &a->songs[a->groups[a->tab][a->open].first]; title_battery(U, a->tab == ALBUMS ? s->album : s->by, bat); }
    else { title_battery(U, "", bat); for (int i = 0; i < TABS; i++) text(U, N[i], X[i], 22, 124, TITLE, i == a->tab ? look->ink : look->dim, LEFT | BOLD); }
    int top = clamp(sel - ROWS / 2, 0, n > ROWS ? n - ROWS : 0); Song *cur = current(a);
    for (int i = top; i < n && i < top + ROWS; i++) {
        int here; const char *one; *c = 0;
        if (a->open >= 0 || a->tab == SONGS) {
            Song *s = &a->songs[song_at(a, i)]; here = s == cur; one = s->title; if (a->open >= 0) snprintf(b, sizeof b, "%s", a->tab == ALBUMS ? s->artist : s->album); else snprintf(b, sizeof b, "%s \xC2\xB7 %s", s->artist, s->album); if (s->secs) length(s->secs, c, sizeof c);
        } else {
            Group *g = &a->groups[a->tab][i]; Song *s = &a->songs[g->first]; here = cur && cur >= s && cur < s + g->n; one = a->tab == ALBUMS ? s->album : s->by; int k = 1; if (a->tab == ARTISTS) for (int j = 1; j < g->n; j++) k += !!strcasecmp(s[j].album, s[j-1].album);
            if (a->tab == ALBUMS) snprintf(b, sizeof b, "%s", s->by); else snprintf(b, sizeof b, "%d album%s", k, k == 1 ? "" : "s"); snprintf(c, sizeof c, "%d song%s", g->n, g->n == 1 ? "" : "s");
        }
        row(U, LIST_Y + (i - top) * STEP, ROW_2, i == sel, here ? I_NOTE : NULL, one, b, c);
    }
    scroll_mark(U, LIST_Y, ROWS * STEP - 6, top, ROWS, n);
}
/* The bottom strip: a short message or the volume if there is one, otherwise the buttons. */
static void bottom(App *a, const char *items) {
    if (a->volume_shown > now()) { strip(U); text(U, "Volume", MARGIN, STRIP + 9, 80, LABEL, look->ink, LEFT); progress(U, 124, STRIP + 20, 240, (float)a->volume / VOLUME_MAX); } else if (a->note_until > now()) { strip(U); text(U, a->note, MARGIN, STRIP + 9, W - 2 * MARGIN, LABEL, look->ink, LEFT); } else buttons(U, items, NULL);
}
static void draw_mini(App *a) {           /* what is playing, under the lists */
    Song *s = current(a); EngineState e = engine_state(); char b[600]; int open = a->open >= 0, plays = open || a->tab == SONGS;
    snprintf(b, sizeof b, "+ Choose|A %s|B %s%s|X Mix all%s", plays ? "Play" : "Open", open ? "Back" : "Home", open ? "" : "|LR Tab", s ? "|Y Player" : "|T Hide"); bottom(a, b); if (!s) return;
    progress(U, MARGIN, 394, W - 2 * MARGIN, e.len > 0 ? (float)(e.pos / e.len) : 0); snprintf(b, sizeof b, "%s \xC2\xB7 %s", s->title, s->artist); icon(U, e.playing ? I_PAUSE : I_PLAY, MARGIN - 4, 405, 24, look->ink); text(U, b, MARGIN + 28, 405, W - 2 * MARGIN - 28, LABEL, look->ink, LEFT);
}
static void draw_playing(App *a) {
    Song *s = current(a); EngineState e = engine_state(); char b[600]; if (!s) return;
    if (a->art) for (int j = 0; j < ART; j++) for (int i = 0; i < ART; i++) { const uint8_t *p = a->art->samples + j * a->art->stride + i * 3; blend(at(U, MARGIN + i, MARGIN + j), dither(p[0], i, j, 5), dither(p[1], i, j, 6), dither(p[2], i, j, 5), 1); }
    else { fill(U, MARGIN, MARGIN, ART, ART, look->panel); icon(U, I_NOTE, MARGIN + 70, MARGIN + 70, 96, look->icon); }
    snprintf(b, sizeof b, "%d of %d", e.at + 1, a->nqueue); text(U, b, 304, 32, 180, LABEL, look->dim, LEFT); int bat = a->host.battery(); if (bat >= 0) { snprintf(b, sizeof b, "%d%%", bat); text(U, b, 504, 32, 100, LABEL, look->dim, RIGHT); }
    icon(U, I_PREV, 316, 208, GLYPH, look->icon); round_fill(U, 412, 188, CIRCLE, CIRCLE, CIRCLE / 2.f, look->ink); icon(U, e.playing ? I_PAUSE : I_PLAY, e.playing ? 432 : 434, 208, GLYPH, look->on); icon(U, I_NEXT, 548, 208, GLYPH, look->icon);
    text(U, s->title, MARGIN, 280, W - 2 * MARGIN, DISPLAY, look->ink, LEFT | BOLD); snprintf(b, sizeof b, "%s \xC2\xB7 %s", s->artist, s->album); text(U, b, MARGIN, 340, W - 2 * MARGIN, ROW, look->dim, LEFT);
    progress(U, MARGIN, 388, W - 2 * MARGIN, e.len > 0 ? (float)(e.pos / e.len) : 0); length((int)e.pos, b, sizeof b); text(U, b, MARGIN, 398, 120, LABEL, look->dim, LEFT); length((int)(e.len + .5), b, sizeof b); text(U, b, 484, 398, 120, LABEL, look->dim, RIGHT);
    if (a->shuffle) icon(U, I_MIX, a->repeat ? 288 : 308, 398, 24, look->ink);
    if (a->repeat) icon(U, a->repeat == REPEAT_ONE ? I_ONE : I_LOOP, a->shuffle ? 328 : 308, 398, 24, look->ink);
    bottom(a, e.playing ? "A Pause|B List|LR Song|< Seek|X Shuffle|Y Repeat" : "A Play|B List|LR Song|< Seek|X Shuffle|Y Repeat");
}
static void draw(App *a) {
    char b[80]; ground(U);
    if (!a->nsongs) empty(U, I_NOTE, "No music yet", "Copy MP3, FLAC or OGG files into the Music folder on the card.");
    else if (!ready(a)) { title_battery(U, "Adding your music", a->host.battery()); snprintf(b, sizeof b, "%d of %d songs", a->scanned, a->nsongs); text(U, b, MARGIN, 196, W - 2 * MARGIN, ROW, look->ink, LEFT); progress(U, MARGIN, 240, W - 2 * MARGIN, (float)a->scanned / a->nsongs); }
    else if (a->playing) draw_playing(a); else { draw_list(a); draw_mini(a); }
    if (!a->nsongs || !ready(a)) bottom(a, "B Home|T Hide");
    EngineState e = engine_state(); a->drawn = (long)e.pos * 8 + e.playing + (a->volume_shown > now()) * 2 + (a->note_until > now()) * 4 + (long)e.changes * 1000003; a->host.present(a->ui.pix->samples, a->ui.pix->stride);
}

/* ---------- buttons ---------- */
static void say(App *a, const char *s) { snprintf(a->note, sizeof a->note, "%s", s); a->note_until = now() + 1.5; }
static void play_row(App *a) {
    if (a->open >= 0) { Group *g = &a->groups[a->tab][a->open]; start(a, NULL, g->first, g->n, a->in, 0, 1); } else start(a, a->az, 0, a->nsongs, a->sel[SONGS], 0, 1);
    a->playing = 1;
}
static void key_list(App *a, unsigned k) {
    int n = rows(a), *s = a->open >= 0 ? &a->in : &a->sel[a->tab];
    if (k == K_UP) *s = (*s + n - 1) % n;
    if (k == K_DOWN) *s = (*s + 1) % n;
    if (k == K_LEFT) *s = clamp(*s - ROWS, 0, n - 1);
    if (k == K_RIGHT) *s = clamp(*s + ROWS, 0, n - 1);
    if (a->open < 0 && (k == K_L || k == K_R)) a->tab = (a->tab + (k == K_R ? 1 : TABS - 1)) % TABS;
    if (k == K_X) { a->shuffle = 1; int at = rand() % a->nsongs; start(a, a->az, 0, a->nsongs, at, 0, 1); a->playing = 1; }
    if (k == K_Y && a->nqueue) a->playing = 1;
    if (k == K_A) { if (a->open >= 0 || a->tab == SONGS) play_row(a); else { a->open = a->sel[a->tab]; a->in = 0; Song *c = current(a); Group *g = &a->groups[a->tab][a->open]; if (c && c - a->songs >= g->first && c - a->songs < g->first + g->n) a->in = (int)(c - a->songs) - g->first; } }
}
static void key_playing(App *a, unsigned k) {
    EngineState e = engine_state(); static const char *R[] = { "Repeat off", "Repeat all", "Repeat this song" };
    if (k == K_A) engine_pause(e.playing);
    if (k == K_LEFT) engine_seek(e.pos - 10);
    if (k == K_RIGHT) engine_seek(e.pos + 10);
    if (k == K_L) engine_skip(-1);
    if (k == K_R) engine_skip(1);
    if (k == K_UP) set_volume(a, a->volume + 1);
    if (k == K_DOWN) set_volume(a, a->volume - 1);
    if (k == K_X) { toggle_shuffle(a); say(a, a->shuffle ? "Shuffle on" : "Shuffle off"); }
    if (k == K_Y) { a->repeat = (a->repeat + 1) % 3; engine_repeat(a->repeat); say(a, R[a->repeat]); }
    if (k == K_B) a->playing = 0;
}
int app_key(App *a, unsigned k) {
    if (k == K_MENU) return 0;
    if (k == K_SELECT) { strip_toggle(); draw(a); return 1; }
    if (k == K_VOLUP) set_volume(a, a->volume + 1); else if (k == K_VOLDOWN) set_volume(a, a->volume - 1);
    else if (!a->nsongs || !ready(a)) { if (k == K_B) return 0; }
    else if (k == K_START) { if (a->nqueue) engine_pause(engine_state().playing); }
    else if (a->playing) key_playing(a, k);
    else if (k == K_B) { if (a->open < 0) return 0; a->open = -1; }
    else key_list(a, k);
    a->art_due = 1; draw(a); return 1;
}
int app_idle(App *a) {
    if (a->nsongs && !ready(a)) {
        for (double t = now(); a->scanned < a->nsongs && now() - t < .12; a->scanned++) if (!a->songs[a->scanned].known) { learn(a, &a->songs[a->scanned]); a->dirty = 1; }
        if (ready(a)) { arrange(a); if (a->dirty) save_library(a); restore(a); }
        draw(a); return 1;
    }
    Song *s = a->nsongs ? current(a) : NULL; if (s && a->playing && a->art_for != (int)(s - a->songs)) { a->art_for = (int)(s - a->songs); load_art(a, s); draw(a); return 0; }
    EngineState e = engine_state(); if (e.failed) { static int told; if (told != e.changes) { told = e.changes; say(a, "This can't be played"); } }
    long v = (long)e.pos * 8 + e.playing + (a->volume_shown > now()) * 2 + (a->note_until > now()) * 4 + (long)e.changes * 1000003; if (v != a->drawn) draw(a);
    return a->volume_shown > now() || a->note_until > now();
}
void app_save(App *a) { save_state(a); }
int app_exit_code(App *a) { (void)a; return 0; }
static fz_font *load_font(fz_context *ctx, const char *name, int bold, int italic, int exact) { (void)italic; (void)exact; return ui_font(ctx, name, bold); }
App *app_new(const Host *host) {
    App *a = calloc(1, sizeof *a); a->host = *host; a->open = a->art_for = -1; mkdir(host->state, 0755); a->ui.ctx = fz_new_context(NULL, NULL, 8 << 20); if (!a->ui.ctx) { free(a); return NULL; }
    fz_try(a->ui.ctx) { fz_register_document_handlers(a->ui.ctx); fz_install_load_system_font_funcs(a->ui.ctx, load_font, NULL, load_fallback); a->ui.pix = fz_new_pixmap(a->ui.ctx, fz_device_rgb(a->ui.ctx), W, H, NULL, 0); }
    fz_catch(a->ui.ctx) { fz_drop_context(a->ui.ctx); free(a); return NULL; }
    look_open(getenv("HOME_STATE")); char *s = read_file(host->state, "player.txt");
    a->volume = clamp(num(s, "volume", 12), 0, VOLUME_MAX); a->shuffle = !!num(s, "shuffle", 0); a->repeat = clamp(num(s, "repeat", REPEAT_OFF), 0, 2); a->tab = clamp(num(s, "tab", ALBUMS), 0, TABS - 1); a->resume = str(s, "song"); a->resume_at = num(s, "at", 0); free(s);
    srand((unsigned)time(NULL)); engine_volume(a->volume); engine_repeat(a->repeat); engine_start();
    walk(a, host->books, 0); qsort(a->songs, a->nsongs, sizeof(Song), cmp_path); load_library(a); while (a->scanned < a->nsongs && a->songs[a->scanned].known) a->scanned++;
    if (a->nsongs && ready(a)) { arrange(a); if (a->dirty) save_library(a); restore(a); }
    draw(a); return a;
}
void app_free(App *a) {
    engine_stop(); for (int i = 0; i < a->nsongs; i++) free_song(&a->songs[i]);
    free(a->songs); free(a->groups[0]); free(a->groups[1]); free(a->az); free(a->queue); free(a->resume); fz_drop_pixmap(a->ui.ctx, a->art); fz_context *ctx = a->ui.ctx; ui_free(&a->ui); fz_drop_context(ctx); free(a);
}
