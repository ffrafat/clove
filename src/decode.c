/* Opens MP3, FLAC and Ogg Vorbis files with the decoders in third-party/, and reads their tags and covers. */
#include "decode.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../third-party/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#include "../third-party/dr_flac.h"
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_INTEGER_CONVERSION
#include "../third-party/stb_vorbis.c"
#undef L
#undef R
#undef C

enum { MP3, FLAC, OGG };
typedef struct { long start, size, audio; int rate, toc; double seconds; uint8_t table[100]; } Mp3Info;   /* audio: bytes of sound after start */
struct Decoder { int kind, rate; double seconds; FILE *f; Mp3Info mi; drmp3 mp3; drflac *flac; stb_vorbis *ogg; long base; int mp3_on; };

static int ext(const char *n, const char *e) { size_t l = strlen(n), m = strlen(e); return l > m && !strcasecmp(n + l - m, e); }
static int kind(const char *n) { return ext(n, ".mp3") ? MP3 : ext(n, ".flac") ? FLAC : ext(n, ".ogg") || ext(n, ".oga") ? OGG : -1; }
int is_music(const char *name) { return name[0] != '.' && kind(name) >= 0; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t be24(const uint8_t *p) { return (uint32_t)p[0] << 16 | p[1] << 8 | p[2]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static uint32_t safe(const uint8_t *p) { return (p[0] & 127u) << 21 | (p[1] & 127u) << 14 | (p[2] & 127u) << 7 | (p[3] & 127u); }

/* ---------- MP3: length and seeking from the headers, so that long files open and jump at once ---------- */
typedef struct { int rate, samples, bytes, kbps, side; } Frame;
static int frame(const uint8_t *h, Frame *f) {
    static const short K[2][3][15] = { { { 0,32,64,96,128,160,192,224,256,288,320,352,384,416,448 }, { 0,32,48,56,64,80,96,112,128,160,192,224,256,320,384 }, { 0,32,40,48,56,64,80,96,112,128,160,192,224,256,320 } },
                                       { { 0,32,48,56,64,80,96,112,128,144,160,176,192,224,256 }, { 0,8,16,24,32,40,48,56,64,80,96,112,128,144,160 }, { 0,8,16,24,32,40,48,56,64,80,96,112,128,144,160 } } };
    static const int S[] = { 44100, 48000, 32000 }; int v = h[1] >> 3 & 3, l = h[1] >> 1 & 3, b = h[2] >> 4, s = h[2] >> 2 & 3, pad = h[2] >> 1 & 1;
    if (h[0] != 255 || (h[1] & 0xE0) != 0xE0 || v == 1 || !l || !b || b == 15 || s == 3) return 0;
    int low = v != 3, layer = 4 - l; f->rate = S[s] >> (v == 3 ? 0 : v == 2 ? 1 : 2); f->kbps = K[low][layer-1][b]; f->samples = layer == 1 ? 384 : layer == 3 && low ? 576 : 1152;
    f->bytes = layer == 1 ? (12000 * f->kbps / f->rate + pad) * 4 : f->samples / 8 * 1000 * f->kbps / f->rate + pad; f->side = low ? (h[3] >> 6 == 3 ? 9 : 17) : (h[3] >> 6 == 3 ? 17 : 32); return f->bytes > 24;
}
static int mp3_info(FILE *f, Mp3Info *m) {
    memset(m, 0, sizeof *m); uint8_t *b = malloc(65536), h[10]; if (!b) return 0; fseek(f, 0, SEEK_END); m->size = ftell(f); rewind(f); long s = 0; int ok = 0;
    while (fread(h, 1, 10, f) == 10 && !memcmp(h, "ID3", 3)) { s += 10 + safe(h + 6) + (h[5] & 16 ? 10 : 0); if (fseek(f, s, SEEK_SET)) break; }
    for (int tries = 0; tries < 8 && !ok; tries++) {      /* two frames in a row, or it isn't sound */
        fseek(f, s, SEEK_SET); int n = (int)fread(b, 1, 65536, f); if (n < 200) break;
        for (int i = 0; i + 200 < n; i++) {
            Frame a, c; if (!frame(b + i, &a)) continue;
            if (i + a.bytes + 4 < n ? !frame(b + i + a.bytes, &c) || c.rate != a.rate : s + i + a.bytes < m->size) continue;
            m->start = s + i; m->audio = m->size - m->start; m->rate = a.rate; ok = 1; if (m->audio > 128) { uint8_t t[3]; fseek(f, -128, SEEK_END); if (fread(t, 1, 3, f) == 3 && !memcmp(t, "TAG", 3)) m->audio -= 128; }
            uint32_t frames = 0; const uint8_t *x = b + i + 4 + a.side, *v = b + i + 36;
            if (i + 4 + a.side + 120 < n && (!memcmp(x, "Xing", 4) || !memcmp(x, "Info", 4))) {
                uint32_t fl = be32(x + 4); const uint8_t *p = x + 8; if (fl & 1) frames = be32(p), p += 4;
                if (fl & 2) p += 4;
                if (fl & 4) { memcpy(m->table, p, 100); m->toc = !memcmp(x, "Xing", 4); }
            } else if (i + 60 < n && !memcmp(v, "VBRI", 4)) frames = be32(v + 14);
            m->seconds = frames ? (double)frames * a.samples / a.rate : m->audio * 8. / (a.kbps * 1000.); break;
        }
        s += 65536 - 256;
    }
    free(b); return ok;
}
static size_t mp3_read(void *u, void *b, size_t n) { return fread(b, 1, n, ((Decoder *)u)->f); }
static drmp3_bool32 mp3_begin(Decoder *d, long offset) {
    if (d->mp3_on) drmp3_uninit(&d->mp3);
    d->base = offset; fseek(d->f, offset, SEEK_SET); d->mp3_on = drmp3_init(&d->mp3, mp3_read, NULL, NULL, NULL, d, NULL); return d->mp3_on;
}
Decoder *dec_open(const char *path) {
    Decoder *d = calloc(1, sizeof *d); if (!d) return NULL; int ok = 0; d->kind = kind(path);
    if (d->kind == MP3 && (d->f = fopen(path, "rb")) && mp3_info(d->f, &d->mi) && mp3_begin(d, d->mi.start)) { d->rate = d->mp3.sampleRate; d->seconds = d->mi.seconds; ok = 1; }
    if (d->kind == FLAC && (d->flac = drflac_open_file(path, NULL))) { d->rate = d->flac->sampleRate; d->seconds = (double)d->flac->totalPCMFrameCount / d->rate; ok = d->flac->channels > 0; }
    if (d->kind == OGG) { int e = 0; if ((d->ogg = stb_vorbis_open_filename(path, &e, NULL))) { d->rate = d->ogg->sample_rate; d->seconds = stb_vorbis_stream_length_in_seconds(d->ogg); ok = 1; } }
    if (!ok || d->rate < 8000 || d->rate > 192000) { dec_close(d); return NULL; }
    return d;
}
void dec_close(Decoder *d) { if (!d) return; if (d->mp3_on) drmp3_uninit(&d->mp3); if (d->flac) drflac_close(d->flac); if (d->ogg) stb_vorbis_close(d->ogg); if (d->f) fclose(d->f); free(d); }
int dec_rate(Decoder *d) { return d->rate; }
double dec_length(Decoder *d) { return d->seconds; }
double dec_seek(Decoder *d, double s) {
    if (s < 0) s = 0;
    if (d->kind == FLAC) return drflac_seek_to_pcm_frame(d->flac, (drflac_uint64)(s * d->rate)) ? s : 0;
    if (d->kind == OGG) return stb_vorbis_seek(d->ogg, (unsigned)(s * d->rate)) ? s : 0;
    double k = d->seconds > 0 ? s / d->seconds : 0; if (k > 1) k = 1;
    if (d->mi.toc) { double p = k * 100; int i = p >= 99 ? 99 : (int)p; double a = d->mi.table[i], b = i < 99 ? d->mi.table[i+1] : 256; k = (a + (b - a) * (p - i)) / 256; }
    mp3_begin(d, d->mi.start + (long)(k * d->mi.audio)); static float drop[1152 * 2]; if (s > 0 && d->mp3_on) drmp3_read_pcm_frames_f32(&d->mp3, 1152, drop);   /* the first piece after a jump is incomplete */
    return s;
}
static int32_t whole(float v) { return v >= 1 ? 2147483647 : v <= -1 ? -2147483647 - 1 : (int32_t)(v * 2147483392.f); }
int dec_read(Decoder *d, int32_t *o, int n) {
    int got = 0;
    if (d->kind == MP3) { static float b[2 * 1152]; if (n > 1152) n = 1152; if (!d->mp3_on) return 0; int c = d->mp3.channels; got = (int)drmp3_read_pcm_frames_f32(&d->mp3, n, b); for (int i = 0; i < got; i++) { o[2*i] = whole(b[i*c]); o[2*i+1] = whole(b[i*c + (c > 1)]); } }
    if (d->kind == FLAC) { static int32_t b[8 * 1152]; if (n > 1152) n = 1152; int c = d->flac->channels; got = (int)drflac_read_pcm_frames_s32(d->flac, n, b); for (int i = 0; i < got; i++) { o[2*i] = b[i*c]; o[2*i+1] = b[i*c + (c > 1)]; } }
    if (d->kind == OGG) { static float b[2 * 1152]; if (n > 1152) n = 1152; got = stb_vorbis_get_samples_float_interleaved(d->ogg, 2, b, n * 2); if (d->ogg->channels == 1) for (int i = 0; i < got; i++) b[2*i+1] = b[2*i]; for (int i = 0; i < got * 2; i++) o[i] = whole(b[i]); }
    return got;
}

/* ---------- tags ---------- */
static void put_utf8(char **o, unsigned c) { char *p = *o; if (c < 128) *p++ = (char)c; else if (c < 0x800) { *p++ = (char)(0xC0 | c >> 6); *p++ = (char)(0x80 | (c & 63)); } else if (c < 0x10000) { *p++ = (char)(0xE0 | c >> 12); *p++ = (char)(0x80 | (c >> 6 & 63)); *p++ = (char)(0x80 | (c & 63)); } else { *p++ = (char)(0xF0 | c >> 18); *p++ = (char)(0x80 | (c >> 12 & 63)); *p++ = (char)(0x80 | (c >> 6 & 63)); *p++ = (char)(0x80 | (c & 63)); } *o = p; }
static int valid_utf8(const uint8_t *s, int n) { for (int i = 0; i < n; ) { int k = s[i] < 128 ? 0 : (s[i] & 0xE0) == 0xC0 ? 1 : (s[i] & 0xF0) == 0xE0 ? 2 : (s[i] & 0xF8) == 0xF0 ? 3 : -1; if (k < 0 || i + k >= n + 0) return 0; for (int j = 1; j <= k; j++) if ((s[i+j] & 0xC0) != 0x80) return 0; i += k + 1; } return 1; }
/* enc: 0 Latin-1, 1 UTF-16 with mark, 2 UTF-16 big-endian, 3 UTF-8. Stops at the first zero, turns control characters into spaces, trims. */
static char *decode_text(const uint8_t *s, int n, int enc) {
    if (n > 2000) n = 2000;
    if (n < 0) n = 0;
    char *b = malloc(n * 3 + 8), *o = b;
    if (enc == 1 || enc == 2) {
        int big = enc == 2; if (n >= 2 && s[0] == 0xFE && s[1] == 0xFF) big = 1, s += 2, n -= 2; else if (n >= 2 && s[0] == 0xFF && s[1] == 0xFE) big = 0, s += 2, n -= 2;
        for (int i = 0; i + 1 < n; i += 2) { unsigned c = big ? s[i] << 8 | s[i+1] : s[i+1] << 8 | s[i]; if (!c) break; if (c >= 0xD800 && c < 0xDC00 && i + 3 < n) { unsigned d = big ? s[i+2] << 8 | s[i+3] : s[i+3] << 8 | s[i+2]; if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i += 2; } else c = 0xFFFD; } else if (c >= 0xD800 && c < 0xE000) c = 0xFFFD; put_utf8(&o, c < 32 ? ' ' : c); }
    } else { int l = 0; while (l < n && s[l]) l++; int u = valid_utf8(s, l); for (int i = 0; i < l; i++) { unsigned c = s[i] < 32 ? ' ' : s[i]; if (u) *o++ = (char)c; else put_utf8(&o, c); } }
    while (o > b && o[-1] == ' ') o--;
    *o = 0; char *p = b; while (*p == ' ') p++; memmove(b, p, strlen(p) + 1); return b;
}
static void take(char **slot, char *v) { if (*slot || !*v) free(v); else *slot = v; }
typedef struct { uint8_t *data; int size, front; } Pic;
static void take_pic(Pic *p, const uint8_t *d, int n, int type) { if (n < 16 || (p->data && (p->front || type != 3))) return; free(p->data); p->data = malloc(n); memcpy(p->data, d, n); p->size = n; p->front = type == 3; }

static int unsync(uint8_t *b, int n) { int o = 0; for (int i = 0; i < n; i++) { b[o++] = b[i]; if (b[i] == 255 && i + 1 < n && !b[i+1]) i++; } return o; }
static void id3(FILE *f, Tags *t, Pic *pic) {
    uint8_t h[10]; rewind(f); if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3)) return;
    int v = h[3], n = (int)safe(h + 6); if (v < 2 || v > 4 || n <= 0) return; if (n > (24 << 20)) n = 24 << 20;
    if (!pic && n > (256 << 10)) n = 256 << 10;          /* the words come first; don't load megabytes of cover for them */
    uint8_t *b = malloc(n); if (!b) return; n = (int)fread(b, 1, n, f); if (h[5] & 128 && v < 4) n = unsync(b, n);
    int i = 0, head = v == 2 ? 6 : 10; if (h[5] & 64 && v > 2 && n > 4) i = v == 4 ? (int)safe(b) : (int)be32(b) + 4;
    while (i >= 0 && i + head < n && b[i]) {
        uint8_t *p = b + i; uint32_t len = v == 2 ? be24(p + 3) : v == 4 ? safe(p + 4) : be32(p + 4); int fl = v == 2 ? 0 : p[9]; uint8_t *d = p + head; if (len > (uint32_t)(n - i - head)) { if (pic || p[0] != 'T') break; len = n - i - head; }
        i += head + (int)len; int l = (int)len; if (v == 4 && fl & 1 && l > 4) d += 4, l -= 4; if (v == 4 && fl & 2) l = unsync(d, l); if (l < 2) continue;
        #define IS(a, c) !memcmp(p, v == 2 ? a : c, v == 2 ? 3 : 4)
        if (pic) {
            if (!IS("PIC", "APIC")) continue; int e = d[0], q = 1; if (v == 2) q = 4; else { while (q < l && d[q]) q++; q++; } if (q >= l) continue; int type = d[q++];
            if (e == 1 || e == 2) { while (q + 1 < l && (d[q] || d[q+1])) q += 2; q += 2; } else { while (q < l && d[q]) q++; q++; } if (q < l) take_pic(pic, d + q, l - q, type); continue;
        }
        if (p[0] != 'T') continue; char *s = decode_text(d + 1, l - 1, d[0]);
        if (IS("TT2", "TIT2")) take(&t->title, s); else if (IS("TP1", "TPE1")) take(&t->artist, s); else if (IS("TP2", "TPE2")) take(&t->album_artist, s); else if (IS("TAL", "TALB")) take(&t->album, s);
        else { if (IS("TRK", "TRCK")) t->track = atoi(s); else if (IS("TPA", "TPOS")) t->disc = atoi(s); free(s); }
    }
    free(b);
}
static void id3v1(FILE *f, Tags *t) {
    uint8_t b[128]; if (fseek(f, -128, SEEK_END) || fread(b, 1, 128, f) != 128 || memcmp(b, "TAG", 3)) return;
    take(&t->title, decode_text(b + 3, 30, 0)); take(&t->artist, decode_text(b + 33, 30, 0)); take(&t->album, decode_text(b + 63, 30, 0)); if (!t->track && !b[125]) t->track = b[126];
}
static void comment(Tags *t, const char *c, int n) {
    static const char *K[] = { "TITLE=", "ARTIST=", "ALBUM=", "ALBUMARTIST=", "TRACKNUMBER=", "DISCNUMBER=" }; char **S[] = { &t->title, &t->artist, &t->album, &t->album_artist };
    for (int i = 0; i < 6; i++) { int k = (int)strlen(K[i]); if (n <= k || strncasecmp(c, K[i], k)) continue; char *s = decode_text((const uint8_t *)c + k, n - k, 3); if (i < 4) take(S[i], s); else { *(i == 4 ? &t->track : &t->disc) = atoi(s); free(s); } }
}
static void flac_meta(FILE *f, Tags *t, Pic *pic) {
    uint8_t h[4]; rewind(f); if (fread(h, 1, 4, f) != 4) return; if (!memcmp(h, "ID3", 3)) { uint8_t r[6]; if (fread(r, 1, 6, f) != 6) return; fseek(f, 10 + safe(r + 2), SEEK_SET); if (fread(h, 1, 4, f) != 4) return; }
    if (memcmp(h, "fLaC", 4)) return;
    for (int last = 0; !last && fread(h, 1, 4, f) == 4; ) {
        int type = h[0] & 127, n = (int)be24(h + 1); last = h[0] >> 7; long next = ftell(f) + n; uint8_t *b = NULL;
        if ((type == 0 && !pic) || (type == 4 && !pic) || (type == 6 && pic)) { b = malloc(n + 1); if (!b || (int)fread(b, 1, n, f) != n) { free(b); return; } }
        if (b && type == 0 && n >= 18) { int rate = b[10] << 12 | b[11] << 4 | b[12] >> 4; double total = (double)(b[13] & 15) * 4294967296. + be32(b + 14); if (rate) t->seconds = total / rate; }
        if (b && type == 4 && n >= 8) { uint32_t p = 4 + le32(b); if (p <= (uint32_t)n - 4) { uint32_t c = le32(b + p); p += 4; while (c-- && p + 4 <= (uint32_t)n) { uint32_t l = le32(b + p); p += 4; if (l > (uint32_t)n - p) break; comment(t, (char *)b + p, (int)l); p += l; } } }
        if (b && type == 6 && n > 32) { uint32_t p = 4, l = be32(b + p); if (l < (uint32_t)n - 32) { p += 4 + l; l = be32(b + p); if (l < (uint32_t)n - p - 24) { p += 4 + l + 16; l = be32(b + p); p += 4; if (l <= (uint32_t)n - p) take_pic(pic, b + p, (int)l, (int)be32(b)); } } }
        free(b); fseek(f, next, SEEK_SET);
    }
}
void tags_read(const char *path, Tags *t) {
    memset(t, 0, sizeof *t); int k = kind(path);
    if (k == OGG) { int e; stb_vorbis *v = stb_vorbis_open_filename(path, &e, NULL); if (v) { stb_vorbis_comment c = stb_vorbis_get_comment(v); for (int i = 0; i < c.comment_list_length; i++) if (c.comment_list[i]) comment(t, c.comment_list[i], (int)strlen(c.comment_list[i])); t->seconds = stb_vorbis_stream_length_in_seconds(v); stb_vorbis_close(v); } }
    else { FILE *f = fopen(path, "rb"); if (f) { if (k == FLAC) flac_meta(f, t, NULL); else { Mp3Info m; id3(f, t, NULL); id3v1(f, t); if (mp3_info(f, &m)) t->seconds = m.seconds; } fclose(f); } }
    char **S[] = { &t->title, &t->artist, &t->album, &t->album_artist }; for (int i = 0; i < 4; i++) if (!*S[i]) *S[i] = strdup("");
}
void tags_free(Tags *t) { free(t->title); free(t->artist); free(t->album); free(t->album_artist); memset(t, 0, sizeof *t); }
uint8_t *picture_read(const char *path, int *size) {
    Pic p = { 0 }; int k = kind(path); FILE *f = k == OGG ? NULL : fopen(path, "rb"); if (f) { Tags t = { 0 }; if (k == FLAC) flac_meta(f, &t, &p); else id3(f, &t, &p); fclose(f); tags_free(&t); } *size = p.size; return p.data;
}
