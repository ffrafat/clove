#pragma once
#include <stdint.h>
typedef struct Decoder Decoder;
int      is_music(const char *name);
Decoder *dec_open(const char *path);                  /* NULL when it can't be played */
int      dec_rate(Decoder *d);
double   dec_length(Decoder *d);                      /* seconds, 0 when unknown */
double   dec_seek(Decoder *d, double seconds);        /* returns where it landed */
int      dec_read(Decoder *d, int32_t *stereo, int frames);   /* 0 at the end */
void     dec_close(Decoder *d);
/* Tags. Strings are malloc'ed, never NULL. */
typedef struct { char *title, *artist, *album, *album_artist; int disc, track; double seconds; } Tags;
void     tags_read(const char *path, Tags *t);
void     tags_free(Tags *t);
uint8_t *picture_read(const char *path, int *size);   /* the embedded cover as JPEG or PNG data, or NULL; free() it */
