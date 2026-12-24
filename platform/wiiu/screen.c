/*
 * The game's picture on the TV and the GamePad (see screen.h); GodModeU's screen module, fed with
 * the game's XRGB frame instead of a YUY2 framebuffer.
 *
 * Each screen has a linear RGBA staging surface the CPU writes, only the rows that changed since the last
 * frame. The GPU copies it into an ordinary colour buffer and from there to the scan buffer every frame,
 * through GX2CopyColorBufferToScanBuffer and GX2SwapScanBuffers, the calls Aroma's plugin menu and plugins
 * such as screenshot tools hook. GX2 only takes calls from the core that started it, so the present thread
 * runs there.
 */
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include <coreinit/cache.h>
#include <coreinit/core.h>
#include <coreinit/memfrmheap.h>
#include <coreinit/memheap.h>
#include <coreinit/mutex.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <gx2/clear.h>
#include <gx2/context.h>
#include <gx2/display.h>
#include <gx2/event.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#include <gx2/swap.h>
#include <proc_ui/procui.h>

#include "screen.h"

#define TV_W     1280
#define TV_H     720
#define DRC_W    854
#define DRC_H    480
#define HEAP_TAG 0x4C413255

static uint32_t *frame; /* the latest frame the game handed over */
static uint32_t snap[SCREEN_W * SCREEN_H] __attribute__((aligned(64)));
static volatile bool ready, running, have_frame;
static volatile bool bg; /* the system is taking the foreground: no more frames */
static OSMutex lock;
static OSThread thread;
static uint8_t *stack;
static volatile uint32_t frames;

typedef struct {
    GX2Surface stage;        /* linear, in MEM2: kept while the app is in the background */
    uint32_t hash[SCREEN_H]; /* what the staging surface holds, per frame row */
    bool valid;
    bool copy; /* the CPU changed the staging surface since the GPU last read it */
} scr_t;
static scr_t scr[2];
static bool scan_on;

static inline uint32_t rgba(uint32_t c)
{
    return c << 8 | 0xff;
}
static inline uint32_t avg(uint32_t a, uint32_t b)
{
    return ((a >> 1) & 0x7f7f7f7f) + ((b >> 1) & 0x7f7f7f7f) + (a & b & 0x01010101);
}
static uint32_t row_hash(const uint32_t *w)
{
    /* every bit of every word counts: a row that changes anywhere must hash differently */
    uint32_t h = 2166136261u;
    for (int i = 0; i < SCREEN_W; i++) {
        h = (h ^ w[i]) * 16777619u;
        h ^= h >> 15;
    }
    return h;
}

/* ---------------------------------------------------------------- GX2 targets */

typedef struct {
    GX2ColorBuffer color;
    GX2DepthBuffer depth;
    GX2ContextState *ctx;
} gx2_target;
static gx2_target tgt[2];
static void *tv_scan, *drc_scan;

static void *fg_alloc(uint32_t size, uint32_t align)
{
    return MEMAllocFromFrmHeapEx(MEMGetBaseHeapHandle(MEM_BASE_HEAP_FG), size, align);
}
static void *mem1_alloc(uint32_t size, uint32_t align)
{
    return MEMAllocFromFrmHeapEx(MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1), size, align);
}

static bool target_init(gx2_target *t, uint32_t w, uint32_t h)
{
    memset(t, 0, sizeof(*t));
    GX2Surface *c = &t->color.surface;
    c->use = GX2_SURFACE_USE_TEXTURE_COLOR_BUFFER_TV;
    c->dim = GX2_SURFACE_DIM_TEXTURE_2D;
    c->width = w;
    c->height = h;
    c->depth = 1;
    c->mipLevels = 1;
    c->format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    c->aa = GX2_AA_MODE1X;
    c->tileMode = GX2_TILE_MODE_DEFAULT;
    t->color.viewNumSlices = 1;
    GX2CalcSurfaceSizeAndAlignment(c);
    GX2InitColorBufferRegs(&t->color);
    c->image = mem1_alloc(c->imageSize, c->alignment);
    if (!c->image) return false;
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, c->image, c->imageSize);

    GX2Surface *d = &t->depth.surface;
    d->use = GX2_SURFACE_USE_DEPTH_BUFFER | GX2_SURFACE_USE_TEXTURE;
    d->dim = GX2_SURFACE_DIM_TEXTURE_2D;
    d->width = w;
    d->height = h;
    d->depth = 1;
    d->mipLevels = 1;
    d->format = GX2_SURFACE_FORMAT_FLOAT_D24_S8;
    d->aa = GX2_AA_MODE1X;
    d->tileMode = GX2_TILE_MODE_DEFAULT;
    t->depth.viewNumSlices = 1;
    t->depth.depthClear = 1.0f;
    GX2CalcSurfaceSizeAndAlignment(d);
    GX2InitDepthBufferRegs(&t->depth);
    d->image = mem1_alloc(d->imageSize, d->alignment);
    if (!d->image) return false;
    GX2Invalidate(GX2_INVALIDATE_MODE_CPU, d->image, d->imageSize);

    t->ctx = memalign(GX2_CONTEXT_STATE_ALIGNMENT, sizeof(GX2ContextState));
    if (!t->ctx) return false;
    GX2SetupContextStateEx(t->ctx, TRUE);
    GX2SetContextState(t->ctx);
    GX2SetColorBuffer(&t->color, GX2_RENDER_TARGET_0);
    GX2SetDepthBuffer(&t->depth);
    GX2SetViewport(0, 0, (float)w, (float)h, 0.0f, 1.0f);
    GX2SetScissor(0, 0, w, h);
    return true;
}

/* ---------------------------------------------------------------- conversion */

static uint32_t cur_hash[SCREEN_H];
static uint32_t rowbuf[2][SCREEN_W];

static void row_rgba(const uint32_t *s, uint32_t *out)
{
    for (int x = 0; x < SCREEN_W; x++)
        out[x] = rgba(s[x]);
}
/* the bars beside the picture: each row's edge colours carried out to the screen's edges */
static void bars(uint32_t *line, int x0, int pw, int w, uint32_t left, uint32_t right)
{
    for (int x = 0; x < x0; x++)
        line[x] = left;
    for (int x = x0 + pw; x < w; x++)
        line[x] = right;
}

/* TV: two frame rows -> three screen rows (the middle one their average), and two pixels -> three the same
 * way, so the 1.5 scale stays even. */
static void draw_tv(scr_t *s, const uint32_t *src)
{
    GX2Surface *st = &s->stage;
    uint32_t *buf = st->image;
    for (int r = 0; r < SCREEN_H; r += 2) {
        if (s->valid && s->hash[r] == cur_hash[r] && s->hash[r + 1] == cur_hash[r + 1]) continue;
        row_rgba(src + r * SCREEN_W, rowbuf[0]);
        row_rgba(src + (r + 1) * SCREEN_W, rowbuf[1]);
        int y = r * 3 / 2;
        uint32_t *l0 = buf + y * st->pitch, *l1 = l0 + st->pitch, *l2 = l1 + st->pitch;
        uint32_t *o0 = l0 + SCREEN_TV_X0, *o1 = l1 + SCREEN_TV_X0, *o2 = l2 + SCREEN_TV_X0;
        for (int x = 0, o = 0; x < SCREEN_W; x += 2, o += 3) {
            uint32_t a = rowbuf[0][x], b = rowbuf[0][x + 1], c = rowbuf[1][x], d = rowbuf[1][x + 1];
            uint32_t ab = avg(a, b), cd = avg(c, d);
            o0[o] = a;
            o0[o + 1] = ab;
            o0[o + 2] = b;
            o1[o] = avg(a, c);
            o1[o + 1] = avg(ab, cd);
            o1[o + 2] = avg(b, d);
            o2[o] = c;
            o2[o + 1] = cd;
            o2[o + 2] = d;
        }
        uint32_t L0 = rowbuf[0][0], R0 = rowbuf[0][SCREEN_W - 1], L1 = rowbuf[1][0], R1 = rowbuf[1][SCREEN_W - 1];
        bars(l0, SCREEN_TV_X0, 960, TV_W, L0, R0);
        bars(l1, SCREEN_TV_X0, 960, TV_W, avg(L0, L1), avg(R0, R1));
        bars(l2, SCREEN_TV_X0, 960, TV_W, L1, R1);
        s->hash[r] = cur_hash[r];
        s->hash[r + 1] = cur_hash[r + 1];
        s->copy = true;
    }
    s->valid = true;
}

/* GamePad: 1:1. */
static void draw_drc(scr_t *s, const uint32_t *src)
{
    GX2Surface *st = &s->stage;
    uint32_t *buf = st->image;
    for (int r = 0; r < SCREEN_H; r++) {
        if (s->valid && s->hash[r] == cur_hash[r]) continue;
        uint32_t *line = buf + r * st->pitch;
        row_rgba(src + r * SCREEN_W, line + SCREEN_DRC_X0);
        bars(line, SCREEN_DRC_X0, SCREEN_W, DRC_W, line[SCREEN_DRC_X0], line[SCREEN_DRC_X0 + SCREEN_W - 1]);
        s->hash[r] = cur_hash[r];
        s->copy = true;
    }
    s->valid = true;
}

/* Converts what changed, has the GPU copy it to the colour buffers, and shows them. Every frame swaps, even
 * a still one, since plugins act inside the swap (the plugin menu opens there, a screenshot is taken there). */
static void present(void)
{
    if (bg) return;
    OSLockMutex(&lock);
    if (!ready || bg || !have_frame) {
        OSUnlockMutex(&lock);
        return;
    }
    memcpy(snap, frame, sizeof snap);
    for (int r = 0; r < SCREEN_H; r++)
        cur_hash[r] = row_hash(snap + r * SCREEN_W);
    draw_tv(&scr[0], snap);
    draw_drc(&scr[1], snap);
    /* A flip still pending skips this frame rather than waiting: flips stop while the system takes the
     * foreground away, and released() needs the lock. */
    uint32_t swaps, flips;
    OSTime last_flip, last_vsync;
    GX2GetSwapStatus(&swaps, &flips, &last_flip, &last_vsync);
    if (swaps != flips) {
        OSUnlockMutex(&lock);
        return;
    }
    for (int i = 0; i < 2; i++) {
        GX2SetContextState(tgt[i].ctx);
        if (scr[i].copy) {
            GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, scr[i].stage.image, scr[i].stage.imageSize);
            scr[i].copy = false;
        }
        /* every frame: Aroma's notifications and the plugin menu draw over the colour buffer, as in a game */
        GX2CopySurface(&scr[i].stage, 0, 0, &tgt[i].color.surface, 0, 0);
        GX2CopyColorBufferToScanBuffer(&tgt[i].color, i == 0 ? GX2_SCAN_TARGET_TV : GX2_SCAN_TARGET_DRC);
    }
    GX2SwapScanBuffers();
    GX2Flush();
    if (!scan_on) {
        GX2DrawDone();
        GX2SetTVEnable(TRUE);
        GX2SetDRCEnable(TRUE);
        scan_on = true;
    }
    frames++;
    OSUnlockMutex(&lock);
}

static int present_thread(int argc, const char **argv)
{
    (void)argc;
    (void)argv;
    while (running) {
        OSTime start = OSGetSystemTime();
        present();
        OSTime spent = OSGetSystemTime() - start, frame_t = OSMicrosecondsToTicks(16667);
        OSSleepTicks(spent < frame_t ? frame_t - spent : OSMillisecondsToTicks(1));
    }
    return 0;
}

/* ---------------------------------------------------------------- foreground */

static bool stage_init(GX2Surface *st, uint32_t w, uint32_t h)
{
    memset(st, 0, sizeof(*st));
    st->use = GX2_SURFACE_USE_TEXTURE;
    st->dim = GX2_SURFACE_DIM_TEXTURE_2D;
    st->width = w;
    st->height = h;
    st->depth = 1;
    st->mipLevels = 1;
    st->format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
    st->aa = GX2_AA_MODE1X;
    st->tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
    GX2CalcSurfaceSizeAndAlignment(st);
    st->image = memalign(st->alignment, st->imageSize);
    if (!st->image) return false;
    memset(st->image, 0, st->imageSize);
    return true;
}

static void free_targets(void)
{
    for (int i = 0; i < 2; i++) {
        free(tgt[i].ctx);
        tgt[i].ctx = NULL;
    }
    MEMFreeByStateToFrmHeap(MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1), HEAP_TAG);
    MEMFreeByStateToFrmHeap(MEMGetBaseHeapHandle(MEM_BASE_HEAP_FG), HEAP_TAG);
    tv_scan = drc_scan = NULL;
}

/* The scan buffers (foreground bucket) and colour buffers (MEM1) are the system's again while the app is in
 * the background, as libwhb's WHBGfx does it. */
static uint32_t acquired(void *ctx)
{
    (void)ctx;
    OSLockMutex(&lock);
    if (ready) {
        OSUnlockMutex(&lock);
        return 0;
    }
    MEMRecordStateForFrmHeap(MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1), HEAP_TAG);
    MEMRecordStateForFrmHeap(MEMGetBaseHeapHandle(MEM_BASE_HEAP_FG), HEAP_TAG);
    uint32_t size, unk;
    GX2CalcTVSize(GX2_TV_RENDER_MODE_WIDE_720P, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE, &size,
                  &unk);
    tv_scan = fg_alloc(size, GX2_SCAN_BUFFER_ALIGNMENT);
    if (tv_scan) {
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU, tv_scan, size);
        GX2SetTVBuffer(tv_scan, size, GX2_TV_RENDER_MODE_WIDE_720P, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8,
                       GX2_BUFFERING_MODE_DOUBLE);
        GX2SetTVScale(TV_W, TV_H);
    }
    GX2CalcDRCSize(GX2_DRC_RENDER_MODE_SINGLE, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8, GX2_BUFFERING_MODE_DOUBLE, &size,
                   &unk);
    drc_scan = fg_alloc(size, GX2_SCAN_BUFFER_ALIGNMENT);
    if (drc_scan) {
        GX2Invalidate(GX2_INVALIDATE_MODE_CPU, drc_scan, size);
        GX2SetDRCBuffer(drc_scan, size, GX2_DRC_RENDER_MODE_SINGLE, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8,
                        GX2_BUFFERING_MODE_DOUBLE);
        GX2SetDRCScale(DRC_W, DRC_H);
    }
    bg = false;
    ready = tv_scan && drc_scan && target_init(&tgt[0], TV_W, TV_H) && target_init(&tgt[1], DRC_W, DRC_H);
    if (!ready) free_targets();
    for (int i = 0; i < 2; i++) {
        scr[i].valid = false;
        scr[i].copy = true;
    }
    scan_on = false;
    OSUnlockMutex(&lock);
    return 0;
}

static uint32_t released(void *ctx)
{
    (void)ctx;
    bg = true; /* before the lock: the present thread stops issuing GX2 work */
    OSLockMutex(&lock);
    if (ready) {
        GX2DrawDone();
        free_targets();
    }
    ready = false;
    OSUnlockMutex(&lock);
    return 0;
}

/* ---------------------------------------------------------------- API */

bool screen_init(void)
{
    OSInitMutex(&lock);
    frame = memalign(64, SCREEN_W * SCREEN_H * 4);
    if (!frame) return false;
    memset(frame, 0, SCREEN_W * SCREEN_H * 4);
    GX2Init(NULL);
    if (!stage_init(&scr[0].stage, TV_W, TV_H) || !stage_init(&scr[1].stage, DRC_W, DRC_H)) return false;
    acquired(NULL);
    ProcUIRegisterCallback(PROCUI_CALLBACK_ACQUIRE, acquired, NULL, 100);
    ProcUIRegisterCallback(PROCUI_CALLBACK_RELEASE, released, NULL, 100);

    /* above the game's own priority, so a slow frame can't stall the picture */
    stack = memalign(16, 0x10000);
    running = true;
    if (stack && OSCreateThread(&thread, (OSThreadEntryPointFn)present_thread, 0, NULL, stack + 0x10000, 0x10000, 15,
                                (OSThreadAttributes)(1 << OSGetCoreId()))) {
        OSSetThreadName(&thread, "Little Alchemy 2 screen");
        OSResumeThread(&thread);
    } else {
        running = false;
    }
    return ready;
}

void screen_shutdown(void)
{
    if (running) {
        running = false;
        int r;
        OSJoinThread(&thread, &r);
    }
    released(NULL);
    GX2Shutdown();
}

void screen_frame(const uint32_t *xrgb)
{
    OSLockMutex(&lock);
    memcpy(frame, xrgb, SCREEN_W * SCREEN_H * 4);
    have_frame = true;
    OSUnlockMutex(&lock);
    if (!running) present();
}

void screen_vsync(void)
{
    if (!running) {
        OSSleepTicks(OSMillisecondsToTicks(16));
        return;
    }
    uint32_t f = frames;
    OSTime until = OSGetSystemTime() + OSMillisecondsToTicks(40);
    while (frames == f && OSGetSystemTime() < until)
        OSSleepTicks(OSMicrosecondsToTicks(500));
}

const uint32_t *screen_stage(int drc, int *w, int *h, int *pitch)
{
    GX2Surface *st = &scr[drc ? 1 : 0].stage;
    if (!st->image) return NULL;
    *w = drc ? DRC_W : TV_W;
    *h = drc ? DRC_H : TV_H;
    *pitch = st->pitch;
    return st->image;
}
