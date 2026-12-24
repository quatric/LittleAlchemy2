/* Little Alchemy 2 music and sound effects from the audio pack (tools/fetch_audio.py):
 * Ogg Vorbis files on the SD card, decoded with Tremor. Effects are decoded once at start-up;
 * music is streamed from the card by a thread that picks tracks the way the original does. */
#include <gccore.h>
#include <asndlib.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ogc/lwp_watchdog.h>
#include <tremor/ivorbisfile.h>
#include "audio.h"
#include "game.h"
#include "tracks.h"

#define MUSIC_VOICE 15 /* effects use the voices below it */

static char dir[128];

/* ---------------- effects ---------------- */
typedef struct {
    int id;
    const char *name;
    int volume;
    s16 *pcm;
    int bytes, rate, stereo;
} Effect;
static Effect fx[] = {
    /* volumes (percent) as in the original */
    {SFX_CLICK, "GenericClick", 100},   {SFX_PICK, "PickUpItem", 100},  {SFX_DROP, "DropItem", 100},
    {SFX_COMBINE, "AlreadyMixed", 400}, {SFX_CLONE, "CloneItem", 150},  {SFX_FAIL, "FailedToMix", 80},
    {SFX_DELETE, "RemoveItem", 80},     {SFX_DISCOVER, "ChargeUp", 10}, {SFX_POP, "PopUp", 30},
};
#define NFX (int)(sizeof fx / sizeof *fx)

/* decode a whole file, scaling it by gain (clipped); returns the number of effects loaded */
static int load_effect(Effect *e)
{
    char path[192];
    snprintf(path, sizeof path, "%s/sfx/%s.ogg", dir, e->name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    OggVorbis_File vf;
    if (ov_open(f, &vf, NULL, 0) < 0) {
        fclose(f);
        return 0;
    }
    vorbis_info *vi = ov_info(&vf, -1);
    e->rate = vi->rate;
    e->stereo = vi->channels == 2;
    int cap = 1 << 16, n = 0, bs;
    char *buf = malloc(cap);
    for (long r = 1; buf && r != 0;) {
        if (cap - n < 4096) {
            char *nb = realloc(buf, cap * 2);
            if (!nb) {
                free(buf);
                buf = NULL;
                break;
            }
            buf = nb;
            cap *= 2;
        }
        r = ov_read(&vf, buf + n, cap - n, &bs);
        if (r > 0) n += r;
    }
    ov_clear(&vf);
    if (!buf || !n) {
        free(buf);
        return 0;
    }
    int bytes = (n + 31) & ~31;
    e->pcm = memalign(32, bytes);
    if (!e->pcm) {
        free(buf);
        return 0;
    }
    memset(e->pcm, 0, bytes);
    float g = e->volume / 100.f;
    const s16 *src = (const s16 *)buf;
    for (int i = 0; i < n / 2; i++) {
        int v = (int)(src[i] * g);
        e->pcm[i] = (s16)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    free(buf);
    e->bytes = bytes;
    DCFlushRange(e->pcm, bytes);
    return 1;
}

int audio_sfx(int id)
{
    for (int i = 0; i < NFX; i++) {
        if (fx[i].id != id) continue;
        if (!fx[i].pcm) return 0;
        for (int v = 0; v < MUSIC_VOICE; v++)
            if (ASND_StatusVoice(v) == SND_UNUSED) {
                ASND_SetVoice(v, fx[i].stereo ? VOICE_STEREO_16BIT : VOICE_MONO_16BIT, fx[i].rate, 0, fx[i].pcm,
                              fx[i].bytes, 255, 255, NULL);
                break;
            }
        return 1;
    }
    return 0;
}

/* ---------------- music ---------------- */
/* the track table and the choice of the next track are in source/tracks.h */
static lwp_t musicThread = LWP_THREAD_NULL;
static volatile int running, musicOn = 1;
static TrackPicker picker;

/* discoveries in the last few minutes decide whether the next track is busy or calm */
static u64 found[32];
static int nfound;
void audio_note_discovery(void)
{
    found[nfound++ % 32] = gettime();
}
static int mood(void)
{
    u64 now = gettime();
    unsigned ages[32];
    int n = 0;
    for (int i = 0; i < 32 && i < nfound; i++)
        ages[n++] = ticks_to_millisecs(now - found[i]);
    return tracks_mood(ages, n);
}

/* sleep in short steps, giving up early when the music is stopped */
static int wait_ms(int ms)
{
    for (; ms > 0 && running && musicOn; ms -= 20)
        usleep(20000);
    return running && musicOn;
}

#define MBYTES (4096 * 4)
static s16 mbuf[2][MBYTES / 2] ATTRIBUTE_ALIGN(32);

static void play(const Track *t)
{
    if (!t->file) {
        wait_ms(t->duration * 1000);
        return;
    }
    char path[192];
    snprintf(path, sizeof path, "%s/music/%s.ogg", dir, t->file);
    FILE *f = fopen(path, "rb");
    if (!f) {
        wait_ms(2000);
        return;
    }
    OggVorbis_File vf;
    if (ov_open(f, &vf, NULL, 0) < 0) {
        fclose(f);
        wait_ms(2000);
        return;
    }
    vorbis_info *vi = ov_info(&vf, -1);
    int rate = vi->rate, stereo = vi->channels == 2, frame = stereo ? 4 : 2, started = 0, b = 0, bs, errs = 0;
    float full = 255 * MUSIC_GAIN * t->volume / 100, secs = 0, end = t->loop ? t->duration : 1e9f;
    while (running && musicOn && secs < end) {
        if (started)
            while (running && musicOn && !ASND_TestVoiceBufferReady(MUSIC_VOICE))
                usleep(2000);
        if (!running || !musicOn) break;
        int n = 0;
        while (n < MBYTES) {
            long r = ov_read(&vf, (char *)mbuf[b] + n, MBYTES - n, &bs);
            if (r > 0)
                n += r;
            else if (r == 0) {
                if (!t->loop || ov_pcm_seek(&vf, 0)) break;
            } else if (++errs > 16)
                break; /* a damaged file: give up on it */
        }
        if (!n) break;
        memset((char *)mbuf[b] + n, 0, MBYTES - n);
        DCFlushRange(mbuf[b], MBYTES);
        float v = full;
        if (t->fadeIn && secs < t->fadeIn) v *= secs / t->fadeIn;
        if (t->loop && t->fadeOut && secs > end - t->fadeOut) v *= (end - secs) / t->fadeOut;
        int vol = v < 0 ? 0 : (int)v;
        if (!started) {
            ASND_SetVoice(MUSIC_VOICE, stereo ? VOICE_STEREO_16BIT : VOICE_MONO_16BIT, rate, 0, mbuf[b], MBYTES, vol,
                          vol, NULL);
            started = 1;
        } else {
            ASND_AddVoice(MUSIC_VOICE, mbuf[b], MBYTES);
            ASND_ChangeVolumeVoice(MUSIC_VOICE, vol, vol);
        }
        secs += (float)n / frame / rate;
        b ^= 1;
    }
    /* let the queued audio finish, unless the music was switched off */
    while (running && musicOn && ASND_StatusVoice(MUSIC_VOICE) != SND_UNUSED)
        usleep(5000);
    ASND_StopVoice(MUSIC_VOICE);
    ov_clear(&vf);
    wait_ms(t->silenceAfter * 1000);
}

static void *music_main(void *arg)
{
    (void)arg;
    while (running) {
        if (!musicOn) {
            usleep(50000);
            continue;
        }
        play(&TRACKS[tracks_next(&picker, mood())]);
    }
    return NULL;
}

void audio_music(int on)
{
    musicOn = on;
    if (!on) ASND_StopVoice(MUSIC_VOICE);
}

int audio_init(const char *base)
{
    snprintf(dir, sizeof dir, "%s", base);
    int n = 0;
    for (int i = 0; i < NFX; i++)
        n += load_effect(&fx[i]);
    char path[192];
    snprintf(path, sizeof path, "%s/music/%s.ogg", dir, TRACKS[FIRST_TRACK].file);
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        srand(gettime());
        running = 1;
        /* below the main thread (64): decoding runs while the game waits for vsync, never instead of a frame */
        LWP_CreateThread(&musicThread, music_main, NULL, NULL, 0x8000, 32);
    }
    return n;
}

void audio_shutdown(void)
{
    running = 0;
    if (musicThread != LWP_THREAD_NULL) LWP_JoinThread(musicThread, NULL);
    musicThread = LWP_THREAD_NULL;
    ASND_StopVoice(MUSIC_VOICE);
}
