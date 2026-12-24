/* Little Alchemy 2 for Wii U (Aroma, .wuhb) - console layer, built like GodModeU: the game's 640 x 480
 * picture on the TV (x1.5) and the GamePad (1:1) through screen.c, every controller through libwiiuinput
 * (GamePad with its touch screen, Wii Remote pointer, Nunchuk, Classic, Pro Controller, GameCube adapter,
 * USB pads, keyboard and mouse), sound through AX, saves on the SD card and updates via libwiiuupdate. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <coreinit/foreground.h>
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <proc_ui/procui.h>
#include <sysapp/launch.h>
#include <whb/proc.h>
#include <input_wiiu.h>
#include <wiiuupdate.h>
#include "screen.h"
#include "audio_ax.h"
#include "game.h"
#include "gfx.h"
#include "sound.h"
#include "updatebox.h"
#include "font_ttf.h"
#include "logo_rgba.h"
#ifdef AUTOTEST
#include "autotest.h"
#endif

#define APPDIR "fs:/vol/external01/wiiu/apps/LittleAlchemy2"

/* GamePad touch and the Wii Remote pointer come in libwiiuinput's 1280 x 720 screen space: the TV's pixels,
 * and the GamePad's 854 x 480 screen stretched over it. */
#define TV_K   1.5f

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

/* ---------------- saves ---------------- */
static const char *SAVE_PATHS[] = {APPDIR "/LittleAlchemy2.sav", "fs:/vol/external01/LittleAlchemy2.sav"};
int plat_load(char *buf, int max)
{
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "rb");
        if (!f) continue;
        int n = (int)fread(buf, 1, max, f);
        fclose(f);
        return n;
    }
    return -1;
}
void plat_save(const char *buf, int len)
{
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(SAVE_PATHS[i], "wb");
        if (!f) continue;
        fwrite(buf, 1, len, f);
        fclose(f);
        return;
    }
}
/* the packs travel inside the .wuhb; copies in the app's folder on the SD card work too */
static const char *find(const char *a, const char *b)
{
    struct stat st;
    return !stat(a, &st) ? a : !stat(b, &st) ? b : NULL;
}
const char *plat_icon_path(void)
{
    return find("fs:/vol/content/icons.bin", APPDIR "/icons.bin");
}

/* ---------------- sound, rumble ---------------- */
static int soundOK;
void plat_sfx(int id)
{
    if (soundOK) snd_play(id);
}
void plat_audio(int music, int effects)
{
    snd_set(music, effects);
}
static OSTime rumbleUntil;
static int rumbleDev = -1;
void plat_rumble(int ms)
{
    if (INPUT_DeviceCount() <= 0) return;
    rumbleDev = 0;
    INPUT_DeviceRumble(0, true);
    rumbleUntil = OSGetSystemTime() + OSMillisecondsToTicks(ms);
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
    if (b & INPUT_BUTTON_Z) o |= BTN_A;
    if (b & INPUT_BUTTON_C) o |= BTN_B;
    return o;
}

static void input_init(void)
{
    INPUT_InitEx(0);
    INPUT_SetScreenSize(1280, 720);
    INPUT_SetTouchButton(0); /* touch is handled here: it drags */
    /* GameCube (adapter): Start / R = menu, X / L = clear, Z = 1, Y = 2 */
    INPUT_GameCubeMapClear();
    INPUT_GameCubeMapSet(0x0100, WPAD_BUTTON_A); /* PAD_BUTTON_A */
    INPUT_GameCubeMapSet(0x0200, WPAD_BUTTON_B); /* PAD_BUTTON_B */
    INPUT_GameCubeMapSet(0x0008, WPAD_BUTTON_UP);
    INPUT_GameCubeMapSet(0x0004, WPAD_BUTTON_DOWN);
    INPUT_GameCubeMapSet(0x0001, WPAD_BUTTON_LEFT);
    INPUT_GameCubeMapSet(0x0002, WPAD_BUTTON_RIGHT);
    INPUT_GameCubeMapSet(0x1000 | 0x0020, WPAD_BUTTON_PLUS);  /* Start | R */
    INPUT_GameCubeMapSet(0x0400 | 0x0040, WPAD_BUTTON_MINUS); /* X | L */
    INPUT_GameCubeMapSet(0x0010, WPAD_BUTTON_1);              /* Z */
    INPUT_GameCubeMapSet(0x0800, WPAD_BUTTON_2);              /* Y */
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

/* One frame of raw input, as libwiiuinput reports it (the test harness makes these up instead). */
typedef struct {
    uint32_t buttons;  /* WPAD_BUTTON_* */
    int touch, tx, ty; /* GamePad touch, 1280 x 720 space */
    int ir;            /* Wii Remote pointer, TV pixels */
    float px, py;
    float sx, sy;        /* the strongest stick, -1..1, y up */
    int mdx, mdy, wheel; /* mouse */
    uint8_t mouse;
    int warp; /* harness only: put the cursor at (wx, wy) */
    float wx, wy;
} Raw;

static __attribute__((unused)) void read_raw(Raw *r)
{
    memset(r, 0, sizeof *r);
    INPUT_Update();
    r->buttons = INPUT_ButtonsHeld();
    r->touch = INPUT_Touch(&r->tx, &r->ty);
    r->ir = INPUT_Pointer(&r->px, &r->py);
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
static int haveCursor, touching;
static uint32_t prevHeld;

static void touch_to_layout(int tx, int ty, float *x, float *y)
{
    *x = tx * (854.f / 1280.f) - SCREEN_DRC_X0;
    *y = ty * (480.f / 720.f);
}

static void build_input(const Raw *r, Input *in, float dt)
{
    uint32_t held = map_buttons(r->buttons);
    float sx = fabsf(r->sx) < .18f ? 0 : r->sx, sy = fabsf(r->sy) < .18f ? 0 : -r->sy;
    if (r->mouse & INPUT_MOUSE_LEFT) held |= BTN_A;
    if (r->mouse & INPUT_MOUSE_RIGHT) held |= BTN_B;
    if (r->mouse & INPUT_MOUSE_MIDDLE) held |= BTN_PLUS;
    /* the GamePad's touch screen: the cursor goes where it is touched, and touching drags like A */
    if (r->touch) {
        touch_to_layout(r->tx, r->ty, &curX, &curY);
        haveCursor = 1;
        touching = 1;
        held |= BTN_A;
    } else
        touching = 0;
    if (r->ir) {
        float x = (r->px - SCREEN_TV_X0) / TV_K, y = r->py / TV_K;
        if (!touching && (fabsf(x - curX) + fabsf(y - curY) > 1 || !haveCursor)) {
            curX = x;
            curY = y;
            haveCursor = 1;
        }
    }
    if (sx || sy || r->mdx || r->mdy) {
        haveCursor = 1;
        curX += sx * fabsf(sx) * 520 * dt + r->mdx;
        curY += sy * fabsf(sy) * 520 * dt + r->mdy;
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
/* The harness's input, made into what libwiiuinput would report: A held with the cursor somewhere is a
 * GamePad touch there; the other buttons are the GamePad's. */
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
        r->tx = (int)lroundf((w->x + SCREEN_DRC_X0) * (1280.f / 854.f));
        r->ty = (int)lroundf(w->y * (720.f / 480.f));
    } else {
        r->warp = 1;
        r->wx = w->x;
        r->wy = w->y;
    }
}
static int shots;
void autotest_platform_shot(const char *path)
{
    /* what the TV and the GamePad show, from the staging surfaces */
    for (int d = 0; d < 2; d++) {
        int w, h, pitch;
        const uint32_t *px = screen_stage(d, &w, &h, &pitch);
        if (!px) continue;
        char p[256];
        snprintf(p, sizeof p, "%s_%s.ppm", path, d ? "gamepad" : "tv");
        FILE *f = fopen(p, "wb");
        if (!f) continue;
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        static unsigned char row[1280 * 3];
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                uint32_t c = px[y * pitch + x];
                row[x * 3] = c >> 24;
                row[x * 3 + 1] = c >> 16;
                row[x * 3 + 2] = c >> 8;
            }
            fwrite(row, 1, w * 3, f);
        }
        fclose(f);
    }
    shots++;
}
int autotest_platform_sound(char *detail, int len)
{
    long n = snd_frames_rendered();
    snprintf(detail, len, "AX mixer rendered %ld frames; pack: %d effects, music %s, %s now", n, snd_pack_effects(),
             snd_has_music() ? "found" : "missing", snd_music_playing() ? "streaming" : "not streaming");
    return soundOK && n > 0;
}
#endif

/* ---------------- update popup ---------------- */
/* the popup takes VPAD_BUTTON_* bits: A and B are all it needs */
static __attribute__((unused)) uint32_t vpad_bits(uint32_t wpad_down)
{
    return (wpad_down & WPAD_BUTTON_A ? 0x8000 : 0) | (wpad_down & WPAD_BUTTON_B ? 0x4000 : 0);
}

/* The same title IDs WHBProcInit treats as the Homebrew Launcher. */
static int launched_from_hbl(void)
{
    uint64_t id = OSGetTitleID();
    return id == 0x0005000013374842ULL || id == 0x000500101004A000ULL || id == 0x000500101004A100ULL ||
           id == 0x000500101004A200ULL;
}

/* ---------------- main loop ---------------- */
int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    /* HOME leaves the game, as on the Wii; this must come before ProcUI starts */
    OSEnableHomeButtonMenu(FALSE);
    WHBProcInit();
    /* before the drawing setup: a Pro Controller that reconnects before it is allowed stays unsupported */
    input_init();
    screen_init();
    mkdir("fs:/vol/external01/wiiu", 0777);
    mkdir("fs:/vol/external01/wiiu/apps", 0777);
    mkdir(APPDIR, 0777);
    const char *sfx = find("fs:/vol/content/audio/sfx", APPDIR "/audio/sfx");
    snd_init(!sfx                                   ? NULL
             : !strncmp(sfx, "fs:/vol/content", 15) ? "fs:/vol/content/audio"
                                                    : APPDIR "/audio",
             audio_ax_rate());
    soundOK = audio_ax_start();
#ifdef AUTOTEST
    autotest_init(APPDIR "/autotest");
    for (int i = 0; i < 2; i++)
        remove(SAVE_PATHS[i]); /* every run starts from a new game */
    autotest_log("INFO icon pack: %s; audio pack: %s", plat_icon_path() ? plat_icon_path() : "none",
                 sfx ? sfx : "none");
#else
    WIIUUPDATE_Start("quatric", "LittleAlchemy2", APP_VERSION);
#endif

    gfx_init(font_ttf);
    game_init();

    Input in;
    memset(&in, 0, sizeof in);
    OSTime last = OSGetSystemTime();
    int popupShown = 0;
    while (WHBProcIsRunning() && !game_quit()) {
        OSTime now = OSGetSystemTime();
        float dt = (float)OSTicksToMicroseconds(now - last) / 1e6f;
        last = now;
        if (dt > .05f) dt = .05f;
        if (dt < .001f) dt = .001f;
        if (rumbleUntil && now > rumbleUntil) {
            INPUT_DeviceRumble(rumbleDev, false);
            rumbleUntil = 0;
        }

        Raw raw;
#ifdef AUTOTEST
        Input want;
        INPUT_Update();
        autotest_want(&want);
        raw_from(&want, &raw);
        dt = 1 / 60.f;
#else
        read_raw(&raw);
#endif
        build_input(&raw, &in, dt);
#ifdef AUTOTEST
        autotest_got(&in);
#else
        /* the update popup has the controls while it is up, and for the frame it closes on */
        wiiuupdate_popup pop;
        int ust = WIIUUPDATE_Popup(vpad_bits(INPUT_ButtonsDown()), &pop);
        if (ust == WIIUUPDATE_POPUP_EXIT) break;
        if (ust == WIIUUPDATE_POPUP_OPEN || popupShown) {
            in.held = in.down = in.up = 0;
            in.wheel = 0;
        }
        popupShown = ust == WIIUUPDATE_POPUP_OPEN;
#endif
        game_update(&in, dt);
        game_draw();
#ifndef AUTOTEST
        if (popupShown) updatebox_draw(pop.title, pop.text, pop.detail, pop.hint, pop.progress);
#endif
        screen_frame(&fb[0][0]);
        screen_vsync();
#ifdef AUTOTEST
        autotest_after_frame();
#endif
    }
    int quitRequested = !WHBProcIsRunning();
#ifdef AUTOTEST
    autotest_finish();
#else
    /* stop the update check's network thread before anything it uses goes away */
    WIIUUPDATE_Cancel();
    WIIUUPDATE_Wait(4000);
#endif
    (void)popupShown;
    audio_ax_stop();
    snd_shutdown();
    INPUT_Shutdown();

    /* Outside the Homebrew Launcher a title may only leave through the Wii U Menu, with ProcUI running. */
    if (!quitRequested && !launched_from_hbl()) {
        SYSLaunchMenu();
        while (WHBProcIsRunning()) {
        }
    }
    /* only after the foreground is handed back: shutting the screens down first left the Wii U Menu black */
    screen_shutdown();
    WHBProcShutdown();
    return 0;
}
