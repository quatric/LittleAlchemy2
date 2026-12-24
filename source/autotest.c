/* The in-app test harness (see autotest.h). The session is the one tests/wii/la2_wii.py plays on the Wii. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "autotest.h"
#include "gfx.h"

enum { WAIT, MOVE, HOLD, RELEASE, TAP, SHOT, CHECK, MARK, END };
enum {
    C_BOOT_ITEMS,
    C_BOOT_DISC,
    C_STEAM,
    C_SECOND,
    C_MENU_OPEN,
    C_MENU_CLOSED,
    C_SCROLLED,
    C_REMOVED,
    C_CLEARED,
    C_SAVED,
    C_SOUND,
    C_INPUT,
    C_QUIT
};
typedef struct {
    int op;
    float a, b;
    int n;
    const char *name;
} Step;
static const Step SCRIPT[] = {
    {WAIT, 0, 0, 90, NULL},
    {MOVE, 200, 250, 10, NULL},
    {WAIT, 0, 0, 30, NULL},
    {SHOT, 0, 0, 0, "01_start"},
    {CHECK, 0, 0, C_BOOT_ITEMS, "boots with the four starting elements on the table"},
    {CHECK, 0, 0, C_BOOT_DISC, "starts with the four starting elements discovered"},
    /* drag water (160,150) onto fire (340,150) */
    {MOVE, 160, 150, 15, NULL},
    {WAIT, 0, 0, 5, NULL},
    {HOLD, 0, 0, BTN_A, NULL},
    {MOVE, 340, 150, 25, NULL},
    {RELEASE, 0, 0, BTN_A, NULL},
    {WAIT, 0, 0, 45, NULL},
    {SHOT, 0, 0, 0, "02_discovery"},
    {CHECK, 0, 0, C_STEAM, "dragging water onto fire discovers steam"},
    {TAP, 0, 0, BTN_A, NULL},
    {WAIT, 0, 0, 30, NULL},
    /* earth (160,320) onto air (340,320): dust */
    {MOVE, 160, 320, 15, NULL},
    {WAIT, 0, 0, 5, NULL},
    {HOLD, 0, 0, BTN_A, NULL},
    {MOVE, 330, 318, 25, NULL},
    {RELEASE, 0, 0, BTN_A, NULL},
    {WAIT, 0, 0, 45, NULL},
    {SHOT, 0, 0, 0, "03_second"},
    {CHECK, 0, 0, C_SECOND, "a second combination is discovered"},
    {TAP, 0, 0, BTN_A, NULL},
    {WAIT, 0, 0, 30, NULL},
    /* hint, then the menu open and closed */
    {MOVE, 250, 400, 10, NULL},
    {TAP, 0, 0, BTN_1, NULL},
    {WAIT, 0, 0, 20, NULL},
    {SHOT, 0, 0, 0, "04_hint"},
    {TAP, 0, 0, BTN_PLUS, NULL},
    {WAIT, 0, 0, 15, NULL},
    {SHOT, 0, 0, 0, "05_menu"},
    {CHECK, 0, 0, C_MENU_OPEN, "+ opens the menu"},
    {TAP, 0, 0, BTN_PLUS, NULL},
    {WAIT, 0, 0, 15, NULL},
    {CHECK, 0, 0, C_MENU_CLOSED, "+ closes the menu"},
    /* the D-pad scrolls the element list */
    {HOLD, 0, 0, BTN_DOWN, NULL},
    {WAIT, 0, 0, 40, NULL},
    {RELEASE, 0, 0, BTN_DOWN, NULL},
    {WAIT, 0, 0, 10, NULL},
    {SHOT, 0, 0, 0, "06_scrolled"},
    {CHECK, 0, 0, C_SCROLLED, "element list after holding down"},
    /* B removes the element under the cursor, - clears the table */
    {MOVE, 340, 150, 15, NULL},
    {WAIT, 0, 0, 5, NULL},
    {MARK, 0, 0, 0, NULL},
    {TAP, 0, 0, BTN_B, NULL},
    {WAIT, 0, 0, 20, NULL},
    {CHECK, 0, 0, C_REMOVED, "B removes the element under the cursor"},
    {TAP, 0, 0, BTN_MINUS, NULL},
    {WAIT, 0, 0, 30, NULL},
    {SHOT, 0, 0, 0, "07_cleared"},
    {CHECK, 0, 0, C_CLEARED, "- clears the table"},
    {CHECK, 0, 0, C_SAVED, "progress is saved"},
    {CHECK, 0, 0, C_SOUND, "sound plays"},
    {CHECK, 0, 0, C_INPUT, "the console's input code delivers the scripted input"},
    {TAP, 0, 0, BTN_HOME, NULL},
    {WAIT, 0, 0, 2, NULL},
    {CHECK, 0, 0, C_QUIT, "HOME exits the game"},
    {END, 0, 0, 0, NULL},
};

static char dir[192];
static int pc, left, running, npass, nfail, mark, mismatches;
static float cx = 320, cy = 240, mx0, my0;
static uint32_t held, lastHeld;
static Input want;

void autotest_log(const char *fmt, ...)
{
    char p[256];
    snprintf(p, sizeof p, "%s/result.txt", dir);
    /* not "a": append mode fails on some consoles' SD cards (3DS) */
    FILE *f = fopen(p, "r+");
    if (f)
        fseek(f, 0, SEEK_END);
    else
        f = fopen(p, "w");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void ppm(const char *path, const uint32_t *px, int w, int h)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    unsigned char *row = malloc(w * 3);
    for (int y = 0; row && y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t c = px[y * w + x];
            row[x * 3] = CR(c);
            row[x * 3 + 1] = CG(c);
            row[x * 3 + 2] = CB(c);
        }
        fwrite(row, 1, w * 3, f);
    }
    free(row);
    fclose(f);
}

void autotest_init(const char *d)
{
    snprintf(dir, sizeof dir, "%s", d);
    mkdir(dir, 0777);
    char p[256];
    snprintf(p, sizeof p, "%s/result.txt", dir);
    remove(p);
    autotest_log("INFO autotest started, screen %dx%d", FBW, FBH);
    running = 1;
}
int autotest_running(void)
{
    return running;
}

static void check(const char *name, int ok, const char *detail)
{
    if (ok)
        npass++;
    else
        nfail++;
    autotest_log("%s %s %s", ok ? "PASS" : "FAIL", name, detail ? detail : "");
}

static void run_check(int id, const char *name)
{
    GameState st;
    game_state(&st);
    char d[160];
    switch (id) {
    case C_BOOT_ITEMS:
        snprintf(d, sizeof d, "nitems=%d", st.nitems);
        check(name, st.nitems == 4, d);
        break;
    case C_BOOT_DISC:
        snprintf(d, sizeof d, "ndisc=%d", st.ndisc);
        check(name, st.ndisc == 4, d);
        break;
    case C_STEAM:
        snprintf(d, sizeof d, "steam=%d", game_known("Steam"));
        check(name, game_known("Steam") == 1, d);
        break;
    case C_SECOND:
        snprintf(d, sizeof d, "ndisc=%d dust=%d", st.ndisc, game_known("Dust"));
        check(name, st.ndisc == 6, d);
        break;
    case C_MENU_OPEN:
        snprintf(d, sizeof d, "menu=%d", st.menu);
        check(name, st.menu == 1, d);
        break;
    case C_MENU_CLOSED:
        snprintf(d, sizeof d, "menu=%d", st.menu);
        check(name, st.menu == 0, d);
        break;
    case C_SCROLLED: /* six elements fit without scrolling; the D-pad itself is checked by C_INPUT */
        autotest_log("INFO %s: scroll=%.1f", name, st.scroll);
        break;
    case C_REMOVED:
        snprintf(d, sizeof d, "nitems %d -> %d", mark, st.nitems);
        check(name, st.nitems == mark - 1, d);
        break;
    case C_CLEARED:
        snprintf(d, sizeof d, "nitems=%d", st.nitems);
        check(name, st.nitems == 0, d);
        break;
    case C_SAVED: {
        static char buf[32768];
        int n = plat_load(buf, sizeof buf - 1);
        if (n < 0) n = 0;
        buf[n] = 0;
        int ok = strstr(buf, "Steam") && strstr(buf, "Dust");
        snprintf(d, sizeof d, "%d bytes read back", n);
        check(name, ok, d);
        break;
    }
    case C_SOUND: {
        char det[120] = "";
        int r = autotest_platform_sound(det, sizeof det);
        if (r < 0)
            autotest_log("INFO %s: %s", name, det[0] ? det : "not checked on this console");
        else
            check(name, r, det);
        break;
    }
    case C_INPUT:
        snprintf(d, sizeof d, "%d mismatched frames", mismatches);
        check(name, mismatches == 0, d);
        break;
    case C_QUIT:
        snprintf(d, sizeof d, "quit=%d", st.quit);
        check(name, st.quit == 1, d);
        break;
    }
}

static void shot(const char *name)
{
    char p[256];
    snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
    ppm(p, &fb[0][0], FBW, FBH);
    snprintf(p, sizeof p, "%s/%s", dir, name);
    autotest_platform_shot(p);
}

/* runs steps until one needs frames to pass */
static void advance(void)
{
    while (running && left <= 0) {
        const Step *s = &SCRIPT[pc];
        switch (s->op) {
        case WAIT:
            if (left < 0) {
                left = 0;
                pc++;
                break;
            }
            left = s->n;
            break;
        case MOVE:
            if (left < 0) {
                left = 0;
                pc++;
                break;
            }
            mx0 = cx;
            my0 = cy;
            left = s->n;
            break;
        case HOLD:
            held |= s->n;
            pc++;
            break;
        case RELEASE:
            held &= ~(uint32_t)s->n;
            pc++;
            break;
        case TAP:
            if (left < 0) {
                held &= ~(uint32_t)s->n;
                left = 0;
                pc++;
                break;
            }
            held |= s->n;
            left = 3;
            break;
        case SHOT:
            pc++;
            break; /* the last frame drawn */
        case CHECK:
            run_check(s->n, s->name);
            pc++;
            break;
        case MARK: {
            GameState st;
            game_state(&st);
            mark = st.nitems;
            pc++;
            break;
        }
        case END:
            autotest_log("SUMMARY %d/%d passed", npass, npass + nfail);
            autotest_log("DONE");
            running = 0;
            break;
        }
        if (s->op == SHOT) {
            shot(s->name);
        }
    }
}

void autotest_want(Input *in)
{
    if (!running) {
        memset(in, 0, sizeof *in);
        return;
    }
    advance();
    const Step *s = &SCRIPT[pc];
    if (s->op == MOVE && left > 0) {
        float k = 1.f - (float)(left - 1) / s->n;
        cx = mx0 + (s->a - mx0) * k;
        cy = my0 + (s->b - my0) * k;
    }
    memset(&want, 0, sizeof want);
    want.x = cx;
    want.y = cy;
    want.valid = 1;
    want.held = held;
    want.down = held & ~lastHeld;
    want.up = lastHeld & ~held;
    lastHeld = held;
    *in = want;
    if (left > 0 && --left == 0) left = -1; /* the step finishes on the next call */
}

void autotest_got(const Input *got)
{
    if (!running) return;
    int bad = got->held != want.held || got->down != want.down || got->up != want.up || !got->valid ||
              fabsf(got->x - want.x) > 1.6f || fabsf(got->y - want.y) > 1.6f;
    if (bad && ++mismatches <= 5)
        autotest_log(
            "INFO input mismatch at step %d: want (%.1f,%.1f) held %x down %x, got (%.1f,%.1f) valid %d held %x down %x",
            pc, want.x, want.y, want.held, want.down, got->x, got->y, got->valid, got->held, got->down);
}

void autotest_after_frame(void) {}

/* After the main loop ends (HOME quits the game): the steps that are left, without waiting. */
void autotest_finish(void)
{
    while (running) {
        const Step *s = &SCRIPT[pc];
        if (s->op == WAIT || s->op == MOVE || s->op == TAP || s->op == SHOT) {
            pc++;
            continue;
        }
        left = 0;
        advance();
    }
}
