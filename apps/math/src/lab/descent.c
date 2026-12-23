/*
 * descent.c - labs on gradient descent.
 *
 * descent-step: put the point where the next step lands.
 *   1: the slope is given; 2: only the formula; 3: two steps ahead.
 * descent-rate: choose the learning rate that brings the last step into the
 * marked zone. 1: the steps follow as you change it; 2: they show only once
 * checked; 3: a long valley with two variables. Exploring: level 1 or 3.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>

/* f(x) = c/2 (x - m)^2 + 1 */
enum { M, C, X0, ETA };

static double loss(const void *arg, double x)
{
	const double *t = arg;
	return t[C] / 2 * (x - t[M]) * (x - t[M]) + 1;
}

/* The curve in a frame where it fills the height, whatever its scale. */
static void draw_loss(const Lab *l, LabView *v)
{
	double top = loss(l->t, l->t[X0]) * 1.35;
	lab_plot(v, -6.3, 6.3, -0.16 * top, top);
	plot_axes(v->ui, &v->plot, "x", NULL);
	plot_curve(v->ui, &v->plot, loss, l->t, dp(v->ui, 5), 0, GRAY_BLACK);
}

static void loss_formula(const double *t, char *out, size_t n)
{
	char c[16] = "", in[32];
	if (t[C] != 2) snprintf(c, sizeof c, "%g", t[C] / 2);
	if (t[M]) snprintf(in, sizeof in, "(x %c %g)^2", t[M] > 0 ? '-' : '+', fabs(t[M]));
	else snprintf(in, sizeof in, "x^2");
	snprintf(out, n, "f(x) = %s%s + 1", c, in);
}

/* ---- descent-step ---------------------------------------------------------- */

static int ds_nparams(const Lab *l) { return 1; }

static void ds_solve(const Lab *l, double *p)
{
	double x = l->t[X0];
	for (int i = 0; i < (l->level == 3 ? 2 : 1); i++) x -= l->t[ETA] * l->t[C] * (x - l->t[M]);
	p[0] = x;
}

static void ds_make(Lab *l, uint32_t *rng)
{
	static const double cs[] = { 0.5, 1, 2 }, etas[] = { 0.1, 0.2, 0.5, 1 };
	double              x1;
	do {
		l->t[M]   = lab_rand(rng, -3, 3);
		l->t[C]   = cs[lab_rand(rng, 0, 2)];
		l->t[X0]  = lab_rand(rng, -5, 5);
		l->t[ETA] = etas[lab_rand(rng, 0, 3)];
		ds_solve(l, &x1);
	} while (fabs(l->t[X0] - l->t[M]) < 2 || fabs(x1) > 5.5 || fabs(x1 - l->t[X0]) < 0.4);
	l->p[0] = l->t[X0];
}

static double ds_error(const Lab *l)
{
	double x;
	ds_solve(l, &x);
	return fabs(l->p[0] - x) / 0.15;
}

static void ds_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	double        want, x = l->p[0], g = t[C] * (t[X0] - t[M]), y0 = loss(t, t[X0]);
	ds_solve(l, &want);
	draw_loss(l, v);
	/* the tangent where we stand, and the step along the axis */
	const Plot *p = &v->plot;
	canvas_line(ui->c, plot_x(p, t[X0] - 1.6), plot_y(p, y0 - 1.6 * g), plot_x(p, t[X0] + 1.6), plot_y(p, y0 + 1.6 * g), (float) dp(ui, 4), GRAY_DARK);
	canvas_dashed_line(ui->c, plot_x(p, t[X0]), plot_y(p, y0), plot_x(p, t[X0]), plot_y(p, 0), (float) dp(ui, 3), (float) dp(ui, 10), GRAY_MID);
	canvas_disc(ui->c, plot_x(p, t[X0]), plot_y(p, y0), (float) dp(ui, 12), GRAY_BLACK);
	lab_text(v, t[X0], 0, 0, 78, FONT_SERIF_ITALIC, "x\xE2\x82\x80");
	char f[64], tex[200], num[24];
	loss_formula(t, f, sizeof f);
	if (l->level == 1) snprintf(tex, sizeof tex, "$x_0 = %g$, $f'(x_0) = %g$, $\\eta = %g$", t[X0], g, t[ETA]);
	else snprintf(tex, sizeof tex, "$%s$, $x_0 = %g$, $\\eta = %g$", f, t[X0], t[ETA]);
	lab_math(v, tex);
	if (v->reveal) x = want;
	lab_arrow(v, t[X0], 0, x, 0, 7, GRAY_BLACK);
	canvas_dashed_line(ui->c, plot_x(p, x), plot_y(p, 0), plot_x(p, x), plot_y(p, loss(t, x)), (float) dp(ui, 3), (float) dp(ui, 10), GRAY_MID);
	canvas_disc(ui->c, plot_x(p, x), plot_y(p, loss(t, x)), (float) dp(ui, 8), GRAY_DARK);
	lab_handle(v, 0, x, 0);
	plot_number(num, sizeof num, x);
	char lab[64];
	snprintf(lab, sizeof lab, "x%s = %s", l->level == 3 ? "\xE2\x82\x82" : "\xE2\x82\x81", num);
	lab_text(v, x, 0, 0, -58, FONT_SERIF_ITALIC, lab);
}

static void one_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap(x, &l->def->params[0]); }

const LabDef LAB_DESCENT_STEP = {
	.id      = "descent-step",
	.levels  = 3,
	.height  = 580,
	.params  = { { "x", -6, 6, 0.1 } },
	.nparams = ds_nparams,
	.make    = ds_make,
	.solve   = ds_solve,
	.error   = ds_error,
	.draw    = ds_draw,
	.drag    = one_drag,
};

/* ---- descent-rate -------------------------------------------------------------- */

static const double RATES[] = { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5 };
enum { STEPS1 = 4, STEPS2 = 12 };
#define NARROW 8.0 /* level 3: how many times steeper the valley is across than along */

static bool   valley(const Lab *l) { return l->level == 3; }
static double rate(const Lab *l) { return RATES[(int) l->p[0]]; }

static void dr_show(const Lab *l, int param, char *buf, size_t n) { plot_number(buf, n, rate(l)); }

static void dr_solve(const Lab *l, double *p)
{
	for (int i = 0; i < (int) MB_ARRAY_LEN(RATES); i++)
		if (fabs(RATES[i] * l->t[C] - 1) < 1e-9) p[0] = i;
}

static void dr_make(Lab *l, uint32_t *rng)
{
	static const double cs[] = { 0.2, 0.5, 1, 2, 5 };
	double             *t    = l->t;
	t[C]  = cs[lab_rand(rng, 0, 4)];
	t[M]  = valley(l) ? 0 : lab_rand(rng, -2, 2);
	int d = lab_rand(rng, 3, 5) * (lab_rand(rng, 0, 1) ? 1 : -1);
	t[X0] = t[M] + d;
	if (fabs(t[X0]) > 5.5) t[X0] = t[M] - d;
	if (valley(l)) t[X0] = d > 0 ? 5 : -5;
	l->p[0] = lab_rand(rng, 0, 8);
	if (l->play) { /* explore from steps that creep */
		dr_solve(l, l->p);
		l->p[0] = MB_MAX(0, l->p[0] - 3);
	}
}

/* How far from the bottom the last step is, in units of the marked zone. */
static double dr_error(const Lab *l)
{
	double k = 1 - rate(l) * l->t[C], d = fabs(l->t[X0] - l->t[M]);
	if (valley(l)) {
		double x = 5 * pow(fabs(1 - rate(l) * l->t[C] / NARROW), STEPS2), y = 2 * pow(fabs(k), STEPS2);
		return MB_MIN(99, hypot(x / 1.4, y / 0.4));
	}
	return MB_MIN(99, pow(fabs(k), STEPS1) * d / (0.05 * d));
}

static double bowl(const Lab *l, double x, double y) { return x * x / NARROW + y * y; }

static void numbered(LabView *v, float X, float Y, int i, bool number)
{
	int s = dp(v->ui, number ? 44 : 20);
	Rect r = rect_make((int) X - s / 2, (int) Y - s / 2, s, s);
	canvas_round_rect(v->ui->c, r, s / 2, i || !number ? GRAY_BLACK : GRAY_WHITE, dp(v->ui, 3), GRAY_BLACK);
	if (!number) return;
	char buf[8];
	snprintf(buf, sizeof buf, "%d", i);
	draw_text_centered(v->ui->c, FONT_SANS_BOLD, dp(v->ui, FS_SMALL), r, buf, i ? GRAY_WHITE : GRAY_BLACK);
}

static void dr_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	const Plot   *p = &v->plot;
	bool          walk = l->play || l->level == 1 || l->shown || v->reveal; /* the steps are visible */
	Lab           best = *l;
	if (v->reveal && !l->play) dr_solve(l, best.p);
	double eta = rate(&best);
	char   tex[160], f[64];
	if (valley(l)) {
		lab_plot_square(v, 100);
		lab_contours(v, bowl, l, 0.35, 0.7, 14);
		if (!l->play)
			for (int i = 0; i < 24; i++) { /* the zone */
				double a0 = i * M_PI / 12, a1 = a0 + M_PI / 18;
				canvas_line(ui->c, plot_x(p, 1.4 * cos(a0)), plot_y(p, 0.4 * sin(a0)), plot_x(p, 1.4 * cos(a1)), plot_y(p, 0.4 * sin(a1)), (float) dp(ui, 7), GRAY_BLACK);
			}
		if (t[C] == 2) snprintf(tex, sizeof tex, "$f(x, y) = x^2/%g + y^2$", NARROW);
		else snprintf(tex, sizeof tex, "$f(x, y) = %g(x^2/%g + y^2)$", t[C] / 2, NARROW);
	} else {
		draw_loss(l, v);
		if (!l->play) {
			double w = 0.05 * fabs(t[X0] - t[M]);
			float  a = plot_x(p, t[M] - w), b = plot_x(p, t[M] + w);
			canvas_fill_rect(ui->c, rect_make((int) a, (int) plot_y(p, 0) - dp(ui, 14), (int) (b - a) + 1, dp(ui, 28)), GRAY_BLACK);
			canvas_dashed_line(ui->c, a, plot_y(p, 0), a, plot_y(p, p->ymax), (float) dp(ui, 2), (float) dp(ui, 8), GRAY_MID);
			canvas_dashed_line(ui->c, b, plot_y(p, 0), b, plot_y(p, p->ymax), (float) dp(ui, 2), (float) dp(ui, 8), GRAY_MID);
		}
		loss_formula(t, f, sizeof f);
		snprintf(tex, sizeof tex, "$%s$", f);
	}
	int    n = valley(l) ? STEPS2 : STEPS1, last = 0;
	double xs[STEPS2 + 1], ys[STEPS2 + 1];
	xs[0] = t[X0];
	ys[0] = valley(l) ? 2 : loss(t, t[X0]);
	for (int i = 1; i <= n && walk; i++) {
		xs[i] = valley(l) ? xs[i - 1] * (1 - eta * t[C] / NARROW) : xs[i - 1] - eta * t[C] * (xs[i - 1] - t[M]);
		ys[i] = valley(l) ? ys[i - 1] * (1 - eta * t[C]) : loss(t, xs[i]);
		/* a step too long leaves the picture: draw the way out, then stop */
		bool out = fabs(xs[i]) > 40 || fabs(ys[i]) > 40 * fabs(p->ymax);
		if (!out) canvas_line(ui->c, plot_x(p, xs[i - 1]), plot_y(p, ys[i - 1]), plot_x(p, xs[i]), plot_y(p, ys[i]), (float) dp(ui, 4), GRAY_BLACK);
		if (out) break;
		last = i;
	}
	for (int i = last; i >= 0; i--) numbered(v, plot_x(p, xs[i]), plot_y(p, ys[i]), i, !valley(l) || i == 0 || i == last);
	lab_math(v, tex);
}

const LabDef LAB_DESCENT_RATE = {
	.id      = "descent-rate",
	.levels  = 3,
	.height  = 580,
	.params  = { { "\xCE\xB7", 0, 8, 1 } },
	.nparams = ds_nparams,
	.show    = dr_show,
	.make    = dr_make,
	.solve   = dr_solve,
	.error   = dr_error,
	.draw    = dr_draw,
};
