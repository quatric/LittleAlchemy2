/* Wii U sound output: the shared mixer (source/sound.c) renders 48 kHz stereo into two looping AX voices,
 * one per channel, on both the TV and the GamePad. A thread keeps about 40 ms written ahead of the voices,
 * the way GodModeU's ASND layer does it. */
#include <malloc.h>
#include <string.h>
#include <coreinit/cache.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <sndcore2/core.h>
#include <sndcore2/device.h>
#include <sndcore2/voice.h>
#include "audio_ax.h"
#include "sound.h"

#define RATE  48000
#define RING  8192 /* samples per channel in each voice's loop */
#define CHUNK 256
#define AHEAD 2048

static int16_t *ring[2];
static AXVoice *ax[2];
static uint32_t wpos;
static volatile int running;
static OSThread thread;
static uint8_t *stack;
static int16_t mixbuf[CHUNK * 2];

static void fill(void)
{
    AXVoiceOffsets o;
    AXGetVoiceOffsets(ax[0], &o);
    uint32_t play = o.currentOffset % RING;
    uint32_t ahead = (wpos + RING - play) % RING;
    if (ahead > RING / 2) { /* fell behind (a long stall): start again just ahead */
        wpos = (play + CHUNK) % RING;
        ahead = CHUNK;
    }
    while (ahead < AHEAD) {
        uint32_t start = wpos;
        int n = CHUNK;
        if (start + n > RING) n = RING - start;
        snd_render(mixbuf, n);
        for (int i = 0; i < n; i++) {
            ring[0][start + i] = mixbuf[i * 2];
            ring[1][start + i] = mixbuf[i * 2 + 1];
        }
        DCFlushRange(ring[0] + start, n * 2);
        DCFlushRange(ring[1] + start, n * 2);
        wpos = (start + n) % RING;
        ahead += n;
    }
}

static int mixer_thread(int argc, const char **argv)
{
    (void)argc;
    (void)argv;
    while (running) {
        fill();
        OSSleepTicks(OSMillisecondsToTicks(3));
    }
    return 0;
}

bool audio_ax_start(void)
{
    if (!AXIsInit()) {
        AXInitParams p = {AX_INIT_RENDERER_48KHZ, {0}, AX_INIT_PIPELINE_SINGLE};
        AXInitWithParams(&p);
    }
    for (int c = 0; c < 2; c++) {
        ring[c] = memalign(64, RING * 2);
        if (!ring[c]) return false;
        memset(ring[c], 0, RING * 2);
        DCFlushRange(ring[c], RING * 2);
        ax[c] = AXAcquireVoice(31, NULL, NULL);
        if (!ax[c]) return false;
    }
    for (int c = 0; c < 2; c++) {
        AXVoiceBegin(ax[c]);
        AXSetVoiceType(ax[c], 0);
        AXVoiceVeData ve = {.volume = 0x8000, .delta = 0};
        AXSetVoiceVe(ax[c], &ve);
        AXVoiceDeviceMixData tv[6], drc[4];
        memset(tv, 0, sizeof(tv));
        memset(drc, 0, sizeof(drc));
        tv[c].bus[0].volume = 0x8000;
        drc[c].bus[0].volume = 0x8000;
        AXSetVoiceDeviceMix(ax[c], AX_DEVICE_TYPE_TV, 0, tv);
        AXSetVoiceDeviceMix(ax[c], AX_DEVICE_TYPE_DRC, 0, drc);
        AXSetVoiceSrcType(ax[c], AX_VOICE_SRC_TYPE_LINEAR);
        AXSetVoiceSrcRatio(ax[c], (float)RATE / (float)AXGetInputSamplesPerSec());
        AXVoiceOffsets o = {.dataType = AX_VOICE_FORMAT_LPCM16,
                            .loopingEnabled = 1,
                            .loopOffset = 0,
                            .endOffset = RING - 1,
                            .currentOffset = 0,
                            .data = ring[c]};
        AXSetVoiceOffsets(ax[c], &o);
        AXVoiceEnd(ax[c]);
    }
    wpos = CHUNK;
    AXSetVoiceState(ax[0], AX_VOICE_STATE_PLAYING);
    AXSetVoiceState(ax[1], AX_VOICE_STATE_PLAYING);
    stack = memalign(16, 0x8000);
    running = 1;
    if (!stack || !OSCreateThread(&thread, (OSThreadEntryPointFn)mixer_thread, 0, NULL, stack + 0x8000, 0x8000, 10,
                                  OS_THREAD_ATTRIB_AFFINITY_CPU0)) {
        running = 0;
        return false;
    }
    OSSetThreadName(&thread, "Little Alchemy 2 audio");
    OSResumeThread(&thread);
    return true;
}

void audio_ax_stop(void)
{
    if (running) {
        running = 0;
        int r;
        OSJoinThread(&thread, &r);
    }
    for (int c = 0; c < 2; c++) {
        if (ax[c]) {
            AXSetVoiceState(ax[c], AX_VOICE_STATE_STOPPED);
            AXFreeVoice(ax[c]);
            ax[c] = NULL;
        }
    }
    AXQuit();
}

int audio_ax_rate(void)
{
    return RATE;
}
