#pragma once
#include "app.h"
/* The power menu: opened over any app by holding the power button. It sits between the apps and the screen, so an app can go on working
   and drawing underneath; its latest picture comes back when the menu closes. */
enum { P_STAY = -1, P_CANCEL, P_OFF, P_RESTART, P_SCREEN, P_HOME };
void power_init(void (*show)(const uint8_t *rgb, int stride), int (*battery)(void), int in_home);
void screen_present(const uint8_t *rgb, int stride);     /* what the apps draw to */
void power_open(void);
int  power_is_open(void);
void power_close(void);
int  power_key(unsigned key);                            /* P_STAY while it stays open; otherwise it has closed */
extern int power_locked;                                 /* set while turning off would do harm, such as during installing */
