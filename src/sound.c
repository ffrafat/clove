#include "sound.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <sound/asound.h>
static int fd = -1; int sound_gaps;
static void any(struct snd_pcm_hw_params *p) {
    memset(p, 0, sizeof *p); p->rmask = ~0u; p->info = ~0u;
    for (int i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_MASK - SNDRV_PCM_HW_PARAM_FIRST_MASK; i++) memset(p->masks[i].bits, 0xff, 8);
    for (int i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; i++) p->intervals[i].max = ~0u;
}
static void mask(struct snd_pcm_hw_params *p, int n, unsigned bit) { struct snd_mask *m = &p->masks[n - SNDRV_PCM_HW_PARAM_FIRST_MASK]; memset(m, 0, sizeof *m); m->bits[bit >> 5] = 1u << (bit & 31); }
static struct snd_interval *iv(struct snd_pcm_hw_params *p, int n) { return &p->intervals[n - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL]; }
static void fix(struct snd_pcm_hw_params *p, int n, unsigned v) { struct snd_interval *i = iv(p, n); i->min = i->max = v; i->integer = 1; }
int sound_open(int rate) {
    sound_close(); if ((fd = open("/dev/snd/pcmC0D0p", O_RDWR | O_CLOEXEC | O_NONBLOCK)) < 0) return -1;
    fcntl(fd, F_SETFL, 0);
    struct snd_pcm_hw_params h; any(&h);
    mask(&h, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED); mask(&h, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S32_LE); mask(&h, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
    fix(&h, SNDRV_PCM_HW_PARAM_SAMPLE_BITS, 32); fix(&h, SNDRV_PCM_HW_PARAM_FRAME_BITS, 64); fix(&h, SNDRV_PCM_HW_PARAM_CHANNELS, 2); fix(&h, SNDRV_PCM_HW_PARAM_RATE, rate);
    fix(&h, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, 2048); fix(&h, SNDRV_PCM_HW_PARAM_PERIODS, 8);
    if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &h)) goto bad;
    unsigned buf = iv(&h, SNDRV_PCM_HW_PARAM_BUFFER_SIZE)->min;
    struct snd_pcm_sw_params s; memset(&s, 0, sizeof s);
    s.tstamp_mode = SNDRV_PCM_TSTAMP_NONE; s.period_step = 1; s.avail_min = 1; s.start_threshold = buf / 2; s.stop_threshold = buf; s.boundary = buf; while (s.boundary * 2 <= 0x7fffffffUL - buf) s.boundary *= 2;
    if (ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &s) || ioctl(fd, SNDRV_PCM_IOCTL_PREPARE)) goto bad;
    return rate;
bad: { int e = errno; sound_close(); errno = e; } return -1;
}
int sound_write(const int32_t *f, int n) {
    while (n > 0) {
        struct snd_xferi x = { 0, (void *)f, (snd_pcm_uframes_t)n };
        if (ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x)) { if (errno == EINTR) continue; if ((errno == EPIPE || errno == ESTRPIPE) && !ioctl(fd, SNDRV_PCM_IOCTL_PREPARE)) { sound_gaps++; continue; } return -1; }
        if (x.result <= 0) return -1;
        f += x.result * 2; n -= x.result;
    }
    return 0;
}
int sound_queued(void) { snd_pcm_sframes_t d = 0; return fd < 0 || ioctl(fd, SNDRV_PCM_IOCTL_DELAY, &d) || d < 0 ? 0 : (int)d; }
void sound_drop(void) { if (fd >= 0) { ioctl(fd, SNDRV_PCM_IOCTL_DROP); ioctl(fd, SNDRV_PCM_IOCTL_PREPARE); } }
void sound_close(void) { if (fd >= 0) close(fd); fd = -1; }
