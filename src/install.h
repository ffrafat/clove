#pragma once
/* Installing and removing Clove, one step at a time. Every function that can fail returns NULL when all is well, or a sentence for the user. */
typedef struct { const char *card, *misc, *self; } Paths;           /* the games partition, the start-up partition, the running program */
enum { PIC_ORIGINAL, PIC_OURS, PIC_OLDER, PIC_UNKNOWN };
void install_paths(Paths p);
const char *install_check(void);                                     /* may Clove be installed on this card? */
int  installed(void);                                                /* does the console start with Clove? */
int  charging_state(void);                                           /* which charging pictures are there: PIC_... */
int  install_steps(int removing);
const char *install_name(int removing, int step);
const char *install_step(int removing, int step, int charging);      /* do one step; charging: use our pictures */
