/* Stands in for the console's sound chip on the Mac: plays silently at SOUND_SPEED times real time, keeps what was heard in SOUND_OUT. */
#include "../src/sound.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
int sound_gaps;
enum { BUF = 16384 };
static int rate; static double t0; static long put; static FILE *out; static int32_t ring[BUF * 2]; static long saved;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static double speed(void) { const char *s = getenv("SOUND_SPEED"); return s ? atof(s) : 1; }
static long heard(void) { long h = (long)((now() - t0) * rate * speed()); return h > put ? put : h; }
static void save(long to) { if (!out && getenv("SOUND_OUT")) out = fopen(getenv("SOUND_OUT"), "wb"); for (; saved < to; saved++) if (out) fwrite(ring + (saved % BUF) * 2, 8, 1, out); if (out) fflush(out); }
int sound_open(int r) { rate = r; put = saved = 0; t0 = now(); return r; }
int sound_queued(void) { if (!rate) return 0; long h = heard(); save(h); return (int)(put - h); }
int sound_write(const int32_t *f, int n) {
    while (n > 0) { int q = sound_queued(); if (!q) { t0 = now() - put / (rate * speed()); } if (q >= BUF) { usleep(200); continue; } ring[put % BUF * 2] = f[0]; ring[put % BUF * 2 + 1] = f[1]; put++; f += 2; n--; if (q + n > BUF && !(put & 255)) usleep(50); }
    return 0;
}
void sound_drop(void) { sound_queued(); put = saved = 0; t0 = now(); }
void sound_close(void) { if (rate) sound_queued(); rate = 0; }
