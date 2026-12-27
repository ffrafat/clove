/* compare FOLDER   Checks the files that engine-test.sh made. Part of that script. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { int32_t *s; long n; } Snd;
static const char *T; static int bad;
static Snd load(const char *f, const char *e) { char p[500]; snprintf(p, sizeof p, "%s/%s%s", T, f, e); FILE *h = fopen(p, "rb"); Snd r = { 0 }; if (!h) { printf("missing %s\n", p); exit(1); } fseek(h, 0, SEEK_END); r.n = ftell(h) / 8; rewind(h); r.s = malloc(r.n * 8 + 8); if (fread(r.s, 8, r.n, h) != (size_t)r.n) exit(1); fclose(h); return r; }
static void say(int ok) { printf(ok ? "   ok\n" : "   BAD\n"); bad += !ok; }
static double at(Snd s, long i) { return s.s[2*i] / 2147483648.; }
/* where in b, around `near`, does a[i..i+n) sound best? */
static long find(Snd a, long i, long n, Snd b, long near, long reach) {
    double best = 1e99; long w = 0; for (long k = near - reach; k <= near + reach; k++) { if (k < 0 || k + n > b.n) continue; double e = 0; for (long j = 0; j < n && e < best; j++) { double d = at(a, i + j) - at(b, k + j); e += d * d; } if (e < best) best = e, w = k; } return w;
}
static double worst(Snd a, long i, Snd b, long k, long n) { double w = 0; for (long j = 0; j < n * 2; j++) { double d = fabs((double)a.s[2*i + j] - b.s[2*k + j]) / 2147483648.; if (d > w) w = d; } return w; }
int main(int c, char **v) {
    if (c < 2) return 2;
    T = v[1]; const char *F[] = { "vbr.mp3", "cbr.mp3", "mono.mp3", "a.flac", "hi.flac", "a.ogg" };
    for (int i = 0; i < 6; i++) { Snd a = load(F[i], ".s32"), b = load(F[i], ".ref"); int mp3 = !!strstr(F[i], "mp3"), fl = !!strstr(F[i], "flac"); long s = mp3 ? find(a, 30000, 4000, b, 30000, 3000) - 30000 : 0, k = 6000, n = (a.n < b.n ? a.n : b.n) - 12000; double w = worst(a, k, b, k + s, n);
        printf("%-9s against ffmpeg: largest difference %.1e, shifted %ld, %ld and %ld frames", F[i], w, s, a.n, b.n); say(w < (fl ? 1e-9 : 2e-3) && labs(a.n - b.n) < (mp3 ? 4000 : 2)); }
    Snd w = load("a.flac", ".ref"); const char *S[] = { "vbr.mp3", "cbr.mp3", "a.flac", "a.ogg" };
    for (int i = 0; i < 4; i++) { Snd a = load(S[i], ".seek.s32"); double t = (find(a, 6000, 2000, w, 12.5 * 44100 + 6000, 40000) - 6000) / 44100.; printf("%-9s jump to 12.50 s landed at %.2f s", S[i], t); say(fabs(t - 12.5) < .5); }
    Snd g = load("gap.s32", ""); double d = worst(g, 1100, w, 1100, g.n < 264600 ? g.n - 1100 : 263500); printf("gapless   %ld of 264600 frames, largest difference %.1e", g.n, d); say(g.n == 264600 && d < 1e-4);
    Snd p = load("pause.s32", ""); long diff = 0; for (long i = 0; i < p.n && i < w.n; i++) diff += fabs(at(p, i) - at(w, i)) > 1e-4; printf("pause     %ld of 132300 frames, %ld differ (only the soft starts may)", p.n, diff); say(labs(p.n - 132300) < 300 && diff < 3300);
    printf(bad ? "%d BAD\n" : "ALL OK\n", bad); return bad > 0;
}
