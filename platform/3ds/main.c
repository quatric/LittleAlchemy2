/* Little Alchemy 2 for 3DS - console layer. The game draws its 640 x 480 layout as everywhere else; the
 * touch screen shows all of it at half size (320 x 240) and is where you drag, and the top screen shows the
 * part around the cursor at full size (400 x 240), so names stay readable. Circle Pad / C-Stick move the
 * cursor, A drags, D-pad scrolls the list. Sound through NDSP from the shared mixer, saves and the packs on
 * the SD card in sdmc:/3ds/LittleAlchemy2/, updates via lib3dsupdate. */
#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <3dsupdate.h>
#include "game.h"
#include "gfx.h"
#include "sound.h"
#include "updatebox.h"
#include "font_ttf.h"
#include "logo_rgba.h"
#ifdef AUTOTEST
#include "autotest.h"
#endif

#define APPDIR "sdmc:/3ds/LittleAlchemy2"
#define TOP_W  400
#define BOT_W  320
#define SCR_H  240

const unsigned char *plat_logo(void)
{
    return logo_rgba;
}
const char *plat_hint(void)
{
    return "drag to combine    A A copy    B remove    START settings";
}
const char *plat_exit_label(void)
{
    return "Exit";
}

/* ---------------- saves and packs ---------------- */
static const char *SAVE_PATH = APPDIR "/LittleAlchemy2.sav";
int plat_load(char *buf, int max)
{
    FILE *f = fopen(SAVE_PATH, "rb");
    if (!f) return -1;
    int n = (int)fread(buf, 1, max, f);
    fclose(f);
    return n;
}
void plat_save(const char *buf, int len)
{
    FILE *f = fopen(SAVE_PATH, "wb");
    if (!f) return;
    fwrite(buf, 1, len, f);
    fclose(f);
}
const char *plat_icon_path(void)
{
    struct stat st;
    return stat(APPDIR "/icons.bin", &st) ? NULL : APPDIR "/icons.bin";
}

/* ---------------- sound: NDSP, fed by a thread ---------------- */
#define RATE      32728
#define NBUF      4
#define BUFFRAMES 1024
static ndspWaveBuf wbuf[NBUF];
static int16_t *pcm;
static LightEvent audioEvent;
static Thread audioThread;
static volatile int audioRun;
static int soundOK;

static void ndsp_callback(void *arg)
{
    (void)arg;
    LightEvent_Signal(&audioEvent);
}
static void audio_main(void *arg)
{
    (void)arg;
    while (audioRun) {
        for (int i = 0; i < NBUF; i++) {
            if (wbuf[i].status != NDSP_WBUF_DONE && wbuf[i].status != NDSP_WBUF_FREE) continue;
            snd_render(wbuf[i].data_pcm16, BUFFRAMES);
            DSP_FlushDataCache(wbuf[i].data_pcm16, BUFFRAMES * 4);
            ndspChnWaveBufAdd(0, &wbuf[i]);
        }
        LightEvent_Wait(&audioEvent);
    }
}
static int audio_start(void)
{
    if (R_FAILED(ndspInit())) return 0; /* needs sdmc:/3ds/dspfirm.cdc, dumped from the console */
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, RATE);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = {1.f, 1.f};
    ndspChnSetMix(0, mix);
    pcm = linearAlloc(NBUF * BUFFRAMES * 4);
    if (!pcm) {
        ndspExit();
        return 0;
    }
    memset(pcm, 0, NBUF * BUFFRAMES * 4);
    memset(wbuf, 0, sizeof wbuf);
    for (int i = 0; i < NBUF; i++) {
        wbuf[i].data_pcm16 = pcm + i * BUFFRAMES * 2;
        wbuf[i].nsamples = BUFFRAMES;
        wbuf[i].status = NDSP_WBUF_FREE;
    }
    LightEvent_Init(&audioEvent, RESET_ONESHOT);
    ndspSetCallback(ndsp_callback, NULL);
    audioRun = 1;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    /* above the game's thread, so decoding never waits for a frame to finish */
    audioThread = threadCreate(audio_main, NULL, 32 * 1024, prio - 1, -1, false);
    if (!audioThread) {
        audioRun = 0;
        ndspExit();
        linearFree(pcm);
        return 0;
    }
    return 1;
}
static void audio_stop(void)
{
    if (!audioThread) return;
    audioRun = 0;
    LightEvent_Signal(&audioEvent);
    threadJoin(audioThread, U64_MAX);
    threadFree(audioThread);
    audioThread = NULL;
    ndspChnWaveBufClear(0);
    ndspExit();
    linearFree(pcm);
}

void plat_sfx(int id)
{
    if (soundOK) snd_play(id);
}
void plat_audio(int music, int effects)
{
    snd_set(music, effects);
}
void plat_rumble(int ms)
{
    (void)ms;
} /* no rumble on the 3DS */

/* ---------------- screens ---------------- */
/* the top screen's window onto the 640 x 480 picture (follows the cursor) */
static float viewX = (SW - TOP_W) / 2.f, viewY = (SH - SCR_H) / 2.f;

static inline uint32_t rgba(uint32_t c)
{
    return c << 8 | 0xFF;
}

/* The framebuffers are 240 pixels wide and stored a column at a time: (x, y) is at x * 240 + 239 - y. */
static void draw_top(void)
{
    uint32_t *dst = (uint32_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    int vx = (int)viewX, vy = (int)viewY;
    for (int x = 0; x < TOP_W; x++) {
        uint32_t *col = dst + x * SCR_H;
        for (int y = 0; y < SCR_H; y++)
            col[SCR_H - 1 - y] = rgba(fb[vy + y][vx + x]);
    }
}
/* The whole picture at half size: each pixel the average of a 2 x 2 block. */
static void draw_bottom(void)
{
    uint32_t *dst = (uint32_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    for (int x = 0; x < BOT_W; x++) {
        uint32_t *col = dst + x * SCR_H;
        for (int y = 0; y < SCR_H; y++) {
            const uint32_t *a = &fb[y * 2][x * 2], *b = &fb[y * 2 + 1][x * 2];
            uint32_t rb = ((a[0] & 0xFF00FF) + (a[1] & 0xFF00FF) + (b[0] & 0xFF00FF) + (b[1] & 0xFF00FF)) >> 2;
            uint32_t g = ((a[0] & 0xFF00) + (a[1] & 0xFF00) + (b[0] & 0xFF00) + (b[1] & 0xFF00)) >> 2;
            col[SCR_H - 1 - y] = rgba((rb & 0xFF00FF) | (g & 0xFF00));
        }
    }
    /* a faint frame around what the top screen shows */
    int x0 = (int)viewX / 2, y0 = (int)viewY / 2, x1 = x0 + TOP_W / 2 - 1, y1 = y0 + SCR_H / 2 - 1;
    for (int x = x0; x <= x1; x++) {
        uint32_t *col = dst + x * SCR_H;
        col[SCR_H - 1 - y0] = (col[SCR_H - 1 - y0] >> 1 & 0x7F7F7F00) + 0x7F6A4AFF;
        col[SCR_H - 1 - y1] = (col[SCR_H - 1 - y1] >> 1 & 0x7F7F7F00) + 0x7F6A4AFF;
    }
    for (int y = y0 + 1; y < y1; y++) {
        dst[x0 * SCR_H + SCR_H - 1 - y] = (dst[x0 * SCR_H + SCR_H - 1 - y] >> 1 & 0x7F7F7F00) + 0x7F6A4AFF;
        dst[x1 * SCR_H + SCR_H - 1 - y] = (dst[x1 * SCR_H + SCR_H - 1 - y] >> 1 & 0x7F7F7F00) + 0x7F6A4AFF;
    }
}
static void follow(float cx, float cy, int snap)
{
    float tx = clampf(cx - TOP_W / 2.f, 0, SW - TOP_W), ty = clampf(cy - SCR_H / 2.f, 0, SH - SCR_H);
    if (snap) {
        viewX = tx;
        viewY = ty;
        return;
    }
    viewX += (tx - viewX) * .25f;
    viewY += (ty - viewY) * .25f;
}

/* ---------------- input ---------------- */
typedef struct {
    u32 keys;          /* hidKeysHeld */
    int touch, tx, ty; /* bottom screen pixels */
    float sx, sy;      /* Circle Pad or C-Stick, -1..1, y up */
    int warp;          /* harness only: put the cursor at (wx, wy) */
    float wx, wy;
} Raw;

static uint32_t map_keys(u32 k)
{
    uint32_t o = 0;
    if (k & KEY_A) o |= BTN_A;
    if (k & KEY_B) o |= BTN_B;
    if (k & KEY_DUP) o |= BTN_UP;
    if (k & KEY_DDOWN) o |= BTN_DOWN;
    if (k & KEY_DLEFT) o |= BTN_LEFT;
    if (k & KEY_DRIGHT) o |= BTN_RIGHT;
    if (k & (KEY_START | KEY_R | KEY_ZR)) o |= BTN_PLUS;
    if (k & (KEY_SELECT | KEY_L | KEY_ZL)) o |= BTN_MINUS;
    if (k & KEY_Y) o |= BTN_1;
    if (k & KEY_X) o |= BTN_2;
    return o;
}

static __attribute__((unused)) void read_raw(Raw *r)
{
    memset(r, 0, sizeof *r);
    r->keys = hidKeysHeld();
    if (r->keys & KEY_TOUCH) {
        touchPosition tp;
        hidTouchRead(&tp);
        r->touch = 1;
        r->tx = tp.px;
        r->ty = tp.py;
    }
    circlePosition cp, cs;
    hidCircleRead(&cp);
    hidCstickRead(&cs);
    if (abs(cs.dx) + abs(cs.dy) > abs(cp.dx) + abs(cp.dy)) cp = cs;
    r->sx = clampf(cp.dx / 150.f, -1, 1);
    r->sy = clampf(cp.dy / 150.f, -1, 1);
}

static float curX = SW / 2.f, curY = SH / 2.f;
static uint32_t prevHeld;
static int touchedLast;

static void build_input(const Raw *r, Input *in, float dt)
{
    uint32_t held = map_keys(r->keys);
    float sx = fabsf(r->sx) < .15f ? 0 : r->sx, sy = fabsf(r->sy) < .15f ? 0 : -r->sy;
    if (r->touch) {
        curX = r->tx * 2.f + .5f;
        curY = r->ty * 2.f + .5f;
        held |= BTN_A; /* touching drags */
    }
    if (sx || sy) {
        curX += sx * fabsf(sx) * 520 * dt;
        curY += sy * fabsf(sy) * 520 * dt;
    }
    if (r->warp) {
        curX = r->wx;
        curY = r->wy;
    }
    curX = clampf(curX, 0, SW - 1);
    curY = clampf(curY, 0, SH - 1);
    in->held = held;
    in->down = held & ~prevHeld;
    in->up = prevHeld & ~held;
    in->wheel = 0;
    prevHeld = held;
    in->x = curX;
    in->y = curY;
    in->valid = 1;
    /* the top screen jumps to a new touch, then glides after the cursor */
    follow(curX, curY, r->touch && !touchedLast);
    touchedLast = r->touch;
}

#ifdef AUTOTEST
/* The harness's input as the 3DS would report it: A held is a touch at the cursor, other buttons are keys. */
static void raw_from(const Input *w, Raw *r)
{
    memset(r, 0, sizeof *r);
    static const struct {
        uint32_t btn;
        u32 key;
    } B[] = {
        {BTN_B, KEY_B},          {BTN_UP, KEY_DUP},       {BTN_DOWN, KEY_DDOWN},
        {BTN_LEFT, KEY_DLEFT},   {BTN_RIGHT, KEY_DRIGHT}, {BTN_PLUS, KEY_START},
        {BTN_MINUS, KEY_SELECT}, {BTN_1, KEY_Y},          {BTN_2, KEY_X},
    };
    for (unsigned i = 0; i < sizeof B / sizeof *B; i++)
        if (w->held & B[i].btn) r->keys |= B[i].key;
    if (w->held & BTN_A) {
        r->keys |= KEY_TOUCH;
        r->touch = 1;
        r->tx = (int)(w->x / 2);
        r->ty = (int)(w->y / 2);
    }
    r->warp = !(w->held & BTN_A);
    r->wx = w->x;
    r->wy = w->y;
}
/* touch has half the layout's resolution: the harness's positions come back to within a unit */
static void ppm_screen(const char *path, gfxScreen_t s, int w)
{
    const uint32_t *src = (const uint32_t *)gfxGetFramebuffer(s, GFX_LEFT, NULL, NULL);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, SCR_H);
    static unsigned char row[TOP_W * 3];
    for (int y = 0; y < SCR_H; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t c = src[x * SCR_H + SCR_H - 1 - y];
            row[x * 3] = c >> 24;
            row[x * 3 + 1] = c >> 16;
            row[x * 3 + 2] = c >> 8;
        }
        fwrite(row, 1, w * 3, f);
    }
    fclose(f);
}
void autotest_platform_shot(const char *path)
{
    char p[256];
    snprintf(p, sizeof p, "%s_top.ppm", path);
    ppm_screen(p, GFX_TOP, TOP_W);
    snprintf(p, sizeof p, "%s_bottom.ppm", path);
    ppm_screen(p, GFX_BOTTOM, BOT_W);
}
int autotest_platform_sound(char *detail, int len)
{
    long n = snd_frames_rendered();
    snprintf(detail, len, "NDSP mixer rendered %ld frames; pack: %d effects, music %s, %s now", n, snd_pack_effects(),
             snd_has_music() ? "found" : "missing", snd_music_playing() ? "streaming" : "not streaming");
    return soundOK && n > 0;
}
#endif

/* ---------------- main loop ---------------- */
int main(int argc, char **argv)
{
    gfxInit(GSP_RGBA8_OES, GSP_RGBA8_OES, false);
    osSetSpeedupEnable(true); /* New 3DS: 804 MHz */
    mkdir("sdmc:/3ds", 0777);
    mkdir(APPDIR, 0777);
    struct stat st;
    snd_init(stat(APPDIR "/audio/sfx", &st) ? NULL : APPDIR "/audio", RATE);
    soundOK = audio_start();
#ifdef AUTOTEST
    autotest_init(APPDIR "/autotest");
    remove(SAVE_PATH); /* every run starts from a new game */
    autotest_log("INFO icon pack: %s; sound output %s", plat_icon_path() ? plat_icon_path() : "none",
                 soundOK ? "up" : "failed");
#else
    CTRUPDATE_SetAppPath(argc > 0 ? argv[0] : NULL);
    CTRUPDATE_Start("quatric", "LittleAlchemy2", APP_VERSION);
#endif
    (void)argc;
    (void)argv;

    gfx_init(font_ttf);
    game_init();

    Input in;
    memset(&in, 0, sizeof in);
    u64 last = osGetTime();
    int popupShown = 0;
    while (aptMainLoop() && !game_quit()) {
        hidScanInput();
        u64 now = osGetTime();
        float dt = (now - last) / 1000.f;
        last = now;
        if (dt > .05f) dt = .05f;
        if (dt < .001f) dt = .001f;

        Raw raw;
#ifdef AUTOTEST
        Input want;
        autotest_want(&want);
        raw_from(&want, &raw);
        dt = 1 / 60.f;
#else
        read_raw(&raw);
#endif
        build_input(&raw, &in, dt);
#ifdef AUTOTEST
        autotest_got(&in);
        /* HOME is the console's own button: the harness's HOME ends the game the way its menu does */
        if (want.down & BTN_HOME) in.down |= BTN_HOME, in.held |= BTN_HOME;
        ctrupdate_popup pop;
        (void)popupShown;
#else
        ctrupdate_popup pop;
        int ust = CTRUPDATE_Popup(hidKeysDown(), &pop);
        if (ust == CTRUPDATE_POPUP_EXIT) break;
        if (ust == CTRUPDATE_POPUP_OPEN || popupShown) in.held = in.down = in.up = 0;
        popupShown = ust == CTRUPDATE_POPUP_OPEN;
#endif
#ifdef AUTOTEST
        u64 t0 = svcGetSystemTick();
#endif
        game_update(&in, dt);
        game_draw();
#ifdef AUTOTEST
        u64 t1 = svcGetSystemTick();
#endif
#ifndef AUTOTEST
        if (popupShown) updatebox_draw(pop.title, pop.text, pop.detail, pop.hint, pop.progress);
#else
        (void)pop;
#endif
        draw_top();
        draw_bottom();
#ifdef AUTOTEST
        {
            static int frames;
            static u64 tGame, tScreens, tStart;
            u64 t2 = svcGetSystemTick();
            if (!tStart) tStart = t0;
            tGame += t1 - t0;
            tScreens += t2 - t1;
            if (++frames % 120 == 0) {
                const double ms = 1000.0 / SYSCLOCK_ARM11;
                autotest_log("INFO frames %d: game %.1f ms, screens %.1f ms per frame, %.1f fps", frames,
                             tGame * ms / 120, tScreens * ms / 120, 120 / ((t2 - tStart) * ms / 1000));
                tGame = tScreens = 0;
                tStart = t2;
            }
        }
#endif
        gfxFlushBuffers();
        gfxSwapBuffers();
        gspWaitForVBlank();
#ifdef AUTOTEST
        autotest_after_frame();
#endif
    }
#ifdef AUTOTEST
    autotest_finish();
#else
    CTRUPDATE_Cancel();
    CTRUPDATE_Wait(4000);
#endif
    audio_stop();
    snd_shutdown();
    gfxExit();
    return 0;
}
