/* Little Alchemy 2 for the DS - console layer. The game draws a 384 x 288 picture of its 640 x 480
 * layout. The touch screen shows all of it at two-thirds size (256 x 192) and is where you drag; the top
 * screen shows the part around the cursor at full size, so names stay readable. The D-pad moves the
 * cursor (or the menu's selection), A drags, L/R scroll the list. Effects are synthesized and played on
 * the DS's sound channels; saves and the icon pack live in /data/LittleAlchemy2/ on the card. */
#include <nds.h>
#include <fat.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "game.h"
#include "gfx.h"
#include "sound.h"
#include "font_ttf.h"
#include "logo_rgba.h"
#ifdef AUTOTEST
#include "autotest.h"
#endif

#define APPDIR "/data/LittleAlchemy2"
#define DS_W   256
#define DS_H   192

const unsigned char *plat_logo(void)
{
    return logo_rgba;
}
const char *plat_hint(void)
{
    return "drag to combine   A A copy   B remove   L/R scroll   START settings";
}
const char *plat_exit_label(void)
{
    return "Exit";
}

/* ---------------- saves and the icon pack ---------------- */
static int haveFat;
static const char *SAVE_PATH = APPDIR "/LittleAlchemy2.sav";
int plat_load(char *buf, int max)
{
    FILE *f = haveFat ? fopen(SAVE_PATH, "rb") : NULL;
    if (!f) return -1;
    int n = (int)fread(buf, 1, max, f);
    fclose(f);
    return n;
}
void plat_save(const char *buf, int len)
{
    FILE *f = haveFat ? fopen(SAVE_PATH, "wb") : NULL;
    if (!f) return;
    fwrite(buf, 1, len, f);
    fclose(f);
}
const char *plat_icon_path(void)
{
    struct stat st;
    return haveFat && !stat(APPDIR "/icons.bin", &st) ? APPDIR "/icons.bin" : NULL;
}

/* ---------------- sound: each effect made once, played on a free channel ---------------- */
#define FX_RATE 16384
static int16_t *fx[SFX_COUNT];
static int fxFrames[SFX_COUNT], fxOn = 1;
static long fxPlayed;

static void sound_start(void)
{
    soundEnable();
    for (int i = 0; i < SFX_COUNT; i++) {
        fx[i] = snd_synth(i, FX_RATE, &fxFrames[i]);
        if (fx[i]) DC_FlushRange(fx[i], fxFrames[i] * 2); /* the ARM7 reads it from main RAM */
    }
}
void plat_sfx(int id)
{
    if (!fxOn || id < 0 || id >= SFX_COUNT || !fx[id]) return;
    if (soundPlaySample(fx[id], SoundFormat_16Bit, fxFrames[id] * 2, FX_RATE, 110, 64, false, 0) >= 0) fxPlayed++;
}
void plat_audio(int music, int effects)
{
    (void)music;
    fxOn = effects;
}
void plat_rumble(int ms)
{
    (void)ms;
}

/* ---------------- screens ---------------- */
static u16 *vTop, *vBot;
/* the top screen's window onto the 384 x 288 picture (follows the cursor), in picture pixels */
static float viewX = (FBW - DS_W) / 2.f, viewY = (FBH - DS_H) / 2.f;

static inline u16 c15(uint32_t c)
{
    return 0x8000 | (c >> 19 & 0x1F) << 0 | (c >> 11 & 0x1F) << 5 | (c >> 3 & 0x1F) << 10;
}

static ITCM_CODE void draw_top(void)
{
    int vx = (int)viewX, vy = (int)viewY;
    for (int y = 0; y < DS_H; y++) {
        const uint32_t *s = &fb[vy + y][vx];
        u32 *d = (u32 *)(vTop + y * 256); /* 32-bit stores: VRAM takes no byte writes */
        for (int x = 0; x < DS_W; x += 2)
            d[x >> 1] = c15(s[x]) | (u32)c15(s[x + 1]) << 16;
    }
}
/* The whole picture at two-thirds size: every 3 x 3 block becomes 2 x 2, each output pixel the
 * average of the 2 x 2 source pixels nearest to it. In ITCM, reading each block once. */
#define RB(c) ((c) & 0xFF00FF)
#define GG(c) ((c) & 0xFF00)
static inline u16 avg15(uint32_t rb, uint32_t g)
{ /* sums of four */
    /* red in the low five bits, blue in the high */
    return 0x8000 | (rb >> 21 & 0x1F) | (g >> 8 & 0x3E0) | (rb << 5 & 0x7C00);
}
static ITCM_CODE void draw_bottom_px(void)
{
    for (int by = 0; by < FBH / 3; by++) {
        const uint32_t *r0 = fb[by * 3], *r1 = fb[by * 3 + 1], *r2 = fb[by * 3 + 2];
        u32 *d0 = (u32 *)(vBot + by * 2 * 256), *d1 = (u32 *)(vBot + (by * 2 + 1) * 256);
        for (int bx = 0; bx < FBW / 3; bx++, r0 += 3, r1 += 3, r2 += 3) {
            const uint32_t a = r0[0], b = r0[1], c = r0[2], d = r1[0], e = r1[1], f = r1[2], g = r2[0], h = r2[1],
                           i = r2[2];
            const uint32_t be = RB(b) + RB(e), bg = GG(b) + GG(e), eh = RB(e) + RB(h), eg = GG(e) + GG(h);
            d0[bx] = avg15(RB(a) + RB(d) + be, GG(a) + GG(d) + bg) | (u32)avg15(RB(c) + RB(f) + be, GG(c) + GG(f) + bg)
                                                                         << 16;
            d1[bx] = avg15(RB(d) + RB(g) + eh, GG(d) + GG(g) + eg) | (u32)avg15(RB(f) + RB(i) + eh, GG(f) + GG(i) + eg)
                                                                         << 16;
        }
    }
}
static void draw_bottom(void)
{
    draw_bottom_px();
    /* a faint frame around what the top screen shows */
    int x0 = (int)viewX * 2 / 3, y0 = (int)viewY * 2 / 3, x1 = x0 + DS_W * 2 / 3 - 1, y1 = y0 + DS_H * 2 / 3 - 1;
    for (int x = x0; x <= x1; x++) {
        vBot[y0 * 256 + x] = (vBot[y0 * 256 + x] >> 1 & 0x3DEF) + 0xAA2F;
        vBot[y1 * 256 + x] = (vBot[y1 * 256 + x] >> 1 & 0x3DEF) + 0xAA2F;
    }
    for (int y = y0 + 1; y < y1; y++) {
        vBot[y * 256 + x0] = (vBot[y * 256 + x0] >> 1 & 0x3DEF) + 0xAA2F;
        vBot[y * 256 + x1] = (vBot[y * 256 + x1] >> 1 & 0x3DEF) + 0xAA2F;
    }
}
static void follow(float cx, float cy, int snap)
{
    /* layout units to picture pixels */
    float tx = clampf(cx * GFX_K - DS_W / 2.f, 0, FBW - DS_W), ty = clampf(cy * GFX_K - DS_H / 2.f, 0, FBH - DS_H);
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
    u32 keys;          /* keysHeld */
    int touch, tx, ty; /* touch screen pixels */
    int warp;          /* harness only: put the cursor at (wx, wy) */
    float wx, wy;
} Raw;

static __attribute__((unused)) void read_raw(Raw *r)
{
    memset(r, 0, sizeof *r);
    r->keys = keysHeld();
    if (r->keys & KEY_TOUCH) {
        touchPosition tp;
        touchRead(&tp);
        r->touch = 1;
        r->tx = tp.px;
        r->ty = tp.py;
    }
}

static float curX = SW / 2.f, curY = SH / 2.f, padT;
static uint32_t prevHeld;
static int touchedLast;

static void build_input(const Raw *r, Input *in, float dt)
{
    u32 k = r->keys;
    uint32_t held = 0;
    if (k & KEY_A) held |= BTN_A;
    if (k & KEY_B) held |= BTN_B;
    if (k & KEY_START) held |= BTN_PLUS;
    if (k & KEY_SELECT) held |= BTN_MINUS;
    if (k & KEY_Y) held |= BTN_1;
    if (k & KEY_X) held |= BTN_2;
    if (k & KEY_L) held |= BTN_UP; /* the list scrolls with the shoulder buttons */
    if (k & KEY_R) held |= BTN_DOWN;
    GameState st;
    game_state(&st);
    const u32 pad = k & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
    if (st.menu || st.popup) {
        /* the D-pad picks in the menu */
        if (k & KEY_UP) held |= BTN_UP;
        if (k & KEY_DOWN) held |= BTN_DOWN;
        if (k & KEY_LEFT) held |= BTN_LEFT;
        if (k & KEY_RIGHT) held |= BTN_RIGHT;
        padT = 0;
    } else if (pad) {
        /* and otherwise moves the cursor, faster the longer it is held */
        padT += dt;
        float sp = (180 + fminf(padT, 1.f) * 420) * dt;
        if (k & KEY_LEFT) curX -= sp;
        if (k & KEY_RIGHT) curX += sp;
        if (k & KEY_UP) curY -= sp;
        if (k & KEY_DOWN) curY += sp;
    } else
        padT = 0;
    if (r->touch) {
        curX = (r->tx + .5f) * SW / DS_W;
        curY = (r->ty + .5f) * SH / DS_H;
        held |= BTN_A; /* touching drags */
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
    follow(curX, curY, r->touch && !touchedLast);
    touchedLast = r->touch;
}

#ifdef AUTOTEST
/* The harness's input as the DS would report it: A held is a touch at the cursor, the rest keys. */
static void raw_from(const Input *w, Raw *r)
{
    memset(r, 0, sizeof *r);
    static const struct {
        uint32_t btn;
        u32 key;
    } B[] = {
        {BTN_B, KEY_B}, {BTN_PLUS, KEY_START}, {BTN_MINUS, KEY_SELECT}, {BTN_1, KEY_Y},
        {BTN_2, KEY_X}, {BTN_UP, KEY_L},       {BTN_DOWN, KEY_R},
    };
    for (unsigned i = 0; i < sizeof B / sizeof *B; i++)
        if (w->held & B[i].btn) r->keys |= B[i].key;
    if (w->held & BTN_A) {
        r->keys |= KEY_TOUCH;
        r->touch = 1;
        r->tx = (int)(w->x * DS_W / SW);
        r->ty = (int)(w->y * DS_H / SH);
    }
    r->warp = !(w->held & BTN_A);
    r->wx = w->x;
    r->wy = w->y;
}
static void ppm_screen(const char *path, const u16 *src)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", DS_W, DS_H);
    static unsigned char row[DS_W * 3];
    for (int y = 0; y < DS_H; y++) {
        for (int x = 0; x < DS_W; x++) {
            u16 c = src[y * 256 + x];
            row[x * 3] = (c & 31) << 3;
            row[x * 3 + 1] = (c >> 5 & 31) << 3;
            row[x * 3 + 2] = (c >> 10 & 31) << 3;
        }
        fwrite(row, 1, sizeof row, f);
    }
    fclose(f);
}
void autotest_platform_shot(const char *path)
{
    char p[256];
    snprintf(p, sizeof p, "%s_top.ppm", path);
    ppm_screen(p, vTop);
    snprintf(p, sizeof p, "%s_bottom.ppm", path);
    ppm_screen(p, vBot);
}
int autotest_platform_sound(char *detail, int len)
{
    int n = 0;
    for (int i = 0; i < SFX_COUNT; i++)
        n += fx[i] != NULL;
    snprintf(detail, len, "%d effects synthesized (all but the pack-only pop), %ld played on the sound channels", n,
             fxPlayed);
    return n == SFX_COUNT - 1 && fxPlayed > 0;
}
#endif

#ifdef GAME_PROF
/* time spent in each section of game_draw, summed over 60 frames */
static u32 profT[10], profLast;
void game_prof(int n)
{
    u32 now = cpuGetTiming();
    if (n) profT[n] += now - profLast;
    profLast = now;
}
static void prof_report(void)
{
    char b[200];
    int o = snprintf(b, sizeof b, "INFO draw ms per frame by section:");
    for (int i = 1; i < 10; i++) {
        o += snprintf(b + o, sizeof b - o, " %d:%d", i, (int)(timerTicks2usec(profT[i]) / 60000));
        profT[i] = 0;
    }
    autotest_log("%s", b);
}
#endif

/* ---------------- main loop ---------------- */
int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    defaultExceptionHandler();
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetPrimaryBanks(VRAM_A_MAIN_BG, VRAM_B_LCD, VRAM_C_SUB_BG, VRAM_D_LCD);
    vTop = bgGetGfxPtr(bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
    vBot = bgGetGfxPtr(bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
    lcdMainOnTop();
    memset(vTop, 0, 256 * DS_H * 2);
    memset(vBot, 0, 256 * DS_H * 2);

    haveFat = fatInitDefault();
    if (haveFat) {
        mkdir("/data", 0777);
        mkdir(APPDIR, 0777);
    }
    sound_start();
#ifdef AUTOTEST
    autotest_init(APPDIR "/autotest");
    remove(SAVE_PATH); /* every run starts from a new game */
    autotest_log("INFO card %s, icon pack: %s", haveFat ? "mounted" : "missing",
                 plat_icon_path() ? plat_icon_path() : "none");
#endif

    gfx_init(font_ttf);
    game_init();
#ifdef AUTOTEST
    {
        struct mallinfo mi = mallinfo();
        /* in DS mode main RAM ends at 0x02400000 (the last 16 KB or so belong to the system) */
        char *top = sbrk(0);
        autotest_log("INFO memory: heap in use %d KB, heap top at %p, about %d KB of main RAM above it",
                     mi.uordblks / 1024, top, (int)((char *)0x02400000 - top) / 1024);
    }
#endif

    Input in;
    memset(&in, 0, sizeof in);
    cpuStartTiming(0);
    u32 last = cpuGetTiming();
    while (pmMainLoop() && !game_quit()) {
        scanKeys();
        u32 now = cpuGetTiming();
        float dt = (now - last) / (float)BUS_CLOCK;
        last = now;
        if (dt > .1f) dt = .1f;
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
        /* the DS has no HOME button: the harness's HOME ends the game the way the menu's Exit does */
        if (want.down & BTN_HOME) in.down |= BTN_HOME, in.held |= BTN_HOME;
        u32 t0 = cpuGetTiming();
#endif
        game_update(&in, dt);
        game_draw();
#ifdef AUTOTEST
        u32 t1 = cpuGetTiming();
#endif
        swiWaitForVBlank();
        draw_top();
        draw_bottom();
#ifdef AUTOTEST
        {
            static int frames;
            static u32 tGame, tScreens, tStart;
            u32 t2 = cpuGetTiming();
            if (!tStart) tStart = t0;
            tGame += t1 - t0;
            tScreens += t2 - t1;
            if (++frames % 60 == 0) {
                autotest_log("INFO frames %d: game %d ms, screens %d ms per frame, %d.%d fps", frames,
                             (int)(timerTicks2msec(tGame) / 60), (int)(timerTicks2msec(tScreens) / 60),
                             (int)(600000 / timerTicks2msec(t2 - tStart)) / 10,
                             (int)(600000 / timerTicks2msec(t2 - tStart)) % 10);
                tGame = tScreens = 0;
                tStart = t2;
#ifdef GAME_PROF
                prof_report();
#endif
            }
        }
        autotest_after_frame();
#endif
    }
#ifdef AUTOTEST
    autotest_finish();
    /* melonDS keeps the card image's latest writes in a cache; this pushes the results out of it */
    FILE *pad = fopen(APPDIR "/autotest/flush.bin", "wb");
    if (pad) {
        static char z[4096];
        for (int i = 0; i < 128; i++)
            fwrite(z, 1, sizeof z, pad);
        fclose(pad);
    }
#endif
    snd_shutdown();
    return 0;
}
