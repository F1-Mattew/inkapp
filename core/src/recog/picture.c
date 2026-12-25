/*
 * picture.c - draws one line of handwriting for the readers that look at
 * pictures (ml/line_et.h). They learnt from scans and photos: the pen gets the
 * width of a ballpoint next to the writing, whatever it is on the page.
 */
#include "recog.h"

#include "../util/util.h"

#include <math.h>
#include <stdlib.h>

#define PEN    0.038f /* width of the pen, for writing 1 high */
#define MARGIN 0.16f  /* paper left and right, same unit */

static float to_segment(float x, float y, RPoint a, RPoint b)
{
	float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy;
	float u = l > 0 ? ((x - a.x) * dx + (y - a.y) * dy) / l : 0;
	u = u < 0 ? 0 : u > 1 ? 1 : u;
	return hypotf(x - a.x - u * dx, y - a.y - u * dy);
}

float *recog_picture(const RStroke *s, int ns, const RFrame *f, int *width)
{
	float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
	for (int i = 0; i < ns; i++)
		for (int k = 0; k < s[i].n; k++) {
			x0 = fminf(x0, s[i].pts[k].x), x1 = fmaxf(x1, s[i].pts[k].x);
			y0 = fminf(y0, s[i].pts[k].y), y1 = fmaxf(y1, s[i].pts[k].y);
		}
	*width = 0;
	if (!(x1 >= x0)) return NULL;
	/* a lone dash is not stretched to the height of a line */
	float tall = fmaxf(fmaxf(y1 - y0, 0.1f * (x1 - x0)), 1e-3f), pen = PEN * tall;
	y0 = (y0 + y1 - tall) / 2;
	float high = tall + pen, zy = f->height / (high * (1 + 2 * f->margin)), zx = zy * f->stretch;
	float ox = MARGIN * high + pen / 2, oy = f->margin * high + pen / 2;
	float wide = x1 - x0 + 2 * ox;
	int   room = f->max_width - f->grey;
	if (wide * zx > (float) room) zx = (float) room / wide;
	int ink = (int) lroundf(wide * zx), W = (ink + f->grey + 7) / 8 * 8, H = f->height;
	if (ink < 24) ink = 24;
	if (W < 32) W = 32;
	float *p = xcalloc((size_t) W * (size_t) H, sizeof(float));
	float  r = pen * zy / 2;
	for (int i = 0; i < ns; i++)
		for (int k = 0; k < s[i].n; k++) {
			const RPoint *q = &s[i].pts[k], *o = k ? q - 1 : q;
			RPoint        a = { (o->x - x0 + ox) * zx, (o->y - y0 + oy) * zy }, b = { (q->x - x0 + ox) * zx, (q->y - y0 + oy) * zy };
			int           xa = (int) floorf(fminf(a.x, b.x) - r) - 1, xb = (int) ceilf(fmaxf(a.x, b.x) + r) + 1;
			int           ya = (int) floorf(fminf(a.y, b.y) - r) - 1, yb = (int) ceilf(fmaxf(a.y, b.y) + r) + 1;
			for (int y = ya < 0 ? 0 : ya; y <= yb && y < H; y++)
				for (int x = xa < 0 ? 0 : xa; x <= xb && x < W; x++) {
					float in = r + 0.5f - to_segment((float) x + 0.5f, (float) y + 0.5f, a, b);
					float *v = &p[y * W + x];
					*v       = fmaxf(*v, in > 1 ? 1 : in < 0 ? 0 : in);
				}
		}
	if (f->grey)
		for (int y = 0; y < H; y++)
			for (int x = ink; x < W; x++) p[y * W + x] = 0.5f;
	*width = W;
	return p;
}
