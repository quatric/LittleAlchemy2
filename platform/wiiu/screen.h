#ifndef LA2_SCREEN_H
#define LA2_SCREEN_H
#include <stdbool.h>
#include <stdint.h>

/* The game's 640 x 480 picture on both Wii U screens, as GodModeU shows its framebuffer: a thread on
 * the GX2 core shows it about 60 times a second, on the TV scaled by 1.5 (960 x 720, centered) and on
 * the GamePad 1:1 (centered in 854 x 480). Only the rows that changed are converted again. The bars
 * at the sides continue each row's edge colour. */
#define SCREEN_W      640
#define SCREEN_H      480
#define SCREEN_TV_X0  160 /* the 960 x 720 picture on the 1280 x 720 TV */
#define SCREEN_DRC_X0 107 /* the 640 x 480 picture on the 854 x 480 GamePad */

bool screen_init(void);
void screen_shutdown(void);
/* Hands over a finished frame (0x00RRGGBB, SCREEN_W x SCREEN_H); it is copied. */
void screen_frame(const uint32_t *xrgb);
/* Waits for the next frame to be shown. */
void screen_vsync(void);
/* What the TV and GamePad show (RGBA8 staging surfaces), for the test harness: NULL when not set up. */
const uint32_t *screen_stage(int drc, int *w, int *h, int *pitch);
#endif
