#ifndef GFX_H
#define GFX_H
#include <stdint.h>

/* The game's layout is 640 x 480 units on every console. */
#define SW 640
#define SH 480
/* The screen buffer the game draws into, FBW x FBH pixels in the same 4:3 shape: the layout is
 * scaled by GFX_K on the way in. A console with a small screen or little memory draws smaller
 * (the DS: 384 x 288), one with a large screen sharper (the Switch: 960 x 720). */
#ifndef FBW
#define FBW SW
#define FBH SH
#endif
#define GFX_K        ((float)FBW / SW)

#define RGB(r, g, b) ((uint32_t)(((r) << 16) | ((g) << 8) | (b)))
#define CR(c)        (((c) >> 16) & 255)
#define CG(c)        (((c) >> 8) & 255)
#define CB(c)        ((c) & 255)

/* The screen; drawing goes to the current target, which is the screen unless redirected.
 * Coordinates are layout units on the screen and on a layer, and plain pixels on any other target. */
extern uint32_t fb[FBH][FBW];
void gfx_target(uint32_t *buf, int w, int h);        /* a w x h pixel buffer, unscaled (sprites) */
void gfx_layer(uint32_t *buf);                       /* an FBW x FBH buffer drawn like the screen */
void gfx_sprite_target(uint32_t *buf, int w, int h); /* a w x h pixel buffer drawn at the screen's scale */
void gfx_screen(void);
void gfx_clip(int x0, int y0, int x1, int y1);
void gfx_noclip(void);
void gfx_fade_in(const uint32_t *layer, int a);
void gfx_restore(const uint32_t *layer);
/* the clip rectangle copied from an FBW x FBH layer */ /* an FBW x FBH layer over the target, at alpha a */

typedef struct Font Font;
extern Font *fHuge, *fBig, *fUI, *fName, *fSmall, *fTiny;
enum { AL_LEFT = 0, AL_CENTER = 1, AL_RIGHT = 2 };
void gfx_init(const unsigned char *ttf);

void blend(int x, int y, uint32_t c, int a); /* one pixel of the target, in pixels */
void fill_rect(int x, int y, int w, int h, uint32_t c, int a);
void rrect(float x, float y, float w, float h, float r, uint32_t c, int a);
void disc(float cx, float cy, float rad, uint32_t c, int a);
void ellipse(float cx, float cy, float rx, float ry, uint32_t c, int a);
void ring(float cx, float cy, float rad, float thick, uint32_t c, int a);
void line_aa(float x0, float y0, float x1, float y1, float w, uint32_t c, int a);
void poly_fill(const float *pts, int n, uint32_t c, int a);

/* ARGB sprite with straight alpha */
typedef struct {
    int w, h;
    uint32_t *px;
} Sprite;
void blit(const Sprite *s, int x, int y, int alpha);
void blit_px(const Sprite *s, int x, int y, int alpha); /* unscaled, at pixel (x, y) of the target */
void blit_scaled(const Sprite *s, float cx, float cy, float size, int alpha);

float text_w(Font *f, const char *s);
float text_h(Font *f);
void text(Font *f, float x, float y, const char *s, uint32_t c, int a, int align);

uint32_t shade(uint32_t c, float f); /* f<1 darker, f>1 lighter */
uint32_t mix(uint32_t a, uint32_t b, float t);

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
static inline int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}
#endif
