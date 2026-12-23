/*
 * gradients.c - labs on functions of two variables, drawn as maps.
 *
 * gradient-arrow: turn the arrow so that it climbs fastest.
 *   1: round hills and bowls; 2: stretched ones, where the way up is not the
 *   way to the top; 3: a hill and a basin. Exploring (play): drag the point.
 * steepest: tap the point where the slope is steepest.
 *   1: one hill; 2: a hill and a basin.
 * partial: 1: the two derivatives of a formula, then at a point, six cells;
 *   2: of a loss with two examples. Exploring: the two slices through a point.
 * directional: turn the arrow until the slope along it is the one asked.
 *   1: the gradient is drawn; 2: it is not; 3: three cells.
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

/* The arrow the learner turns. Its tip stops short of the handle, which would hide half of it. */
static void turned_arrow(LabView *v, double x, double y, double ex, double ey, int width)
{
	float dx = plot_x(&v->plot, ex) - plot_x(&v->plot, x), dy = plot_y(&v->plot, ey) - plot_y(&v->plot, y);
	double k = 1 - dp(v->ui, 30) / fmax(hypot(dx, dy), dp(v->ui, 60));
	lab_arrow(v, x, y, x + k * (ex - x), y + k * (ey - y), width, GRAY_BLACK);
	lab_handle(v, 0, ex, ey);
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
	if (v->reveal) lab_arrow(v, x, y, ex, ey, 5, GRAY_MID);
	else turned_arrow(v, x, y, ex, ey, 9);
	canvas_disc(c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(v->ui, 14), GRAY_BLACK);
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

/* ---- partial ---------------------------------------------------------------------------- */

/* t[], when not exploring: 1: f = a x^2 + b xy + c y^2, then the point;
 * 2: two examples (x, t) of the loss (wx + b - t)^2 + ..., then w and b */
enum { PA_F, PA_AT = 4 };

static int pa_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int pa_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 6 : 4; }

static void pa_solve(const Lab *l, double *p)
{
	const double *t = l->t, x = t[PA_AT], y = t[PA_AT + 1];
	if (l->level == 1) {
		p[0] = 2 * t[0], p[1] = t[1], p[2] = t[1], p[3] = 2 * t[2];
		p[4] = p[0] * x + p[1] * y, p[5] = p[2] * x + p[3] * y;
	} else {
		p[0] = x * t[0] + y - t[1], p[1] = x * t[2] + y - t[3];
		p[2] = 2 * (p[0] * t[0] + p[1] * t[2]), p[3] = 2 * (p[0] + p[1]);
	}
}

static void pa_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, r[LAB_P];
	if (l->play) {
		make_land(l, 3, rng);
		t[SIGN] = 1;
		l->p[0] = 1, l->p[1] = 1;
		return;
	}
	bool fits;
	do {
		for (int i = 0; i < 4; i++) t[i] = lab_rand_nz(rng, -5, 5);
		t[PA_AT] = lab_rand_nz(rng, -3, 3), t[PA_AT + 1] = lab_rand_nz(rng, -3, 3);
		if (l->level == 2) t[0] = lab_rand(rng, 1, 2), t[2] = lab_rand(rng, 3, 4);
		pa_solve(l, r);
		fits = l->level == 1 || (r[0] && r[1] && fabs(r[2]) <= 60);
	} while (!fits);
}

static double pa_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* What is seen when one of the variables stays put */
static double slice_x(const void *arg, double x) { return height(arg, x, ((const Lab *) arg)->p[1]); }
static double slice_y(const void *arg, double y) { return height(arg, ((const Lab *) arg)->p[0], y); }

static void pa_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	Rect          whole = v->plot.box, clip = ui->c->clip;
	char          tex[200], a[90];
	if (l->play) {
		double x = l->p[0], y = l->p[1], g[2];
		int    w = whole.w * 11 / 20, gap = dp(ui, 20);
		slope(l, x, y, &g[0], &g[1]);
		v->plot.box.w = w;
		canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
		lab_plot(v, -5.5, 5.5, -4.5, 4.5);
		lab_contours(v, height, l, -6, 1, 13);
		float X = plot_x(&v->plot, x), Y = plot_y(&v->plot, y);
		canvas_line(ui->c, (float) whole.x, Y, (float) (whole.x + w), Y, (float) dp(ui, 6), GRAY_BLACK);
		canvas_dashed_line(ui->c, X, (float) whole.y, X, (float) (whole.y + whole.h), (float) dp(ui, 6), (float) dp(ui, 16), GRAY_BLACK);
		lab_handle(v, 0, x, y);
		for (int k = 0; k < 2; k++) {
			double at = l->p[k], h = height(l, x, y);
			v->plot.box = rect_make(whole.x + w + gap, whole.y + k * (whole.h / 2 + gap / 2), whole.w - w - gap, whole.h / 2 - gap / 2);
			canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
			lab_plot(v, k ? -4.5 : -5.5, k ? 4.5 : 5.5, -6, 11);
			canvas_hline(ui->c, v->plot.box.x, v->plot.box.x + v->plot.box.w, (int) plot_y(&v->plot, 0), dp(ui, 2), GRAY_MID);
			plot_curve(ui, &v->plot, k ? slice_y : slice_x, l, dp(ui, 6), k ? dp(ui, 16) : 0, GRAY_BLACK);
			canvas_line(ui->c, plot_x(&v->plot, at - 1.5), plot_y(&v->plot, h - 1.5 * g[k]), plot_x(&v->plot, at + 1.5), plot_y(&v->plot, h + 1.5 * g[k]), (float) dp(ui, 7), GRAY_MID);
			canvas_disc(ui->c, plot_x(&v->plot, at), plot_y(&v->plot, h), (float) dp(ui, 14), GRAY_BLACK);
			snprintf(tex, sizeof tex, "$\\frac{\\partial f}{\\partial %c} = %.1f$", k ? 'y' : 'x', fabs(g[k]) < 0.05 ? 0 : g[k]);
			lab_math(v, tex);
		}
		canvas_set_clip(ui->c, clip);
		return;
	}
	double right[LAB_P];
	pa_solve(l, right);
	lab_plot_page(v);
	if (l->level == 1) {
		static const char *const x[] = { "x^2", "xy", "y^2" };
		lab_sum(a, sizeof a, t, x, 3);
		snprintf(tex, sizeof tex, "$f(x, y) = %s$", a);
		lab_label(v, 540, 70, tex);
		for (int k = 0; k < 2; k++) {
			double y = 210 + 120 * k;
			snprintf(tex, sizeof tex, "$\\frac{\\partial f}{\\partial %c} =$", k ? 'y' : 'x');
			lab_label(v, 260, y, tex);
			lab_cell(v, l, 2 * k, lab_box(v, 420, y, 170, 92), right[2 * k]);
			lab_label(v, 555, y, "$x \\;+$");
			lab_cell(v, l, 2 * k + 1, lab_box(v, 700, y, 170, 92), right[2 * k + 1]);
			lab_label(v, 810, y, "$y$");
		}
		snprintf(tex, sizeof tex, "$\\nabla f(%g, %g) =$", t[PA_AT], t[PA_AT + 1]);
		lab_label(v, 330, 470, tex);
		lab_cell(v, l, 4, lab_box(v, 570, 470, 170, 92), right[4]);
		lab_cell(v, l, 5, lab_box(v, 770, 470, 170, 92), right[5]);
		return;
	}
	lab_label(v, 540, 55, "$L = (w x_1 + b - t_1)^2 + (w x_2 + b - t_2)^2$");
	snprintf(tex, sizeof tex, "$x_1 = %g \\quad t_1 = %g \\qquad x_2 = %g \\quad t_2 = %g \\qquad w = %g \\quad b = %g$", t[0], t[1], t[2], t[3], t[PA_AT], t[PA_AT + 1]);
	lab_label(v, 540, 145, tex);
	static const char *const name[] = { "$w x_1 + b - t_1 =$", "$w x_2 + b - t_2 =$", "$\\frac{\\partial L}{\\partial w} =$", "$\\frac{\\partial L}{\\partial b} =$" };
	for (int k = 0; k < 4; k++) {
		double x = k < 2 ? 470 : 850, y = 285 + 150 * (k % 2);
		lab_label(v, x - (k < 2 ? 220 : 145), y, name[k]);
		lab_cell(v, l, k, lab_box(v, x, y, 160, 92), right[k]);
	}
}

static void pa_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_PARTIAL = {
	.id = "partial", .levels = 2, .height = 580, .params = { { "x", -5, 5, 0.25 }, { "y", -4, 4, 0.25 } }, .nparams = pa_nparams, .cells = pa_cells,
	.make = pa_make, .solve = pa_solve, .error = pa_error, .draw = pa_draw, .drag = pa_drag,
};

/* ---- directional ------------------------------------------------------------------------- */

/* t[]: the land and the point, then the cosine to reach; on level 3 only the
 * gradient, in PX and PY, and the direction */
enum { DI_COS = PY + 1, DI_DX, DI_DY };

static int di_cells(const Lab *l) { return !l->play && l->level == 3 ? 3 : 0; }

static void di_make(Lab *l, uint32_t *rng)
{
	static const double goal[] = { 0, -1, 0.5, -0.5 }, unit[][2] = { { 0.6, 0.8 }, { 0.8, 0.6 }, { 1, 0 }, { 0, 1 } };
	double             *t = l->t, gx, gy;
	if (l->level == 3 && !l->play) {
		const double *d = unit[lab_rand(rng, 0, 5) % 4];
		t[PX] = lab_rand_nz(rng, -9, 9), t[PY] = lab_rand_nz(rng, -9, 9);
		t[DI_DX] = d[0] * (lab_rand(rng, 0, 1) ? 1 : -1), t[DI_DY] = d[1] * (lab_rand(rng, 0, 1) ? 1 : -1);
		return;
	}
	do {
		make_land(l, l->play ? 2 : l->level, rng);
		t[PX] = lab_rand(rng, -14, 14) * 0.25;
		t[PY] = lab_rand(rng, -3, 3) * 0.25;
		slope(l, t[PX], t[PY], &gx, &gy);
	} while (hypot(gx, gy) < 0.8 || (l->play && hypot(gx, gy) > 3));
	t[DI_COS]    = goal[lab_rand(rng, 0, l->level == 1 ? 3 : 1)];
	double start = atan2(gy, gx) + (l->play ? 0.6 : 0.25);
	l->p[0] = cos(start), l->p[1] = sin(start);
}

static void di_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 3) {
		p[0] = t[PX] * t[DI_DX], p[1] = t[PY] * t[DI_DY], p[2] = p[0] + p[1];
		return;
	}
	double gx, gy;
	slope(l, t[PX], t[PY], &gx, &gy);
	double a = atan2(gy, gx), b = acos(t[DI_COS]);
	/* of the two right ones, the closer to the learner's */
	if (cos(a + b) * l->p[0] + sin(a + b) * l->p[1] < cos(a - b) * l->p[0] + sin(a - b) * l->p[1]) b = -b;
	p[0] = cos(a + b), p[1] = sin(a + b);
}

/* 12 degrees is accepted */
static double di_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level == 3) return lab_cells_error(l);
	double d[2];
	di_solve(l, d);
	return fabs(atan2(d[0] * l->p[1] - d[1] * l->p[0], d[0] * l->p[0] + d[1] * l->p[1])) / (12 * M_PI / 180);
}

static void di_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	char          tex[160];
	if (l->level == 3 && !l->play) {
		static const char *const name[] = { "$\\frac{\\partial f}{\\partial x}\\,d_1 =$", "$\\frac{\\partial f}{\\partial y}\\,d_2 =$", "$\\nabla f \\cdot d =$" };
		double right[LAB_P];
		di_solve(l, right);
		lab_plot_page(v);
		snprintf(tex, sizeof tex, "$\\nabla f = \\mat{%g \\\\ %g} \\qquad d = \\mat{%g \\\\ %g}$", t[PX], t[PY], t[DI_DX], t[DI_DY]);
		lab_label(v, 540, 90, tex);
		for (int k = 0; k < 3; k++) {
			lab_label(v, 430, 235 + 125 * k, name[k]);
			lab_cell(v, l, k, lab_box(v, 660, 235 + 125 * k, 200, 92), right[k]);
		}
		return;
	}
	draw_map(l, v);
	double x = t[PX], y = t[PY], gx, gy, d[2] = { l->p[0], l->p[1] }, m = hypot(d[0], d[1]);
	slope(l, x, y, &gx, &gy);
	double n = hypot(gx, gy);
	if (l->play || l->level == 1 || v->reveal || v->locked) lab_arrow(v, x, y, x + ARROW * gx / n, y + ARROW * gy / n, 12, GRAY_MID);
	double ex = x + ARROW * d[0] / m, ey = y + ARROW * d[1] / m;
	if (!v->reveal) turned_arrow(v, x, y, ex, ey, 9);
	else {
		lab_arrow(v, x, y, ex, ey, 4, GRAY_DARK);
		double good[2];
		di_solve(l, good);
		lab_arrow(v, x, y, x + ARROW * good[0], y + ARROW * good[1], 10, GRAY_BLACK);
	}
	canvas_disc(v->ui->c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(v->ui, 14), GRAY_BLACK);
	if (l->play) {
		double along = (gx * d[0] + gy * d[1]) / m;
		snprintf(tex, sizeof tex, "$\\|\\nabla f\\| = %.1f \\qquad \\nabla f \\cdot d = %.1f$", n, fabs(along) < 0.05 ? 0 : along);
	} else snprintf(tex, sizeof tex, "$\\nabla f \\cdot d = %s$", !t[DI_COS] ? "0" : t[DI_COS] == -1 ? "-\\|\\nabla f\\|" : t[DI_COS] > 0 ? "\\frac{1}{2}\\,\\|\\nabla f\\|" : "-\\frac{1}{2}\\,\\|\\nabla f\\|");
	lab_math(v, tex);
}

static void di_drag(Lab *l, int spot, double x, double y)
{
	double dx = x - l->t[PX], dy = y - l->t[PY], n = hypot(dx, dy);
	if (n < 0.2) return; /* no direction there */
	l->p[0] = dx / n;
	l->p[1] = dy / n;
}

const LabDef LAB_DIRECTIONAL = {
	.id = "directional", .levels = 3, .height = 580, .nparams = none, .cells = di_cells, .make = di_make, .solve = di_solve, .error = di_error,
	.draw = di_draw, .drag = di_drag,
};
