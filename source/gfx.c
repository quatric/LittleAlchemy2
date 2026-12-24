/* Software 2D renderer: anti-aliased primitives, sprites and TrueType text into a 32-bit buffer. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#include "gfx.h"

uint32_t fb[FBH][FBW];
static uint32_t *tg = &fb[0][0];
static int tw = FBW, th = FBH;
static int cx0 = 0, cy0 = 0, cx1 = FBW, cy1 = FBH;
static int scl[4] = {0, 0, FBW, FBH}; /* the screen's clip (pixels) while drawing elsewhere */
/* layout units -> pixels on the current target: GFX_K on the screen and layers, 1 on sprites */
static float K = GFX_K;
#define SCALED (K != 1.f)

static void retarget(uint32_t *buf, int w, int h, float k)
{
    if (tg == &fb[0][0] && buf != tg) {
        scl[0] = cx0;
        scl[1] = cy0;
        scl[2] = cx1;
        scl[3] = cy1;
    }
    tg = buf;
    tw = w;
    th = h;
    K = k;
    cx0 = 0;
    cy0 = 0;
    cx1 = tw;
    cy1 = th;
}
void gfx_target(uint32_t *buf, int w, int h)
{
    retarget(buf, w, h, 1.f);
}
void gfx_layer(uint32_t *buf)
{
    retarget(buf, FBW, FBH, GFX_K);
}
void gfx_sprite_target(uint32_t *buf, int w, int h)
{
    retarget(buf, w, h, GFX_K);
}
/* back to the screen, with the clip it had before gfx_target redirected drawing */
void gfx_screen(void)
{
    retarget(&fb[0][0], FBW, FBH, GFX_K);
    cx0 = scl[0];
    cy0 = scl[1];
    cx1 = scl[2];
    cy1 = scl[3];
}
void gfx_clip(int x0, int y0, int x1, int y1)
{
    if (SCALED) {
        x0 = (int)floorf(x0 * K);
        y0 = (int)floorf(y0 * K);
        x1 = (int)ceilf(x1 * K);
        y1 = (int)ceilf(y1 * K);
    }
    cx0 = clampi(x0, 0, tw);
    cy0 = clampi(y0, 0, th);
    cx1 = clampi(x1, 0, tw);
    cy1 = clampi(y1, 0, th);
}
void gfx_noclip(void)
{
    cx0 = 0;
    cy0 = 0;
    cx1 = tw;
    cy1 = th;
}

uint32_t mix(uint32_t a, uint32_t b, float t)
{
    t = clampf(t, 0.f, 1.f);
    int ar = CR(a), ag = CG(a), ab = CB(a), br = CR(b), bg = CG(b), bb = CB(b);
    return RGB((int)(ar + (br - ar) * t), (int)(ag + (bg - ag) * t), (int)(ab + (bb - ab) * t));
}
uint32_t shade(uint32_t c, float f)
{
    if (f <= 1.f) return RGB((int)(CR(c) * f), (int)(CG(c) * f), (int)(CB(c) * f));
    return mix(c, 0xFFFFFF, f - 1.f);
}

/* source-over with packed red/blue and green lanes: two multiplies per pixel */
static inline uint32_t mixpx(uint32_t d, uint32_t c, unsigned a1)
{
    unsigned ia = 256 - a1;
    uint32_t rb = (((d & 0xFF00FF) * ia + (c & 0xFF00FF) * a1) >> 8) & 0xFF00FF;
    uint32_t g = (((d & 0x00FF00) * ia + (c & 0x00FF00) * a1) >> 8) & 0x00FF00;
    return rb | g;
}
static inline void bl(int x, int y, uint32_t c, int a)
{
    uint32_t *p = &tg[y * tw + x];
    if (a >= 255) {
        *p = c;
        return;
    }
    *p = mixpx(*p, c, a + (a >> 7));
}
void blend(int x, int y, uint32_t c, int a)
{
    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1 || a <= 0) return;
    bl(x, y, c, a);
}
void gfx_fade_in(const uint32_t *layer, int a)
{
    if (a <= 0) return;
    if (a >= 255) {
        memcpy(tg, layer, (size_t)tw * th * 4);
        return;
    }
    const unsigned a1 = a + (a >> 7);
    for (int i = 0, n = tw * th; i < n; i++)
        tg[i] = mixpx(tg[i], layer[i], a1);
}
void gfx_restore(const uint32_t *layer)
{
    if (cx1 <= cx0) return;
    for (int y = cy0; y < cy1; y++)
        memcpy(&tg[y * tw + cx0], &layer[y * tw + cx0], (size_t)(cx1 - cx0) * 4);
}
void fill_rect(int x, int y, int w, int h, uint32_t c, int a)
{
    if (SCALED) {
        int px = (int)floorf(x * K + .5f), py = (int)floorf(y * K + .5f);
        w = (int)floorf((x + w) * K + .5f) - px;
        h = (int)floorf((y + h) * K + .5f) - py;
        x = px;
        y = py;
    }
    int x0 = x < cx0 ? cx0 : x, x1 = x + w > cx1 ? cx1 : x + w;
    int y0 = y < cy0 ? cy0 : y, y1 = y + h > cy1 ? cy1 : y + h;
    if (a <= 0 || x1 <= x0) return;
    if (a >= 255) {
        for (int j = y0; j < y1; j++) {
            uint32_t *p = &tg[j * tw];
            for (int i = x0; i < x1; i++)
                p[i] = c;
        }
        return;
    }
    unsigned a1 = a + (a >> 7), ia = 256 - a1;
    uint32_t crb = (c & 0xFF00FF) * a1, cg = (c & 0x00FF00) * a1;
    for (int j = y0; j < y1; j++) {
        uint32_t *p = &tg[j * tw];
        for (int i = x0; i < x1; i++) {
            uint32_t d = p[i];
            p[i] = ((((d & 0xFF00FF) * ia + crb) >> 8) & 0xFF00FF) | ((((d & 0x00FF00) * ia + cg) >> 8) & 0x00FF00);
        }
    }
}

/* one row from x0 to x1 (device pixels, already clipped to the box) in one colour and alpha */
static void fill_span(int x0, int x1, int y, uint32_t c, int a)
{
    if (a <= 0 || y < cy0 || y >= cy1) return;
    if (x0 < cx0) x0 = cx0;
    if (x1 > cx1) x1 = cx1;
    uint32_t *p = &tg[y * tw];
    if (a >= 255) {
        for (int i = x0; i < x1; i++)
            p[i] = c;
        return;
    }
    unsigned a1 = a + (a >> 7);
    for (int i = x0; i < x1; i++)
        p[i] = mixpx(p[i], c, a1);
}

/* coverage-driven fill over a bounding box: cov() returns the signed distance inside (px) */
#define BOX(bx0, by0, bx1, by1)                                                                                        \
    int X0 = (int)floorf(bx0), X1 = (int)ceilf(bx1), Y0 = (int)floorf(by0), Y1 = (int)ceilf(by1);                      \
    if (X0 < cx0) X0 = cx0;                                                                                            \
    if (Y0 < cy0) Y0 = cy0;                                                                                            \
    if (X1 > cx1) X1 = cx1;                                                                                            \
    if (Y1 > cy1) Y1 = cy1;

void disc(float cx, float cy, float rad, uint32_t c, int a)
{
    if (SCALED) {
        cx *= K;
        cy *= K;
        rad *= K;
    }
    BOX(cx - rad - 1, cy - rad - 1, cx + rad + 1, cy + rad + 1)
    float in2 = rad > 1 ? (rad - 1) * (rad - 1) : 0;
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            float dx = x + .5f - cx, dy = y + .5f - cy, d2 = dx * dx + dy * dy;
            if (d2 < in2) {
                bl(x, y, c, a);
                continue;
            }
            float cov = rad + .5f - sqrtf(d2);
            if (cov > 0) blend(x, y, c, (int)(a * clampf(cov, 0, 1)));
        }
}
void ellipse(float cx, float cy, float rx, float ry, uint32_t c, int a)
{
    if (SCALED) {
        cx *= K;
        cy *= K;
        rx *= K;
        ry *= K;
    }
    BOX(cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1)
    float m = rx < ry ? rx : ry;
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            float dx = (x + .5f - cx) / rx, dy = (y + .5f - cy) / ry;
            float d = (1.f - sqrtf(dx * dx + dy * dy)) * m;
            if (d > -.5f) blend(x, y, c, (int)(a * clampf(d + .5f, 0, 1)));
        }
}
void ring(float cx, float cy, float rad, float thick, uint32_t c, int a)
{
    if (SCALED) {
        cx *= K;
        cy *= K;
        rad *= K;
        thick *= K;
    }
    float e = rad + thick * .5f + 1;
    BOX(cx - e, cy - e, cx + e, cy + e)
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            float dx = x + .5f - cx, dy = y + .5f - cy;
            float d = thick * .5f + .5f - fabsf(sqrtf(dx * dx + dy * dy) - rad);
            if (d > 0) blend(x, y, c, (int)(a * clampf(d, 0, 1)));
        }
}
void rrect(float x, float y, float w, float h, float r, uint32_t c, int a)
{
    if (SCALED) {
        x *= K;
        y *= K;
        w *= K;
        h *= K;
        r *= K;
    }
    BOX(x - 1, y - 1, x + w + 1, y + h + 1)
    if (r > w * .5f) r = w * .5f;
    if (r > h * .5f) r = h * .5f;
    float hx = w * .5f - r, hy = h * .5f - r, mx = x + w * .5f, my = y + h * .5f;
    /* the columns where |i + .5 - mx| <= hx: there the distance does not depend on i (for r >= .5) */
    int ia = (int)ceilf(mx - hx - .5f), ib = (int)floorf(mx + hx - .5f) + 1;
    if (r < .5f) ia = ib = X0;
    if (ia < X0) ia = X0;
    if (ib > X1) ib = X1;
    if (ib < ia) ib = ia;
    for (int j = Y0; j < Y1; j++) {
        float qy = fabsf(j + .5f - my) - hy;
        for (int i = X0; i < X1; i++) {
            if (i == ia && ib > ia) {
                float cov = qy > 0 ? .5f - (qy - r) : 1.f;
                if (cov > 0) fill_span(ia, ib, j, c, (int)(a * clampf(cov, 0, 1)));
                i = ib - 1;
                continue;
            }
            float qx = fabsf(i + .5f - mx) - hx;
            float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
            float d = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0.f) - r;
            float cov = .5f - d;
            if (cov > 0) blend(i, j, c, (int)(a * clampf(cov, 0, 1)));
        }
    }
}
void line_aa(float x0, float y0, float x1, float y1, float w, uint32_t c, int a)
{
    if (SCALED) {
        x0 *= K;
        y0 *= K;
        x1 *= K;
        y1 *= K;
        w *= K;
    }
    float h = w * .5f + 1.f;
    BOX(fminf(x0, x1) - h, fminf(y0, y1) - h, fmaxf(x0, x1) + h, fmaxf(y0, y1) + h)
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    for (int y = Y0; y < Y1; y++)
        for (int x = X0; x < X1; x++) {
            float px = x + .5f - x0, py = y + .5f - y0;
            float t = l2 > 0 ? clampf((px * dx + py * dy) / l2, 0.f, 1.f) : 0.f;
            float ex = px - dx * t, ey = py - dy * t;
            float cov = w * .5f + .5f - sqrtf(ex * ex + ey * ey);
            if (cov > 0) blend(x, y, c, (int)(a * clampf(cov, 0, 1)));
        }
}

/* scanline polygon fill with 4 vertical sub-samples and exact horizontal coverage */
#define MAXEDGE 128
void poly_fill(const float *pts, int n, uint32_t c, int a)
{
    static float E[MAXEDGE][4];
    static float cov[2048 + 2];
    static float sp[MAXEDGE * 2];
    if (SCALED) {
        if (n > MAXEDGE) n = MAXEDGE;
        for (int i = 0; i < n * 2; i++)
            sp[i] = pts[i] * K;
        pts = sp;
    }
    int ne = 0;
    float miny = 1e9f, maxy = -1e9f, minx = 1e9f, maxx = -1e9f;
    for (int i = 0; i < n; i++) {
        float x0 = pts[i * 2], y0 = pts[i * 2 + 1];
        float x1 = pts[(i + 1) % n * 2], y1 = pts[(i + 1) % n * 2 + 1];
        minx = fminf(minx, x0);
        maxx = fmaxf(maxx, x0);
        miny = fminf(miny, y0);
        maxy = fmaxf(maxy, y0);
        if (y0 == y1 || ne >= MAXEDGE) continue;
        if (y0 < y1) {
            E[ne][0] = x0;
            E[ne][1] = y0;
            E[ne][2] = x1;
            E[ne][3] = y1;
        } else {
            E[ne][0] = x1;
            E[ne][1] = y1;
            E[ne][2] = x0;
            E[ne][3] = y0;
        }
        ne++;
    }
    int ys = (int)floorf(miny), ye = (int)ceilf(maxy);
    int xs0 = (int)floorf(minx), xs1 = (int)ceilf(maxx);
    if (xs0 < cx0) xs0 = cx0;
    if (xs1 > cx1 - 1) xs1 = cx1 - 1;
    if (ys < cy0) ys = cy0;
    if (ye > cy1) ye = cy1;
    if (xs1 < xs0) return;
    for (int y = ys; y < ye; y++) {
        for (int x = xs0; x <= xs1 + 1; x++)
            cov[x] = 0;
        for (int s = 0; s < 4; s++) {
            float sy = y + (s + .5f) / 4.f, xs[32];
            int nx = 0;
            for (int e = 0; e < ne && nx < 32; e++)
                if (E[e][1] <= sy && sy < E[e][3])
                    xs[nx++] = E[e][0] + (sy - E[e][1]) * (E[e][2] - E[e][0]) / (E[e][3] - E[e][1]);
            for (int i = 1; i < nx; i++) {
                float v = xs[i];
                int j = i - 1;
                while (j >= 0 && xs[j] > v) {
                    xs[j + 1] = xs[j];
                    j--;
                }
                xs[j + 1] = v;
            }
            for (int i = 0; i + 1 < nx; i += 2) {
                float a0 = fmaxf(xs[i], (float)xs0), a1 = fminf(xs[i + 1], (float)xs1 + 1);
                if (a1 <= a0) continue;
                int p0 = (int)floorf(a0), p1 = (int)floorf(a1);
                if (p0 == p1) {
                    cov[p0] += (a1 - a0) * .25f;
                    continue;
                }
                cov[p0] += (p0 + 1 - a0) * .25f;
                for (int p = p0 + 1; p < p1; p++)
                    cov[p] += .25f;
                cov[p1] += (a1 - p1) * .25f;
            }
        }
        for (int x = xs0; x <= xs1; x++)
            if (cov[x] > 0.004f) bl(x, y, c, (int)(a * clampf(cov[x], 0.f, 1.f)));
    }
}

/* ---------------- sprites ---------------- */
void blit(const Sprite *s, int x, int y, int alpha)
{
    if (SCALED) {
        blit_scaled(s, x + s->w * .5f, y + s->h * .5f, (float)s->w, alpha);
        return;
    }
    blit_px(s, x, y, alpha);
}
void blit_px(const Sprite *s, int x, int y, int alpha)
{
    int i0 = x < cx0 ? cx0 - x : 0, j0 = y < cy0 ? cy0 - y : 0;
    int i1 = x + s->w > cx1 ? cx1 - x : s->w, j1 = y + s->h > cy1 ? cy1 - y : s->h;
    for (int j = j0; j < j1; j++) {
        const uint32_t *sp = s->px + j * s->w;
        for (int i = i0; i < i1; i++) {
            uint32_t p = sp[i];
            int a = (int)(p >> 24);
            if (!a) continue;
            if (alpha < 255) a = a * (alpha + (alpha >> 7)) >> 8;
            bl(x + i, y + j, p & 0xFFFFFF, a);
        }
    }
}
/* bilinear scale so the sprite's width becomes `size`, centred on (cx, cy). Fixed point and no division
 * per pixel (the DS has neither an FPU nor a divide instruction). */
static uint32_t RECIP[256]; /* 2^24 / a */
void blit_scaled(const Sprite *s, float cx, float cy, float size, int alpha)
{
    if (SCALED) {
        cx *= K;
        cy *= K;
        size *= K;
    }
    float k = size / s->w, hw = s->w * k * .5f, hh = s->h * k * .5f;
    BOX(cx - hw, cy - hh, cx + hw, cy + hh)
    if (X1 <= X0 || Y1 <= Y0) return;
    if (!RECIP[1])
        for (int a = 1; a < 256; a++)
            RECIP[a] = (1u << 24) / a;
    const float inv = 1.f / k;
    const int32_t step = (int32_t)(inv * 65536.f);
    const int32_t sx0 = (int32_t)(((X0 + .5f - (cx - hw)) * inv - .5f) * 65536.f);
    int32_t sy = (int32_t)(((Y0 + .5f - (cy - hh)) * inv - .5f) * 65536.f);
    const int w = s->w, h = s->h;
    const unsigned al = alpha + (alpha >> 7); /* 0..256 */
    for (int y = Y0; y < Y1; y++, sy += step) {
        const int y0 = sy >> 16, fy = (sy >> 8) & 0xFF;
        const uint32_t *r0 = y0 >= 0 && y0 < h ? s->px + y0 * w : NULL,
                       *r1 = y0 + 1 >= 0 && y0 + 1 < h ? s->px + (y0 + 1) * w : NULL;
        if (!r0 && !r1) continue;
        int32_t sx = sx0;
        uint32_t *dst = &tg[y * tw];
        for (int x = X0; x < X1; x++, sx += step) {
            const int x0 = sx >> 16, fx = (sx >> 8) & 0xFF;
            const int okx0 = x0 >= 0 && x0 < w, okx1 = x0 + 1 >= 0 && x0 + 1 < w;
            const uint32_t p00 = r0 && okx0 ? r0[x0] : 0, p01 = r0 && okx1 ? r0[x0 + 1] : 0;
            const uint32_t p10 = r1 && okx0 ? r1[x0] : 0, p11 = r1 && okx1 ? r1[x0 + 1] : 0;
            if (!((p00 | p01 | p10 | p11) >> 24)) continue;
            /* weights out of 256 */
            const unsigned w00 = (256 - fx) * (256 - fy) >> 8, w01 = fx * (256 - fy) >> 8, w10 = (256 - fx) * fy >> 8,
                           w11 = fx * fy >> 8;
            const unsigned a00 = (p00 >> 24) * w00, a01 = (p01 >> 24) * w01, a10 = (p10 >> 24) * w10,
                           a11 = (p11 >> 24) * w11;
            const unsigned acc = a00 + a01 + a10 + a11; /* alpha * 256 */
            if (acc < 128) continue;
            const unsigned a8 = (acc + 128) >> 8;
            uint32_t c;
            if (a8 >= 255 && (p00 & p01 & p10 & p11) >> 24 == 255) {
                /* all four opaque: a plain weighted average */
                const unsigned rb = ((p00 & 0xFF00FF) * w00 + (p01 & 0xFF00FF) * w01 + (p10 & 0xFF00FF) * w10 +
                                     (p11 & 0xFF00FF) * w11) >>
                                    8;
                const unsigned g =
                    ((p00 & 0xFF00) * w00 + (p01 & 0xFF00) * w01 + (p10 & 0xFF00) * w10 + (p11 & 0xFF00) * w11) >> 8;
                c = (rb & 0xFF00FF) | (g & 0xFF00);
            } else {
                /* weighted by alpha too, then divided by the total alpha (by reciprocal) */
                const unsigned r =
                    ((CR(p00) * a00 + CR(p01) * a01 + CR(p10) * a10 + CR(p11) * a11) >> 8) * RECIP[a8] >> 24;
                const unsigned g =
                    ((CG(p00) * a00 + CG(p01) * a01 + CG(p10) * a10 + CG(p11) * a11) >> 8) * RECIP[a8] >> 24;
                const unsigned b =
                    ((CB(p00) * a00 + CB(p01) * a01 + CB(p10) * a10 + CB(p11) * a11) >> 8) * RECIP[a8] >> 24;
                c = RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
            }
            const unsigned a = (a8 > 255 ? 255 : a8) * al >> 8;
            if (a >= 255)
                dst[x] = c;
            else if (a)
                dst[x] = mixpx(dst[x], c, a + (a >> 7));
        }
    }
}

/* ---------------- fonts ----------------
 * Glyphs are rasterized at the screen's scale; advances and heights are kept in layout units. */
typedef struct {
    uint8_t *bm;
    int w, h, xo, yo;
    float adv;
} Glyph;
struct Font {
    Glyph g[95];
    float ascent, height;
};
Font *fHuge, *fBig, *fUI, *fName, *fSmall, *fTiny;

static Font *font_new(const unsigned char *ttf, float px)
{
    stbtt_fontinfo info;
    Font *f = calloc(1, sizeof *f);
    stbtt_InitFont(&info, ttf, stbtt_GetFontOffsetForIndex(ttf, 0));
    float sc = stbtt_ScaleForPixelHeight(&info, px), lay = sc; /* lay: font units -> layout units */
    sc *= GFX_K;
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
    f->ascent = asc * lay;
    f->height = (asc - desc) * lay;
    for (int i = 0; i < 95; i++) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&info, 32 + i, &adv, &lsb);
        f->g[i].adv = adv * lay;
        if (i == 0) continue;
        f->g[i].bm = stbtt_GetCodepointBitmap(&info, sc, sc, 32 + i, &f->g[i].w, &f->g[i].h, &f->g[i].xo, &f->g[i].yo);
    }
    return f;
}

void gfx_init(const unsigned char *ttf)
{
    fHuge = font_new(ttf, 40.f);
    fBig = font_new(ttf, 30.f);
    fUI = font_new(ttf, 19.f);
    fName = font_new(ttf, 15.f);
    fSmall = font_new(ttf, 13.f);
    fTiny = font_new(ttf, 11.f);
}

float text_w(Font *f, const char *s)
{
    float w = 0;
    for (; *s; s++) {
        int i = (unsigned char)*s - 32;
        if (i >= 0 && i < 95) w += f->g[i].adv;
    }
    return w;
}
float text_h(Font *f)
{
    return f->height;
}

void text(Font *f, float x, float y, const char *s, uint32_t c, int a, int align)
{
    float w = text_w(f, s);
    if (align == AL_CENTER)
        x -= w * .5f;
    else if (align == AL_RIGHT)
        x -= w;
    float by = y + f->ascent;
    const int a1 = a <= 0 ? 0 : a >= 255 ? 256 : a + (a >> 7);
    if (!a1) return;
    for (; *s; s++) {
        int i = (unsigned char)*s - 32;
        if (i < 0 || i >= 95) continue;
        Glyph *g = &f->g[i];
        if (g->bm) {
            int gx = (int)floorf(x * K + .5f) + g->xo, gy = (int)floorf(by * K + .5f) + g->yo;
            int k0 = gx < cx0 ? cx0 - gx : 0, k1 = gx + g->w > cx1 ? cx1 - gx : g->w;
            int j0 = gy < cy0 ? cy0 - gy : 0, j1 = gy + g->h > cy1 ? cy1 - gy : g->h;
            for (int j = j0; j < j1; j++)
                for (int k = k0; k < k1; k++) {
                    int v = g->bm[j * g->w + k] * a1 >> 8;
                    if (v) bl(gx + k, gy + j, c, v);
                }
        }
        x += g->adv;
    }
}
