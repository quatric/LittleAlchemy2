/* Desktop test harness: runs the game with scripted input and writes PPM screenshots.
 * usage: host <outdir> [all|unlock|icons]
 *   all:    start with every element discovered
 *   unlock: start one discovery short of the first progress unlock, then make Steam */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../source/game.h"
#include "../../source/gfx.h"
#include "../../source/icons.h"
#include "../../source/elements.h"
#include "../../source/autotest.h"

static const char *outdir;
static int allMode, unlockMode, autoMode;
static char saved[65536];
static int savedLen = -1;
static unsigned char *ttf;

int plat_load(char *buf, int max)
{
    int n = 0;
    if (allMode)
        for (int e = 0; e < NEL; e++)
            n += snprintf(buf + n, max - n, "%s\n", ELEMS[e].name);
    if (unlockMode) {
        /* NSTART + picked = first progress threshold - 1, leaving out Steam and every unlockable element */
        int need = 0, picked = 0;
        for (int u = 0; u < NUNLOCK; u++)
            if (UNLOCKS[u].progress && (!need || UNLOCKS[u].progress < need)) need = UNLOCKS[u].progress;
        for (int e = 0; e < NEL && picked < need - 1 - NSTART; e++) {
            int skip = !strcmp(ELEMS[e].name, "Steam");
            for (int k = 0; k < NSTART; k++)
                skip |= STARTERS[k] == e;
            for (int u = 0; u < NUNLOCK; u++)
                skip |= UNLOCKS[u].el == e;
            for (int u = 0; u < NUNLOCK; u++)
                for (int k = 0; k < UNLOCKS[u].count; k++)
                    skip |= UNLOCK_ELS[UNLOCKS[u].first + k] == e;
            if (skip) continue;
            n += snprintf(buf + n, max - n, "%s\n", ELEMS[e].name);
            picked++;
        }
    }
    if (autoMode && savedLen >= 0) {
        n = savedLen < max ? savedLen : max;
        memcpy(buf, saved, n);
        return n;
    }
    return n ? n : -1;
}
void plat_save(const char *buf, int len)
{
    if (!autoMode || len > (int)sizeof saved) return;
    memcpy(saved, buf, len);
    savedLen = len;
}
void autotest_platform_shot(const char *path)
{
    (void)path;
}
int autotest_platform_sound(char *detail, int len)
{
    snprintf(detail, len, "the desktop harness has no sound");
    return -1;
}
const unsigned char *plat_logo(void)
{
    static unsigned char *logo;
    if (!logo) {
        FILE *f = fopen("data/logo.rgba", "rb");
        if (!f) return NULL;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        logo = malloc(n);
        if (fread(logo, 1, n, f) != (size_t)n) {
            free(logo);
            logo = NULL;
        }
        fclose(f);
    }
    return logo;
}
/* LA2_ICONS overrides the pack; set it to "" to see the drawn icons */
const char *plat_icon_path(void)
{
    const char *p = getenv("LA2_ICONS");
    return p ? (*p ? p : NULL) : "apps/LittleAlchemy2/icons.bin";
}
void plat_sfx(int id)
{
    (void)id;
}
void plat_audio(int music, int sfx)
{
    (void)music;
    (void)sfx;
}
void plat_rumble(int ms)
{
    (void)ms;
}
const char *plat_hint(void)
{
    return "A drag    A A copy    B remove    + settings";
}
const char *plat_exit_label(void)
{
    return "Exit to Homebrew Channel";
}

static void shot(const char *name)
{
    char p[512];
    snprintf(p, sizeof p, "%s/%s.ppm", outdir, name);
    FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n%d %d\n255\n", FBW, FBH);
    for (int y = 0; y < FBH; y++)
        for (int x = 0; x < FBW; x++) {
            uint32_t c = fb[y][x];
            unsigned char px[3] = {CR(c), CG(c), CB(c)};
            fwrite(px, 1, 3, f);
        }
    fclose(f);
}

static Input in;
static void step(int n)
{
    for (int i = 0; i < n; i++) {
        game_update(&in, 1 / 60.f);
        in.down = in.up = 0;
    }
    game_draw();
}
static void moveto(float x, float y, int frames)
{
    float x0 = in.x, y0 = in.y;
    for (int i = 1; i <= frames; i++) {
        in.x = x0 + (x - x0) * i / frames;
        in.y = y0 + (y - y0) * i / frames;
        step(1);
    }
}
static void press(uint32_t b)
{
    in.held |= b;
    in.down |= b;
    step(1);
}
static void release(uint32_t b)
{
    in.held &= ~b;
    in.up |= b;
    step(1);
}
static void dragto(float x0, float y0, float x1, float y1)
{
    moveto(x0, y0, 8);
    press(BTN_A);
    moveto(x1, y1, 20);
    release(BTN_A);
}

/* Console artwork: square icons and the Wii U splash screens, in the game's colours with its logo
 * (large) or its water and fire icons (too small for the logo). Written as PPM. */
static void write_ppm(const char *path, const uint32_t *px, int w, int h)
{
    FILE *o = fopen(path, "wb");
    if (!o) return;
    fprintf(o, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        unsigned char c[3] = {CR(px[i]), CG(px[i]), CB(px[i])};
        fwrite(c, 1, 3, o);
    }
    fclose(o);
}
static int find_el(const char *name)
{
    for (int e = 0; e < NEL; e++)
        if (!strcmp(ELEMS[e].name, name)) return e;
    return 0;
}
static void art(const char *dir, const char *name, int w, int h)
{
    uint32_t *buf = malloc(w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            buf[y * w + x] = mix(0x380028, 0x260026, (float)y / h);
    const unsigned char *lg = plat_logo();
    Sprite logo = {lg[0] << 8 | lg[1], lg[2] << 8 | lg[3], NULL};
    logo.px = malloc(logo.w * logo.h * 4);
    for (int i = 0; i < logo.w * logo.h; i++) {
        const unsigned char *p = lg + 4 + i * 4;
        logo.px[i] = (uint32_t)p[3] << 24 | RGB(p[0], p[1], p[2]);
    }
    const Sprite *water = icon_get(find_el("Water"), 1);
    Sprite wcopy = {water->w, water->h, malloc(water->w * water->h * 4)};
    memcpy(wcopy.px, water->px, water->w * water->h * 4);
    const Sprite *fire = icon_get(find_el("Fire"), 1);
    gfx_target(buf, w, h);
    float cx = w / 2.f, cy = h / 2.f, m = w < h ? w : h;
    if (w != h) { /* splash: the discovery card's rays behind the logo */
        for (int i = 0; i < 18; i++) {
            float a0 = .3f + i * 3.1416f / 9, a1 = a0 + 3.1416f / 18, r = w * 1.2f;
            float tri[6] = {cx, cy, cx + cosf(a0) * r, cy + sinf(a0) * r, cx + cosf(a1) * r, cy + sinf(a1) * r};
            poly_fill(tri, 3, 0x1C001C, 120);
        }
        for (int r = (int)(m * .5f); r > 10; r -= (int)(m / 48))
            disc(cx, cy, r, 0x5A1E50, 9);
        blit_scaled(&logo, cx, cy, w * .42f, 255);
    } else if (m >= 128) {
        blit_scaled(&wcopy, cx - m * .2f, m * .3f, m * .34f, 255);
        blit_scaled(fire, cx + m * .2f, m * .3f, m * .34f, 255);
        blit_scaled(&logo, cx, m * .71f, m * .86f, 255);
    } else {
        blit_scaled(&wcopy, cx - m * .19f, cy - m * .1f, m * .6f, 255);
        blit_scaled(fire, cx + m * .19f, cy + m * .1f, m * .6f, 255);
    }
    gfx_screen();
    char p[512];
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    write_ppm(p, buf, w, h);
    free(buf);
    free(logo.px);
    free(wcopy.px);
}

static void icon_sheets(void)
{
    for (int page = 0; page * 48 < NEL; page++) {
        for (int y = 0; y < FBH; y++)
            for (int x = 0; x < FBW; x++)
                fb[y][x] = 0xF4EFE6;
        for (int i = 0; i < 48 && page * 48 + i < NEL; i++) {
            int el = page * 48 + i, cx = 40 + (i % 8) * 80, cy = 10 + (i / 8) * 78;
            const Sprite *s = icon_get(el, 0);
            blit(s, cx - s->w / 2, cy, 255);
            text(fSmall, cx, cy + 54, ELEMS[el].name, 0x3E342B, 255, AL_CENTER);
        }
        char n[32];
        snprintf(n, sizeof n, "icons%d", page);
        shot(n);
    }
}

int main(int argc, char **argv)
{
    outdir = argc > 1 ? argv[1] : ".";
    allMode = argc > 2 && !strcmp(argv[2], "all");
    unlockMode = argc > 2 && !strcmp(argv[2], "unlock");
    FILE *f = fopen("data/font.ttf", "rb");
    if (!f) {
        fprintf(stderr, "run from project root\n");
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    ttf = malloc(n);
    fread(ttf, 1, n, f);
    fclose(f);
    gfx_init(ttf);
    if (argc > 2 && !strcmp(argv[2], "icons")) {
        icon_sheets();
        return 0;
    }
    if (argc > 2 && !strcmp(argv[2], "art")) {
        art(outdir, "icon128", 128, 128);
        art(outdir, "icon256", 256, 256);
        art(outdir, "icon48", 48, 48);
        art(outdir, "icon32", 32, 32);
        art(outdir, "tv-splash", 1280, 720);
        art(outdir, "drc-splash", 854, 480);
        return 0;
    }
    if (argc > 2 && !strcmp(argv[2], "banner")) {
        /* 128x48 Homebrew Channel icon in the top-left corner of the screen buffer */
        for (int y = 0; y < 48; y++)
            for (int x = 0; x < 128; x++)
                fb[y][x] = mix(0x380028, 0x260026, y / 48.f);
        static const char *pick[2] = {"Water", "Fire"};
        for (int k = 0; k < 2; k++)
            for (int e = 0; e < NEL; e++)
                if (!strcmp(ELEMS[e].name, pick[k])) blit_scaled(icon_get(e, 0), 15 + k * 14, 16 + k * 16, 30, 255);
        text(fSmall, 84, 15, "Little Alchemy 2", 0xD79F47, 255, AL_CENTER);
        FILE *o = fopen(argv[1], "wb");
        fprintf(o, "P6\n128 48\n255\n");
        for (int y = 0; y < 48; y++)
            for (int x = 0; x < 128; x++) {
                unsigned char px[3] = {CR(fb[y][x]), CG(fb[y][x]), CB(fb[y][x])};
                fwrite(px, 1, 3, o);
            }
        fclose(o);
        return 0;
    }
    if (argc > 2 && !strcmp(argv[2], "autotest")) {
        /* the in-app harness's session, with the input passed straight through */
        autoMode = 1;
        autotest_init(outdir);
        game_init();
        while (!game_quit() && autotest_running()) {
            Input w;
            autotest_want(&w);
            autotest_got(&w);
            game_update(&w, 1 / 60.f);
            game_draw();
        }
        autotest_finish();
        return 0;
    }
    game_init();
    in.valid = 1;
    in.x = 200;
    in.y = 250;
    if (unlockMode) {
        step(30);
        shot("u1_start");
        dragto(160, 150, 340, 150);
        step(20);
        shot("u2_steam");
        press(BTN_A);
        release(BTN_A);
        step(30);
        shot("u3_unlocked");
        press(BTN_A);
        release(BTN_A);
        step(30);
        shot("u4_after");
        printf("ok\n");
        return 0;
    }
    step(30);
    shot("01_start");
    /* water (160,150) onto fire (340,150) */
    dragto(160, 150, 340, 150);
    step(20);
    shot("02_discovery");
    press(BTN_A);
    release(BTN_A);
    step(30);
    /* earth (160,320) onto air (340,320) */
    moveto(160, 320, 8);
    press(BTN_A);
    moveto(330, 318, 20);
    shot("03_dragging");
    release(BTN_A);
    step(40);
    press(BTN_A);
    release(BTN_A);
    step(30);
    /* grab Fire from the library onto the dust */
    moveto(530, 100, 10);
    step(2);
    shot("04_hover");
    press(BTN_1);
    release(BTN_1);
    step(10);
    shot("05_hint");
    press(BTN_PLUS);
    release(BTN_PLUS);
    step(10);
    shot("06_menu");
    press(BTN_PLUS);
    release(BTN_PLUS);
    in.held |= BTN_DOWN;
    step(40);
    in.held = 0;
    step(10);
    shot("07_scrolled");
    printf("ok\n");
    return 0;
}
