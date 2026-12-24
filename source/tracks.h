#ifndef TRACKS_H
#define TRACKS_H
/* Little Alchemy 2's music: the original's track table and the way it picks the next track
 * (busy or calm from how fast you are discovering). Shared by the Wii's ASND player (wii/audio.c)
 * and the software mixer the other consoles use (source/sound.c). */
#include <stdlib.h>
#include <string.h>

/* the original mixes effects at gain 0.6 and music at 0.08; effects get full scale here */
#define MUSIC_GAIN (.08f / .6f)

enum { TRACK, CONNECTOR };
enum { CALM = 1, BUSY = 2 };
typedef struct {
    const char *name, *file;
    int type, loop, mood, duration, volume, silenceAfter, fadeIn, fadeOut;
    const char *prevents;
} Track;
/* the original's track table; looped tracks play for `duration` seconds */
static const Track TRACKS[] = {
    {"LA_001", "LA_001", TRACK, 0, BUSY, 0, 100, 10, 0, 0, "LA_001_loop"},
    {"LA_002", "LA_002", TRACK, 0, BUSY, 0, 100, 10, 0, 0, "LA_002_loop"},
    {"LA_003", "LA_003", TRACK, 0, BUSY, 0, 100, 15, 0, 0, "LA_003_loop"},
    {"LA_FS_3_4", "LA_FS_3_4", TRACK, 0, BUSY, 0, 100, 10, 0, 0, "LA_FS_3_4_loop"},
    {"LA_004", "LA_004_Loop", TRACK, 1, CALM, 320, 70, 6, 4, 4, ""},
    {"LA_005", "LA_005_Loop", TRACK, 1, CALM, 246, 70, 20, 4, 4, ""},
    {"LA_006", "LA_006_Loop", TRACK, 1, BUSY, 180, 100, 6, 2, 2, ""},
    {"LA_FS_001", "LA_FS_001_Loop", TRACK, 1, CALM, 200, 70, 10, 4, 4, ""},
    {"LA_FS_0032", "LA_FS_0032_Loop", TRACK, 1, CALM, 60, 100, 0, 0, 0, ""},
    {"LA_001_loop", "LA_001_Loop", CONNECTOR, 1, CALM, 50, 50, 6, 6, 6, "LA_001"},
    {"LA_002_loop", "LA_002_Loop", CONNECTOR, 1, CALM, 100, 50, 15, 3, 6, "LA_002"},
    {"LA_003_loop", "LA_003_Loop", CONNECTOR, 1, CALM, 90, 50, 10, 2, 5, "LA_003"},
    {"LA_FS_3_4_loop", "LA_FS_3_4_Loop", CONNECTOR, 1, CALM, 64, 50, 10, 3, 6, "LA_FS_3_4"},
    {"silence", NULL, CONNECTOR, 0, 0, 20, 0, 0, 0, 0, ""},
};
#define NTRACK      (int)(sizeof TRACKS / sizeof *TRACKS)
#define FIRST_TRACK 6 /* LA_006 opens every session */

typedef struct {
    int history[5], nhistory, started;
} TrackPicker;

static int tracks_pick(int type, int md, int latest)
{
    int c[NTRACK], n = 0;
    for (int i = 0; i < NTRACK; i++) {
        const Track *t = &TRACKS[i];
        if (t->type != type || i == latest || (md && t->mood != md)) continue;
        if (latest >= 0 && strstr(TRACKS[latest].prevents, t->name)) continue;
        c[n++] = i;
    }
    return n ? c[rand() % n] : FIRST_TRACK;
}
static int tracks_follow(const TrackPicker *p, int mood)
{
    int latest = p->nhistory ? p->history[0] : -1;
    const Track *cur = latest >= 0 ? &TRACKS[latest] : NULL;
    if (!cur) return NTRACK - 1;
    if (cur->type == TRACK && cur->mood == BUSY) return tracks_pick(CONNECTOR, 0, latest);
    if (cur->mood == CALM) return rand() & 1 ? tracks_pick(CONNECTOR, 0, latest) : tracks_pick(TRACK, CALM, latest);
    return cur->type == CONNECTOR ? tracks_pick(TRACK, mood, latest) : tracks_pick(CONNECTOR, 0, latest);
}
/* The next track to play (and remembers it). mood: CALM or BUSY, from the recent discoveries. */
static int tracks_next(TrackPicker *p, int mood)
{
    int t = p->started ? tracks_follow(p, mood) : FIRST_TRACK;
    if (p->started && p->nhistory && t != FIRST_TRACK) {
        /* tracks heard recently get one re-roll, like the original */
        for (int i = 0; i < p->nhistory; i++)
            if (p->history[i] == t) {
                t = tracks_follow(p, mood);
                break;
            }
    }
    p->started = 1;
    memmove(p->history + 1, p->history, sizeof p->history - sizeof *p->history);
    p->history[0] = t;
    if (p->nhistory < 5) p->nhistory++;
    return t;
}
/* discoveries in the last 1, 2.5 and 5 minutes decide whether the next track is busy or calm */
static int tracks_mood(const unsigned *ages_ms, int n)
{
    int score = 0;
    for (int i = 0; i < n; i++)
        score += ages_ms[i] < 60000 ? 3 : ages_ms[i] < 150000 ? 2 : ages_ms[i] < 300000 ? 1 : 0;
    return score > 1 ? BUSY : CALM;
}
#endif
