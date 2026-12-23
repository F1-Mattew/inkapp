/*
 * chance.c - probability by drawing, counting and weighing.
 *
 * frequencies: ten balls in a bag, how many are black? The more you draw, the
 *              better you know. 1: two colours; 2: three.
 * cases:       count the outcomes of two dice. 1: the table is filled in;
 *              2: other dice, only the rule is given.
 * balance:     the mean is where the beam balances. 1: equal weights, the beam
 *              tilts; 2: probabilities, it stays level; 3: from the numbers.
 * spread:      1: the variance step by step; 2: down to the standard deviation.
 * bell:        1: put your curve on the dashed one; 2: on 400 draws.
 * bell-area:   1: the interval that holds 68, 95 or 99.7 %; 2: other areas.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static void bar(LabView *v, double x, double w, double y0, double y1, uint8_t shade)
{
	int X0 = (int) plot_x(&v->plot, x - w / 2), X1 = (int) plot_x(&v->plot, x + w / 2);
	int Y0 = (int) plot_y(&v->plot, y0), Y1 = (int) plot_y(&v->plot, y1);
	canvas_fill_rect(v->ui->c, rect_make(X0, MB_MIN(Y0, Y1), X1 - X0, abs(Y1 - Y0)), shade);
}

/* ---- frequencies ----------------------------------------------------------------- */

enum { FQ_K, FQ_J };                  /* t[]: balls of each colour out of 10 */
static const int DRAWS[] = { 10, 50, 200, 1000, 5000 };

static int fq_nparams(const Lab *l) { return l->level > 1 && !l->play ? 3 : 2; }

static void fq_make(Lab *l, uint32_t *rng)
{
	l->t[FQ_K] = l->play ? 5 : lab_rand(rng, 1, l->level == 1 ? 9 : 7);
	l->t[FQ_J] = l->level == 1 ? 0 : lab_rand(rng, 1, 9 - (int) l->t[FQ_K]);
	l->p[0]    = 0; /* how many draws, as an index */
	l->p[1]    = l->play ? 5 : 0;
	l->p[2]    = 0;
}

static void fq_solve(const Lab *l, double *p)
{
	p[0] = MB_ARRAY_LEN(DRAWS) - 1; /* the solution shows the curves once they have settled */
	p[1] = l->t[FQ_K], p[2] = l->t[FQ_J];
}

static double fq_error(const Lab *l)
{
	if (l->play) return 2;
	return l->p[1] == l->t[FQ_K] && (l->level == 1 || l->p[2] == l->t[FQ_J]) ? 0 : 9;
}

static void fq_show(const Lab *l, int param, char *buf, size_t n)
{
	if (param == 0) snprintf(buf, n, "%d", DRAWS[(int) l->p[0]]);
	else snprintf(buf, n, "%d", (int) l->p[param]);
}

static void fq_draw(const Lab *l, LabView *v)
{
	UI      *ui  = v->ui;
	int      n   = DRAWS[v->reveal ? (int) MB_ARRAY_LEN(DRAWS) - 1 : (int) l->p[0]], got[2] = { 0, 0 };
	uint32_t rng = l->seed * 2654435761u + 77;
	lab_plot(v, -0.09, 1.03, -0.14, 1.1);
	plot_axes(ui, &v->plot, NULL, NULL);
	canvas_fill_rect(ui->c, rect_make(v->plot.box.x, (int) plot_y(&v->plot, -0.015), v->plot.box.w, v->plot.box.y + v->plot.box.h + dp(ui, 6) - (int) plot_y(&v->plot, -0.015)), GRAY_WHITE);
	int colours = l->level > 1 && !l->play ? 2 : 1;
	for (int k = 0; k < colours; k++) { /* what the learner thinks */
		float y = plot_y(&v->plot, (v->reveal ? l->t[FQ_K + k] : l->p[1 + k]) / 10);
		canvas_dashed_line(ui->c, plot_x(&v->plot, 0), y, plot_x(&v->plot, 1), y, (float) dp(ui, 5), (float) dp(ui, 18), k ? GRAY_MID : GRAY_BLACK);
	}
	float px[2], py[2];
	int   every = MB_MAX(1, n / 250);
	for (int i = 1; i <= n; i++) {
		int ball = lab_rand(&rng, 0, 9);
		got[0] += ball < l->t[FQ_K];
		got[1] += ball >= l->t[FQ_K] && ball < l->t[FQ_K] + l->t[FQ_J];
		if (i % every && i != n && i > 20) continue;
		for (int k = 0; k < colours; k++) {
			float X = plot_x(&v->plot, (double) i / n), Y = plot_y(&v->plot, (double) got[k] / i);
			if (i > 1) canvas_line(ui->c, px[k], py[k], X, Y, (float) dp(ui, 5), k ? GRAY_MID : GRAY_BLACK);
			px[k] = X, py[k] = Y;
		}
	}
	char buf[48];
	for (int f = 0; f <= 2; f++) {
		snprintf(buf, sizeof buf, "%d", n * f / 2);
		lab_text(v, f / 2.0, 0, f == 2 ? -24 : 0, 34, FONT_SANS, buf);
	}
	if (colours == 1) snprintf(buf, sizeof buf, "$\\frac{%d}{%d} = %.3f$", got[0], n, (double) got[0] / n);
	else snprintf(buf, sizeof buf, "$%.3f \\qquad %.3f$", (double) got[0] / n, (double) got[1] / n);
	lab_math(v, buf);
	if (!v->reveal) lab_handle(v, 1, 1.0 - 0.04, l->p[1] / 10);
	if (!v->reveal && colours > 1) lab_handle(v, 2, 0.88, l->p[2] / 10);
}

static void fq_drag(Lab *l, int spot, double x, double y) { l->p[spot] = lab_snap(y * 10, &l->def->params[spot]); }

const LabDef LAB_FREQUENCIES = {
	.id = "frequencies", .levels = 2, .height = 600, .params = { { "n", 0, 4, 1 }, { "k", 0, 10, 1 }, { "j", 0, 10, 1 } }, .nparams = fq_nparams, .show = fq_show,
	.make = fq_make, .solve = fq_solve, .error = fq_error, .draw = fq_draw, .drag = fq_drag,
};

/* ---- cases ------------------------------------------------------------------------- */

/* t[]: the sizes and faces of two dice, the rule, and the values asked */
enum { CA_N, CA_M, CA_RULE, CA_ASK, CA_FACE = CA_ASK + 4 };
enum { RULE_SUM, RULE_MAX, RULE_DIFF };

static double outcome(const Lab *l, int i, int j)
{
	double a = l->t[CA_FACE + i], b = l->t[CA_FACE + 5 + j];
	switch ((int) l->t[CA_RULE]) {
	case RULE_MAX: return MB_MAX(a, b);
	case RULE_DIFF: return fabs(a - b);
	default: return a + b;
	}
}

static int cases(const Lab *l, double x)
{
	int n = 0;
	for (int i = 0; i < l->t[CA_N]; i++)
		for (int j = 0; j < l->t[CA_M]; j++) n += outcome(l, i, j) == x;
	return n;
}

static int  ca_cells(const Lab *l) { return l->play ? 0 : 4; }
static void ca_solve(const Lab *l, double *p)
{
	for (int k = 0; k < 4; k++) p[k] = cases(l, l->t[CA_ASK + k]);
}
static double ca_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void ca_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	int     values;
	do {
		t[CA_N]    = lab_rand(rng, 3, 4);
		t[CA_M]    = lab_rand(rng, 4, 5);
		t[CA_RULE] = l->level == 1 ? RULE_SUM : lab_rand(rng, RULE_SUM, RULE_DIFF);
		for (int d = 0; d < 2; d++) {
			double f = 1;
			for (int i = 0; i < 5; i++) {
				t[CA_FACE + d * 5 + i] = f;
				f += l->level == 1 ? 1 : lab_rand(rng, 0, 2);
			}
		}
		/* four different values of X, in order */
		values = 0;
		double all[16];
		for (int x = 0; x <= 20 && values < 16; x++)
			if (cases(l, x)) all[values++] = x;
		if (values < 4) continue;
		int from = lab_rand(rng, 0, values - 4);
		for (int k = 0; k < 4; k++) t[CA_ASK + k] = all[from + k];
	} while (values < 4 || values > 9);
}

static void ca_draw(const Lab *l, LabView *v)
{
	static const char *rule[] = { "$X = A + B$", "$X = \\max(A, B)$", "$X = |A - B|$" };
	UI                *ui     = v->ui;
	const double      *t      = l->t;
	int                n = (int) t[CA_N], m = (int) t[CA_M];
	double             right[LAB_P], s = 84, x0 = 130, y0 = 150;
	lab_plot_page(v);
	ca_solve(l, right);
	lab_label(v, 250, 40, rule[(int) t[CA_RULE]]);
	bool full = l->level == 1 || l->play || v->reveal;
	for (int j = 0; j <= m; j++)
		for (int i = 0; i <= n; i++) {
			Rect r = lab_box(v, x0 + (j - 0.5) * s, y0 + (i - 0.5) * s, s, s);
			if (!i && !j) {
				lab_text(v, x0 - s / 2, y0 - s / 2, 12, -18, FONT_SERIF_ITALIC, "B");
				lab_text(v, x0 - s / 2, y0 - s / 2, -20, 18, FONT_SERIF_ITALIC, "A");
				continue;
			}
			if (i && j) canvas_stroke_rect(ui->c, r, dp(ui, 2), GRAY_MID);
			if (!i) lab_number(v, r, t[CA_FACE + 5 + j - 1], FONT_SERIF_BOLD, GRAY_BLACK);
			else if (!j) lab_number(v, r, t[CA_FACE + i - 1], FONT_SERIF_BOLD, GRAY_BLACK);
			else if (full) lab_number(v, r, outcome(l, i - 1, j - 1), FONT_SERIF, GRAY_BLACK);
		}
	/* the values of X on the right: how many cases each, as a bar once typed */
	if (l->play) {
		int most = 1, k = 0;
		for (int x = 0; x <= 20; x++) most = MB_MAX(most, cases(l, x));
		for (int x = 0; x <= 20; x++) {
			int c = cases(l, x);
			if (!c) continue;
			double X = 650 + 54 * k++;
			for (int q = 0; q < c; q++) canvas_fill_rect(ui->c, lab_box(v, X, 455 - q * 66, 44, 60), GRAY_DARK);
			lab_number(v, lab_box(v, X, 520, 54, 50), x, FONT_SERIF, GRAY_BLACK);
		}
		return;
	}
	lab_label(v, 690, 60, "$x$");
	char tex[48];
	snprintf(tex, sizeof tex, "$P(X = x) = \\frac{\\ldots}{%d}$", n * m);
	lab_label(v, 930, 60, tex);
	for (int k = 0; k < 4; k++) {
		double y = 165 + 100 * k;
		lab_number(v, lab_box(v, 690, y, 80, 80), t[CA_ASK + k], FONT_SERIF, GRAY_BLACK);
		lab_cell(v, l, k, lab_box(v, 860, y, 130, 82), right[k]);
		int    c = isnan(l->p[k]) && !v->reveal ? 0 : (int) MB_CLAMP(v->reveal ? right[k] : l->p[k], 0, 36);
		double w = MB_MIN(24, 200.0 / MB_MAX(c, 1));
		for (int q = 0; q < c; q++) canvas_fill_rect(ui->c, lab_box(v, 946 + (q + 0.5) * w, y, 0.75 * w, 50), GRAY_DARK);
	}
}

const LabDef LAB_CASES = {
	.id = "cases", .levels = 2, .height = 590, .cells = ca_cells, .make = ca_make, .solve = ca_solve, .error = ca_error, .draw = ca_draw,
};

/* ---- balance ------------------------------------------------------------------------ */

/* t[]: BL_N places and their weights */
enum { BL_N, BL_X, BL_W = BL_X + 5 };

static double mean_of(const Lab *l)
{
	double s = 0, w = 0;
	for (int i = 0; i < l->t[BL_N]; i++) s += l->t[BL_X + i] * l->t[BL_W + i], w += l->t[BL_W + i];
	return s / w;
}

static int    bl_nparams(const Lab *l) { return 1; }
static void   bl_solve(const Lab *l, double *p) { p[0] = mean_of(l); }
static double bl_error(const Lab *l) { return l->play ? 2 : fabs(l->p[0] - mean_of(l)) < 1e-6 ? 0 : 1 + fabs(l->p[0] - mean_of(l)); }

static void bl_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	double  m;
	do {
		int n   = l->level == 1 ? lab_rand(rng, 3, 5) : lab_rand(rng, 3, 4);
		t[BL_N] = n;
		int left = 10;
		for (int i = 0; i < n; i++) {
			bool twice;
			do {
				t[BL_X + i] = lab_rand(rng, -5, 5);
				twice       = false;
				for (int j = 0; j < i; j++) twice |= t[BL_X + j] == t[BL_X + i];
			} while (twice);
			t[BL_W + i] = l->level == 1 ? 1 : i == n - 1 ? left : lab_rand(rng, 1, MB_MIN(6, left - (n - 1 - i)));
			left -= (int) t[BL_W + i];
		}
		m = mean_of(l);
	} while (fabs(m * 10 - round(m * 10)) > 1e-9 || fabs(m) < 0.05);
	for (int i = 1; i < t[BL_N]; i++) /* in order, for the table */
		for (int j = i; j > 0 && t[BL_X + j] < t[BL_X + j - 1]; j--) {
			double x = t[BL_X + j], w = t[BL_W + j];
			t[BL_X + j] = t[BL_X + j - 1], t[BL_W + j] = t[BL_W + j - 1];
			t[BL_X + j - 1] = x, t[BL_W + j - 1] = w;
		}
	l->p[0] = 0;
}

static void bl_draw(const Lab *l, LabView *v)
{
	UI           *ui   = v->ui;
	Canvas       *c    = ui->c;
	const double *t    = l->t;
	bool          told = l->play || l->shown || v->reveal, tilts = told || l->level == 1, table = l->level == 3 && !l->play;
	double        m = mean_of(l), at = v->reveal && !l->play ? m : l->p[0];
	lab_plot(v, -6, 6, -1.9, 4.6);
	/* the turning point and the tilt of the beam around it */
	double slope = tilts ? MB_CLAMP((m - at) * 0.07, -0.14, 0.14) : 0;
	float  X = plot_x(&v->plot, at), Y = plot_y(&v->plot, 0), ux = (float) (1 / sqrt(1 + slope * slope)), uy = ux * (float) slope;
	float  unit = (float) v->plot.box.w / 12, r = (float) dp(ui, 27);
	for (int k = -5; k <= 5; k++) {
		float d = (float) (k - at) * unit, tx = X + d * ux, ty = Y + d * uy;
		canvas_line(c, tx - uy * r * 0.3f, ty + ux * r * 0.3f, tx + uy * r * 0.3f, ty - ux * r * 0.3f, (float) dp(ui, 3), GRAY_MID);
	}
	canvas_line(c, X + (float) (-5.6 - at) * unit * ux, Y + (float) (-5.6 - at) * unit * uy, X + (float) (5.6 - at) * unit * ux, Y + (float) (5.6 - at) * unit * uy, (float) dp(ui, 6), GRAY_BLACK);
	for (int i = 0; (!table || told) && i < t[BL_N]; i++) {
		float d = (float) (t[BL_X + i] - at) * unit;
		for (int q = 0; q < t[BL_W + i]; q++) {
			float h = r + (float) dp(ui, 5) + (float) q * 2 * r;
			canvas_disc(c, X + d * ux + uy * h, Y + d * uy - ux * h, r - 2, l->level == 1 ? GRAY_BLACK : GRAY_DARK);
		}
	}
	char buf[48];
	if (!table || told)
		for (int i = 0; i < t[BL_N]; i++) { /* values under the beam, probabilities under them */
			plot_number(buf, sizeof buf, t[BL_X + i]);
			lab_text(v, t[BL_X + i], -1.1, 0, 0, FONT_SERIF, buf);
			if (l->level == 1 || l->play) continue;
			snprintf(buf, sizeof buf, "%g", t[BL_W + i] / 10);
			lab_text(v, t[BL_X + i], -1.65, 0, 0, FONT_SANS, buf);
		}
	else {
		for (int i = 0; i <= t[BL_N]; i++) {
			double x = -4 + 2.0 * i;
			if (!i) lab_text(v, x, 3.6, 0, 0, FONT_SERIF_ITALIC, "x"), lab_text(v, x, 2.7, 0, 0, FONT_SERIF_ITALIC, "P(X = x)");
			else {
				plot_number(buf, sizeof buf, t[BL_X + i - 1]);
				lab_text(v, x, 3.6, 0, 0, FONT_SERIF, buf);
				snprintf(buf, sizeof buf, "%g", t[BL_W + i - 1] / 10);
				lab_text(v, x, 2.7, 0, 0, FONT_SERIF, buf);
			}
		}
		canvas_hline(c, (int) plot_x(&v->plot, -5), (int) plot_x(&v->plot, -3 + 2 * t[BL_N]), (int) plot_y(&v->plot, 3.15), dp(ui, 3), GRAY_MID);
		for (int k = -5; k <= 5; k += 5) {
			plot_number(buf, sizeof buf, k);
			lab_text(v, k, -1.05, 0, 0, FONT_SERIF, buf);
		}
	}
	/* the support, with the grip under it */
	float h = (float) dp(ui, 46), y0 = Y + (float) dp(ui, 6);
	for (float q = 0; q <= h; q += 1) canvas_hline(c, (int) (X - q * 0.6f), (int) (X + q * 0.6f), (int) (y0 + q), 1, GRAY_BLACK);
	if (!v->locked) lab_spot(v, 0, rect_make((int) X - dp(ui, 65), (int) y0 - dp(ui, 30), dp(ui, 130), dp(ui, 130)), true);
}

static void bl_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap(x, &l->def->params[0]); }

const LabDef LAB_BALANCE = {
	.id = "balance", .levels = 3, .height = 560, .params = { { "m", -5, 5, 0.1 } }, .nparams = bl_nparams, .make = bl_make, .solve = bl_solve, .error = bl_error, .draw = bl_draw, .drag = bl_drag,
};

/* ---- spread ---------------------------------------------------------------------------- */

static int sp_n(const Lab *l) { return l->level == 1 || l->play ? 4 : 5; }

static double sp_mean(const Lab *l)
{
	double s = 0;
	for (int i = 0; i < sp_n(l); i++) s += l->t[i];
	return s / sp_n(l);
}
static double sp_var(const Lab *l)
{
	double s = 0, m = sp_mean(l);
	for (int i = 0; i < sp_n(l); i++) s += (l->t[i] - m) * (l->t[i] - m);
	return s / sp_n(l);
}

static int sp_nparams(const Lab *l) { return l->play ? 4 : 0; }
static int sp_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 6 : 3; }

static void sp_make(Lab *l, uint32_t *rng)
{
	double m, var, sd;
	int    twins; /* pairs of equal values: a few at most */
	do {
		for (int i = 0; i < 5; i++) l->t[i] = i < sp_n(l) ? lab_rand(rng, 0, 12) : 0;
		twins = 0;
		for (int i = 0; i < sp_n(l); i++)
			for (int j = 0; j < i; j++) twins += l->t[i] == l->t[j];
		m = sp_mean(l), var = sp_var(l), sd = sqrt(var);
	} while (twins > 3 || m != floor(m) || var == 0 || (l->level == 2 && sd != floor(sd)) || (l->level == 1 && var * 2 != floor(var * 2)));
	for (int i = 0; l->play && i < 4; i++) l->p[i] = 4 + i;
}

static void sp_solve(const Lab *l, double *p)
{
	double m = sp_mean(l);
	if (l->level == 2) {
		p[0] = m, p[1] = sp_var(l), p[2] = sqrt(sp_var(l));
		return;
	}
	p[0] = m;
	for (int i = 0; i < 4; i++) p[1 + i] = (l->t[i] - m) * (l->t[i] - m);
	p[5] = sp_var(l);
}
static double sp_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void sp_draw(const Lab *l, LabView *v)
{
	UI  *ui = v->ui;
	Lab  in = *l;
	int  n  = sp_n(l);
	Rect whole = v->plot.box;
	for (int i = 0; l->play && i < 4; i++) in.t[i] = l->p[i];
	double m = sp_mean(&in), var = sp_var(&in), right[LAB_P];
	sp_solve(l, right);
	/* the values on a line, and once it is known the mean with one standard deviation around it */
	v->plot.box.h = whole.h * 3 / 10;
	lab_plot(v, -1, 13, -1, 2.6);
	float y0 = plot_y(&v->plot, 0);
	if (l->play || v->reveal || l->shown) {
		double sd = sqrt(var);
		canvas_fill_rect(ui->c, rect_make((int) plot_x(&v->plot, m - sd), (int) plot_y(&v->plot, 2), (int) (plot_x(&v->plot, m + sd) - plot_x(&v->plot, m - sd)), (int) (y0 - plot_y(&v->plot, 2))), GRAY_LIGHT);
		canvas_vline(ui->c, (int) plot_x(&v->plot, m), (int) plot_y(&v->plot, 2.2), (int) y0, dp(ui, 5), GRAY_BLACK);
	}
	canvas_line(ui->c, plot_x(&v->plot, -0.6), y0, plot_x(&v->plot, 12.6), y0, (float) dp(ui, 4), GRAY_BLACK);
	char buf[96];
	for (int k = 0; k <= 12; k += 2) {
		snprintf(buf, sizeof buf, "%d", k);
		canvas_vline(ui->c, (int) plot_x(&v->plot, k), (int) y0 - dp(ui, 8), (int) y0 + dp(ui, 8), dp(ui, 3), GRAY_BLACK);
		lab_text(v, k, -0.55, 0, 6, FONT_SANS, buf);
	}
	for (int i = 0; i < n; i++) { /* equal values one above the other */
		int below = 0;
		for (int j = 0; j < i; j++) below += in.t[j] == in.t[i];
		canvas_disc(ui->c, plot_x(&v->plot, in.t[i]), y0 - (float) dp(ui, 24 + below * 36), (float) dp(ui, 18), GRAY_BLACK);
	}
	v->plot.box = whole;
	lab_plot_page(v);
	if (l->play) {
		snprintf(buf, sizeof buf, "$\\mu = %g \\qquad \\sigma^2 = %g \\qquad \\sigma = %.2f$", round(m * 100) / 100, round(var * 100) / 100, sqrt(var));
		lab_label(v, 568, 300, buf);
		return;
	}
	if (l->level == 2) {
		static const char *name[] = { "$\\mu =$", "$\\sigma^2 =$", "$\\sigma =$" };
		for (int i = 0; i < n; i++) lab_number(v, lab_box(v, 250 + 160 * i, 280, 120, 80), l->t[i], FONT_SERIF, GRAY_BLACK);
		lab_label(v, 110, 280, "$x$");
		for (int k = 0; k < 3; k++) {
			lab_label(v, 120 + 360 * k, 440, name[k]);
			lab_cell(v, l, k, lab_box(v, 265 + 360 * k, 440, 170, 92), right[k]);
		}
		return;
	}
	lab_label(v, 110, 250, "$x$");
	lab_label(v, 110, 370, "$(x - \\mu)^2$");
	for (int i = 0; i < 4; i++) {
		lab_number(v, lab_box(v, 310 + 170 * i, 250, 120, 80), l->t[i], FONT_SERIF, GRAY_BLACK);
		lab_cell(v, l, 1 + i, lab_box(v, 310 + 170 * i, 370, 140, 88), right[1 + i]);
	}
	lab_label(v, 955, 250, "$\\mu =$");
	lab_cell(v, l, 0, lab_box(v, 1055, 250, 130, 84), right[0]);
	lab_label(v, 700, 500, "$\\sigma^2 =$");
	lab_cell(v, l, 5, lab_box(v, 850, 500, 170, 88), right[5]);
}

const LabDef LAB_SPREAD = {
	.id = "spread", .levels = 2, .height = 590, .params = { { "a", 0, 12, 1 }, { "b", 0, 12, 1 }, { "c", 0, 12, 1 }, { "d", 0, 12, 1 } }, .nparams = sp_nparams, .cells = sp_cells,
	.make = sp_make, .solve = sp_solve, .error = sp_error, .draw = sp_draw,
};

/* ---- bell ------------------------------------------------------------------------------- */

enum { BE_M, BE_S }; /* p[] and t[] */
#define BE_DRAWS 400

static double bell(const void *arg, double x)
{
	const double *q = arg, z = (x - q[BE_M]) / q[BE_S];
	return exp(-z * z / 2) / (q[BE_S] * sqrt(2 * M_PI));
}

static int be_nparams(const Lab *l) { return 2; }

static void be_make(Lab *l, uint32_t *rng)
{
	l->t[BE_M] = lab_rand(rng, -6, 6) * 0.5;
	do l->t[BE_S] = lab_rand(rng, 2, 8) * 0.25;
	while (l->t[BE_S] == 1 && l->t[BE_M] == 0);
	l->p[BE_M] = 0;
	l->p[BE_S] = 1;
}
static void   be_solve(const Lab *l, double *p) { p[BE_M] = l->t[BE_M], p[BE_S] = l->t[BE_S]; }
static double be_error(const Lab *l)
{
	double em = fabs(l->p[BE_M] - l->t[BE_M]), es = fabs(l->p[BE_S] - l->t[BE_S]);
	if (l->play) return 2;
	if (l->level == 1) return em + es < 1e-6 ? 0 : 1 + em + es;
	return MB_MAX(em / 0.25, es / 0.25); /* one step off is fine: draws are not exact */
}

/* From uniform numbers to a bell: the mean of twelve is close enough. */
static double draw_normal(uint32_t *rng)
{
	double s = 0;
	for (int i = 0; i < 12; i++) s += lab_rand(rng, 0, 9999) / 9999.0;
	return s - 6;
}

static void be_draw(const Lab *l, LabView *v)
{
	UI  *ui    = v->ui;
	bool draws = l->level == 2 && !l->play;
	lab_plot(v, -6, 6, -0.09, 0.86);
	if (draws) {
		uint32_t rng = l->seed * 2654435761u + 5;
		int      n[25] = { 0 };
		for (int i = 0; i < BE_DRAWS; i++) {
			int k = (int) floor((l->t[BE_M] + l->t[BE_S] * draw_normal(&rng) + 6.25) / 0.5);
			if (k >= 0 && k < 25) n[k]++;
		}
		for (int k = 0; k < 25; k++) bar(v, -6 + 0.5 * k, 0.44, 0, n[k] / (BE_DRAWS * 0.5), GRAY_LIGHT);
	}
	plot_axes(ui, &v->plot, "x", NULL);
	if (!l->play && !draws) plot_curve(ui, &v->plot, bell, l->t, dp(ui, 6), v->reveal ? 0 : dp(ui, 22), v->reveal ? GRAY_BLACK : GRAY_DARK);
	if (draws && v->reveal) plot_curve(ui, &v->plot, bell, l->t, dp(ui, 6), 0, GRAY_BLACK);
	plot_curve(ui, &v->plot, bell, l->p, dp(ui, 6), 0, v->reveal ? GRAY_MID : GRAY_BLACK);
	const double *q = v->reveal && !l->play ? l->t : l->p;
	char          tex[64];
	snprintf(tex, sizeof tex, "$\\mu = %g \\quad \\sigma = %g$", q[BE_M], q[BE_S]);
	lab_math(v, tex);
	if (v->reveal) return;
	double top = bell(l->p, l->p[BE_M]), side = l->p[BE_M] + l->p[BE_S];
	canvas_dashed_line(ui->c, plot_x(&v->plot, l->p[BE_M]), plot_y(&v->plot, 0), plot_x(&v->plot, l->p[BE_M]), plot_y(&v->plot, top), (float) dp(ui, 4), (float) dp(ui, 10), GRAY_DARK);
	lab_handle(v, BE_S, side, bell(l->p, side)); /* one standard deviation to the right */
	lab_handle(v, BE_M, l->p[BE_M], top);
}

static void be_drag(Lab *l, int spot, double x, double y)
{
	if (spot == BE_M) l->p[BE_M] = lab_snap(x, &l->def->params[BE_M]);
	else l->p[BE_S] = lab_snap(x - l->p[BE_M], &l->def->params[BE_S]);
}

const LabDef LAB_BELL = {
	.id = "bell", .levels = 2, .height = 600, .params = { { "\xCE\xBC", -4, 4, 0.25 }, { "\xCF\x83", 0.5, 3, 0.25 } }, .nparams = be_nparams,
	.make = be_make, .solve = be_solve, .error = be_error, .draw = be_draw, .drag = be_drag,
};

/* ---- bell-area ---------------------------------------------------------------------------- */

enum { AR_M, AR_S, AR_K, AR_Q }; /* t[]: the curve, how many standard deviations, which areas */

static double phi(double z) { return 0.5 * erfc(-z / sqrt(2)); }

/* The rule 68 - 95 - 99.7 cuts the bell into these, in percent, from -3 sigma to +3 sigma. */
static const double SLICE[] = { 0.15, 2.35, 13.5, 34, 34, 13.5, 2.35, 0.15 };
/* areas to find: from slice a to slice b */
static const int AREAS[][2] = { { 3, 4 }, { 2, 5 }, { 6, 7 }, { 0, 1 }, { 5, 7 }, { 0, 2 }, { 0, 4 }, { 3, 7 }, { 0, 5 }, { 2, 7 }, { 4, 5 }, { 2, 3 }, { 5, 5 }, { 2, 2 }, { 2, 4 }, { 3, 5 } };

static double area_of(int q)
{
	double s = 0;
	for (int i = AREAS[q][0]; i <= AREAS[q][1]; i++) s += SLICE[i];
	return s;
}

static int ar_nparams(const Lab *l) { return l->level == 1 || l->play ? 2 : 0; }
static int ar_cells(const Lab *l) { return l->level == 2 && !l->play ? 3 : 0; }

static void ar_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	t[AR_K] = lab_rand(rng, 1, 3);
	do {
		bool big = ar_cells(l) > 0; /* numbers as in real data: the curve itself is drawn without a scale */
		t[AR_M]  = big ? 50 + 10 * lab_rand(rng, -3, 3) : lab_rand(rng, -3, 3);
		t[AR_S]  = big ? lab_rand(rng, 1, 4) * 5 : lab_rand(rng, 2, 6) * 0.25;
	} while (!ar_cells(l) && fabs(t[AR_M]) + t[AR_K] * t[AR_S] > 5.75);
	for (int k = 0; k < 3; k++) {
		bool twice;
		do {
			t[AR_Q + k] = lab_rand(rng, 0, (int) MB_ARRAY_LEN(AREAS) - 1);
			twice       = false;
			for (int j = 0; j < k; j++) twice |= t[AR_Q + j] == t[AR_Q + k];
		} while (twice);
	}
	if (l->level == 1 || l->play) {
		l->p[0] = t[AR_M] - 0.25;
		l->p[1] = t[AR_M] + 0.25;
	}
}

static void ar_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) p[0] = t[AR_M] - t[AR_K] * t[AR_S], p[1] = t[AR_M] + t[AR_K] * t[AR_S];
	else for (int k = 0; k < 3; k++) p[k] = area_of((int) t[AR_Q + k]);
}

static double ar_error(const Lab *l)
{
	double p[LAB_P];
	if (l->play) return 2;
	if (l->level == 2) return lab_cells_error(l);
	ar_solve(l, p);
	return MB_MAX(fabs(l->p[0] - p[0]), fabs(l->p[1] - p[1])) < 1e-6 ? 0 : 2;
}

static void shade(LabView *v, const double *q, double a, double b)
{
	int X0 = (int) plot_x(&v->plot, MB_MAX(a, v->plot.xmin)), X1 = (int) plot_x(&v->plot, MB_MIN(b, v->plot.xmax)), Y0 = (int) plot_y(&v->plot, 0);
	for (int X = X0; X < X1; X++) {
		int Y = (int) plot_y(&v->plot, bell(q, plot_wx(&v->plot, (float) X)));
		canvas_vline(v->ui->c, X, Y, Y0, 1, GRAY_LIGHT);
	}
}

static void ar_draw(const Lab *l, LabView *v)
{
	UI           *ui = v->ui;
	const double *t  = l->t;
	char          buf[96], num[24];
	Rect          whole = v->plot.box;
	if (ar_cells(l)) {
		for (int k = 0; k < 3; k++) {
			const int *cut = AREAS[(int) t[AR_Q + k]];
			double     unit[2] = { 0, 1 }, edge[2] = { cut[0] - 4, cut[1] - 3 };
			v->plot.box = rect_make(whole.x + k * whole.w / 3 + dp(ui, 10), whole.y + dp(ui, 90), whole.w / 3 - dp(ui, 20), whole.h * 45 / 100);
			lab_plot(v, -3.6, 3.6, 0, 0.42);
			shade(v, unit, cut[0] == 0 ? -4 : edge[0], cut[1] == 7 ? 4 : edge[1]);
			plot_curve(ui, &v->plot, bell, unit, dp(ui, 5), 0, GRAY_BLACK);
			canvas_hline(ui->c, v->plot.box.x, v->plot.box.x + v->plot.box.w, v->plot.box.y + v->plot.box.h, dp(ui, 3), GRAY_BLACK);
			for (int e = 0; e < 2; e++) {
				if ((e ? cut[1] == 7 : cut[0] == 0)) continue;
				float X = plot_x(&v->plot, edge[e]);
				canvas_vline(ui->c, (int) X, (int) plot_y(&v->plot, bell(unit, edge[e])), (int) plot_y(&v->plot, 0), dp(ui, 4), GRAY_BLACK);
				plot_number(num, sizeof num, t[AR_M] + edge[e] * t[AR_S]);
				draw_text(ui->c, FONT_SERIF, dp(ui, FS_LABEL), X - text_width(FONT_SERIF, dp(ui, FS_LABEL), num) / 2, (int) plot_y(&v->plot, 0) + dp(ui, 48), num, GRAY_BLACK);
			}
		}
		v->plot.box = whole;
		lab_plot_page(v);
		double right[LAB_P];
		ar_solve(l, right);
		for (int k = 0; k < 3; k++) {
			lab_cell(v, l, k, lab_box(v, 172 + 379 * k, 480, 190, 88), right[k]);
			lab_label(v, 300 + 379 * k, 480, "$\\%$");
		}
	} else {
		double p[LAB_P] = { l->p[0], l->p[1] };
		if (v->reveal && !l->play) ar_solve(l, p);
		double lo = MB_MIN(p[0], p[1]), hi = MB_MAX(p[0], p[1]);
		lab_plot(v, -6, 6, -0.1, 0.95 / (t[AR_S] < 0.7 ? 1.05 : t[AR_S] * 1.6));
		v->plot.ymin = -0.13 * v->plot.ymax;
		shade(v, t, lo, hi);
		plot_axes(ui, &v->plot, "x", NULL);
		canvas_fill_rect(ui->c, rect_make((int) plot_x(&v->plot, 0) - dp(ui, 70), v->plot.box.y, dp(ui, 66), (int) (plot_y(&v->plot, 0) - (float) v->plot.box.y) - dp(ui, 4)), GRAY_WHITE);
		canvas_fill_rect(ui->c, rect_make((int) plot_x(&v->plot, 0) - dp(ui, 70), (int) plot_y(&v->plot, 0) + dp(ui, 12), dp(ui, 66), dp(ui, 60)), GRAY_WHITE);
		shade(v, t, lo, MB_MIN(hi, 0.02));
		plot_curve(ui, &v->plot, bell, t, dp(ui, 6), 0, GRAY_BLACK);
		for (int e = 0; e < 2; e++) canvas_vline(ui->c, (int) plot_x(&v->plot, p[e]), (int) plot_y(&v->plot, bell(t, p[e])), (int) plot_y(&v->plot, 0), dp(ui, 5), GRAY_BLACK);
		if (!v->reveal)
			for (int e = 0; e < 2; e++) lab_handle(v, e, p[e], 0);
		double inside = 100 * (phi((hi - t[AR_M]) / t[AR_S]) - phi((lo - t[AR_M]) / t[AR_S]));
		static const char *goal[] = { "68", "95", "99.7" };
		if (l->play || l->shown || v->reveal) snprintf(num, sizeof num, "%.1f", inside);
		else snprintf(num, sizeof num, "%s", goal[(int) t[AR_K] - 1]);
		if (l->play || !(l->shown || v->reveal)) snprintf(buf, sizeof buf, "$\\mu = %g \\quad \\sigma = %g \\qquad %s\\%%$", t[AR_M], t[AR_S], num);
		else snprintf(buf, sizeof buf, "$\\mu = %g \\quad \\sigma = %g \\qquad %s\\%% \\to %s\\%%$", t[AR_M], t[AR_S], num, goal[(int) t[AR_K] - 1]);
		lab_math(v, buf);
		return;
	}
	snprintf(buf, sizeof buf, "$\\mu = %g \\quad \\sigma = %g$", t[AR_M], t[AR_S]);
	lab_math(v, buf);
}

static void ar_drag(Lab *l, int spot, double x, double y) { l->p[spot] = lab_snap(x, &l->def->params[spot]); }

const LabDef LAB_BELL_AREA = {
	.id = "bell-area", .levels = 2, .height = 600, .params = { { "a", -6, 6, 0.25 }, { "b", -6, 6, 0.25 } }, .nparams = ar_nparams, .cells = ar_cells,
	.make = ar_make, .solve = ar_solve, .error = ar_error, .draw = ar_draw, .drag = ar_drag,
};
