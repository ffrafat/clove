/* engine-test decode FILE OUT.s32 | tags FILE | seek FILE SECONDS OUT.s32 | play SCRIPT FILE...   (SCRIPT: p pause, r resume, n next, b back, digits wait in 0.1 s, e to the end) */
#include "../src/decode.h"
#include "../src/engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int c, char **v) {
    if (c < 3) return 2;
    if (!strcmp(v[1], "tags")) { Tags t; tags_read(v[2], &t); int n = 0; uint8_t *p = picture_read(v[2], &n); printf("%s|%s|%s|%s|%d|%d|%.2f|pic %d %02x%02x\n", t.title, t.artist, t.album, t.album_artist, t.disc, t.track, t.seconds, n, p ? p[0] : 0, p ? p[1] : 0); free(p); tags_free(&t); return 0; }
    if (!strcmp(v[1], "decode") || !strcmp(v[1], "seek")) {
        Decoder *d = dec_open(v[2]); if (!d) { puts("cannot play"); return 1; } int s = v[1][0] == 's'; if (s) dec_seek(d, atof(v[3])); FILE *o = fopen(v[s ? 4 : 3], "wb"); int32_t b[2048]; int n; long t = 0; while ((n = dec_read(d, b, 1024)) > 0) { fwrite(b, 8, n, o); t += n; if (s && t > dec_rate(d)) break; }
        printf("%d Hz, says %.3f s, decoded %.3f s\n", dec_rate(d), dec_length(d), (double)t / dec_rate(d)); fclose(o); dec_close(d); return 0; }
    engine_volume(VOLUME_MAX); engine_start(); engine_play(v + 3, c - 3, 0, 0, 1);
    for (char *p = v[2]; *p; p++) { if (*p == 'p') engine_pause(1); if (*p == 'r') engine_pause(0); if (*p == 'n') engine_skip(1); if (*p == 'b') engine_skip(-1); if (*p >= '0' && *p <= '9') usleep((*p - '0') * 100000); if (*p == 'e') for (int i = 0; i < 600 && engine_state().playing; i++) usleep(50000);
        EngineState s = engine_state(); printf("%c: song %d %s %.2f of %.2f changes %d failed %d\n", *p, s.at, s.playing ? "playing" : "stopped", s.pos, s.len, s.changes, s.failed); }
    engine_stop(); return 0;
}
