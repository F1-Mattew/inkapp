/*
 * algebra.c - algebra one can see: areas for products, columns for sums.
 *
 * area: a rectangle cut in four. 1: (x + b)(x + d); 2: any two brackets, with
 *       signs. Exploring: the square (a + b)^2, its pieces and its area.
 * sum:  the sign sigma. 1: one term per value of i, with the substitution
 *       written; 2: without it, and i does not always start at 1; 3: with the
 *       rules, from the sum of the x_i. Exploring: columns that change (x_i)
 *       beside columns that do not (c).
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>

/* ---- area ------------------------------------------------------------------------ */

/* t[]: (a x + b)(c x + d) */
enum { AR_A, AR_B, AR_C, AR_D };
#define AR_UNIT 40.0 /* exploring: one unit of length */
enum { AR_X0 = 90, AR_Y0 = 70 };

static int ar_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int ar_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 4 : 5; }

static void ar_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	if (l->level == 1) {
		t[AR_A] = t[AR_C] = 1;
		t[AR_B] = lab_rand(rng, 1, 9), t[AR_D] = lab_rand(rng, 1, 9);
	} else {
		t[AR_A] = lab_rand(rng, 1, 4), t[AR_C] = lab_rand(rng, 1, 4);
		t[AR_B] = lab_rand_nz(rng, -7, 7);
		do t[AR_D] = lab_rand_nz(rng, -7, 7);
		while (t[AR_B] > 0 && t[AR_D] > 0);
	}
	l->p[0] = 5, l->p[1] = 3;
}

/* The pieces, from left to right and from top to bottom, then the terms in x together */
static void ar_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	int           k = 0;
	if (l->level > 1) p[k++] = t[AR_A] * t[AR_C];
	p[k++] = t[AR_A] * t[AR_D];
	p[k++] = t[AR_B] * t[AR_C];
	p[k++] = t[AR_B] * t[AR_D];
	p[k]   = t[AR_A] * t[AR_D] + t[AR_B] * t[AR_C];
}
static double ar_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void piece(LabView *v, double x, double y, double w, double h, uint8_t shade)
{
	float X0 = plot_x(&v->plot, x), Y0 = plot_y(&v->plot, y), X1 = plot_x(&v->plot, x + w), Y1 = plot_y(&v->plot, y + h);
	int   s  = dp(v->ui, 4);
	/* the borders of two neighbours fall on the same pixels */
	canvas_round_rect(v->ui->c, rect_make((int) X0 - s / 2, (int) Y0 - s / 2, (int) X1 - (int) X0 + s, (int) Y1 - (int) Y0 + s), 0, shade, s, GRAY_BLACK);
}

static void ar_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	char          tex[120], one[40], two[40];
	lab_plot_page(v);
	if (l->play) {
		double a = l->p[0], b = l->p[1], A = a * AR_UNIT, B = b * AR_UNIT;
		piece(v, AR_X0, AR_Y0, A, A, GRAY_WHITE);
		piece(v, AR_X0 + A, AR_Y0, B, A, GRAY_LIGHT);
		piece(v, AR_X0, AR_Y0 + A, A, B, GRAY_LIGHT);
		piece(v, AR_X0 + A, AR_Y0 + A, B, B, GRAY_WHITE);
		lab_label(v, AR_X0 + A / 2, 36, "$a$");
		lab_label(v, AR_X0 + A + B / 2, 36, "$b$");
		lab_label(v, 50, AR_Y0 + A / 2, "$a$");
		lab_label(v, 50, AR_Y0 + A + B / 2, "$b$");
		if (a >= 2) lab_label(v, AR_X0 + A / 2, AR_Y0 + A / 2, "$a^2$");
		if (a >= 2 && b >= 2) {
			lab_label(v, AR_X0 + A + B / 2, AR_Y0 + A / 2, "$ab$");
			lab_label(v, AR_X0 + A / 2, AR_Y0 + A + B / 2, "$ab$");
		}
		if (b >= 2) lab_label(v, AR_X0 + A + B / 2, AR_Y0 + A + B / 2, "$b^2$");
		snprintf(tex, sizeof tex, "$(a + b)^2 = %g^2 = %g$", a + b, (a + b) * (a + b));
		lab_label(v, 850, 90, tex);
		snprintf(tex, sizeof tex, "$a^2 + b^2 = %g + %g = %g$", a * a, b * b, a * a + b * b);
		lab_label(v, 850, 220, tex);
		snprintf(tex, sizeof tex, "$2ab = 2 \\times %g = %g$", a * b, 2 * a * b);
		lab_label(v, 850, 310, tex);
		snprintf(tex, sizeof tex, "$%g + %g = %g$", a * a + b * b, 2 * a * b, (a + b) * (a + b));
		lab_label(v, 850, 440, tex);
		lab_handle(v, 0, AR_X0 + A, AR_Y0 + A);
		return;
	}
	double right[LAB_P];
	ar_solve(l, right);
	static const char *const x[] = { "x", "" };
	lab_sum(one, sizeof one, t + AR_A, x, 2);
	lab_sum(two, sizeof two, t + AR_C, x, 2);
	snprintf(tex, sizeof tex, "$(%s)(%s)$", one, two);
	lab_label(v, 540, 40, tex);
	const double X[] = { 250, 680, 970 }, Y[] = { 150, 310, 430 }; /* the edges */
	for (int i = 0; i < 4; i++) piece(v, X[i % 2], Y[i / 2], X[i % 2 + 1] - X[i % 2], Y[i / 2 + 1] - Y[i / 2], i == 1 || i == 2 ? GRAY_LIGHT : GRAY_WHITE);
	/* the sides: each term with its sign */
	for (int i = 0; i < 4; i++) {
		double c = t[(int[]) { AR_C, AR_D, AR_A, AR_B }[i]];
		if (i % 2) snprintf(tex, sizeof tex, "$%s%g$", c > 0 ? "+" : "", c);
		else {
			lab_sum(one, sizeof one, &c, x, 1);
			snprintf(tex, sizeof tex, "$%s$", one);
		}
		double mid = i < 2 ? (X[i] + X[i + 1]) / 2 : (Y[i - 2] + Y[i - 1]) / 2;
		lab_label(v, i < 2 ? mid : 190, i < 2 ? 112 : mid, tex);
	}
	int           k      = 0;
	static const char *const unit[] = { "$x^2$", "$x$", "$x$", "" };
	for (int i = 0; i < 4; i++) {
		double cx = (X[i % 2] + X[i % 2 + 1]) / 2, cy = (Y[i / 2] + Y[i / 2 + 1]) / 2;
		if (!i && l->level == 1) {
			lab_label(v, cx, cy, unit[0]);
			continue;
		}
		lab_cell(v, l, k, lab_box(v, cx - (i < 3 ? 25 : 0), cy, 140, 84), right[k]);
		k++;
		if (i < 3) lab_label(v, cx + (i ? 68 : 76), cy, unit[i]);
	}
	/* the two shaded pieces together */
	piece(v, 330, 480, 40, 40, GRAY_LIGHT);
	lab_label(v, 405, 500, "$+$");
	piece(v, 440, 480, 40, 40, GRAY_LIGHT);
	lab_label(v, 520, 500, "$=$");
	lab_cell(v, l, k, lab_box(v, 630, 500, 150, 84), right[k]);
	lab_label(v, 730, 500, "$x$");
}

static void ar_drag(Lab *l, int spot, double x, double y)
{
	(void) spot;
	l->p[0] = lab_snap(((x - AR_X0) + (y - AR_Y0)) / 2 / AR_UNIT, &l->def->params[0]);
}

const LabDef LAB_AREA = {
	.id = "area", .levels = 2, .height = 590, .params = { { "a", 1, 7, 1 }, { "b", 1, 5, 1 } }, .nparams = ar_nparams, .cells = ar_cells,
	.make = ar_make, .solve = ar_solve, .error = ar_error, .draw = ar_draw, .drag = ar_drag,
};

/* ---- sum --------------------------------------------------------------------------- */

/* t[]: the term is a i + b, or i^2 + b; i goes from FROM to FROM + 2.
 * Level 3: a x_i + b, n values whose sum is S. */
enum { SU_A, SU_B, SU_FROM, SU_SQUARE, SU_N, SU_S };
static const double SU_X[] = { 2, 5, 1, 4, 3 }; /* exploring */

static int su_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int su_cells(const Lab *l) { return l->play ? 0 : l->level == 3 ? 3 : 4; }

static void su_make(Lab *l, uint32_t *rng)
{
	double *t    = l->t;
	t[SU_A]      = lab_rand(rng, 2, 6);
	t[SU_B]      = lab_rand_nz(rng, l->level == 1 ? 1 : -5, l->level == 1 ? 9 : 5);
	t[SU_FROM]   = l->level == 2 ? lab_rand(rng, 0, 4) : 1;
	t[SU_SQUARE] = l->level == 2 && lab_rand(rng, 0, 1);
	t[SU_N]      = lab_rand(rng, 3, 9);
	t[SU_S]      = lab_rand(rng, 4, 30);
	l->p[0] = 4, l->p[1] = 3;
}

static double su_term(const Lab *l, double i) { return (l->t[SU_SQUARE] ? i * i : l->t[SU_A] * i) + l->t[SU_B]; }

static void su_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 3) {
		p[0] = t[SU_A] * t[SU_S], p[1] = t[SU_N] * t[SU_B], p[2] = p[0] + p[1];
		return;
	}
	p[3] = 0;
	for (int k = 0; k < 3; k++) p[3] += p[k] = su_term(l, t[SU_FROM] + k);
}
static double su_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* n columns of unit squares, h(k) high, and under each its name */
static void columns(LabView *v, double x0, int n, double c)
{
	const double u = 54, base = 340;
	char         tex[40];
	for (int k = 0; k < n; k++) {
		double h = c ? c : SU_X[k], x = x0 + k * (u + 40);
		for (int q = 0; q < (int) h; q++) piece(v, x, base - (q + 1) * u, u, u, GRAY_LIGHT);
		if (c) snprintf(tex, sizeof tex, "$c$");
		else snprintf(tex, sizeof tex, "$x_%d$", k + 1);
		lab_label(v, x + u / 2, base + 36, tex);
	}
}

static void su_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	char          tex[200], a[60];
	double        right[LAB_P];
	lab_plot_page(v);
	if (l->play) {
		int    n = (int) l->p[0], c = (int) l->p[1];
		double s = 0;
		columns(v, 60, n, 0);
		columns(v, 640, n, c);
		size_t len = (size_t) snprintf(tex, sizeof tex, "$");
		for (int k = 0; k < n; k++) {
			s += SU_X[k];
			len += (size_t) snprintf(tex + len, sizeof tex - len, "%s%g", k ? " + " : "", SU_X[k]);
		}
		if (n > 1) snprintf(tex + len, sizeof tex - len, " = %g$", s);
		else snprintf(tex + len, sizeof tex - len, "$");
		lab_label(v, 285, 440, "$\\sum x_i$");
		lab_label(v, 285, 520, tex);
		len = (size_t) snprintf(tex, sizeof tex, "$");
		for (int k = 0; k < n; k++) len += (size_t) snprintf(tex + len, sizeof tex - len, "%s%d", k ? " + " : "", c);
		snprintf(tex + len, sizeof tex - len, " = %d \\times %d = %d$", n, c, n * c);
		lab_label(v, 850, 440, "$\\sum c$");
		lab_label(v, 850, 520, tex);
		return;
	}
	su_solve(l, right);
	if (l->level == 3) {
		static const char *const term[] = { "x_i", "" };
		lab_sum(a, sizeof a, t, term, 2);
		snprintf(tex, sizeof tex, "$\\sum_{i=1}^{%g} x_i = %g \\qquad\\quad \\sum_{i=1}^{%g} (%s) = \\; ?$", t[SU_N], t[SU_S], t[SU_N], a);
		lab_label(v, 540, 90, tex);
		snprintf(tex, sizeof tex, "$\\sum %g x_i$", t[SU_A]);
		lab_label(v, 200, 260, tex);
		snprintf(tex, sizeof tex, "$\\sum %s%g%s$", t[SU_B] < 0 ? "(" : "", t[SU_B], t[SU_B] < 0 ? ")" : "");
		lab_label(v, 540, 260, tex);
		lab_label(v, 890, 260, "$\\sum$");
		for (int k = 0; k < 3; k++) lab_cell(v, l, k, lab_box(v, 200 + 345 * k, 380, 180, 92), right[k]);
		lab_label(v, 370, 380, "$+$");
		lab_label(v, 718, 380, "$=$");
		return;
	}
	const char *b = t[SU_B] < 0 ? "-" : "+";
	if (t[SU_SQUARE]) snprintf(a, sizeof a, "i^2 %s %g", b, fabs(t[SU_B]));
	else snprintf(a, sizeof a, "%gi %s %g", t[SU_A], b, fabs(t[SU_B]));
	snprintf(tex, sizeof tex, "$\\sum_{i=%g}^{%g} (%s)$", t[SU_FROM], t[SU_FROM] + 2, a);
	lab_label(v, 540, 90, tex);
	for (int k = 0; k < 3; k++) {
		double i = t[SU_FROM] + k, x = 170 + 270 * k;
		snprintf(tex, sizeof tex, "$i = %g$", i);
		lab_label(v, x, 225, tex);
		if (l->level == 1) {
			snprintf(tex, sizeof tex, "$%g \\times %g + %g$", t[SU_A], i, t[SU_B]);
			lab_label(v, x, 300, tex);
		}
		lab_cell(v, l, k, lab_box(v, x, 390, 150, 92), right[k]);
		lab_label(v, x + 135, 390, k < 2 ? "$+$" : "$=$");
	}
	lab_cell(v, l, 3, lab_box(v, 990, 390, 170, 92), right[3]);
}

const LabDef LAB_SUM = {
	.id = "sum", .levels = 3, .height = 590, .params = { { "n", 1, 5, 1 }, { "c", 1, 5, 1 } }, .nparams = su_nparams, .cells = su_cells,
	.make = su_make, .solve = su_solve, .error = su_error, .draw = su_draw,
};
