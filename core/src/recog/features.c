/*
 * features.c - a fixed-size description of a handwritten symbol.
 *
 * The symbol is scaled into a unit square (keeping its aspect ratio) and its
 * strokes are resampled at equal distances. Each small segment adds:
 *   - ink to a 16x16 map (blurred, so small shifts matter little);
 *   - its orientation (0, 45, 90, 135 degrees) to four 8x8 direction maps.
 * Eight numbers describe what the maps lose: aspect ratio, size compared to
 * the rest of the writing, and the number of strokes.
 *
 * The training script uses this exact code (through tools/recog/features.c)
 * so training and the device always agree.
 */
#include "recog.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int cmp_float(const void *a, const void *b)
{
	float x = *(const float *) a, y = *(const float *) b;
	return (x > y) - (x < y);
}

float recog_ref_height(const RStroke *s, int ns)
{
	if (ns <= 0) return 1;
	float *h = malloc(sizeof(float) * (size_t) ns);
	int    m = 0;
	float  big = 0;
	for (int i = 0; i < ns; i++) {
		if (s[i].n <= 0) continue;
		float y0 = s[i].pts[0].y, y1 = y0, x0 = s[i].pts[0].x, x1 = x0;
		for (int j = 1; j < s[i].n; j++) {
			if (s[i].pts[j].y < y0) y0 = s[i].pts[j].y;
			if (s[i].pts[j].y > y1) y1 = s[i].pts[j].y;
			if (s[i].pts[j].x < x0) x0 = s[i].pts[j].x;
			if (s[i].pts[j].x > x1) x1 = s[i].pts[j].x;
		}
		h[m++] = y1 - y0;
		if (x1 - x0 > big) big = x1 - x0;
		if (y1 - y0 > big) big = y1 - y0;
	}
	float r = 1;
	if (m > 0) {
		qsort(h, (size_t) m, sizeof(float), cmp_float);
		r = h[m / 2];
		/* flat strokes only (a minus sign): use their length */
		if (r < big * 0.15f) r = big * 0.5f;
	}
	free(h);
	return r > 1e-6f ? r : 1;
}

static void splat(float *map, int g, float u, float v, float w)
{
	float fx = u * g - 0.5f, fy = v * g - 0.5f;
	int   ix = (int) floorf(fx), iy = (int) floorf(fy);
	float ax = fx - ix, ay = fy - iy;
	for (int dy = 0; dy < 2; dy++)
		for (int dx = 0; dx < 2; dx++) {
			int x = ix + dx, y = iy + dy;
			if (x < 0 || y < 0 || x >= g || y >= g) continue;
			float k = (dx ? ax : 1 - ax) * (dy ? ay : 1 - ay);
			map[y * g + x] += w * k;
		}
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

int recog_features(const RStroke *s, int ns, float ref, float *out)
{
	memset(out, 0, sizeof(float) * RECOG_NFEAT);
	float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
	int   used = 0;
	for (int i = 0; i < ns; i++)
		for (int j = 0; j < s[i].n; j++) {
			const RPoint *p = &s[i].pts[j];
			if (p->x < x0) x0 = p->x;
			if (p->x > x1) x1 = p->x;
			if (p->y < y0) y0 = p->y;
			if (p->y > y1) y1 = p->y;
			used++;
		}
	if (!used) return RECOG_NFEAT;
	float w = x1 - x0, h = y1 - y0;
	float size = w > h ? w : h;
	if (size < 1e-6f) size = 1e-6f;
	/* a dot or a short dash should not fill the square */
	if (ref > 0 && size < ref * 0.3f) size = ref * 0.3f;
	float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
	float sc  = 0.84f / size; /* small margin around the symbol */
	float stp = size / 40;

	float *ink = out;
	float *dir = out + RECOG_GRID * RECOG_GRID;
	const int G = RECOG_GRID, D = RECOG_DGRID;

	for (int i = 0; i < ns; i++) {
		const RStroke *st = &s[i];
		if (st->n <= 0) continue;
		/* resample along the stroke */
		float px = st->pts[0].x, py = st->pts[0].y;
		float rest = 0;
		splat(ink, G, (px - cx) * sc + 0.5f, (py - cy) * sc + 0.5f, 1);
		for (int j = 1; j < st->n; j++) {
			float qx = st->pts[j].x, qy = st->pts[j].y;
			float dx = qx - px, dy = qy - py;
			float len = sqrtf(dx * dx + dy * dy);
			if (len < 1e-9f) continue;
			/* orientation weights for this segment */
			float ux = dx / len, uy = dy / len;
			float ang = atan2f(uy, ux); /* -pi..pi */
			if (ang < 0) ang += (float) M_PI;
			float  pos = ang / ((float) M_PI / 4); /* 0..4 */
			int    o0  = (int) floorf(pos) % 4;
			float  fo  = pos - floorf(pos);
			int    o1  = (o0 + 1) % 4;
			float  t   = stp - rest;
			while (t <= len) {
				float u = (px + dx * t / len - cx) * sc + 0.5f;
				float v = (py + dy * t / len - cy) * sc + 0.5f;
				splat(ink, G, u, v, 1);
				splat(dir + o0 * D * D, D, u, v, 1 - fo);
				splat(dir + o1 * D * D, D, u, v, fo);
				t += stp;
			}
			rest = len - (t - stp);
			px = qx;
			py = qy;
		}
	}
	/* blur the ink map (3x3) */
	float tmp[RECOG_GRID * RECOG_GRID];
	for (int y = 0; y < G; y++)
		for (int x = 0; x < G; x++) {
			float a = 0;
			for (int dy = -1; dy <= 1; dy++)
				for (int dx = -1; dx <= 1; dx++) {
					int xx = x + dx, yy = y + dy;
					if (xx < 0 || yy < 0 || xx >= G || yy >= G) continue;
					a += ink[yy * G + xx] * ((dx == 0 ? 2 : 1) * (dy == 0 ? 2 : 1));
				}
			tmp[y * G + x] = a;
		}
	float m = 0;
	for (int k = 0; k < G * G; k++)
		if (tmp[k] > m) m = tmp[k];
	for (int k = 0; k < G * G; k++) ink[k] = m > 0 ? tmp[k] / m : 0;
	m = 0;
	for (int k = 0; k < 4 * D * D; k++)
		if (dir[k] > m) m = dir[k];
	for (int k = 0; k < 4 * D * D; k++) dir[k] = m > 0 ? dir[k] / m : 0;

	float *ex = dir + 4 * D * D;
	float  r  = ref > 1e-6f ? ref : size;
	ex[0] = clampf(logf((w + r * 0.05f) / (h + r * 0.05f)) / 3, -1, 1);
	ex[1] = clampf(logf((h + r * 0.05f) / r) / 2, -1.5f, 1.5f);
	ex[2] = clampf(logf((w + r * 0.05f) / r) / 2, -1.5f, 1.5f);
	ex[3] = ns == 1;
	ex[4] = ns == 2;
	ex[5] = ns == 3;
	ex[6] = ns >= 4;
	ex[7] = 1; /* bias-like constant */
	return RECOG_NFEAT;
}
