/* Scripted key presses for testing, on the Mac and on the console.
   u d l r a b x y L R < > (L2 R2) s (SELECT) S (START) m (MENU) + - (volume); p = open the power menu, which then gets the keys; t = wait 0.1 s; a number repeats the next key;
   w = finish background work, i = one idle step, ! = save a picture of the screen */
#include "app.h"
#include "power.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int run_script(App *a, const char *keys, const char *out, const uint8_t *frame) {
    static const char K[] = "udlrabxyLRsSm<>+-"; static const unsigned C[] = { K_UP,K_DOWN,K_LEFT,K_RIGHT,K_A,K_B,K_X,K_Y,K_L,K_R,K_SELECT,K_START,K_MENU,K_L2,K_R2,K_VOLUP,K_VOLDOWN };
    int shot = 0, on = 1;
    for (const char *p = keys; *p && on; p++) {
        int n = isdigit((unsigned char)*p) ? (int)strtol(p, (char **)&p, 10) : 1; double t = now(), worst = 0;
        if (*p == '!') { char f[1100]; snprintf(f, sizeof f, "%s/%02d.ppm", out, shot++); FILE *o = fopen(f, "wb"); if (o) { fprintf(o, "P6 %d %d 255\n", W, H); fwrite(frame, 1, W*H*3, o); fclose(o); } continue; }
        if (*p == 'p') power_open();
        else if (*p == 'w') while (app_idle(a)) usleep(5000);
        else if (*p == 'i') app_idle(a);
        else if (*p == 't') usleep(n * 100000);
        else { const char *q = strchr(K, *p); if (!q || !*q) { fprintf(stderr, "bad key %c\n", *p); return -1; }
            for (int i = 0; i < n && on; i++) { double s = now(); if (power_is_open()) { int r = power_key(C[q-K]); if (r != P_STAY) printf("power menu: %d\n", r); on = r == P_STAY || r == P_CANCEL || r == P_SCREEN; } else on = app_key(a, C[q-K]); s = now() - s; if (s > worst) worst = s; } }
        printf("%d%c %.0f ms, slowest %.0f\n", n, *p, (now() - t) * 1e3, worst * 1e3); fflush(stdout);
    }
    return on;
}
