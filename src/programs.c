/* Clove is one program with four faces: clove home | reader | music | setup. Each app is compiled with its own prefix (see build.sh);
   this file passes the App interface on to the one that was asked for. */
#include "app.h"
#include <string.h>
#define APP(p) App *p##_app_new(const Host *); int p##_app_key(App *, unsigned); int p##_app_idle(App *); void p##_app_save(App *); int p##_app_exit_code(App *); void p##_app_free(App *);
APP(home) APP(reader) APP(music) APP(setup)
#define ROW(p) { #p, p##_app_new, p##_app_key, p##_app_idle, p##_app_save, p##_app_exit_code, p##_app_free }
static const struct { const char *name; App *(*make)(const Host *); int (*key)(App *, unsigned), (*idle)(App *); void (*save)(App *); int (*code)(App *); void (*end)(App *); } ALL[] = { ROW(home), ROW(reader), ROW(music), ROW(setup) };
static int now;
int choose_program(const char *name) { for (int i = 0; i < 4; i++) if (!strcmp(ALL[i].name, name)) { now = i; return 1; } return 0; }
App *app_new(const Host *h) { return ALL[now].make(h); }
int app_key(App *a, unsigned k) { return ALL[now].key(a, k); }
int app_idle(App *a) { return ALL[now].idle(a); }
void app_save(App *a) { ALL[now].save(a); }
int app_exit_code(App *a) { return ALL[now].code(a); }
void app_free(App *a) { ALL[now].end(a); }
