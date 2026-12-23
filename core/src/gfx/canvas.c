/* canvas.c - see canvas.h */
#include "canvas.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

Canvas *canvas_new(int w, int h)
{
	Canvas *c = xcalloc(1, sizeof *c);
	c->w      = w;
	c->h      = h;
	c->px     = xmalloc((size_t) w * (size_t) h);
	memset(c->px, 0xFF, (size_t) w * (size_t) h);
	c->tint = xcalloc((size_t) w * (size_t) h, 1);
	canvas_reset_clip(c);
	return c;
}

void canvas_free(Canvas *c)
{
	if (!c) return;
	free(c->px);
	free(c->tint);
	free(c);
}

void canvas_reset_clip(Canvas *c) { c->clip = rect_make(0, 0, c->w, c->h); }
void canvas_set_clip(Canvas *c, Rect r) { c->clip = rect_intersect(r, rect_make(0, 0, c->w, c->h)); }

void canvas_clear(Canvas *c, uint8_t v) { canvas_fill_rect(c, rect_make(0, 0, c->w, c->h), v); }

void canvas_fill_rect(Canvas *c, Rect r, uint8_t v)
{
	r = rect_intersect(r, c->clip);
	if (rect_empty(r)) return;
	for (int y = r.y; y < r.y + r.h; y++) {
		memset(&c->px[y * c->w + r.x], v, (size_t) r.w);
		memset(&c->tint[y * c->w + r.x], 0, (size_t) r.w);
	}
}

bool canvas_has_tint(const Canvas *c, Rect r)
{
	r = rect_intersect(r, rect_make(0, 0, c->w, c->h));
	for (int y = r.y; y < r.y + r.h; y++) {
		const uint8_t *t = &c->tint[y * c->w + r.x];
		for (int x = 0; x < r.w; x++)
			if (t[x]) return true;
	}
	return false;
}

void canvas_stroke_rect(Canvas *c, Rect r, int t, uint8_t v)
{
	canvas_fill_rect(c, rect_make(r.x, r.y, r.w, t), v);
	canvas_fill_rect(c, rect_make(r.x, r.y + r.h - t, r.w, t), v);
	canvas_fill_rect(c, rect_make(r.x, r.y, t, r.h), v);
	canvas_fill_rect(c, rect_make(r.x + r.w - t, r.y, t, r.h), v);
}

void canvas_hline(Canvas *c, int x0, int x1, int y, int t, uint8_t v)
{
	if (x1 < x0) {
		int s = x0;
		x0    = x1;
		x1    = s;
	}
	canvas_fill_rect(c, rect_make(x0, y - t / 2, x1 - x0 + 1, t), v);
}
void canvas_vline(Canvas *c, int x, int y0, int y1, int t, uint8_t v)
{
	if (y1 < y0) {
		int s = y0;
		y0    = y1;
		y1    = s;
	}
	canvas_fill_rect(c, rect_make(x - t / 2, y0, t, y1 - y0 + 1), v);
}

/* Coverage of a pixel by a rounded rectangle, sampled 4x4. */
static unsigned rr_coverage(int px, int py, Rect r, int rad)
{
	unsigned hits = 0;
	for (int sy = 0; sy < 4; sy++)
		for (int sx = 0; sx < 4; sx++) {
			float x = px + (sx + 0.5f) / 4.0f, y = py + (sy + 0.5f) / 4.0f;
			float cx = MB_CLAMP(x, r.x + rad, r.x + r.w - rad);
			float cy = MB_CLAMP(y, r.y + rad, r.y + r.h - rad);
			float dx = x - cx, dy = y - cy;
			if (dx * dx + dy * dy <= (float) rad * rad && x >= r.x && y >= r.y && x <= r.x + r.w && y <= r.y + r.h) hits++;
		}
	return hits * 255u / 16u;
}

void canvas_round_rect(Canvas *c, Rect r, int rad, int fill, int border, int border_v)
{
	if (rect_empty(r)) return;
	rad = MB_MIN(rad, MB_MIN(r.w, r.h) / 2);
	Rect inner = rect_inset(r, border);
	int  irad  = MB_MAX(rad - border, 0);
	Rect area  = rect_intersect(r, c->clip);
	for (int y = area.y; y < area.y + area.h; y++) {
		/* Fast path: rows away from the corners. */
		bool mid = y >= r.y + rad && y < r.y + r.h - rad;
		for (int x = area.x; x < area.x + area.w; x++) {
			bool near_corner = !mid && (x < r.x + rad || x >= r.x + r.w - rad);
			unsigned outer = near_corner ? rr_coverage(x, y, r, rad) : 255u;
			if (!outer) continue;
			unsigned in;
			if (border <= 0) in = 255u;
			else {
				bool inside_box = rect_contains(inner, x, y);
				bool inner_corner = inside_box && (y < inner.y + irad || y >= inner.y + inner.h - irad) &&
				                    (x < inner.x + irad || x >= inner.x + inner.w - irad);
				in = !inside_box ? 0u : inner_corner ? rr_coverage(x, y, inner, irad) : 255u;
			}
			/* Border part = outer - inner; fill part = inner. */
			if (border > 0 && outer > in) canvas_blend(c, x, y, (uint8_t) border_v, outer - in);
			if (fill >= 0 && in) canvas_blend(c, x, y, (uint8_t) fill, border > 0 ? in : outer);
		}
	}
}

void canvas_disc(Canvas *c, float cx, float cy, float r, uint8_t v)
{
	int x0 = (int) floorf(cx - r - 1), x1 = (int) ceilf(cx + r + 1);
	int y0 = (int) floorf(cy - r - 1), y1 = (int) ceilf(cy + r + 1);
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
			float d  = sqrtf(dx * dx + dy * dy);
			float a  = r + 0.5f - d;
			if (a <= 0) continue;
			if (a > 1) a = 1;
			canvas_blend(c, x, y, v, (unsigned) (a * 255.0f));
		}
}

/* Distance from point p to segment ab. */
static float seg_dist(float px, float py, float ax, float ay, float bx, float by)
{
	float dx = bx - ax, dy = by - ay;
	float l2 = dx * dx + dy * dy;
	float t  = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
	t        = MB_CLAMP(t, 0.0f, 1.0f);
	float qx = ax + t * dx - px, qy = ay + t * dy - py;
	return sqrtf(qx * qx + qy * qy);
}

static void line_impl(Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t v, bool darken_only, int tint)
{
	float r  = width / 2.0f;
	int   bx0 = (int) floorf(MB_MIN(x0, x1) - r - 1), bx1 = (int) ceilf(MB_MAX(x0, x1) + r + 1);
	int   by0 = (int) floorf(MB_MIN(y0, y1) - r - 1), by1 = (int) ceilf(MB_MAX(y0, y1) + r + 1);
	bx0 = MB_MAX(bx0, c->clip.x);
	by0 = MB_MAX(by0, c->clip.y);
	bx1 = MB_MIN(bx1, c->clip.x + c->clip.w - 1);
	by1 = MB_MIN(by1, c->clip.y + c->clip.h - 1);
	for (int y = by0; y <= by1; y++)
		for (int x = bx0; x <= bx1; x++) {
			float d = seg_dist(x + 0.5f, y + 0.5f, x0, y0, x1, y1);
			float a = r + 0.5f - d;
			if (a <= 0) continue;
			if (a > 1) a = 1;
			/* Overlapping segments of one stroke must not stack: dark lines keep the
			 * darkest value, light lines (on dark backgrounds) the lightest. */
			uint8_t *p   = &c->px[y * c->w + x];
			unsigned cov = (unsigned) (a * 255.0f);
			bool wrote = false;
			if (v < *p || darken_only) {
				uint8_t nv = (uint8_t) ((255u * (255u - cov) + v * cov) / 255u);
				if (nv < *p) *p = nv, wrote = true;
			} else {
				uint8_t nv = (uint8_t) ((v * cov) / 255u);
				if (nv > *p) *p = nv, wrote = true;
			}
			if (tint >= 0 && wrote && cov >= 128) c->tint[y * c->w + x] = (uint8_t) tint;
		}
}

void canvas_line(Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t v)
{
	line_impl(c, x0, y0, x1, y1, width, v, false, -1);
}

void canvas_ink_line(Canvas *c, float x0, float y0, float x1, float y1, float width, uint8_t v, uint8_t tint, bool darken_only)
{
	line_impl(c, x0, y0, x1, y1, width, v, darken_only, tint);
}

void canvas_dashed_line(Canvas *c, float x0, float y0, float x1, float y1, float width, float dash, uint8_t v)
{
	float dx = x1 - x0, dy = y1 - y0;
	float len = sqrtf(dx * dx + dy * dy);
	if (len < 1) return;
	for (float t = 0; t < len; t += 2 * dash) {
		float t1 = MB_MIN(t + dash, len);
		canvas_line(c, x0 + dx * t / len, y0 + dy * t / len, x0 + dx * t1 / len, y0 + dy * t1 / len, width, v);
	}
}

void canvas_alpha_blit(Canvas *c, const uint8_t *alpha, int aw, int ah, int stride, int x, int y, uint8_t v)
{
	Rect r = rect_intersect(rect_make(x, y, aw, ah), c->clip);
	for (int yy = r.y; yy < r.y + r.h; yy++) {
		const uint8_t *row = alpha + (yy - y) * stride;
		for (int xx = r.x; xx < r.x + r.w; xx++) {
			unsigned a = row[xx - x];
			if (a) canvas_blend(c, xx, yy, v, a);
		}
	}
}

void canvas_copy_rect(Canvas *dst, const Canvas *src, Rect r)
{
	r = rect_intersect(r, rect_make(0, 0, dst->w, dst->h));
	for (int y = r.y; y < r.y + r.h; y++) {
		memcpy(&dst->px[y * dst->w + r.x], &src->px[y * src->w + r.x], (size_t) r.w);
		memcpy(&dst->tint[y * dst->w + r.x], &src->tint[y * src->w + r.x], (size_t) r.w);
	}
}

/* The soft edge of a letter or a black line is cut at the middle; other grays
 * become dots (4x4 ordered dithering, whose pattern stays in place from one frame
 * to the next), so that a gray line does not turn as strong as a black one. */
static uint8_t black_or_white(const Canvas *c, int x, int y)
{
	static const uint8_t BAYER[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	enum { INK = 0x30 };
	const uint8_t *p    = c->px + (size_t) y * (size_t) c->w + x;
	bool           edge = (x > 0 && p[-1] < INK) || (x + 1 < c->w && p[1] < INK) || (y > 0 && p[-c->w] < INK) || (y + 1 < c->h && p[c->w] < INK);
	return *p > (edge ? 127 : BAYER[y & 3][x & 3] * 16 + 8) ? GRAY_WHITE : GRAY_BLACK;
}

Rect canvas_show_fast(Canvas *shown, const Canvas *c, Rect r)
{
	r      = rect_intersect(r, rect_make(0, 0, c->w, c->h));
	int x0 = r.x + r.w, x1 = -1, y0 = -1, y1 = -1;
	for (int y = r.y; y < r.y + r.h; y++) {
		size_t row = (size_t) y * (size_t) c->w;
		if (!memcmp(c->px + row + r.x, shown->px + row + r.x, (size_t) r.w) && !memcmp(c->tint + row + r.x, shown->tint + row + r.x, (size_t) r.w)) continue;
		for (int x = r.x; x < r.x + r.w; x++) {
			if (c->px[row + x] == shown->px[row + x] && c->tint[row + x] == shown->tint[row + x]) continue;
			uint8_t v = black_or_white(c, x, y);
			if (shown->px[row + x] == v && !shown->tint[row + x]) continue;
			shown->px[row + x]   = v;
			shown->tint[row + x] = 0;
			x0 = MB_MIN(x0, x), x1 = MB_MAX(x1, x);
			if (y0 < 0) y0 = y;
			y1 = y;
		}
	}
	return x1 < 0 ? rect_make(0, 0, 0, 0) : rect_make(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}
