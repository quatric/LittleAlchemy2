/* Little Alchemy 2 for the Switch - console layer. The game draws a 960 x 720 picture of its 640 x 480
 * layout, centred on the 1280 x 720 screen through libnx's software framebuffer. Touching drags; the
 * sticks move the cursor and A drags; the D-pad scrolls the list; a USB mouse and keyboard work too
 * (libswitchinput). Sound through audout from the shared mixer; saves and the packs on the SD card in
 * sdmc:/switch/LittleAlchemy2/; updates via libswitchupdate. HOME belongs to the system: a stick click
 * leaves the game, as does the menu's Exit. */
#include <switch.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <input_switch.h>
#include <nxupdate.h>
#include "game.h"
#include "gfx.h"
#include "sound.h"
#include "updatebox.h"
#include "font_ttf.h"
#include "logo_rgba.h"
#ifdef AUTOTEST
#include "autotest.h"
#endif

#define APPDIR "sdmc:/switch/LittleAlchemy2"
#define SCR_W  1280
#define SCR_H  720
#define PIC_X  ((SCR_W - FBW) / 2) /* the picture's left edge on the screen */

const unsigned char *plat_logo(void)
{
    return logo_rgba;
}
const char *plat_hint(void)
{
    return "drag or A move    A A copy    B remove    + settings";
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

/* ---------------- sound: audout, fed by a thread ---------------- */
#define RATE      48000
#define NBUF      3
#define BUFFRAMES 1024 /* 4 KB a buffer, audout's alignment */
static AudioOutBuffer abuf[NBUF];
static int16_t *pcm[NBUF];
static Thread audioThread;
static volatile int audioRun;
static int soundOK;

static void audio_main(void *arg)
{
    (void)arg;
    for (int i = 0; i < NBUF; i++) {
        snd_render(pcm[i], BUFFRAMES);
        audoutAppendAudioOutBuffer(&abuf[i]);
    }
    while (audioRun) {
        AudioOutBuffer *done = NULL;
        u32 n = 0;
        if (R_FAILED(audoutWaitPlayFinish(&done, &n, 100000000ULL)) || !done) continue;
        snd_render(done->buffer, BUFFRAMES);
        audoutAppendAudioOutBuffer(done);
    }
}
static int audio_start(void)
{
    if (R_FAILED(audoutInitialize())) return 0;
    if (R_FAILED(audoutStartAudioOut())) {
        audoutExit();
        return 0;
    }
    for (int i = 0; i < NBUF; i++) {
        pcm[i] = aligned_alloc(0x1000, BUFFRAMES * 4);
        if (!pcm[i]) {
            audoutExit();
            return 0;
        }
        memset(pcm[i], 0, BUFFRAMES * 4);
        abuf[i] = (AudioOutBuffer){.buffer = pcm[i], .buffer_size = BUFFRAMES * 4, .data_size = BUFFRAMES * 4};
    }
    audioRun = 1;
    if (R_FAILED(threadCreate(&audioThread, audio_main, NULL, NULL, 0x8000, 0x2B, -2))) {
        audioRun = 0;
        audoutExit();
        return 0;
    }
    threadStart(&audioThread);
    return 1;
}
static void audio_stop(void)
{
    if (!audioRun) return;
    audioRun = 0;
    threadWaitForExit(&audioThread);
    threadClose(&audioThread);
    audoutStopAudioOut();
    audoutExit();
}

void plat_sfx(int id)
{
    if (soundOK) snd_play(id);
}
void plat_audio(int music, int effects)
{
    snd_set(music, effects);
}
static int rumbleMs;
void plat_rumble(int ms)
{
    rumbleMs = ms;
}

/* ---------------- screen ---------------- */
static Framebuffer frame;
static uint32_t lastBorder = 1;
/* The game's 0x00RRGGBB picture into the RGBA8888 framebuffer (bytes R, G, B, A in memory). */
static void present(void)
{
    u32 stride;
    uint32_t *dst = framebufferBegin(&frame, &stride);
    stride /= 4;
    for (int y = 0; y < FBH; y++) {
        const uint32_t *s = fb[y];
        uint32_t *d = dst + y * stride + PIC_X;
        for (int x = 0; x < FBW; x++) {
            const uint32_t c = s[x];
            d[x] = 0xFF000000 | (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
        }
    }
    /* the bars at the sides in the colour of the picture's edges (the work area and the list) */
    const uint32_t l = fb[0][0], r = fb[0][FBW - 1];
    const uint32_t key = l ^ r * 31;
    static int drawn;
    if (key != lastBorder || drawn < 2) { /* each of the two buffers once after a change */
        drawn = key != lastBorder ? 0 : drawn + 1;
        lastBorder = key;
        const uint32_t cl = 0xFF000000 | (l & 0xFF) << 16 | (l & 0xFF00) | (l >> 16 & 0xFF);
        const uint32_t cr = 0xFF000000 | (r & 0xFF) << 16 | (r & 0xFF00) | (r >> 16 & 0xFF);
        for (int y = 0; y < SCR_H; y++) {
            uint32_t *d = dst + y * stride;
            for (int x = 0; x < PIC_X; x++)
                d[x] = cl;
            for (int x = PIC_X + FBW; x < SCR_W; x++)
                d[x] = cr;
        }
    }
    framebufferEnd(&frame);
}

/* ---------------- input ---------------- */
static uint32_t map_buttons(uint32_t b)
{
    uint32_t o = 0;
    if (b & WPAD_BUTTON_A) o |= BTN_A;
    if (b & WPAD_BUTTON_B) o |= BTN_B;
    if (b & WPAD_BUTTON_UP) o |= BTN_UP;
    if (b & WPAD_BUTTON_DOWN) o |= BTN_DOWN;
    if (b & WPAD_BUTTON_LEFT) o |= BTN_LEFT;
    if (b & WPAD_BUTTON_RIGHT) o |= BTN_RIGHT;
    if (b & WPAD_BUTTON_PLUS) o |= BTN_PLUS;
    if (b & WPAD_BUTTON_MINUS) o |= BTN_MINUS;
    if (b & WPAD_BUTTON_1) o |= BTN_1;
    if (b & WPAD_BUTTON_2) o |= BTN_2;
    if (b & WPAD_BUTTON_HOME) o |= BTN_HOME;
    return o;
}

static void input_init(void)
{
    INPUT_InitEx(0);
    INPUT_SetScreenSize(SCR_W, SCR_H);
    INPUT_SetTouchButton(0); /* touch is handled here: it drags */
    INPUT_SetCursorMode(0);  /* and so are the mouse and the sticks */
    /* USB keyboard: arrows, Enter = A, Backspace = B, X / H = hint, Y = hide, + / M = menu, - / C = clear, Esc = exit
     */
    INPUT_KeyboardMapClear();
    static const struct {
        uint8_t key;
        uint32_t b;
    } KEYS[] = {
        {0x52, WPAD_BUTTON_UP},    {0x51, WPAD_BUTTON_DOWN},  {0x50, WPAD_BUTTON_LEFT}, {0x4F, WPAD_BUTTON_RIGHT},
        {0x28, WPAD_BUTTON_A},     {0x58, WPAD_BUTTON_A},     {0x2C, WPAD_BUTTON_A},    {0x2A, WPAD_BUTTON_B},
        {0x4C, WPAD_BUTTON_B},     {0x1B, WPAD_BUTTON_1},     {0x0B, WPAD_BUTTON_1},    {0x1C, WPAD_BUTTON_2},
        {0x2E, WPAD_BUTTON_PLUS},  {0x57, WPAD_BUTTON_PLUS},  {0x10, WPAD_BUTTON_PLUS}, {0x2D, WPAD_BUTTON_MINUS},
        {0x56, WPAD_BUTTON_MINUS}, {0x06, WPAD_BUTTON_MINUS}, {0x29, WPAD_BUTTON_HOME}, {0x4A, WPAD_BUTTON_HOME},
    };
    for (unsigned i = 0; i < sizeof KEYS / sizeof *KEYS; i++)
        INPUT_KeyboardMapSet(KEYS[i].key, KEYS[i].b);
}

/* One frame of raw input, as libswitchinput reports it (the test harness makes these up instead). */
typedef struct {
    uint32_t buttons;    /* WPAD_BUTTON_* */
    int touch, tx, ty;   /* touch screen, 1280 x 720 */
    float sx, sy;        /* the strongest stick, -1..1, y up */
    int mdx, mdy, wheel; /* mouse */
    uint32_t mouse;
    int warp; /* harness only: put the cursor at (wx, wy) */
    float wx, wy;
} Raw;

static __attribute__((unused)) void read_raw(Raw *r)
{
    memset(r, 0, sizeof *r);
    INPUT_Update();
    r->buttons = INPUT_ButtonsHeld();
    r->touch = INPUT_Touch(&r->tx, &r->ty);
    for (int s = INPUT_STICK_LEFT; s <= INPUT_STICK_RIGHT; s++) {
        float x, y;
        if (INPUT_Stick(s, &x, &y, NULL) > 0 && x * x + y * y > r->sx * r->sx + r->sy * r->sy) {
            r->sx = x;
            r->sy = y;
        }
    }
    INPUT_MouseDelta(&r->mdx, &r->mdy, &r->wheel);
    r->mouse = INPUT_MouseButtonsHeld();
}

static float curX = SW / 2.f, curY = SH / 2.f;
static int haveCursor;
static uint32_t prevHeld;

static void build_input(const Raw *r, Input *in, float dt)
{
    uint32_t held = map_buttons(r->buttons);
    float sx = fabsf(r->sx) < .18f ? 0 : r->sx, sy = fabsf(r->sy) < .18f ? 0 : -r->sy;
    if (r->mouse & INPUT_MOUSE_LEFT) held |= BTN_A;
    if (r->mouse & INPUT_MOUSE_RIGHT) held |= BTN_B;
    if (r->mouse & INPUT_MOUSE_MIDDLE) held |= BTN_PLUS;
    /* the cursor goes where the screen is touched, and touching drags like A */
    if (r->touch) {
        curX = (r->tx - PIC_X + .5f) / GFX_K;
        curY = (r->ty + .5f) / GFX_K;
        haveCursor = 1;
        held |= BTN_A;
    }
    if (sx || sy || r->mdx || r->mdy) {
        haveCursor = 1;
        curX += sx * fabsf(sx) * 520 * dt + r->mdx / GFX_K;
        curY += sy * fabsf(sy) * 520 * dt + r->mdy / GFX_K;
    }
    if (r->warp) {
        curX = r->wx;
        curY = r->wy;
        haveCursor = 1;
    }
    curX = clampf(curX, 0, SW - 1);
    curY = clampf(curY, 0, SH - 1);
    in->held = held;
    in->down = held & ~prevHeld;
    in->up = prevHeld & ~held;
    in->wheel = r->wheel > 0 ? -1 : r->wheel < 0 ? 1 : 0;
    prevHeld = held;
    in->x = curX;
    in->y = curY;
    in->valid = haveCursor;
}

#ifdef AUTOTEST
/* The harness's input, made into what libswitchinput would report: A held with the cursor somewhere is a
 * touch there; the other buttons are the controller's. */
static void raw_from(const Input *w, Raw *r)
{
    memset(r, 0, sizeof *r);
    static const struct {
        uint32_t btn, wpad;
    } B[] = {
        {BTN_B, WPAD_BUTTON_B},         {BTN_UP, WPAD_BUTTON_UP},       {BTN_DOWN, WPAD_BUTTON_DOWN},
        {BTN_LEFT, WPAD_BUTTON_LEFT},   {BTN_RIGHT, WPAD_BUTTON_RIGHT}, {BTN_PLUS, WPAD_BUTTON_PLUS},
        {BTN_MINUS, WPAD_BUTTON_MINUS}, {BTN_1, WPAD_BUTTON_1},         {BTN_2, WPAD_BUTTON_2},
        {BTN_HOME, WPAD_BUTTON_HOME},
    };
    for (unsigned i = 0; i < sizeof B / sizeof *B; i++)
        if (w->held & B[i].btn) r->buttons |= B[i].wpad;
    if (w->held & BTN_A) {
        r->touch = 1;
        r->tx = (int)(w->x * GFX_K) + PIC_X;
        r->ty = (int)(w->y * GFX_K);
    } else {
        r->warp = 1;
        r->wx = w->x;
        r->wy = w->y;
    }
}
void autotest_platform_shot(const char *path)
{
    (void)path; /* the screen is the game's picture plus the side bars: autotest already saved the picture */
}
int autotest_platform_sound(char *detail, int len)
{
    long n = snd_frames_rendered();
    snprintf(detail, len, "audout mixer rendered %ld frames; pack: %d effects, music %s, %s now", n, snd_pack_effects(),
             snd_has_music() ? "found" : "missing", snd_music_playing() ? "streaming" : "not streaming");
    return soundOK && n > 0;
}
#endif

/* ---------------- main loop ---------------- */
int main(int argc, char **argv)
{
    mkdir("sdmc:/switch", 0777);
    mkdir(APPDIR, 0777);
    framebufferCreate(&frame, nwindowGetDefault(), SCR_W, SCR_H, PIXEL_FORMAT_RGBA_8888, 2);
    framebufferMakeLinear(&frame);
    input_init();
    struct stat st;
    snd_init(stat(APPDIR "/audio/sfx", &st) ? NULL : APPDIR "/audio", RATE);
    soundOK = audio_start();
#ifdef AUTOTEST
    autotest_init(APPDIR "/autotest");
    remove(SAVE_PATH); /* every run starts from a new game */
    autotest_log("INFO icon pack: %s; sound output %s", plat_icon_path() ? plat_icon_path() : "none",
                 soundOK ? "up" : "failed");
    (void)argc;
    (void)argv;
#else
    NXUPDATE_SetAppPath(argc > 0 ? argv[0] : NULL);
    NXUPDATE_Start("quatric", "LittleAlchemy2", APP_VERSION);
#endif

    gfx_init(font_ttf);
    game_init();

    Input in;
    memset(&in, 0, sizeof in);
    u64 last = armGetSystemTick();
    int popupShown = 0;
    while (appletMainLoop() && !game_quit()) {
        u64 now = armGetSystemTick();
        float dt = armTicksToNs(now - last) / 1e9f;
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
        (void)popupShown;
#else
        /* the update popup has the controls while it is up, and for the frame it closes on; it takes
         * HidNpadButton_A / _B bits */
        nxupdate_popup pop;
        uint32_t keys = (in.down & BTN_A ? HidNpadButton_A : 0) | (in.down & BTN_B ? HidNpadButton_B : 0);
        int ust = NXUPDATE_Popup(keys, &pop);
        if (ust == NXUPDATE_POPUP_EXIT) break;
        if (ust == NXUPDATE_POPUP_OPEN || popupShown) in.held = in.down = in.up = 0;
        popupShown = ust == NXUPDATE_POPUP_OPEN;
#endif
        game_update(&in, dt);
        game_draw();
#ifndef AUTOTEST
        if (popupShown) updatebox_draw(pop.title, pop.text, pop.detail, pop.hint, pop.progress);
#endif
        if (rumbleMs > 0) {
            for (int i = 0; i < INPUT_DeviceCount(); i++)
                INPUT_DeviceRumble(i, true);
            rumbleMs -= (int)(dt * 1000);
            if (rumbleMs <= 0)
                for (int i = 0; i < INPUT_DeviceCount(); i++)
                    INPUT_DeviceRumble(i, false);
        }
        present();
#ifdef AUTOTEST
        autotest_after_frame();
#endif
    }
#ifdef AUTOTEST
    autotest_finish();
#else
    NXUPDATE_Cancel();
    NXUPDATE_Wait(4000);
#endif
    audio_stop();
    snd_shutdown();
    INPUT_Shutdown();
    framebufferClose(&frame);
    return 0;
}
