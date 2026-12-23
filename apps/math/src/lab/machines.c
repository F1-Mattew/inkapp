/*
 * machines.c - a function as a machine: a number goes in, a number comes out.
 *
 * machine: 1: follow the numbers forwards, then backwards; 2: which machine
 *          is it? 3: the same two machines in both orders.
 * logs:    1: read logarithms as "how many times"; 2: the rules.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>

/* ---- machine ----------------------------------------------------------------- */

/* t[]: x -> times a -> plus b */
enum { MA_A, MA_B, MA_X, MA_X2, MA_X3 };
enum { X_IN = 110, X_ONE = 330, X_MID = 555, X_TWO = 780, X_OUT = 1010 }; /* the columns */

static int ma_nparams(const Lab *l) { return l->play ? 3 : 0; }
static int ma_cells(const Lab *l) { return l->play ? 0 : l->level == 2 ? 2 : 4; }

static void ma_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	do t[MA_A] = lab_rand_nz(rng, -4, 5);
	while (t[MA_A] == 1);
	t[MA_B]  = lab_rand_nz(rng, -6, 6);
	t[MA_X]  = lab_rand_nz(rng, l->level == 3 ? -3 : -4, l->level == 3 ? 3 : 5);
	do t[MA_X2] = lab_rand(rng, -4, 5);
	while (t[MA_X2] == t[MA_X]);
	do t[MA_X3] = lab_rand(rng, -4, 5);
	while (t[MA_X3] == t[MA_X] || t[MA_X3] == t[MA_X2]);
	l->p[0] = 2, l->p[1] = 3, l->p[2] = -1;
}

static void ma_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	double        x = t[MA_X], a = t[MA_A], b = t[MA_B];
	if (l->level == 1) p[0] = a * x, p[1] = a * x + b, p[2] = a * t[MA_X2], p[3] = t[MA_X2];
	else if (l->level == 2) p[0] = a, p[1] = b;
	else p[0] = x * x, p[1] = x * x + b, p[2] = x + b, p[3] = (x + b) * (x + b);
}
static double ma_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* "x 3", "+ 2", "- 5"; "( )^2" when the operation is 's' */
static void op_text(char *out, size_t n, char op, double v)
{
	if (op == 's') snprintf(out, n, "$(\\;\\;)^2$");
	else if (op == 'x') snprintf(out, n, "$\\times %s%g%s$", v < 0 ? "(" : "", v, v < 0 ? ")" : "");
	else snprintf(out, n, "$%c\\,%g$", v < 0 ? '-' : '+', fabs(v));
}

static void box(LabView *v, double x, double y, const char *tex)
{
	canvas_round_rect(v->ui->c, lab_box(v, x, y, 200, 96), dp(v->ui, 16), GRAY_WHITE, dp(v->ui, 5), GRAY_BLACK);
	if (tex) lab_label(v, x, y, tex);
}

static void chain(LabView *v, double y, const char *one, const char *two)
{
	lab_arrow(v, X_IN + 65, y, X_ONE - 104, y, 4, GRAY_BLACK);
	lab_arrow(v, X_ONE + 100, y, X_MID - 65, y, 4, GRAY_BLACK);
	lab_arrow(v, X_MID + 65, y, X_TWO - 104, y, 4, GRAY_BLACK);
	lab_arrow(v, X_TWO + 100, y, X_OUT - 65, y, 4, GRAY_BLACK);
	box(v, X_ONE, y, one);
	box(v, X_TWO, y, two);
}

static void value(LabView *v, double x, double y, double n) { lab_number(v, lab_box(v, x, y, 130, 80), n, FONT_SERIF, GRAY_BLACK); }
static Rect cell_at(LabView *v, double x, double y) { return lab_box(v, x, y, 126, 84); }

static void ma_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	double        right[LAB_P], a = l->play ? l->p[1] : t[MA_A], b = l->play ? l->p[2] : t[MA_B], x = l->play ? l->p[0] : t[MA_X];
	char          one[32], two[32];
	lab_plot_page(v);
	ma_solve(l, right);
	op_text(one, sizeof one, 'x', a);
	op_text(two, sizeof two, '+', b);
	if (l->level == 3 && !l->play) {
		op_text(one, sizeof one, 's', 0);
		for (int k = 0; k < 2; k++) {
			double y = 150 + 230 * k;
			chain(v, y, k ? two : one, k ? one : two);
			value(v, X_IN, y, x);
			lab_cell(v, l, 2 * k, cell_at(v, X_MID, y), right[2 * k]);
			lab_cell(v, l, 2 * k + 1, cell_at(v, X_OUT, y), right[2 * k + 1]);
		}
		return;
	}
	bool find = l->level == 2 && !l->play;
	chain(v, 170, find ? NULL : one, find ? NULL : two);
	lab_label(v, X_IN, 170, "$x$");
	lab_label(v, X_MID, 170, "$u$");
	lab_label(v, X_OUT, 170, "$y$");
	if (find) {
		lab_label(v, X_ONE - 60, 170, "$\\times$");
		lab_label(v, X_TWO - 60, 170, "$+$");
		lab_cell(v, l, 0, lab_box(v, X_ONE + 26, 170, 120, 74), right[0]);
		lab_cell(v, l, 1, lab_box(v, X_TWO + 26, 170, 120, 74), right[1]);
		for (int k = 0; k < 3; k++) {
			double y = 300 + 90 * k;
			value(v, X_IN, y, t[MA_X + k]);
			lab_arrow(v, X_IN + 90, y, X_OUT - 90, y, 3, GRAY_MID);
			value(v, X_OUT, y, a * t[MA_X + k] + b);
		}
		return;
	}
	value(v, X_IN, 330, x);
	if (l->play) {
		value(v, X_MID, 330, a * x);
		value(v, X_OUT, 330, a * x + b);
		return;
	}
	lab_cell(v, l, 0, cell_at(v, X_MID, 330), right[0]);
	lab_cell(v, l, 1, cell_at(v, X_OUT, 330), right[1]);
	value(v, X_OUT, 450, a * t[MA_X2] + b);
	lab_cell(v, l, 2, cell_at(v, X_MID, 450), right[2]);
	lab_cell(v, l, 3, cell_at(v, X_IN, 450), right[3]);
}

const LabDef LAB_MACHINE = {
	.id = "machine", .levels = 3, .height = 540, .params = { { "x", -5, 5, 1 }, { "a", -4, 4, 1 }, { "b", -6, 6, 1 } }, .nparams = ma_nparams, .cells = ma_cells,
	.make = ma_make, .solve = ma_solve, .error = ma_error, .draw = ma_draw,
};

/* ---- logs ----------------------------------------------------------------------- */

/* t[]: level 1: the base and four exponents; level 2: log A, log B, and two powers */
enum { LO_BASE, LO_K };
enum { LO_LA, LO_LB, LO_N, LO_M };

static int lo_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int lo_cells(const Lab *l) { return l->play ? 0 : 4; }

static void lo_make(Lab *l, uint32_t *rng)
{
	static const int bases[] = { 2, 2, 3, 5, 10 }, most[] = { 6, 6, 4, 3, 5 };
	double          *t = l->t;
	l->p[0] = 2, l->p[1] = 3;
	if (l->level == 2) {
		t[LO_LA] = lab_rand(rng, 2, 9);
		do t[LO_LB] = lab_rand(rng, 2, 9);
		while (t[LO_LB] == t[LO_LA]);
		t[LO_N] = lab_rand(rng, 2, 4);
		t[LO_M] = lab_rand(rng, 2, 3);
		return;
	}
	int i = lab_rand(rng, 0, (int) MB_ARRAY_LEN(bases) - 1);
	t[LO_BASE]  = bases[i];
	t[LO_K]     = lab_rand(rng, 2, most[i]);
	t[LO_K + 1] = -lab_rand(rng, 1, 3);
	t[LO_K + 2] = lab_rand(rng, 0, 1);
	do t[LO_K + 3] = lab_rand(rng, 2, most[i] - (bases[i] == 10)); /* typed as a value: not too long */
	while (t[LO_K + 3] == t[LO_K]);
}

static void lo_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 2) p[0] = t[LO_LA] + t[LO_LB], p[1] = t[LO_LA] - t[LO_LB], p[2] = t[LO_N] * t[LO_LA], p[3] = -t[LO_M] * t[LO_LB];
	else p[0] = t[LO_K], p[1] = t[LO_K + 1], p[2] = t[LO_K + 2], p[3] = pow(t[LO_BASE], t[LO_K + 3]);
}
static double lo_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* The same places, named twice: the number above, its exponent below. */
static void ruler(LabView *v, double base, int from, int to, int mark)
{
	Canvas *c = v->ui->c;
	double  y = 160, x0 = 90, gap = (1046.0 - 90) / (to - from);
	lab_arrow(v, 30, y, 1116, y, 4, GRAY_BLACK);
	for (int k = from; k <= to; k++) {
		double x = x0 + (k - from) * gap;
		char   buf[48];
		if (k == mark) canvas_disc(c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(v->ui, 16), GRAY_BLACK);
		canvas_vline(c, (int) plot_x(&v->plot, x), (int) plot_y(&v->plot, y - 14), (int) plot_y(&v->plot, y + 14), dp(v->ui, 4), GRAY_BLACK);
		if (k < 0) snprintf(buf, sizeof buf, "$\\frac{1}{%.0f}$", pow(base, -k));
		else snprintf(buf, sizeof buf, "$%.0f$", pow(base, k));
		lab_label(v, x, y - 62, buf);
		snprintf(buf, sizeof buf, "$%d$", k);
		lab_label(v, x, y + 52, buf);
	}
}

static void lo_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	double        right[LAB_P];
	char          tex[4][80], head[80];
	lab_plot_page(v);
	lo_solve(l, right);
	if (l->play) {
		int b = (int) l->p[0], n = (int) l->p[1];
		ruler(v, b, -2, 5, n);
		if (n < 0) snprintf(head, sizeof head, "$%d^{%d} = \\frac{1}{%.0f} \\qquad \\log_{%d} \\frac{1}{%.0f} = %d$", b, n, pow(b, -n), b, pow(b, -n), n);
		else snprintf(head, sizeof head, "$%d^{%d} = %.0f \\qquad \\log_{%d} %.0f = %d$", b, n, pow(b, n), b, pow(b, n), n);
		lab_label(v, 568, 350, head);
		return;
	}
	if (l->level == 1) {
		int b = (int) t[LO_BASE], k = (int) t[LO_K], neg = (int) t[LO_K + 1], one = (int) t[LO_K + 2];
		ruler(v, b, 0, 3, 99);
		snprintf(tex[0], sizeof tex[0], "$\\log_{%d} %.0f =$", b, pow(b, k));
		snprintf(tex[1], sizeof tex[1], "$\\log_{%d} \\frac{1}{%.0f} =$", b, pow(b, -neg));
		snprintf(tex[2], sizeof tex[2], "$\\log_{%d} %d =$", b, one ? b : 1);
		snprintf(tex[3], sizeof tex[3], "$%d = \\log_{%d}$", (int) t[LO_K + 3], b);
	} else {
		snprintf(head, sizeof head, "$\\log A = %g \\qquad \\log B = %g$", t[LO_LA], t[LO_LB]);
		lab_label(v, 568, 130, head);
		snprintf(tex[0], sizeof tex[0], "$\\log(A \\times B) =$");
		snprintf(tex[1], sizeof tex[1], "$\\log \\frac{A}{B} =$");
		snprintf(tex[2], sizeof tex[2], "$\\log(A^{%g}) =$", t[LO_N]);
		snprintf(tex[3], sizeof tex[3], "$\\log \\frac{1}{B^{%g}} =$", t[LO_M]);
	}
	for (int k = 0; k < 4; k++) {
		double x = k % 2 ? 730 : 180, y = 330 + k / 2 * 130;
		lab_label(v, x, y, tex[k]);
		lab_cell(v, l, k, lab_box(v, x + 245, y, 190, 88), right[k]);
	}
}

const LabDef LAB_LOGS = {
	.id = "logs", .levels = 2, .height = 560, .params = { { "b", 2, 10, 1 }, { "n", -2, 5, 1 } }, .nparams = lo_nparams, .cells = lo_cells,
	.make = lo_make, .solve = lo_solve, .error = lo_error, .draw = lo_draw,
};
