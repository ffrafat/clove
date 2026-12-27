#pragma once
/* The design language, Ink (see DESIGN.md): its colours, text sizes, icons and the parts every screen is made of. */
#include "ui.h"
typedef struct { const char *name; int ground, ink, on, icon, dim, panel, line, alert; } Look;
extern const Look *look;                               /* the theme in use */
void look_open(const char *dir);                       /* read the theme from home.txt; dir may be NULL */
void look_next(void);                                  /* the other theme, saved for all apps */
extern int strip_shown;                                /* SELECT hides the button strip, in all apps */
void strip_toggle(void);
void put_num(const char *dir, const char *file, const char *key, int value);     /* change one "key=value" line */
enum { DISPLAY = 44, TITLE = 30, ROW = 22, LABEL = 17 };                         /* text sizes */
enum { MARGIN = 36, CIRCLE = 84, GLYPH = 44, ROW_1 = 50, ROW_2 = 56 };           /* ROW_1, ROW_2: row heights without and with a second line */
extern const char I_BOOK[], I_PAD[], I_CLOVE[], I_NOTE[], I_SLIDERS[], I_STICK[], I_CHAT[], I_PLAY[], I_PAUSE[], I_NEXT[], I_PREV[], I_MIX[], I_LOOP[], I_ONE[], I_POWER[], I_RESTART[], I_MOON[], I_HOUSE[];
void icon(Ui *u, const char *paths, float x, float y, float size, int rgb);
void ground(Ui *u);                                    /* clears the screen */
void title(Ui *u, const char *s, const char *right);   /* right may be NULL */
void title_battery(Ui *u, const char *s, int percent);
void pill(Ui *u, int y, int h);                        /* the selected row */
void row(Ui *u, int y, int h, int on, const char *mark, const char *name, const char *second, const char *value);   /* mark: icon in front, or NULL; second and value may be NULL */
enum { STRIP = 440 };                                  /* the button strip at the bottom starts here; everything else ends above it */
/* What the buttons do now, "+ Move|A Open|B Back", most important first; what doesn't fit is left out. Before the space: the buttons.
   + D-pad, ^ up and down, < left and right, A B X Y, L and R (L1, R1), l and r (L2, R2), S (START), T (SELECT), M (MENU).
   right: a short text at the end, or NULL; it stays when the strip is hidden. */
void buttons(Ui *u, const char *items, const char *right);
void buttons_in(Ui *u, const char *items, const char *right, int key, int label, int line);   /* in other colours, for book pages */
void strip(Ui *u);                                     /* only its line, for a message instead of the buttons */
void progress(Ui *u, int x, int y, int w, float k);
void scroll_mark(Ui *u, int y, int h, int top, int rows, int n);
void lines(Ui *u, const char *s, int y, int size, int rgb);      /* one line per '\n' */
void empty(Ui *u, const char *paths, const char *name, const char *what);
