#include "gfx.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "font_data.h"

/* ---- integer blending (alpha 0..255). Works for either channel order: all 3 colour channels are treated alike. ---- */
static inline uint32_t blend_a(uint32_t d, uint32_t s, int a) {
    if (a <= 0) return d;
    if (a >= 255) return 0xFF000000u | (s & 0x00FFFFFFu);
    int dr = d & 255, dg = (d >> 8) & 255, db = (d >> 16) & 255;
    int sr = s & 255, sg2 = (s >> 8) & 255, sb = (s >> 16) & 255;
    dr += ((sr - dr) * a + 127) / 255; dg += ((sg2 - dg) * a + 127) / 255; db += ((sb - db) * a + 127) / 255;
    return 0xFF000000u | ((uint32_t)db << 16) | ((uint32_t)dg << 8) | (uint32_t)dr;
}
static inline int cov_to_a(uint32_t s, float cov) { return (int)((float)(s >> 24) * cov + 0.5f); }

void gfx_clear(Gfx *g, uint32_t c) { size_t n = (size_t)g->w * (size_t)g->h; uint32_t *p = g->px; for (size_t i = 0; i < n; i++) p[i] = c; g->cy0 = 0; g->cy1 = g->h; }
void gfx_clip(Gfx *g, float a, float b) {
    g->cy0 = a < 0 ? 0 : (int)(a * g->s); g->cy1 = b * g->s > g->h ? g->h : (int)(b * g->s);
}
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void fill_span(uint32_t *row, int i0, int i1, uint32_t c, int a) {
    if (i1 <= i0 || a <= 0) return;
    if (a >= 255) { uint32_t v = 0xFF000000u | (c & 0x00FFFFFFu); for (int i = i0; i < i1; i++) row[i] = v; }
    else for (int i = i0; i < i1; i++) row[i] = blend_a(row[i], c, a);
}
/* Rounded rect. Only the 4 corner squares and 1-px edge strips need a distance field;
 * the interior is filled with plain spans. */
void gfx_rect(Gfx *g, float x, float y, float w, float h, float r, uint32_t c) {
    float s = g->s; x *= s; y *= s; w *= s; h *= s; r *= s;
    if (r > w / 2) r = w / 2; if (r > h / 2) r = h / 2; if (r < 0) r = 0;
    int x0 = (int)floorf(x), x1 = (int)ceilf(x + w), y0 = (int)floorf(y), y1 = (int)ceilf(y + h);
    if (x0 < 0) x0 = 0; if (x1 > g->w) x1 = g->w; if (y0 < g->cy0) y0 = g->cy0; if (y1 > g->cy1) y1 = g->cy1;
    if (x1 <= x0 || y1 <= y0) return;
    float cx = x + w / 2, cy = y + h / 2, hx = w / 2 - r, hy = h / 2 - r;
    float xi0 = x + r, xi1 = x + w - r, yi0 = y + r, yi1 = y + h - r;
    for (int j = y0; j < y1; j++) {
        float jc = j + 0.5f; uint32_t *row = g->px + (size_t)j * g->w;
        float cv = clamp01(fminf(jc - y, y + h - jc) + 0.5f);
        int corner = r > 0 && (jc < yi0 || jc > yi1);
        int lz, rz;
        if (corner) { lz = (int)ceilf(xi0); rz = (int)floorf(xi1); } else { lz = (int)floorf(x) + 2; rz = (int)ceilf(x + w) - 2; }
        if (lz < x0) lz = x0; if (rz > x1) rz = x1; if (lz > rz) lz = rz = (lz + rz) / 2;
        if (lz > x1) lz = rz = x1; if (rz < x0) lz = rz = x0;
        for (int i = x0; i < lz; i++) {
            float cov;
            if (corner) { float dx = fabsf(i + 0.5f - cx) - hx, dy = fabsf(jc - cy) - hy; float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
                cov = clamp01(0.5f - (sqrtf(ox * ox + oy * oy) + fminf(fmaxf(dx, dy), 0) - r)); }
            else cov = cv * clamp01(i + 0.5f - x + 0.5f);
            int a = cov_to_a(c, cov); if (a > 0) row[i] = blend_a(row[i], c, a);
        }
        fill_span(row, lz, rz, c, cov_to_a(c, cv));
        for (int i = rz; i < x1; i++) {
            float cov;
            if (corner) { float dx = fabsf(i + 0.5f - cx) - hx, dy = fabsf(jc - cy) - hy; float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
                cov = clamp01(0.5f - (sqrtf(ox * ox + oy * oy) + fminf(fmaxf(dx, dy), 0) - r)); }
            else cov = cv * clamp01(x + w - (i + 0.5f) + 0.5f);
            int a = cov_to_a(c, cov); if (a > 0) row[i] = blend_a(row[i], c, a);
        }
    }
}
void gfx_ring(Gfx *g, float cx, float cy, float rad, float th, float frac, uint32_t track, uint32_t fill) {
    float s = g->s; cx *= s; cy *= s; rad *= s; th *= s;
    int y0 = (int)(cy - rad - 2), y1 = (int)(cy + rad + 2);
    if (y0 < g->cy0) y0 = g->cy0; if (y1 > g->cy1) y1 = g->cy1;
    float ro = rad + 1.5f, ri = rad - th - 1.5f;
    for (int j = y0; j < y1; j++) {
        float dy = j + 0.5f - cy; if (fabsf(dy) > ro) continue;
        float xo = sqrtf(ro * ro - dy * dy), xin = fabsf(dy) < ri ? sqrtf(ri * ri - dy * dy) : 0;
        int seg[2][2] = {{(int)(cx - xo), (int)(cx - xin) + 1}, {(int)(cx + xin), (int)(cx + xo) + 1}};
        for (int k = 0; k < 2; k++) for (int i = seg[k][0]; i < seg[k][1]; i++) {
            if (i < 0 || i >= g->w) continue;
            float dx = i + 0.5f - cx, d = fabsf(sqrtf(dx * dx + dy * dy) - (rad - th / 2)) - th / 2;
            float cov = 0.5f - d; if (cov <= 0) continue; if (cov > 1) cov = 1;
            float a = atan2f(dx, -dy); if (a < 0) a += 6.2831853f;
            uint32_t col = a / 6.2831853f <= frac ? fill : track;
            uint32_t *p = &g->px[(size_t)j * g->w + i]; *p = blend_a(*p, col, cov_to_a(col, cov));
        }
    }
}

/* ---- text: glyphs are rasterised once per (face, char, size) into a coverage cache, then blitted ---- */
static const GlyphInfo *gl(int bold, unsigned char c) { return &(bold ? font_bold_gl : font_reg_gl)[(c < 32 || c > 126) ? '?' - 32 : c - 32]; }
/* UTF-8 aware: every non-ASCII code point is drawn/measured as ONE '?' (the bitmap font is ASCII only). */
static unsigned char next_ch(const char **p) {
    unsigned char c = (unsigned char)**p; (*p)++;
    if (c < 0x80) return c;
    while (((unsigned char)**p & 0xC0) == 0x80) (*p)++;     /* skip continuation bytes */
    return '?';
}
float gfx_text_w(float size, int bold, const char *t) {
    float w = 0; while (*t) w += gl(bold, next_ch(&t))->adv; return w * size / FONT_PX;
}
typedef struct { uint32_t key; int16_t x0, y0, w, h; uint32_t off; } CEnt;
#define CSLOTS 4096
#define CARENA (3u << 20)
static CEnt ctab[CSLOTS]; static uint8_t *carena; static uint32_t cused; static int cn;
static void cache_reset(void) { memset(ctab, 0, sizeof ctab); cused = 0; cn = 0; }
static const CEnt *glyph_get(int bold, unsigned char ch, float k) {
    uint32_t kq = (uint32_t)(k * 64.0f + 0.5f);
    uint32_t key = (kq << 9) | ((uint32_t)bold << 8) | ch | 0x80000000u;
    uint32_t h = (key * 2654435761u) >> 20 & (CSLOTS - 1);
    for (int probe = 0; probe < 16; probe++) { CEnt *e = &ctab[(h + (uint32_t)probe) & (CSLOTS - 1)]; if (e->key == key) return e; if (!e->key) { h = (h + (uint32_t)probe) & (CSLOTS - 1); goto make; } }
    cache_reset(); h = (key * 2654435761u) >> 20 & (CSLOTS - 1);
make:;
    if (!carena) { carena = malloc(CARENA); if (!carena) return NULL; }
    const GlyphInfo *G = gl(bold, ch); const unsigned char *src = (bold ? font_bold_px : font_reg_px) + G->off;
    float gx = G->xoff * k, gy = G->yoff * k;       /* relative to pen origin / baseline */
    int x0 = (int)floorf(gx), x1 = (int)ceilf(gx + G->w * k), y0 = (int)floorf(gy), y1 = (int)ceilf(gy + G->h * k);
    int bw = x1 - x0, bh = y1 - y0; if (bw < 0) bw = 0; if (bh < 0) bh = 0;
    if (cused + (uint32_t)(bw * bh) > CARENA) { cache_reset(); h = (key * 2654435761u) >> 20 & (CSLOTS - 1); }
    CEnt *e = &ctab[h]; e->key = key; e->x0 = (int16_t)x0; e->y0 = (int16_t)y0; e->w = (int16_t)bw; e->h = (int16_t)bh; e->off = cused;
    uint8_t *dst = carena + cused; cused += (uint32_t)(bw * bh); cn++;
    for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) {
        float u0 = (x0 + i - gx) / k, u1 = (x0 + i + 1 - gx) / k, v0 = (y0 + j - gy) / k, v1 = (y0 + j + 1 - gy) / k;
        int a0 = (int)floorf(u0), a1 = (int)ceilf(u1), b0 = (int)floorf(v0), b1 = (int)ceilf(v1);
        float sum = 0, n = 0;
        for (int b = b0; b < b1; b++) for (int a = a0; a < a1; a++) { n += 1; if (a >= 0 && a < G->w && b >= 0 && b < G->h) sum += src[b * G->w + a]; }
        dst[j * bw + i] = (n > 0) ? (uint8_t)(sum / n + 0.5f) : 0;
    }
    return e;
}
void gfx_text(Gfx *g, float x, float y, float size, int bold, const char *t, uint32_t c) {
    float k = size * g->s / FONT_PX;               /* atlas px -> device px */
    float top = y * g->s, bot = (y + size * 1.6f) * g->s;
    if (bot < g->cy0 || top > g->cy1) return;      /* fully clipped: skip all glyph work */
    float pen = x * g->s, base = y * g->s + (bold ? FONT_BOLD_ASC : FONT_REG_ASC) * k;
    int by = (int)floorf(base + 0.5f); uint32_t ca = c >> 24;
    while (*t) {
        unsigned char ch = next_ch(&t); const GlyphInfo *G = gl(bold, ch);
        if (G->w) {
            const CEnt *e = glyph_get(bold, ch, k);
            if (e && e->w) {
                int gx0 = (int)floorf(pen + 0.5f) + e->x0, gy0 = by + e->y0; const uint8_t *cv = carena + e->off;
                int j0 = gy0 < g->cy0 ? g->cy0 - gy0 : 0, j1 = gy0 + e->h > g->cy1 ? g->cy1 - gy0 : e->h;
                int i0 = gx0 < 0 ? -gx0 : 0, i1 = gx0 + e->w > g->w ? g->w - gx0 : e->w;
                for (int j = j0; j < j1; j++) {
                    uint32_t *row = g->px + (size_t)(gy0 + j) * g->w + gx0; const uint8_t *cr = cv + j * e->w;
                    for (int i = i0; i < i1; i++) { int a = cr[i]; if (a) { a = (int)(a * ca / 255); row[i] = blend_a(row[i], c, a); } }
                }
            }
        }
        pen += G->adv * k;
    }
}
