/*
 * gradients.c - labs on functions of two variables, drawn as maps.
 *
 * gradient-arrow: turn the arrow so that it climbs fastest.
 *   1: round hills and bowls; 2: stretched ones, where the way up is not the
 *   way to the top; 3: a hill and a basin. Exploring (play): drag the point.
 * steepest: tap the point where the slope is steepest.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>

#define UNIT 92
#define ARROW 1.5 /* its length on the map, in units */

/* t[]: the land, then the points */
enum { KIND, SIGN, CX, CY, WX, WY, TILT, PX, PY, BEST = PX + 8 };
enum { K_QUADRATIC, K_TWO };

static double height(const Lab *l, double x, double y)
{
	const double *t = l->t;
	double        X = x - t[CX], Y = y - t[CY];
	if (t[KIND] == K_TWO) return t[SIGN] * (6 * exp(-(X * X + Y * Y) / 5) - 5 * exp(-((X + 4.6) * (X + 4.6) + (Y - 0.6) * (Y - 0.6)) / 5));
	double u = X * cos(t[TILT]) + Y * sin(t[TILT]), w = -X * sin(t[TILT]) + Y * cos(t[TILT]);
	return t[SIGN] * (u * u / t[WX] + w * w / t[WY]);
}

static void slope(const Lab *l, double x, double y, double *gx, double *gy)
{
	const double e = 1e-4;
	*gx = (height(l, x + e, y) - height(l, x - e, y)) / (2 * e);
	*gy = (height(l, x, y + e) - height(l, x, y - e)) / (2 * e);
}

static void make_land(Lab *l, int level, uint32_t *rng)
{
	double *t = l->t;
	t[SIGN]   = lab_rand(rng, 0, 1) ? 1 : -1;
	t[KIND]   = level >= 3 ? K_TWO : K_QUADRATIC;
	t[CX]     = level >= 3 ? 2 + lab_rand(rng, 0, 4) * 0.25 : lab_rand(rng, -8, 8) * 0.25;
	t[CY]     = lab_rand(rng, -4, 4) * 0.25;
	t[WX] = t[WY] = 4;
	t[TILT]       = 0;
	if (level == 2) {
		t[WX]   = 10;
		t[WY]   = 1.6;
		t[TILT] = lab_rand_nz(rng, -3, 3) * 0.2;
	}
}

/* The map: lines of equal height with their heights written on them. */
static void draw_map(const Lab *l, LabView *v)
{
	UI *ui = v->ui;
	lab_plot_square(v, UNIT);
	bool   two = l->t[KIND] == K_TWO;
	double lo  = two ? -6 : l->t[SIGN] > 0 ? 1 : -16;
	int    n   = two ? 13 : 16;
	lab_contours(v, height, l, lo, 1, n);
	int px = dp(ui, FS_SMALL);
	for (int row = 0; row < 2; row++) {
		double y    = row ? -2.0 : 2.0;
		float  last = -1000;
		double prev = height(l, v->plot.xmin, y);
		for (float X = (float) v->plot.box.x + 4; X < (float) (v->plot.box.x + v->plot.box.w); X += 4) {
			double h = height(l, plot_wx(&v->plot, X), y), f = floor(MB_MAX(h, prev));
			bool   crossed = f > MB_MIN(h, prev) && f >= lo && f < lo + n;
			prev = h;
			if (!crossed || X - last < (float) dp(ui, 120) || X < (float) (v->plot.box.x + dp(ui, 40)) || X > (float) (v->plot.box.x + v->plot.box.w - dp(ui, 130))) continue;
			char buf[16];
			plot_number(buf, sizeof buf, f);
			float w = text_width(FONT_SANS, px, buf);
			int   Y = (int) plot_y(&v->plot, y) + px * 35 / 100;
			canvas_fill_rect(ui->c, rect_make((int) (X - w / 2) - 4, Y - px, (int) w + 8, px + dp(ui, 6)), GRAY_WHITE);
			draw_text(ui->c, FONT_SANS, px, X - w / 2, Y, buf, GRAY_BLACK);
			last = X;
		}
	}
}

/* ---- gradient-arrow -------------------------------------------------------------- */

static int none(const Lab *l) { return 0; }

static void ga_make(Lab *l, uint32_t *rng)
{
	double gx, gy, off;
	do {
		make_land(l, l->level, rng);
		l->t[PX] = lab_rand(rng, -17, 17) * 0.25;
		l->t[PY] = lab_rand(rng, -6, 6) * 0.25;
		slope(l, l->t[PX], l->t[PY], &gx, &gy);
		/* on a stretched hill, the way up must clearly not be the way to the top */
		double tx = l->t[SIGN] * (l->t[PX] - l->t[CX]), ty = l->t[SIGN] * (l->t[PY] - l->t[CY]);
		off = fabs(atan2(gx * ty - gy * tx, gx * tx + gy * ty));
	} while (hypot(gx, gy) < 0.8 || (l->level == 2 && off < 0.45));
	if (l->play) {
		l->p[0] = l->t[PX];
		l->p[1] = l->t[PY];
		return;
	}
	double start = atan2(gy, gx) + lab_rand_nz(rng, -2, 2) * 1.1; /* 63 to 126 degrees off */
	l->p[0]      = cos(start);
	l->p[1]      = sin(start);
}

static void ga_solve(const Lab *l, double *p)
{
	double gx, gy;
	slope(l, l->t[PX], l->t[PY], &gx, &gy);
	double n = hypot(gx, gy);
	p[0]     = gx / n;
	p[1]     = gy / n;
}

/* 15 degrees is accepted */
static double ga_error(const Lab *l)
{
	double g[2];
	ga_solve(l, g);
	double angle = fabs(atan2(g[0] * l->p[1] - g[1] * l->p[0], g[0] * l->p[0] + g[1] * l->p[1]));
	return angle / (15 * M_PI / 180);
}

static void ga_draw(const Lab *l, LabView *v)
{
	draw_map(l, v);
	Canvas *c = v->ui->c;
	double  x = l->play ? l->p[0] : l->t[PX], y = l->play ? l->p[1] : l->t[PY], gx, gy;
	slope(l, x, y, &gx, &gy);
	if (l->play) {
		/* as long as the slope is steep, but always on the map */
		double k = MB_MIN(1.0, 2.2 / MB_MAX(hypot(gx, gy), 1e-9));
		lab_arrow(v, x, y, x + k * gx, y + k * gy, 9, GRAY_BLACK);
		lab_handle(v, 0, x, y);
		char tex[80];
		snprintf(tex, sizeof tex, "$\\nabla f = (%.1f, %.1f)$", fabs(gx) < 0.05 ? 0 : gx, fabs(gy) < 0.05 ? 0 : gy);
		lab_math(v, tex);
		return;
	}
	double n = hypot(gx, gy), m = hypot(l->p[0], l->p[1]);
	if (v->reveal) lab_arrow(v, x, y, x + ARROW * gx / n, y + ARROW * gy / n, 10, GRAY_BLACK);
	double ex = x + ARROW * l->p[0] / m, ey = y + ARROW * l->p[1] / m;
	lab_arrow(v, x, y, ex, ey, v->reveal ? 5 : 9, v->reveal ? GRAY_MID : GRAY_BLACK);
	canvas_disc(c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(v->ui, 14), GRAY_BLACK);
	if (!v->reveal) lab_handle(v, 0, ex, ey);
}

static void ga_drag(Lab *l, int spot, double x, double y)
{
	if (l->play) {
		l->p[0] = MB_CLAMP(x, -5.8, 5.8);
		l->p[1] = MB_CLAMP(y, -2.8, 2.8);
		return;
	}
	double dx = x - l->t[PX], dy = y - l->t[PY], n = hypot(dx, dy);
	if (n < 0.2) return; /* no direction there */
	l->p[0] = dx / n;
	l->p[1] = dy / n;
}

const LabDef LAB_GRADIENT_ARROW = {
	.id = "gradient-arrow", .levels = 3, .height = 580, .nparams = none, .make = ga_make, .solve = ga_solve, .error = ga_error,
	.draw = ga_draw, .drag = ga_drag,
};

/* ---- steepest ----------------------------------------------------------------------- */

static double steepness(const Lab *l, int i)
{
	double gx, gy;
	slope(l, l->t[PX + 2 * i], l->t[PY + 2 * i], &gx, &gy);
	return hypot(gx, gy);
}

static void st_make(Lab *l, uint32_t *rng)
{
	bool good;
	do {
		make_land(l, l->level + 1, rng);
		good        = true;
		double best = 0, second = 0;
		for (int i = 0; i < 4; i++) {
			l->t[PX + 2 * i] = lab_rand(rng, -10, 10) * 0.5;
			l->t[PY + 2 * i] = lab_rand(rng, -2, 2);
			for (int j = 0; j < i; j++)
				good &= hypot(l->t[PX + 2 * i] - l->t[PX + 2 * j], l->t[PY + 2 * i] - l->t[PY + 2 * j]) > 1.8;
			double s = steepness(l, i);
			if (s > best) second = best, best = s, l->t[BEST] = i;
			else if (s > second) second = s;
		}
		good &= best > 1.5 * second && best > 1;
	} while (!good);
	l->p[0] = -1;
}

static void   st_solve(const Lab *l, double *p) { p[0] = l->t[BEST]; }
static double st_error(const Lab *l) { return l->p[0] == l->t[BEST] ? 0 : 9; }

static void st_draw(const Lab *l, LabView *v)
{
	draw_map(l, v);
	for (int i = 0; i < 4; i++) {
		double x = l->t[PX + 2 * i], y = l->t[PY + 2 * i], gx, gy;
		float  X = plot_x(&v->plot, x), Y = plot_y(&v->plot, y);
		bool   on = v->reveal ? i == (int) l->t[BEST] : i == (int) l->p[0];
		if (v->reveal) {
			slope(l, x, y, &gx, &gy);
			double k = 1.8 / steepness(l, (int) l->t[BEST]);
			lab_arrow(v, x, y, x + k * gx, y + k * gy, 7, GRAY_BLACK);
		}
		int s = dp(v->ui, 66);
		Rect r = rect_make((int) X - s / 2, (int) Y - s / 2, s, s);
		canvas_round_rect(v->ui->c, r, s / 2, on ? GRAY_BLACK : GRAY_WHITE, dp(v->ui, 4), GRAY_BLACK);
		draw_text_centered(v->ui->c, FONT_SANS_BOLD, dp(v->ui, FS_LABEL), r, (char[2]) { (char) ('A' + i), 0 }, on ? GRAY_WHITE : GRAY_BLACK);
		lab_tap_spot(v, i, x, y);
	}
}

static void st_tap(Lab *l, int spot) { l->p[0] = spot; }

const LabDef LAB_STEEPEST = {
	.id = "steepest", .levels = 2, .height = 580, .nparams = none, .make = st_make, .solve = st_solve, .error = st_error,
	.draw = st_draw, .tap = st_tap,
};
