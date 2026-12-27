#pragma once
/* Plays a list of songs on its own thread. Knows nothing about the screen. MP3, FLAC and Ogg Vorbis. */
enum { REPEAT_OFF, REPEAT_ALL, REPEAT_ONE, VOLUME_MAX = 20 };
typedef struct { int at, playing, changes, failed; double pos, len; } EngineState;   /* changes: grows with every new song; failed: nothing in the list could be played */
int  engine_start(void);
void engine_stop(void);
void engine_play(char **paths, int n, int at, double seconds, int play);   /* copies the list */
void engine_requeue(char **paths, int n, int at);                          /* new list, same song keeps playing */
void engine_pause(int on);
void engine_skip(int by);                                                  /* -1, +1 */
void engine_seek(double seconds);
void engine_volume(int v);                                                 /* 0..VOLUME_MAX */
void engine_repeat(int mode);
EngineState engine_state(void);
