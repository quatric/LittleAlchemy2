/* Software mixer for the Wii U, 3DS and Switch (see sound.h). The console's audio thread calls
 * snd_render; the game calls snd_play from its own thread, through a small request ring. Music is
 * decoded on the audio thread, straight from the card, a few thousand frames at a time. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound.h"
#include "game.h"
#ifndef SND_NO_PACK
#include <tremor/ivorbisfile.h>
#include "tracks.h"
#endif

static int outRate = 48000;
static volatile int musicOn = 1, sfxOn = 1, running;
static int hasMusic;           /* the pack has the music */
static int packLoaded;         /* effects loaded from the pack */
static volatile long rendered; /* output frames so far: the mixer's clock */

/* ---------------- synthesized effects (as on the Wii without the audio pack) ---------------- */
static int16_t *tone(float dur, float f0, float f1, float vol, int shape, float f2, int rate, int *frames)
{
    int n = (int)(dur * rate);
    int16_t *p = calloc(n, sizeof *p);
    if (!p) return NULL;
    float ph = 0, ph2 = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / n, f = f0 + (f1 - f0) * t;
        float env = (t < .04f ? t / .04f : 1.f) * powf(1.f - t, shape == 2 ? 1.2f : 2.2f);
        ph += f / rate;
        ph2 += f2 / rate;
        float v = sinf(ph * 6.2832f);
        if (shape == 1) v = v * .7f + sinf(ph * 2 * 6.2832f) * .3f;
        if (f2 > 0) v = v * .6f + sinf(ph2 * 6.2832f) * .4f;
        p[i] = (int16_t)(v * env * vol * 32767);
    }
    *frames = n;
    return p;
}
static int16_t *chime(int rate, int *frames)
{
    static const float notes[4] = {659.25f, 783.99f, 987.77f, 1318.5f};
    int n = (int)(.9f * rate);
    int16_t *p = calloc(n, sizeof *p);
    if (!p) return NULL;
    for (int k = 0; k < 4; k++) {
        int s0 = (int)(k * .09f * rate);
        for (int i = s0; i < n; i++) {
            float t = (float)(i - s0) / rate, env = expf(-t * 5.f) * fminf(1, t * 200);
            float v = sinf(t * notes[k] * 6.2832f) * .7f + sinf(t * notes[k] * 2 * 6.2832f) * .15f;
            int s = p[i] + (int)(v * env * .22f * 32767);
            p[i] = (int16_t)(s > 32767 ? 32767 : s < -32767 ? -32767 : s);
        }
    }
    *frames = n;
    return p;
}
int16_t *snd_synth(int id, int rate, int *frames)
{
    *frames = 0;
    switch (id) {
    case SFX_PICK:
    case SFX_CLONE:
        return tone(.07f, 520, 760, .35f, 0, 0, rate, frames);
    case SFX_DROP:
        return tone(.08f, 420, 300, .30f, 0, 0, rate, frames);
    case SFX_COMBINE:
        return tone(.22f, 400, 900, .40f, 1, 0, rate, frames);
    case SFX_DISCOVER:
        return chime(rate, frames);
    case SFX_FAIL:
        return tone(.18f, 180, 140, .35f, 2, 186, rate, frames);
    case SFX_DELETE:
        return tone(.12f, 600, 200, .30f, 0, 0, rate, frames);
    case SFX_CLICK:
        return tone(.04f, 900, 900, .25f, 0, 0, rate, frames);
    default:
        return NULL; /* SFX_POP: only the pack has one */
    }
}

/* ---------------- effects ---------------- */
typedef struct {
    const int16_t *pcm;
    int frames, rate, stereo;
} Clip;
static Clip synthFx[SFX_COUNT], packFx[SFX_COUNT];

#ifndef SND_NO_PACK
typedef struct {
    int id;
    const char *name;
    int volume;
} FxName;
static const FxName FX[] = {
    /* volumes (percent) as in the original */
    {SFX_CLICK, "GenericClick", 100},   {SFX_PICK, "PickUpItem", 100},  {SFX_DROP, "DropItem", 100},
    {SFX_COMBINE, "AlreadyMixed", 400}, {SFX_CLONE, "CloneItem", 150},  {SFX_FAIL, "FailedToMix", 80},
    {SFX_DELETE, "RemoveItem", 80},     {SFX_DISCOVER, "ChargeUp", 10}, {SFX_POP, "PopUp", 30},
};
static char dir[160];

/* decodes a whole effect, scaled by its volume (clipped) */
static int load_effect(const FxName *e)
{
    char path[256];
    snprintf(path, sizeof path, "%s/sfx/%s.ogg", dir, e->name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    OggVorbis_File vf;
    if (ov_open(f, &vf, NULL, 0) < 0) {
        fclose(f);
        return 0;
    }
    vorbis_info *vi = ov_info(&vf, -1);
    int rate = vi->rate, stereo = vi->channels == 2, cap = 1 << 16, n = 0, bs;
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
        if (r > 0)
            n += r;
        else if (r < 0)
            break;
    }
    ov_clear(&vf);
    if (!buf || n < 4) {
        free(buf);
        return 0;
    }
    int16_t *pcm = (int16_t *)buf;
    for (int i = 0; i < n / 2; i++) {
        int v = pcm[i] * e->volume / 100;
        pcm[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    packFx[e->id] = (Clip){pcm, n / (stereo ? 4 : 2), rate, stereo};
    return 1;
}
#endif

#define NVOICE 8
typedef struct {
    const Clip *c;
    uint32_t pos, frac, step;
} Voice;
static Voice voices[NVOICE];
static int reqId[32];
static volatile unsigned reqHead;
static unsigned reqTail;

/* ---------------- music ---------------- */
#ifndef SND_NO_PACK
static TrackPicker picker;
static long found[32];
static int nfound;
static OggVorbis_File mvf;
static int mOpen, mStereo, mTrack = -1, mPlaying;
static long mSilence; /* output frames of silence before the next track */
static double mSecs, mEnd;
static uint32_t mStep, mFrac;
static int16_t dbuf[2048 * 2];
static int dlen, dpos;
static int mood_now(void)
{
    unsigned ages[32];
    int n = 0;
    for (int i = 0; i < 32 && i < nfound; i++)
        ages[n++] = (unsigned)((rendered - found[i]) * 1000.0 / outRate);
    return tracks_mood(ages, n);
}
static void music_close(void)
{
    if (mOpen) ov_clear(&mvf);
    mOpen = mPlaying = 0;
    dlen = dpos = 0;
}
static void music_next(void)
{
    mTrack = tracks_next(&picker, mood_now());
    const Track *t = &TRACKS[mTrack];
    if (!t->file) {
        mSilence = (long)t->duration * outRate;
        return;
    }
    char path[256];
    snprintf(path, sizeof path, "%s/music/%s.ogg", dir, t->file);
    FILE *f = fopen(path, "rb");
    if (!f) {
        mSilence = 2L * outRate;
        return;
    }
    if (ov_open(f, &mvf, NULL, 0) < 0) {
        fclose(f);
        mSilence = 2L * outRate;
        return;
    }
    vorbis_info *vi = ov_info(&mvf, -1);
    mStereo = vi->channels == 2;
    mStep = (uint32_t)(((uint64_t)vi->rate << 16) / outRate);
    mFrac = 0;
    mSecs = 0;
    mEnd = t->loop ? t->duration : 1e9;
    mOpen = mPlaying = 1;
    dlen = dpos = 0;
}
/* decodes the next piece into dbuf (as stereo); 0 at the end of a track that doesn't loop */
static int music_fill(void)
{
    const Track *t = &TRACKS[mTrack];
    int bs, errs = 0;
    for (;;) {
        long r = ov_read(&mvf, (char *)dbuf, mStereo ? sizeof dbuf : sizeof dbuf / 2, &bs);
        if (r > 0) {
            int n = (int)(r / (mStereo ? 4 : 2));
            if (!mStereo)
                for (int i = n - 1; i >= 0; i--)
                    dbuf[i * 2] = dbuf[i * 2 + 1] = dbuf[i];
            dlen = n;
            dpos = 0;
            return n;
        }
        if (r == 0) {
            if (!t->loop || ov_pcm_seek(&mvf, 0)) return 0;
        } else if (++errs > 16)
            return 0; /* a damaged file: give up on it */
    }
}
static void music_end(void)
{
    long after = (long)TRACKS[mTrack].silenceAfter * outRate;
    music_close();
    mSilence = after;
}
static void music_render(int32_t *acc, int n)
{
    if (!musicOn) {
        if (mOpen) music_close();
        mSilence = 0;
        return;
    }
    int i = 0;
    while (i < n) {
        if (mSilence > 0) {
            long s = mSilence < n - i ? mSilence : n - i;
            mSilence -= s;
            i += (int)s;
            continue;
        }
        if (!mOpen) {
            music_next();
            if (!mOpen) continue;
        }
        const Track *t = &TRACKS[mTrack];
        /* the gain for this piece, with the track's fades */
        float v = MUSIC_GAIN * t->volume / 100.f;
        if (t->fadeIn && mSecs < t->fadeIn) v *= (float)(mSecs / t->fadeIn);
        if (t->loop && t->fadeOut && mSecs > mEnd - t->fadeOut) v *= (float)((mEnd - mSecs) / t->fadeOut);
        int g = (int)(v * 256);
        int todo = n - i < 256 ? n - i : 256, done = 0;
        while (done < todo) {
            if (dpos + 1 >= dlen && !music_fill()) {
                music_end();
                break;
            }
            const int16_t *a = &dbuf[dpos * 2], *b = a + 2;
            int32_t L = a[0] + (((b[0] - a[0]) * (int32_t)(mFrac >> 1)) >> 15);
            int32_t R = a[1] + (((b[1] - a[1]) * (int32_t)(mFrac >> 1)) >> 15);
            acc[(i + done) * 2] += (L * g) >> 8;
            acc[(i + done) * 2 + 1] += (R * g) >> 8;
            mFrac += mStep;
            dpos += mFrac >> 16;
            mFrac &= 0xFFFF;
            done++;
        }
        if (!mOpen) {
            i += done;
            continue;
        }
        i += done;
        mSecs += (double)done / outRate;
        if (mSecs >= mEnd) music_end();
    }
}
#endif

/* ---------------- mixing ---------------- */
static void start_voice(int id)
{
    if (id < 0 || id >= SFX_COUNT) return;
    const Clip *c = packFx[id].pcm ? &packFx[id] : &synthFx[id];
    if (!c->pcm) return;
    int v = 0;
    for (int i = 0; i < NVOICE; i++) {
        if (!voices[i].c) {
            v = i;
            break;
        }
        if (voices[i].pos > voices[v].pos) v = i; /* all busy: take the one furthest along */
    }
    voices[v] = (Voice){c, 0, 0, (uint32_t)(((uint64_t)c->rate << 16) / outRate)};
}

void snd_play(int id)
{
#ifndef SND_NO_PACK
    if (id == SFX_DISCOVER) found[nfound++ % 32] = rendered;
#endif
    if (!sfxOn || !running) return;
    reqId[reqHead & 31] = id;
    __sync_synchronize();
    reqHead++;
}

void snd_render(int16_t *out, int frames)
{
    static int32_t acc[512 * 2];
    while (reqTail != reqHead)
        start_voice(reqId[reqTail++ & 31]);
    while (frames > 0) {
        int n = frames < 512 ? frames : 512;
        memset(acc, 0, n * 2 * sizeof *acc);
#ifndef SND_NO_PACK
        if (running) music_render(acc, n);
#endif
        for (int v = 0; v < NVOICE; v++) {
            Voice *vo = &voices[v];
            if (!vo->c) continue;
            const Clip *c = vo->c;
            for (int i = 0; i < n; i++) {
                if (vo->pos >= (uint32_t)c->frames) {
                    vo->c = NULL;
                    break;
                }
                if (c->stereo) {
                    acc[i * 2] += c->pcm[vo->pos * 2];
                    acc[i * 2 + 1] += c->pcm[vo->pos * 2 + 1];
                } else {
                    acc[i * 2] += c->pcm[vo->pos];
                    acc[i * 2 + 1] += c->pcm[vo->pos];
                }
                vo->frac += vo->step;
                vo->pos += vo->frac >> 16;
                vo->frac &= 0xFFFF;
            }
        }
        for (int i = 0; i < n * 2; i++)
            out[i] = (int16_t)(acc[i] > 32767 ? 32767 : acc[i] < -32768 ? -32768 : acc[i]);
        out += n * 2;
        frames -= n;
        rendered += n;
    }
}

void snd_set(int music, int effects)
{
    musicOn = music && hasMusic;
    sfxOn = effects;
}

int snd_init(const char *packdir, int rate)
{
    outRate = rate;
    for (int i = 0; i < SFX_COUNT; i++) {
        int n;
        int16_t *p = snd_synth(i, rate, &n);
        synthFx[i] = (Clip){p, n, rate, 0};
    }
    int loaded = 0;
    packLoaded = 0;
#ifndef SND_NO_PACK
    if (packdir) {
        snprintf(dir, sizeof dir, "%s", packdir);
        for (int i = 0; i < (int)(sizeof FX / sizeof *FX); i++)
            loaded += load_effect(&FX[i]);
        char path[256];
        snprintf(path, sizeof path, "%s/music/%s.ogg", dir, TRACKS[FIRST_TRACK].file);
        FILE *f = fopen(path, "rb");
        if (f) {
            fclose(f);
            hasMusic = 1;
        }
        musicOn = musicOn && hasMusic;
        srand((unsigned)rate ^ 0x5EED);
    } else
        musicOn = 0;
#else
    (void)packdir;
    musicOn = 0;
#endif
    running = 1;
    packLoaded = loaded;
    return loaded;
}

void snd_shutdown(void)
{
    running = 0;
#ifndef SND_NO_PACK
    music_close();
#endif
}

int snd_music_playing(void)
{
#ifndef SND_NO_PACK
    return mPlaying;
#else
    return 0;
#endif
}
long snd_frames_rendered(void)
{
    return rendered;
}
int snd_has_music(void)
{
    return hasMusic;
}
int snd_pack_effects(void)
{
    return packLoaded;
}
