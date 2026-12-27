#include "engine.h"
#include "decode.h"
#include "sound.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>
enum { CHUNK = 1024, KEEP = 32768 };       /* KEEP: heard-or-about-to-be-heard frames, so that pause and resume lose nothing */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cv = PTHREAD_COND_INITIALIZER; static pthread_t th; static int running;
/* shared, under the lock */
static char **list; static int count, at, playing, repeat, volume = 14, changes, failed, load, quit; static double seek_to = -1, start_at, pos, len;
/* the thread's own */
static Decoder *dec; static int rate; static int32_t keep[KEEP * 2]; static long kept, replay;   /* kept: frames ever put in keep; replay: frames to play again */

static void set_list(char **p, int n) { for (int i = 0; i < count; i++) free(list[i]); free(list); list = malloc(sizeof *list * (n + 1)); for (int i = 0; i < n; i++) list[i] = strdup(p[i]); count = n; }
static int next_index(int by, int automatic) {     /* -1: the list is over */
    if (automatic && repeat == REPEAT_ONE) return at;
    int n = at + by; if (n >= 0 && n < count) return n;
    return !automatic || repeat == REPEAT_ALL ? (n + count) % count : -1;
}
static void hush(void) { int q = sound_queued(); if (q > KEEP) q = KEEP; if (q > kept) q = (int)kept; replay += q; if (replay > KEEP) replay = KEEP; if (replay > kept) replay = kept; sound_close(); rate = 0; }
static void scale(const int32_t *in, int32_t *out, int n, int v, int fade) {
    int g = v >= VOLUME_MAX ? 65536 : v * v * 65536 / (VOLUME_MAX * VOLUME_MAX);     /* squared: even steps to the ear */
    for (int i = 0; i < n; i++) { int64_t k = fade ? (int64_t)g * i / n : g; out[2*i] = (int32_t)(in[2*i] * k >> 16); out[2*i+1] = (int32_t)(in[2*i+1] * k >> 16); }
}
static void *work(void *x) {
    (void)x; static int32_t in[CHUNK * 2], out[CHUNK * 2]; int misses = 0, fade = 1, follow = 0; double heard = 0; setpriority(PRIO_PROCESS, 0, -12);
    pthread_mutex_lock(&mu);
    while (!quit) {
        if (load) {
            char *p = count ? strdup(list[at]) : NULL; double from = start_at; load = 0; seek_to = -1; pthread_mutex_unlock(&mu);
            dec_close(dec); dec = p ? dec_open(p) : NULL; free(p); double l = dec ? dec_length(dec) : 0; if (dec && from > 0 && from < l) from = dec_seek(dec, from); else from = 0;
            pthread_mutex_lock(&mu); if (load) continue;
            if (!follow || !dec || dec_rate(dec) != rate) kept = replay = 0;
            heard = from; pos = from; len = l; changes++; fade = !follow; follow = 0;
            if (!dec && count) { int n = next_index(1, repeat != REPEAT_ONE); if (++misses >= count || n < 0) { playing = 0; failed = 1; misses = 0; } else { at = n; start_at = 0; load = 1; } } else failed = 0;
            continue;
        }
        if (seek_to >= 0 && dec) { double s = seek_to; seek_to = -1; pthread_mutex_unlock(&mu); sound_drop(); double r = dec_seek(dec, s); pthread_mutex_lock(&mu); kept = replay = 0; if (seek_to < 0) { heard = r; pos = r; } fade = 1; continue; }
        if (!playing || !dec) {
            if (rate) { pthread_mutex_unlock(&mu); hush(); pthread_mutex_lock(&mu); fade = 1; continue; }
            pthread_cond_wait(&cv, &mu); continue;
        }
        int v = volume; pthread_mutex_unlock(&mu);
        int want = dec_rate(dec), n = CHUNK, bad = 0;
        if (rate != want) { while (rate && sound_queued() > 0) usleep(5000); bad = sound_open(want) < 0; rate = bad ? 0 : want; }
        if (!bad) {
            if (replay > 0) { if (n > replay) n = (int)replay; for (int i = 0; i < n; i++) { long k = (kept - replay + i) % KEEP; in[2*i] = keep[2*k]; in[2*i+1] = keep[2*k+1]; } replay -= n; }
            else { n = dec_read(dec, in, CHUNK); for (int i = 0; i < n; i++, kept++) { long k = kept % KEEP; keep[2*k] = in[2*i]; keep[2*k+1] = in[2*i+1]; } heard += (double)n / want; }
            if (n > 0) { scale(in, out, n, v, fade); fade = 0; bad = sound_write(out, n) < 0; }
        }
        double p = heard - (double)(replay + (bad ? 0 : sound_queued())) / want; pthread_mutex_lock(&mu);
        if (load || seek_to >= 0) continue;
        if (bad) { sound_close(); rate = 0; if (++misses > 3) { playing = 0; failed = 1; misses = 0; } else { pthread_mutex_unlock(&mu); usleep(200000); pthread_mutex_lock(&mu); } continue; }
        if (n > 0) { misses = 0; pos = p < 0 ? 0 : p; continue; }
        int next = next_index(1, 1);                          /* the song is over; the next one follows without a gap */
        if (next < 0) { pthread_mutex_unlock(&mu); while (sound_queued() > 0) usleep(5000); sound_close(); rate = 0; pthread_mutex_lock(&mu); if (!load) { playing = 0; at = 0; } }
        else { at = next; follow = 1; }
        start_at = 0; load = 1;
    }
    pthread_mutex_unlock(&mu); sound_close(); rate = 0; dec_close(dec); dec = NULL; return NULL;
}
int engine_start(void) { quit = 0; running = !pthread_create(&th, NULL, work, NULL); return running; }
#define LOCKED(...) do { pthread_mutex_lock(&mu); __VA_ARGS__; pthread_cond_signal(&cv); pthread_mutex_unlock(&mu); } while (0)
void engine_stop(void) { if (!running) return; LOCKED(quit = 1); pthread_join(th, NULL); running = 0; printf("sound gaps: %d\n", sound_gaps); set_list(NULL, 0); free(list); list = NULL; playing = load = 0; }
void engine_play(char **p, int n, int i, double s, int play) { LOCKED(set_list(p, n); at = i; start_at = s; pos = s; playing = play && n; load = 1; failed = 0); }
void engine_requeue(char **p, int n, int i) { LOCKED(set_list(p, n); at = i); }
void engine_pause(int on) { LOCKED(playing = !on && count); }
void engine_skip(int by) { LOCKED(if (count) { at = by < 0 && pos > 3 ? at : next_index(by, 0); start_at = pos = 0; load = 1; }); }
void engine_seek(double s) { LOCKED(if (count && !load) { double end = len > 1 ? len - 1 : 0; seek_to = s < 0 ? 0 : s > end ? end : s; pos = seek_to; }); }
void engine_volume(int v) { LOCKED(volume = v < 0 ? 0 : v > VOLUME_MAX ? VOLUME_MAX : v); }
void engine_repeat(int m) { LOCKED(repeat = m); }
EngineState engine_state(void) { pthread_mutex_lock(&mu); EngineState s = { at, playing, changes, failed, pos, len }; pthread_mutex_unlock(&mu); return s; }
