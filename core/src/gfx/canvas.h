/*
 * canvas.h - an 8-bit grayscale drawing surface.
 *
 * Everything the app shows is first drawn into a Canvas (0 = black,
 * 255 = white). The platform layer then copies changed regions to the
 * e-ink screen. Drawing is clipped to `clip`.
 */
#ifndef MB_CANVAS_H
#define MB_CANVAS_H

#include "../util/util.h"

/* Gray levels tuned for e-ink: the panel shows 16 levels, so stick to these. */
enum {
	GRAY_BLACK = 0x00,
	GRAY_DARK  = 0x55,
	GRAY_MID   = 0x99,
	GRAY_LIGHT = 0xCC,
	GRAY_FAINT = 0xEE,
	GRAY_WHITE = 0xFF,
};

typedef struct {
	int      w, h;
	uint8_t *px;   /* w*h bytes, row-major, stride == w */
	uint8_t *tint; /* w*h bytes: 0 = plain gray, else a colour from palette.h */
	Rect     clip;
} Canvas;

Canvas *canvas_new(int w, int h);
void    canvas_free(Canvas *c);
void    canvas_reset_clip(Canvas *c);
void    canvas_set_clip(Canvas *c, Rect r); /* intersected with the canvas bounds */

void canvas_clear(Canvas *c, uint8_t v);
void canvas_fill_rect(Canvas *c, Rect r, uint8_t v);
void canvas_stroke_rect(Canvas *c, Rect r, int thickness, uint8_t v);
/* Rounded rectangle, filled and/or outlined (pass fill < 0 for no fill). */
void canvas_round_rect(Canvas *c, Rect r, int radius, int fill, int border, int border_v);
void canvas_hline(Canvas *c, int x0, int x1, int y, int thickness, uint8_t v);
void canvas_vline(Canvas *c, int x, int y0, int y1, int thickness, uint8_t v);

/* Blend value v into pixel (x, y) with coverage a (0..255). */
static inline void canvas_blend(Canvas *c, int x, int y, uint8_t v, unsigned a)
{
	if (x < c->clip.x || y < c->clip.y || x >= c->clip.x + c->clip.w || y >= c->clip.y + c->clip.h) return;
	uint8_t *p = &c->px[y * c->w + x];
	*p         = (uint8_t) ((*p * (255u - a) + v * a + 127u) / 255u);
}

/* Anti-aliased filled disc centred on a sub-pixel position (in 1/16 px). */
void canvas_disc(Canvas *c, float cx, float cy, float r, uint8_t v);
/* Anti-aliased thick line with round caps. */
void canvas_line(Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t v);
/* Ink lines: gray value v plus a colour tint (0 = none) on the pixels they cover. */
void canvas_ink_line(Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t v, uint8_t tint, bool darken_only);
/* Does the rectangle contain coloured pixels? */
bool canvas_has_tint(const Canvas *c, Rect r);
void canvas_dashed_line(Canvas *c, float x0, float y0, float x1, float y1, float width, float dash, uint8_t v);
/* Draw an 8-bit coverage bitmap (e.g. a glyph) with colour v. */
void canvas_alpha_blit(Canvas *c, const uint8_t *alpha, int aw, int ah, int stride, int x, int y, uint8_t v);
/* Copy a rectangle from another canvas of the same size. */
void canvas_copy_rect(Canvas *dst, const Canvas *src, Rect r);
/* What the fast waveform can show of c in r. It draws black and white only, and
 * leaves a pixel as it was when asked for gray: sent as they are, soft edges and
 * gray lines would never appear and the old picture would show through them. So
 * the pixels that change become black or white in `shown` (gray areas become
 * dots), and the others keep their gray. Returns the part of `shown` to send. */
Rect canvas_show_fast(Canvas *shown, const Canvas *c, Rect r);

#endif
