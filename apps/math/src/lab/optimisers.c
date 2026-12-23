/*
 * optimisers.c - labs on what is minimised, and on better ways down.
 *
 * fit-line: a model wx + b is a point (w, b) of a map, whose height is the
 *   mean squared error. 1: find the point of the line shown; 2: three errors
 *   and their mean square, four cells; 3: lower the error, the map shows only
 *   once checked. Exploring: line and map side by side.
 * batch: two steps, each on two examples, four cells. Exploring: the way down
 *   with batches of any size, for the same amount of computing.
 * momentum: 1: two steps, four cells; 2: choose beta to end in the zone.
 *   Exploring: with and without memory, in a long valley.
 * adam: 1: the first step, five cells; 2: plain step or Adam step for two very
 *   different slopes, four cells. Exploring: both ways down.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static void one_panel(LabView *v, Rect whole, Rect clip, int part) /* 0: left half, 1: right half */
{
	int gap = dp(v->ui, 24), w = (whole.w - gap) / 2;
	v->plot.box = rect_inset(rect_make(whole.x + part * (w + gap), whole.y, w, whole.h), dp(v->ui, 10));
	canvas_set_clip(v->ui->c, rect_intersect(rect_make(whole.x + part * (w + gap), whole.y, w, whole.h), clip));
}

static void draw_line(LabView *v, double w, double b, int width, int dash, uint8_t shade)
{
	const Plot *p = &v->plot;
	float       X0 = plot_x(p, p->xmin), Y0 = plot_y(p, w * p->xmin + b), X1 = plot_x(p, p->xmax), Y1 = plot_y(p, w * p->xmax + b);
	if (dash) canvas_dashed_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, width), (float) dp(v->ui, dash), shade);
	else canvas_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, width), shade);
}

static void dot(LabView *v, double x, double y, int r, uint8_t shade)
{
	canvas_disc(v->ui->c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(v->ui, r), shade);
}

/* ---- fit-line -------------------------------------------------------------------- */

/* t[]: the examples x, y; then the best w and b, or on level 2 the ones to try */
enum { FL_POINTS = 4, FL_W = 2 * FL_POINTS, FL_B };

static int fl_nparams(const Lab *l) { return l->play || l->level != 2 ? 2 : 0; }
static int fl_cells(const Lab *l) { return !l->play && l->level == 2 ? 4 : 0; }

static double mse(const double *xy, int n, double w, double b)
{
	double sum = 0;
	for (int i = 0; i < n; i++) {
		double e = w * xy[2 * i] + b - xy[2 * i + 1];
		sum += e * e;
	}
	return sum / n;
}
/* The root of the error: its lines of equal height have the same shapes, evenly spaced. */
static double fl_height(const Lab *l, double w, double b) { return sqrt(mse(l->t, FL_POINTS, w, b)); }

static void fl_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level != 2 || l->play) {
		p[0] = t[FL_W], p[1] = t[FL_B];
		return;
	}
	for (int i = 0; i < 3; i++) p[i] = t[FL_W] * t[2 * i] + t[FL_B] - t[2 * i + 1];
	p[3] = mse(t, 3, t[FL_W], t[FL_B]);
}

static void fl_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	bool    fits;
	if (l->level == 2 && !l->play) {
		do {
			t[FL_W] = lab_rand_nz(rng, -3, 3), t[FL_B] = lab_rand(rng, -3, 3);
			double sum = 0;
			for (int i = 0; i < 3; i++) {
				t[2 * i] = lab_rand(rng, -3, 4), t[2 * i + 1] = lab_rand(rng, -5, 9);
				double e = t[FL_W] * t[2 * i] + t[FL_B] - t[2 * i + 1];
				sum += e * e;
				if (fabs(e) > 5) sum = 1;
			}
			fits = fmod(sum, 3) == 0 && sum > 3 && t[0] < t[2] && t[2] < t[4];
		} while (!fits);
		return;
	}
	do { /* the errors of the best line are at right angles to 1 and to x: it stays the best */
		static const double x[] = { -2, -1, 1, 2 }, e1[] = { 0.5, -0.5, -0.5, 0.5 }, e2[] = { 0.25, -0.5, 0.5, -0.25 };
		t[FL_W]  = lab_rand_nz(rng, l->level == 1 ? -4 : -6, l->level == 1 ? 4 : 6) * (l->level == 1 ? 0.5 : 0.25);
		t[FL_B]  = lab_rand(rng, -4, 4) * 0.5;
		double a = lab_rand_nz(rng, -1, 1), c = lab_rand_nz(rng, -1, 1);
		fits = true;
		for (int i = 0; i < FL_POINTS; i++) {
			t[2 * i]     = x[i];
			t[2 * i + 1] = t[FL_W] * x[i] + t[FL_B] + a * e1[i] + c * e2[i];
			fits         = fits && fabs(t[2 * i + 1]) < 3.8;
		}
		l->p[0] = lab_rand(rng, -5, 5) * 0.5;
		l->p[1] = lab_rand(rng, -5, 5) * 0.5;
	} while (!fits);
}

static double fl_error(const Lab *l)
{
	const double *t = l->t;
	if (l->play) return 2;
	if (l->level == 2) return lab_cells_error(l);
	if (l->level == 1) return MB_MAX(fabs(l->p[0] - t[FL_W]), fabs(l->p[1] - t[FL_B])) / 0.13;
	return sqrt(mse(t, FL_POINTS, l->p[0], l->p[1]) - mse(t, FL_POINTS, t[FL_W], t[FL_B])) / 0.46;
}

static void fl_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	char          tex[160], a[40];
	if (l->level == 2 && !l->play) {
		static const char *const x[] = { "x", "" };
		double                   right[LAB_P];
		fl_solve(l, right);
		lab_plot_page(v);
		lab_sum(a, sizeof a, t + FL_W, x, 2);
		snprintf(tex, sizeof tex, "$\\hat{y} = %s$", a);
		lab_label(v, 540, 60, tex);
		lab_label(v, 200, 160, "$x$"), lab_label(v, 400, 160, "$y$"), lab_label(v, 660, 160, "$\\hat{y} - y$");
		canvas_line(ui->c, plot_x(&v->plot, 110), plot_y(&v->plot, 200), plot_x(&v->plot, 780), plot_y(&v->plot, 200), (float) dp(ui, 3), GRAY_MID);
		for (int i = 0; i < 3; i++) {
			lab_number(v, lab_box(v, 200, 265 + 105 * i, 120, 80), t[2 * i], FONT_SERIF, GRAY_BLACK);
			lab_number(v, lab_box(v, 400, 265 + 105 * i, 120, 80), t[2 * i + 1], FONT_SERIF, GRAY_BLACK);
			lab_cell(v, l, i, lab_box(v, 660, 265 + 105 * i, 170, 88), right[i]);
		}
		lab_label(v, 940, 280, "$L =$");
		lab_cell(v, l, 3, lab_box(v, 940, 370, 180, 92), right[3]);
		return;
	}
	bool   told = l->play || v->locked, target = l->level == 1 && !l->play;
	double w = l->p[0], b = l->p[1];
	Rect   whole = v->plot.box, clip = ui->c->clip;
	/* right first: the picture on which one drags is drawn last */
	for (int pass = 0; pass < 2; pass++) {
		bool map = (pass == 1) == (l->play || target);
		one_panel(v, whole, clip, map);
		if (map) {
			lab_plot(v, -3.4, 3.4, -3.4, 3.4);
			if (told) lab_contours(v, fl_height, l, 0.5, 0.5, 24);
			plot_axes(ui, &v->plot, "w", "b");
			if (told && !l->play) {
				dot(v, t[FL_W], t[FL_B], 22, GRAY_BLACK);
				dot(v, t[FL_W], t[FL_B], 15, GRAY_WHITE);
			}
			if (l->play || target) lab_handle(v, 0, w, b);
			else dot(v, w, b, 14, GRAY_BLACK);
			continue;
		}
		lab_plot(v, -4, 4, -4, 4);
		plot_axes(ui, &v->plot, "x", "y");
		if (target) {
			draw_line(v, t[FL_W], t[FL_B], 7, 0, GRAY_BLACK);
			if (told) draw_line(v, w, b, 5, 16, GRAY_DARK);
			continue;
		}
		for (int i = 0; i < FL_POINTS; i++) {
			float X = plot_x(&v->plot, t[2 * i]);
			canvas_line(ui->c, X, plot_y(&v->plot, t[2 * i + 1]), X, plot_y(&v->plot, w * t[2 * i] + b), (float) dp(ui, 9), GRAY_MID);
		}
		if (v->reveal) draw_line(v, t[FL_W], t[FL_B], 5, 16, GRAY_DARK);
		draw_line(v, w, b, 6, 0, GRAY_BLACK);
		for (int i = 0; i < FL_POINTS; i++) dot(v, t[2 * i], t[2 * i + 1], 14, GRAY_BLACK);
		if (!l->play) {
			static const double at[] = { 2.5, -2.5, 1.2, -1.2 };
			int                 k    = 0;
			while (k < 3 && fabs(at[k] * w + b) > 3.6) k++; /* where the line is in the picture */
			lab_handle(v, 1, 0, b);
			lab_handle(v, 2, at[k], at[k] * w + b);
		}
		snprintf(tex, sizeof tex, "$L = %.2f$", mse(t, FL_POINTS, w, b));
		lab_math(v, tex);
	}
	canvas_set_clip(ui->c, clip);
}

static void fl_drag(Lab *l, int spot, double x, double y)
{
	const LabParam *q = l->def->params;
	if (spot == 2) l->p[0] = fabs(x) > 0.3 ? lab_snap((y - l->p[1]) / x, &q[0]) : l->p[0]; /* the line goes through the pen */
	else if (spot == 1) l->p[1] = lab_snap(y, &q[1]);
	else l->p[0] = lab_snap(x, &q[0]), l->p[1] = lab_snap(y, &q[1]);
}

const LabDef LAB_FIT_LINE = {
	.id = "fit-line", .levels = 3, .height = 580, .params = { { "w", -3, 3, 0.25 }, { "b", -3, 3, 0.25 } }, .nparams = fl_nparams, .cells = fl_cells,
	.make = fl_make, .solve = fl_solve, .error = fl_error, .draw = fl_draw, .drag = fl_drag,
};

/* ---- batch -------------------------------------------------------------------------- */

/* t[]: four examples x, y; then w and the learning rate. Exploring: the examples come from the seed. */
enum { BA_W = 8, BA_ETA, BA_ALL = 16, BA_ROUNDS = 3 };
static const double BA_RATES[] = { 0.01, 0.02, 0.05, 0.1, 0.2 };

static int  ba_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int  ba_cells(const Lab *l) { return l->play ? 0 : 4; }
static void ba_show(const Lab *l, int param, char *buf, size_t n) { plot_number(buf, n, param ? BA_RATES[(int) l->p[1]] : 1 << (int) l->p[0]); }

static void ba_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	double        w = t[BA_W];
	for (int k = 0; k < 2; k++) {
		const double *e = t + 4 * k;
		p[2 * k]        = e[0] * (w * e[0] - e[1]) + e[2] * (w * e[2] - e[3]);
		w -= t[BA_ETA] * p[2 * k];
		p[2 * k + 1] = w;
	}
}

static bool short_number(double x) { return fabs(x) <= 40 && fabs(x * 100 - round(x * 100)) < 1e-6; }

static void ba_make(Lab *l, uint32_t *rng)
{
	static const double eta[] = { 0.1, 0.05, 0.2 };
	double             *t = l->t, r[LAB_P];
	bool                fits;
	do {
		for (int i = 0; i < 4; i++) t[2 * i] = lab_rand_nz(rng, -2, 3), t[2 * i + 1] = lab_rand(rng, -4, 9);
		t[BA_W]   = lab_rand(rng, -2, 4);
		t[BA_ETA] = eta[lab_rand(rng, 0, 2)];
		ba_solve(l, r);
		fits = r[0] && r[2] && fabs(r[1]) <= 6 && fabs(r[3]) <= 6;
		for (int i = 0; i < 4; i++) fits = fits && short_number(r[i]);
	} while (!fits);
	l->p[0] = 4, l->p[1] = 3; /* exploring: all the examples at once */
}

static double ba_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* Sixteen examples around y = 1.2 x + 1 */
static void ba_examples(double *xy)
{
	static const double off[BA_ALL] = { 0.9, -1.1, 0.4, -0.3, 1.2, -0.8, -0.2, 0.7, -1.0, 0.3, 1.0, -0.6, 0.1, -0.9, 0.8, -0.5 };
	for (int i = 0; i < BA_ALL; i++) {
		xy[2 * i]     = -2.1 + 0.28 * i;
		xy[2 * i + 1] = 1.2 * xy[2 * i] + 1 + off[i];
	}
}
static double ba_height(const Lab *l, double w, double b)
{
	double xy[2 * BA_ALL];
	ba_examples(xy);
	return sqrt(mse(xy, BA_ALL, w, b));
}

static void ba_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	char          tex[160];
	if (l->play) {
		double   xy[2 * BA_ALL], w = -2.4, b = -2.2, eta = BA_RATES[(int) l->p[1]];
		int      size = 1 << (int) l->p[0], order[BA_ALL], steps = 0;
		uint32_t rng = 77;
		Rect     whole = v->plot.box, clip = ui->c->clip;
		ba_examples(xy);
		one_panel(v, whole, clip, 1);
		lab_plot(v, -3.4, 3.4, -3.4, 3.4);
		lab_contours(v, ba_height, l, 1, 0.5, 20);
		plot_axes(ui, &v->plot, "w", "b");
		dot(v, w, b, 18, GRAY_BLACK), dot(v, w, b, 12, GRAY_WHITE);
		for (int round = 0; round < BA_ROUNDS; round++) {
			for (int i = 0; i < BA_ALL; i++) order[i] = i;
			for (int i = BA_ALL - 1; i > 0; i--) {
				int j = lab_rand(&rng, 0, i), o = order[i];
				order[i] = order[j], order[j] = o;
			}
			for (int at = 0; at < BA_ALL; at += size, steps++) {
				double gw = 0, gb = 0, w0 = w, b0 = b;
				for (int i = at; i < at + size; i++) {
					double e = w * xy[2 * order[i]] + b - xy[2 * order[i] + 1];
					gw += 2 * e * xy[2 * order[i]] / size, gb += 2 * e / size;
				}
				w -= eta * gw, b -= eta * gb;
				canvas_line(ui->c, plot_x(&v->plot, w0), plot_y(&v->plot, b0), plot_x(&v->plot, w), plot_y(&v->plot, b), (float) dp(ui, 4), GRAY_BLACK);
				dot(v, w, b, 7, GRAY_BLACK);
			}
		}
		dot(v, w, b, 14, GRAY_BLACK);
		one_panel(v, whole, clip, 0);
		lab_plot(v, -4, 4, -4, 4);
		plot_axes(ui, &v->plot, "x", "y");
		for (int i = 0; i < BA_ALL; i++) dot(v, xy[2 * i], xy[2 * i + 1], 10, GRAY_DARK);
		draw_line(v, w, b, 6, 0, GRAY_BLACK);
		snprintf(tex, sizeof tex, "$n = %d$, $L = %.2f$", steps, mse(xy, BA_ALL, w, b));
		lab_math(v, tex);
		canvas_set_clip(ui->c, clip);
		return;
	}
	double right[LAB_P];
	ba_solve(l, right);
	lab_plot_page(v);
	snprintf(tex, sizeof tex, "$\\hat{y} = w x \\qquad w = %g \\qquad \\eta = %g$", t[BA_W], t[BA_ETA]);
	lab_label(v, 540, 55, tex);
	for (int k = 0; k < 2; k++) {
		const double *e = t + 4 * k;
		double        y = 230 + 210 * k;
		Rect          r = lab_box(v, 235, y, 380, 180);
		canvas_round_rect(ui->c, r, dp(ui, 12), GRAY_FAINT, 0, GRAY_MID);
		for (int i = 0; i < 2; i++) {
			snprintf(tex, sizeof tex, "$x = %g \\quad y = %g$", e[2 * i], e[2 * i + 1]);
			lab_label(v, 235, y - 40 + 80 * i, tex);
		}
		lab_label(v, 500, y, "$g =$");
		lab_cell(v, l, 2 * k, lab_box(v, 645, y, 180, 92), right[2 * k]);
		lab_label(v, 830, y, "$w =$");
		lab_cell(v, l, 2 * k + 1, lab_box(v, 980, y, 180, 92), right[2 * k + 1]);
	}
}

const LabDef LAB_BATCH = {
	.id = "batch", .levels = 1, .height = 580, .params = { { "B", 0, 4, 1 }, { "\xCE\xB7", 0, 4, 1 } }, .nparams = ba_nparams, .cells = ba_cells, .show = ba_show,
	.make = ba_make, .solve = ba_solve, .error = ba_error, .draw = ba_draw,
};

/* ---- ways down a valley ------------------------------------------------------------- */

/* f(x, y) = (x^2 / narrow + y^2) / 2, from (x0, y0) */
typedef struct {
	double narrow, x0, y0, eta, beta;
	bool   adam;
	int    steps;
} Way;

enum { WAY_MAX = 80 };

static void way_down(const Way *q, double *x, double *y) /* steps + 1 points */
{
	double v[2] = { 0 }, s[2] = { 0 }, at[2] = { q->x0, q->y0 }, b1 = 1, b2 = 1;
	x[0] = at[0], y[0] = at[1];
	for (int k = 1; k <= q->steps; k++) {
		double g[2] = { at[0] / q->narrow, at[1] };
		b1 *= 0.9, b2 *= 0.999;
		for (int i = 0; i < 2; i++) {
			if (q->adam) {
				v[i] = 0.9 * v[i] + 0.1 * g[i];
				s[i] = 0.999 * s[i] + 0.001 * g[i] * g[i];
				at[i] -= q->eta * (v[i] / (1 - b1)) / (sqrt(s[i] / (1 - b2)) + 1e-8);
			} else {
				v[i] = q->beta * v[i] + g[i];
				at[i] -= q->eta * v[i];
			}
		}
		x[k] = at[0], y[k] = at[1];
	}
}

static double valley(const Lab *l, double x, double y) { return x * x / l->t[0] + y * y; }

static void draw_way(LabView *v, const Way *q, bool main)
{
	UI    *ui = v->ui;
	double x[WAY_MAX + 1], y[WAY_MAX + 1];
	int    n = 0;
	way_down(q, x, y);
	for (int k = 1; k <= q->steps && fabs(x[k]) < 60 && fabs(y[k]) < 60; k++) {
		canvas_line(ui->c, plot_x(&v->plot, x[k - 1]), plot_y(&v->plot, y[k - 1]), plot_x(&v->plot, x[k]), plot_y(&v->plot, y[k]), (float) dp(ui, main ? 5 : 3), main ? GRAY_BLACK : GRAY_DARK);
		n = k;
	}
	for (int k = 1; k <= n; k++) dot(v, x[k], y[k], main ? 8 : 6, main ? GRAY_BLACK : GRAY_DARK);
	for (int k = 1; !main && k <= n; k++) dot(v, x[k], y[k], 4, GRAY_WHITE);
	dot(v, x[n], y[n], 16, GRAY_BLACK);
	if (!main) dot(v, x[n], y[n], 11, GRAY_WHITE);
	dot(v, x[0], y[0], 20, GRAY_BLACK), dot(v, x[0], y[0], 14, GRAY_WHITE);
}

static double way_end(const Way *q) /* the height at the end */
{
	double x[WAY_MAX + 1], y[WAY_MAX + 1], f;
	way_down(q, x, y);
	f = (x[q->steps] * x[q->steps] / q->narrow + y[q->steps] * y[q->steps]) / 2;
	return isfinite(f) ? MB_MIN(f, 999) : 999;
}

/* ---- momentum ------------------------------------------------------------------------- */

/* t[]: exploring and 2: the valley, the start, the rate; 1: w, beta, the rate, both slopes */
enum { MO_NARROW, MO_X, MO_Y, MO_ETA, MO_STEPS = 30 };
enum { MO_W, MO_BETA, MO_RATE, MO_G1, MO_G2 };
static const double BETAS[] = { 0, 0.3, 0.5, 0.7, 0.75, 0.8, 0.85, 0.9, 0.95 };
static const double MO_RATES[] = { 0.05, 0.1, 0.2, 0.5, 1, 1.5 };

static int  mo_nparams(const Lab *l) { return l->play ? 2 : l->level == 2 ? 1 : 0; }
static int  mo_cells(const Lab *l) { return !l->play && l->level == 1 ? 4 : 0; }
static void mo_show(const Lab *l, int param, char *buf, size_t n) { plot_number(buf, n, param ? MO_RATES[(int) l->p[1]] : BETAS[(int) l->p[0]]); }

static Way mo_way(const Lab *l, int beta)
{
	const double *t = l->t;
	return (Way) { .narrow = t[MO_NARROW], .x0 = t[MO_X], .y0 = t[MO_Y], .eta = l->play ? MO_RATES[(int) l->p[1]] : t[MO_ETA], .beta = BETAS[beta], .steps = MO_STEPS };
}

/* How far from the middle the way ends, in units of the marked zone. */
static double mo_end(const Lab *l, int beta)
{
	double x[WAY_MAX + 1], y[WAY_MAX + 1];
	Way    q = mo_way(l, beta);
	way_down(&q, x, y);
	return MB_MIN(99, hypot(x[MO_STEPS] / 0.5, y[MO_STEPS] / 0.25));
}

static void mo_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) {
		p[0] = t[MO_G1], p[1] = t[MO_W] - t[MO_RATE] * p[0];
		p[2] = t[MO_BETA] * p[0] + t[MO_G2], p[3] = p[1] - t[MO_RATE] * p[2];
		return;
	}
	int best = 0;
	for (int i = 1; i < (int) MB_ARRAY_LEN(BETAS); i++)
		if (mo_end(l, i) < mo_end(l, best)) best = i;
	p[0] = best;
}

static void mo_make(Lab *l, uint32_t *rng)
{
	static const double betas[] = { 0.5, 0.9, 0.8 }, rates[] = { 0.1, 0.5, 0.2 };
	/* valleys and rates for which 0.8, 0.85, 0.9 or 0.95 is best: each comes up as often as the others */
	static const double lands[4][2][2] = { { { 35, 0.5 }, { 70, 1 } }, { { 20, 0.2 }, { 45, 0.5 } }, { { 30, 0.2 }, { 120, 1 } }, { { 40, 0.2 }, { 45, 0.2 } } };
	double             *t = l->t, r[LAB_P];
	bool                fits;
	if (l->play) {
		t[MO_NARROW] = 40, t[MO_X] = -5, t[MO_Y] = 2;
		l->p[0] = 0, l->p[1] = 3;
		return;
	}
	int want = lab_rand(rng, 0, 3);
	do {
		if (l->level == 1) {
			t[MO_W] = lab_rand(rng, -5, 5), t[MO_BETA] = betas[lab_rand(rng, 0, 2)], t[MO_RATE] = rates[lab_rand(rng, 0, 2)];
			t[MO_G1] = lab_rand_nz(rng, -8, 8), t[MO_G2] = lab_rand_nz(rng, -8, 8);
			mo_solve(l, r);
			fits = r[2] != 0;
			for (int i = 0; i < 4; i++) fits = fits && short_number(r[i]);
			continue;
		}
		const double *land = lands[want][lab_rand(rng, 0, 1)];
		t[MO_NARROW] = land[0], t[MO_ETA] = land[1];
		t[MO_X]      = lab_rand(rng, 6, 10) * (lab_rand(rng, 0, 1) ? 0.5 : -0.5);
		t[MO_Y]      = lab_rand(rng, 3, 4) * (lab_rand(rng, 0, 1) ? 0.5 : -0.5);
		int good = 0;
		for (int i = 0; i < (int) MB_ARRAY_LEN(BETAS); i++) good += mo_end(l, i) <= 1;
		mo_solve(l, r);
		fits    = good >= 1 && good <= 2 && r[0] == want + 5 && mo_end(l, 0) > 1;
		l->p[0] = 0;
	} while (!fits);
}

static double mo_error(const Lab *l) { return l->play ? 2 : l->level == 1 ? lab_cells_error(l) : mo_end(l, (int) l->p[0]); }

static void mo_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	char          tex[200];
	if (l->level == 1 && !l->play) {
		double right[LAB_P];
		mo_solve(l, right);
		lab_plot_page(v);
		snprintf(tex, sizeof tex, "$w_0 = %g \\qquad \\beta = %g \\qquad \\eta = %g$", t[MO_W], t[MO_BETA], t[MO_RATE]);
		lab_label(v, 540, 60, tex);
		lab_label(v, 540, 150, "$v \\leftarrow \\beta v + g \\qquad w \\leftarrow w - \\eta v$");
		for (int k = 0; k < 2; k++) {
			double y = 290 + 150 * k;
			snprintf(tex, sizeof tex, "$g_%d = %g$", k + 1, t[MO_G1 + k]);
			lab_label(v, 160, y, tex);
			snprintf(tex, sizeof tex, "$v_%d =$", k + 1);
			lab_label(v, 380, y, tex);
			lab_cell(v, l, 2 * k, lab_box(v, 530, y, 180, 92), right[2 * k]);
			snprintf(tex, sizeof tex, "$w_%d =$", k + 1);
			lab_label(v, 750, y, tex);
			lab_cell(v, l, 2 * k + 1, lab_box(v, 905, y, 180, 92), right[2 * k + 1]);
		}
		return;
	}
	Lab best = *l;
	if (v->reveal) mo_solve(l, best.p);
	Way q = mo_way(&best, (int) best.p[0]), plain = mo_way(&best, 0);
	lab_plot_square(v, 100);
	lab_contours(v, valley, l, 0.2, 0.5, 18);
	if (!l->play)
		for (int i = 0; i < 24; i++) { /* the zone */
			double a0 = i * M_PI / 12, a1 = a0 + M_PI / 18;
			canvas_line(ui->c, plot_x(&v->plot, 0.5 * cos(a0)), plot_y(&v->plot, 0.25 * sin(a0)), plot_x(&v->plot, 0.5 * cos(a1)), plot_y(&v->plot, 0.25 * sin(a1)), (float) dp(ui, 7), GRAY_BLACK);
		}
	if (l->play && q.beta > 0) draw_way(v, &plain, false);
	draw_way(v, &q, true);
	if (l->play) snprintf(tex, sizeof tex, q.beta > 0 ? "$f = %.3f$ $\\quad (\\beta = 0:\\; %.3f)$" : "$f = %.3f$", way_end(&q), way_end(&plain));
	else snprintf(tex, sizeof tex, "$\\eta = %g$", t[MO_ETA]);
	lab_math(v, tex);
}

const LabDef LAB_MOMENTUM = {
	.id = "momentum", .levels = 2, .height = 580, .params = { { "\xCE\xB2", 0, 8, 1 }, { "\xCE\xB7", 0, 5, 1 } }, .nparams = mo_nparams, .cells = mo_cells, .show = mo_show,
	.make = mo_make, .solve = mo_solve, .error = mo_error, .draw = mo_draw,
};

/* ---- adam -------------------------------------------------------------------------------- */

/* t[]: exploring: the valley; 1: w, the slope, the rate; 2: two weights, two slopes, the rate */
enum { AD_W, AD_G, AD_RATE, AD_W2, AD_G2 };
static const double AD_RATES[] = { 0.02, 0.05, 0.1, 0.2, 0.5, 1 };

static int  ad_nparams(const Lab *l) { return l->play ? 1 : 0; }
static int  ad_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 5 : 4; }
static void ad_show(const Lab *l, int param, char *buf, size_t n) { plot_number(buf, n, AD_RATES[(int) l->p[0]]); }

static void ad_solve(const Lab *l, double *p)
{
	const double *t = l->t, g = t[AD_G], e = t[AD_RATE];
	if (l->level == 1) p[0] = 0.1 * g, p[1] = 0.01 * g * g, p[2] = g, p[3] = fabs(g), p[4] = t[AD_W] - (g > 0 ? e : -e);
	else {
		p[0] = t[AD_W] - e * g, p[1] = t[AD_W2] - e * t[AD_G2];
		p[2] = t[AD_W] - (g > 0 ? e : -e), p[3] = t[AD_W2] - (t[AD_G2] > 0 ? e : -e);
	}
}

static void ad_make(Lab *l, uint32_t *rng)
{
	static const double rates[] = { 0.1, 0.5, 0.2 }, small[] = { 0.1, 0.2, 0.3, 0.5 };
	double             *t = l->t;
	t[AD_W]    = lab_rand(rng, -5, 5);
	t[AD_RATE] = rates[lab_rand(rng, 0, 2)];
	t[AD_G]    = lab_rand_nz(rng, -9, 9);
	if (l->play) t[0] = 60, l->p[0] = 1;
	else if (l->level == 2) {
		t[AD_G]  = lab_rand_nz(rng, -5, 5) * 10;
		t[AD_W2] = lab_rand(rng, -5, 5);
		t[AD_G2] = small[lab_rand(rng, 0, 3)] * (lab_rand(rng, 0, 1) ? 1 : -1);
	}
}

static double ad_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void ad_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	char          tex[200];
	if (l->play) {
		Way q = { .narrow = t[0], .x0 = -5, .y0 = 2, .eta = AD_RATES[(int) l->p[0]], .adam = true, .steps = 60 }, plain = q;
		plain.adam = false;
		lab_plot_square(v, 100);
		lab_contours(v, valley, l, 0.2, 0.5, 18);
		draw_way(v, &plain, false);
		draw_way(v, &q, true);
		return;
	}
	double right[LAB_P];
	ad_solve(l, right);
	lab_plot_page(v);
	if (l->level == 1) {
		static const char *const name[] = { "$m = 0.1\\,g =$", "$s = 0.01\\,g^2 =$", "$\\hat{m} = \\frac{m}{0.1} =$", "$\\sqrt{\\hat{s}} = \\sqrt{\\frac{s}{0.01}} =$" };
		snprintf(tex, sizeof tex, "$w_0 = %g \\qquad g = %g \\qquad \\eta = %g$", t[AD_W], t[AD_G], t[AD_RATE]);
		lab_label(v, 540, 60, tex);
		for (int k = 0; k < 4; k++) {
			double x = k % 2 ? 950 : 400, y = 185 + 130 * (k / 2);
			lab_label(v, x - 235, y, name[k]);
			lab_cell(v, l, k, lab_box(v, x, y, 170, 92), right[k]);
		}
		lab_label(v, 390, 465, "$w_1 = w_0 - \\eta\\,\\frac{\\hat{m}}{\\sqrt{\\hat{s}}} =$");
		lab_cell(v, l, 4, lab_box(v, 720, 465, 190, 92), right[4]);
		return;
	}
	snprintf(tex, sizeof tex, "$\\eta = %g$", t[AD_RATE]);
	lab_label(v, 160, 60, tex);
	for (int i = 0; i < 2; i++) {
		double x = 480 + 380 * i;
		snprintf(tex, sizeof tex, "$w = %g \\quad g = %g$", t[i ? AD_W2 : AD_W], t[i ? AD_G2 : AD_G]);
		lab_label(v, x, 60, tex);
		for (int row = 0; row < 2; row++) lab_cell(v, l, 2 * row + i, lab_box(v, x, 220 + 180 * row, 200, 92), right[2 * row + i]);
	}
	lab_label(v, 170, 220, "$w - \\eta g$");
	lab_label(v, 170, 400, "$w - \\eta\\,\\frac{\\hat{m}}{\\sqrt{\\hat{s}}}$");
}

const LabDef LAB_ADAM = {
	.id = "adam", .levels = 2, .height = 580, .params = { { "\xCE\xB7", 0, 5, 1 } }, .nparams = ad_nparams, .cells = ad_cells, .show = ad_show,
	.make = ad_make, .solve = ad_solve, .error = ad_error, .draw = ad_draw,
};
