#pragma once
#include <stdint.h>
/* The console's sound chip (ALSA card 0, device 0), without any library. It takes only 32-bit stereo. */
int  sound_open(int rate);                          /* returns the rate in use, or -1 */
int  sound_write(const int32_t *frames, int n);     /* waits until there is room; 0 = fine */
int  sound_queued(void);                            /* frames not heard yet */
void sound_drop(void);                              /* silence at once, ready for more */
void sound_close(void);
extern int sound_gaps;                              /* times the music ran dry */
