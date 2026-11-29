/* Tiny software renderer. Logical units are dp; everything is multiplied by g->s.
 * Pixels are 0xAARRGGBB on host, 0xAABBGGRR (RGBA_8888 bytes) on Android (QUELL_ABGR),
 * so no per-pixel swizzle is needed before handing the frame to the window. */
#ifndef QUELL_GFX_H
#define QUELL_GFX_H
#include <stdint.h>
typedef struct { uint32_t *px; int w, h; float s; int cy0, cy1; /* clip rows in pixels */ } Gfx;
#ifdef QUELL_ABGR
#define RGB(r, g, b) (0xFF000000u | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#define RGBA(r, g, b, a) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(r))
#else
#define RGB(r, g, b) (0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define RGBA(r, g, b, a) (((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#endif
#define WITH_ALPHA(c, a) (((c) & 0x00FFFFFFu) | ((uint32_t)(a) << 24))   /* layout independent */
void  gfx_clear(Gfx *g, uint32_t c);
void  gfx_clip(Gfx *g, float y0_dp, float y1_dp);          /* vertical clip, dp */
void  gfx_rect(Gfx *g, float x, float y, float w, float h, float r, uint32_t c); /* rounded, AA */
void  gfx_ring(Gfx *g, float cx, float cy, float rad, float thick, float frac, uint32_t track, uint32_t fill);
void  gfx_text(Gfx *g, float x, float y, float size, int bold, const char *s, uint32_t c); /* y = top of line */
float gfx_text_w(float size, int bold, const char *s);
#endif
