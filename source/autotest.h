#ifndef AUTOTEST_H
#define AUTOTEST_H
/* The in-app test harness, for the consoles whose emulators can't be scripted from outside (Wii U in
 * Cemu, 3DS in Azahar, DS in melonDS, Switch in Ryujinx); the Wii is driven by tests/wii/la2_wii.py
 * instead. Built with AUTOTEST=1, the app plays a fixed session: each frame the script says what it
 * wants (cursor in layout units, BTN_ bits), the console turns that into its own raw input (touch
 * coordinates, button bits) and runs it through its normal input code, and the script checks the game
 * got exactly that. It checks the game's state, the save and the sound, writes screenshots and
 * result.txt (PASS / FAIL lines, SUMMARY, DONE) to `dir`, and ends by pressing HOME. */
#include "game.h"

void autotest_init(const char *dir);
int autotest_running(void);
/* the input the script wants this frame */
void autotest_want(Input *want);
/* what the console's input code made of it, before game_update */
void autotest_got(const Input *got);
/* after game_draw and the console's present: checks and screenshots */
void autotest_after_frame(void);
void autotest_log(const char *fmt, ...);
/* after the main loop: runs the last checks and writes SUMMARY and DONE */
void autotest_finish(void);

/* provided by the console (only with AUTOTEST): save its screens as <path>*.ppm, and fill `detail`
 * about the sound; return 1 if the sound works, 0 if not, -1 if the console has no sound to check */
void autotest_platform_shot(const char *path);
int autotest_platform_sound(char *detail, int len);
#endif
