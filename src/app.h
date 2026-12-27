#pragma once
#include <stdint.h>
#include <time.h>
enum { W = 640, H = 480 };
enum { K_UP=1, K_DOWN=2, K_LEFT=4, K_RIGHT=8, K_A=16, K_B=32, K_X=64, K_Y=128,
       K_L=256, K_R=512, K_SELECT=1024, K_START=2048, K_MENU=4096, K_L2=8192, K_R2=16384, K_VOLUP=32768, K_VOLDOWN=65536, K_LAST=K_VOLDOWN };
typedef struct App App;
typedef struct {
    const char *books, *state, *fonts, *apps;             /* folders */
    const char *open;                                     /* reader: open this book at once, or NULL */
    void (*present)(const uint8_t *rgb, int stride);      /* show a 640x480 RGB frame */
    void (*brightness)(int level);                        /* 1..10 */
    int  (*battery)(void);                                /* percent, or -1 */
    void (*run)(const char *script, const char *a, const char *b);   /* home: run an app and wait for it */
    time_t (*clock)(void); void (*set_clock)(time_t t);   /* local time, stored as if it were UTC */
    void (*shutdown)(void);
} Host;
enum { EXIT_MENU = 10 };                                  /* home: go to the GarlicOS menu */
App *app_new(const Host *host);
int  app_key(App *a, unsigned key);   /* one press or repeat; returns 0 to quit */
int  app_idle(App *a);                /* background work; returns 1 if there is more to do soon */
void app_save(App *a);
int  app_exit_code(App *a);
void app_free(App *a);
int  choose_program(const char *name);   /* home, reader, music or setup: see programs.c */
int  run_script(App *a, const char *keys, const char *outdir, const uint8_t *frame);   /* testing, see script.c */
