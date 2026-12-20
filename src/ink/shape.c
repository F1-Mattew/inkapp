/* shape.c - see shape.h */
#include "shape.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	float x, y;
} V2;

static float dist(V2 a, V2 b) { return hypotf(a.x - b.x, a.y - b.y); }

/* Distance from p to the segment a-b. */
static float seg_dist(V2 p, V2 a, V2 b)
{
	float dx = b.x - a.x, dy = b.y - a.y;
	float l2 = dx * dx + dy * dy;
	float t  = l2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0;
	t        = t < 0 ? 0 : t > 1 ? 1 : t;
	return hypotf(a.x + t * dx - p.x, a.y + t * dy - p.y);
}

/* Douglas-Peucker: mark the points to keep between a and b (both kept). */
static void simplify(const V2 *p, int a, int b, float eps, bool *keep)
{
	if (b <= a + 1) return;
	float best = -1;
	int   bi   = -1;
	for (int i = a + 1; i < b; i++) {
		float d = seg_dist(p[i], p[a], p[b]);
		if (d > best) {
			best = d;
			bi   = i;
		}
	}
	if (best > eps) {
		keep[bi] = true;
		simplify(p, a, bi, eps, keep);
		simplify(p, bi, b, eps, keep);
	}
}

/* Drop corners that sit on a straight edge (e.g. where the pen started in the
 * middle of a side). Works on a closed polygon. Returns the new count. */
static int merge_straight(V2 *v, int n, float eps)
{
	bool changed = true;
	while (changed && n > 3) {
		changed = false;
		for (int i = 0; i < n; i++) {
			V2 prev = v[(i + n - 1) % n], next = v[(i + 1) % n];
			if (seg_dist(v[i], prev, next) < eps) {
				memmove(&v[i], &v[i + 1], (size_t) (n - i - 1) * sizeof(V2));
				n--;
				changed = true;
				break;
			}
		}
	}
	return n;
}

static InkPoint *make_points(const V2 *v, int n, uint8_t p)
{
	InkPoint *o = malloc((size_t) n * sizeof *o);
	if (!o) return NULL;
	for (int i = 0; i < n; i++) o[i] = (InkPoint) { (int16_t) lroundf(v[i].x), (int16_t) lroundf(v[i].y), p };
	return o;
}

/* Angle of a-b snapped to a multiple of 45 degrees when within 7 degrees. */
static float snap_angle(float ang)
{
	const float step = (float) M_PI / 4, tol = 7.0f * (float) M_PI / 180;
	float       k    = roundf(ang / step);
	return fabsf(ang - k * step) < tol ? k * step : ang;
}

static bool axis_aligned(V2 a, V2 b)
{
	float ang = fabsf(atan2f(b.y - a.y, b.x - a.x));
	float m   = fmodf(ang, (float) M_PI / 2);
	float tol = 12.0f * (float) M_PI / 180;
	return m < tol || (float) M_PI / 2 - m < tol;
}

ShapeKind shape_recognize(const InkPoint *pts, int n, InkPoint **out, int *nout)
{
	*out  = NULL;
	*nout = 0;
	if (n < 4) return SHAPE_NONE;

	V2   *p = malloc((size_t) n * sizeof *p);
	bool *k = calloc((size_t) n, sizeof *k);
	V2    v[8];
	if (!p || !k) {
		free(p);
		free(k);
		return SHAPE_NONE;
	}
	float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f, len = 0, psum = 0;
	for (int i = 0; i < n; i++) {
		p[i] = (V2) { pts[i].x, pts[i].y };
		minx = fminf(minx, p[i].x);
		maxx = fmaxf(maxx, p[i].x);
		miny = fminf(miny, p[i].y);
		maxy = fmaxf(maxy, p[i].y);
		psum += pts[i].p;
		if (i) len += dist(p[i - 1], p[i]);
	}
	uint8_t   pr   = (uint8_t) (psum / (float) n);
	float     diag = hypotf(maxx - minx, maxy - miny);
	float     gap  = dist(p[0], p[n - 1]);
	ShapeKind kind = SHAPE_NONE;
	if (diag < 30 || len < 40) goto done;

	if (gap > 0.25f * diag) {
		/* ---- open strokes: a line, or a few straight segments ---- */
		float tol  = fmaxf(0.06f * gap, 8);
		float worst = 0;
		for (int i = 1; i < n - 1; i++) worst = fmaxf(worst, seg_dist(p[i], p[0], p[n - 1]));
		if (worst < tol && len < 1.25f * gap) {
			float ang = snap_angle(atan2f(p[n - 1].y - p[0].y, p[n - 1].x - p[0].x));
			V2    c   = { (p[0].x + p[n - 1].x) / 2, (p[0].y + p[n - 1].y) / 2 };
			V2    e[2] = { { c.x - cosf(ang) * gap / 2, c.y - sinf(ang) * gap / 2 },
			               { c.x + cosf(ang) * gap / 2, c.y + sinf(ang) * gap / 2 } };
			*out  = make_points(e, 2, pr);
			*nout = 2;
			kind  = SHAPE_LINE;
			goto done;
		}
		float eps = fmaxf(0.05f * diag, 8);
		k[0] = k[n - 1] = true;
		simplify(p, 0, n - 1, eps, k);
		int nv = 0;
		for (int i = 0; i < n && nv < 8; i++)
			if (k[i]) v[nv++] = p[i];
		if (nv < 3 || nv > 5) goto done;
		for (int i = 1; i < nv; i++)
			if (dist(v[i - 1], v[i]) < 0.12f * diag) goto done;
		*out  = make_points(v, nv, pr);
		*nout = nv;
		kind  = SHAPE_POLYLINE;
		goto done;
	}

	/* ---- closed strokes ---- */
	{
		float eps = fmaxf(0.06f * diag, 8);
		int   far = 0;
		for (int i = 1; i < n; i++)
			if (dist(p[0], p[i]) > dist(p[0], p[far])) far = i;
		k[0] = k[far] = k[n - 1] = true;
		simplify(p, 0, far, eps, k);
		simplify(p, far, n - 1, eps, k);
		int nv = 0, total = 0;
		for (int i = 0; i < n - 1; i++) total += k[i];
		if (total <= 8) {
			for (int i = 0; i < n - 1; i++)
				if (k[i]) v[nv++] = p[i];
			nv = merge_straight(v, nv, eps);
		}

		/* how well does the bounding ellipse fit? */
		float cx = (minx + maxx) / 2, cy = (miny + maxy) / 2;
		float rx = fmaxf((maxx - minx) / 2, 1), ry = fmaxf((maxy - miny) / 2, 1);
		float err = 0;
		for (int i = 0; i < n; i++) err += fabsf(hypotf((p[i].x - cx) / rx, (p[i].y - cy) / ry) - 1);
		err /= (float) n;

		if (nv == 3 || nv == 4) {
			if (nv == 4 && axis_aligned(v[0], v[1]) && axis_aligned(v[1], v[2]) && axis_aligned(v[2], v[3]) &&
			    axis_aligned(v[3], v[0])) {
				/* average the corners into clean sides */
				float xs[4], ys[4];
				for (int i = 0; i < 4; i++) {
					xs[i] = v[i].x;
					ys[i] = v[i].y;
				}
				for (int i = 0; i < 4; i++)
					for (int j = i + 1; j < 4; j++) {
						if (xs[j] < xs[i]) { float t = xs[i]; xs[i] = xs[j]; xs[j] = t; }
						if (ys[j] < ys[i]) { float t = ys[i]; ys[i] = ys[j]; ys[j] = t; }
					}
				float l = (xs[0] + xs[1]) / 2, r = (xs[2] + xs[3]) / 2, t = (ys[0] + ys[1]) / 2, b = (ys[2] + ys[3]) / 2;
				V2    q[5] = { { l, t }, { r, t }, { r, b }, { l, b }, { l, t } };
				*out  = make_points(q, 5, pr);
				*nout = 5;
				kind  = SHAPE_RECT;
			} else {
				v[nv] = v[0];
				*out  = make_points(v, nv + 1, pr);
				*nout = nv + 1;
				kind  = nv == 3 ? SHAPE_TRIANGLE : SHAPE_QUAD;
			}
			goto done;
		}
		if (err < 0.14f) {
			bool circle = fabsf(rx - ry) < 0.15f * fmaxf(rx, ry);
			if (circle) rx = ry = (rx + ry) / 2;
			enum { SEG = 72 };
			V2 e[SEG + 1];
			for (int i = 0; i <= SEG; i++) {
				float a = (float) i * 2 * (float) M_PI / SEG;
				e[i]    = (V2) { cx + rx * cosf(a), cy + ry * sinf(a) };
			}
			*out  = make_points(e, SEG + 1, pr);
			*nout = SEG + 1;
			kind  = circle ? SHAPE_CIRCLE : SHAPE_ELLIPSE;
		}
	}
done:
	free(p);
	free(k);
	if (kind != SHAPE_NONE && !*out) kind = SHAPE_NONE;
	return kind;
}

const char *shape_name(ShapeKind k)
{
	static const char *names[] = { "none", "line", "polyline", "triangle", "rectangle", "quad", "ellipse", "circle" };
	return (unsigned) k < sizeof names / sizeof names[0] ? names[k] : "?";
}
