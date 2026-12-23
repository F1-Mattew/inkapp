/*
 * functions.c - labs on functions.
 *
 * match-curve: put y = a f(x - h) + k onto the dashed curve.
 *   1: h and k; 2: a too; 3: another f, and your curve shows only once checked.
 * match-line: the same with y = mx + p.
 *   1: whole and half slopes; 2: finer ones; 3: through two points, blind.
 * rate: how fast a curve climbs between two of its points.
 *   1: from the picture; 2: put B so that the line AB has a given slope.
 * growth: y = a b^x. 1: only b; 2: both; 3: through two points, blind.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum { H, K, A };                    /* p[] */
enum { T_H, T_K, T_A, T_F };         /* t[]: the target, and which f */
enum { F_SQUARE, F_ABS, F_SQRT };

typedef struct {
	int    f;
	double h, k, a;
} Curve;

static double base(int f, double x) { return f == F_SQUARE ? x * x : f == F_ABS ? fabs(x) : sqrt(x); }
static double curve(const void *arg, double x)
{
	const Curve *c = arg;
	return c->a * base(c->f, x - c->h) + c->k;
}
static bool blind(const Lab *l) { return l->level >= 3 && !l->play; }

static int mc_nparams(const Lab *l) { return l->level == 1 && !l->play ? 2 : 3; }

static void mc_make(Lab *l, uint32_t *rng)
{
	static const double as[] = { -2, -1.5, -1, -0.5, 0.5, 1.5, 2 };
	l->t[T_H] = lab_rand(rng, -4, 4);
	l->t[T_K] = lab_rand(rng, -2, 2);
	l->t[T_A] = l->level == 1 ? 1 : as[lab_rand(rng, 0, (int) MB_ARRAY_LEN(as) - 1)];
	l->t[T_F] = l->level < 3 ? F_SQUARE : lab_rand(rng, F_ABS, F_SQRT);
	l->p[A]   = 1;
}

static void mc_solve(const Lab *l, double *p)
{
	p[H] = l->t[T_H];
	p[K] = l->t[T_K];
	p[A] = l->t[T_A];
}

static double mc_error(const Lab *l)
{
	double e = fabs(l->p[H] - l->t[T_H]) + fabs(l->p[K] - l->t[T_K]) + fabs(l->p[A] - l->t[T_A]);
	return e < 1e-6 ? 0 : 1 + e;
}

/* y = 2(x - 1)^2 + 3, without the parts that do nothing */
static void formula(char *out, size_t n, const Curve *c)
{
	char a[24] = "", in[32], k[24] = "";
	if (c->a == -1) snprintf(a, sizeof a, "-");
	else if (c->a != 1) snprintf(a, sizeof a, "%g", c->a);
	if (c->h) snprintf(in, sizeof in, "x %c %g", c->h > 0 ? '-' : '+', fabs(c->h));
	else snprintf(in, sizeof in, "x");
	if (c->k) snprintf(k, sizeof k, " %c %g", c->k > 0 ? '+' : '-', fabs(c->k));
	if (c->a == 0) snprintf(out, n, "$y = %g$", c->k);
	else if (c->f == F_SQUARE) snprintf(out, n, c->h ? "$y = %s(%s)^2%s$" : "$y = %s%s^2%s$", a, in, k);
	else if (c->f == F_ABS) snprintf(out, n, "$y = %s|%s|%s$", a, in, k);
	else snprintf(out, n, "$y = %s\\sqrt{%s}%s$", a, in, k);
}

static void mc_draw(const Lab *l, LabView *v)
{
	UI   *ui     = v->ui;
	int   f      = (int) l->t[T_F];
	Curve mine   = { f, l->p[H], l->p[K], l->p[A] }, target = { f, l->t[T_H], l->t[T_K], l->t[T_A] }, plain = { f, 0, 0, 1 };
	bool  hidden = blind(l) && !l->shown && !v->reveal;
	lab_plot_square(v, 73);
	plot_axes(ui, &v->plot, "x", "y");
	plot_curve(ui, &v->plot, curve, &plain, dp(ui, 3), 0, GRAY_LIGHT); /* where f itself is */
	if (!l->play) plot_curve(ui, &v->plot, curve, &target, dp(ui, 6), v->reveal ? 0 : dp(ui, 22), v->reveal ? GRAY_BLACK : GRAY_DARK);
	char tex[96];
	formula(tex, sizeof tex, v->reveal && !l->play ? &target : &mine);
	if (!hidden) plot_curve(ui, &v->plot, curve, &mine, dp(ui, 6), 0, v->reveal ? GRAY_MID : GRAY_BLACK);
	lab_math(v, tex);
	if (blind(l) || v->reveal) return;
	if (mc_nparams(l) > 2) lab_handle(v, A, l->p[H] + 1, l->p[K] + l->p[A]);
	lab_handle(v, H, l->p[H], l->p[K]);
}

static void mc_drag(Lab *l, int spot, double x, double y)
{
	const LabParam *q = l->def->params;
	if (spot == A) {
		l->p[A] = lab_snap(y - l->p[K], &q[A]);
	} else {
		l->p[H] = lab_snap(x, &q[H]);
		l->p[K] = lab_snap(y, &q[K]);
	}
}

const LabDef LAB_MATCH_CURVE = {
	.id      = "match-curve",
	.levels  = 3,
	.height  = 600,
	.params  = { { "h", -6, 6, 0.5 }, { "k", -3.5, 3.5, 0.5 }, { "a", -3, 3, 0.5 } },
	.nparams = mc_nparams,
	.make    = mc_make,
	.solve   = mc_solve,
	.error   = mc_error,
	.draw    = mc_draw,
	.drag    = mc_drag,
};

/* ---- match-line -------------------------------------------------------------- */

enum { M, P };                             /* p[] */
enum { ML_M, ML_P, ML_X1, ML_X2 };         /* t[] */

static double line_at(const void *arg, double x) { return ((const double *) arg)[0] * x + ((const double *) arg)[1]; }

static int ml_nparams(const Lab *l) { return 2; }

static void ml_make(Lab *l, uint32_t *rng)
{
	double step = l->level == 2 ? 0.25 : 0.5, m, p, x1, x2;
	bool   fits;
	do {
		m = lab_rand_nz(rng, (int) (-2.5 / step), (int) (2.5 / step)) * step;
		p = lab_rand(rng, -3, 3);
		/* two points in view, on the grid, and not where the line crosses the y axis */
		x1   = lab_rand(rng, -3, 2) * 2;
		x2   = x1 + lab_rand(rng, 1, 3) * 2;
		fits = l->level < 3 ? fabs(2 * m + p) <= 3.5 : x1 * x2 != 0 && x2 <= 6 && fabs(m * x1 + p) <= 3.2 && fabs(m * x2 + p) <= 3.2;
	} while (!fits);
	l->t[ML_M] = m, l->t[ML_P] = p, l->t[ML_X1] = x1, l->t[ML_X2] = x2;
	l->p[M]    = l->play ? 0.5 : 0;
	l->p[P]    = l->play ? 1 : 0;
}

static void ml_solve(const Lab *l, double *p) { p[M] = l->t[ML_M], p[P] = l->t[ML_P]; }

static double ml_error(const Lab *l)
{
	double e = fabs(l->p[M] - l->t[ML_M]) + fabs(l->p[P] - l->t[ML_P]);
	return l->play ? 2 : e < 1e-6 ? 0 : 1 + e;
}

static void ml_draw(const Lab *l, LabView *v)
{
	UI   *ui     = v->ui;
	bool  points = blind(l), hidden = points && !l->shown && !v->reveal;
	lab_plot_square(v, 73);
	plot_axes(ui, &v->plot, "x", "y");
	if (!l->play && (!points || v->reveal)) plot_curve(ui, &v->plot, line_at, &l->t[ML_M], dp(ui, 6), v->reveal ? 0 : dp(ui, 22), v->reveal ? GRAY_BLACK : GRAY_DARK);
	if (!hidden) plot_curve(ui, &v->plot, line_at, &l->p[M], dp(ui, 6), 0, v->reveal ? GRAY_MID : GRAY_BLACK);
	for (int k = 0; points && k < 2; k++) {
		double x = l->t[ML_X1 + k], y = line_at(&l->t[ML_M], x);
		char   name[32], a[12], b[12];
		plot_number(a, sizeof a, x);
		plot_number(b, sizeof b, y);
		snprintf(name, sizeof name, "(%s, %s)", a, b);
		canvas_disc(ui->c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(ui, 14), GRAY_BLACK);
		lab_text(v, x, y, 0, 46, FONT_SERIF, name);
	}
	const double *q = v->reveal && !l->play ? &l->t[ML_M] : &l->p[M];
	char          tex[64], m[24] = "", c[24] = "";
	if (q[0] == -1) snprintf(m, sizeof m, "-");
	else if (q[0] != 1) snprintf(m, sizeof m, "%g", q[0]);
	if (q[1]) snprintf(c, sizeof c, " %c %g", q[1] > 0 ? '+' : '-', fabs(q[1]));
	if (q[0] == 0) snprintf(tex, sizeof tex, "$y = %g$", q[1]);
	else snprintf(tex, sizeof tex, "$y = %sx%s$", m, c);
	lab_math(v, tex);
	if (points || v->reveal) return;
	if (l->play) { /* one step to the right, m up */
		canvas_dashed_line(ui->c, plot_x(&v->plot, 0), plot_y(&v->plot, q[1]), plot_x(&v->plot, 1), plot_y(&v->plot, q[1]), (float) dp(ui, 4), (float) dp(ui, 10), GRAY_DARK);
		canvas_dashed_line(ui->c, plot_x(&v->plot, 1), plot_y(&v->plot, q[1]), plot_x(&v->plot, 1), plot_y(&v->plot, q[1] + q[0]), (float) dp(ui, 4), (float) dp(ui, 10), GRAY_DARK);
	}
	lab_handle(v, M, 2, 2 * l->p[M] + l->p[P]);
	lab_handle(v, P, 0, l->p[P]);
}

static void ml_drag(Lab *l, int spot, double x, double y)
{
	const LabParam *q = l->def->params;
	if (spot == M) l->p[M] = lab_snap((y - l->p[P]) / 2, &q[M]);
	else l->p[P] = lab_snap(y, &q[P]);
}

const LabDef LAB_MATCH_LINE = {
	.id = "match-line", .levels = 3, .height = 600, .params = { { "m", -3, 3, 0.25 }, { "p", -3.5, 3.5, 0.5 } }, .nparams = ml_nparams,
	.make = ml_make, .solve = ml_solve, .error = ml_error, .draw = ml_draw, .drag = ml_drag,
};

/* ---- rate -------------------------------------------------------------------- */

/* t[]: y = s (x - h)^2 / 2 + k, the two points, and the slope to reach */
enum { RA_S, RA_H, RA_K, RA_A, RA_B, RA_M };

static double bowl(const void *arg, double x)
{
	const double *t = arg;
	return t[RA_S] * (x - t[RA_H]) * (x - t[RA_H]) / 2 + t[RA_K];
}
static double secant(const double *t, double a, double b) { return a == b ? t[RA_S] * (a - t[RA_H]) : (bowl(t, b) - bowl(t, a)) / (b - a); }

static int ra_nparams(const Lab *l) { return l->play ? 2 : l->level == 1 ? 0 : 1; }
static int ra_cells(const Lab *l) { return !l->play && l->level == 1 ? 3 : 0; }

static void ra_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, start;
	bool    fits;
	do { /* both an even or both an odd distance from the top: the slope is whole */
		t[RA_S] = lab_rand_nz(rng, l->level == 1 ? -2 : -1, l->level == 1 ? 2 : 1);
		t[RA_H] = lab_rand(rng, -2, 2);
		t[RA_K] = -t[RA_S] * lab_rand(rng, 1, 3);
		t[RA_A] = t[RA_H] + lab_rand(rng, -3, 3);
		t[RA_B] = t[RA_A] + 2 * lab_rand_nz(rng, -3, 3);
		double top = l->level == 1 ? 5 : 3.4, a = t[RA_A], b = t[RA_B];
		start = a + (b > a ? -1 : 1); /* B starts on the other side of A */
		fits  = fabs(bowl(t, a)) <= top && fabs(bowl(t, b)) <= top && fabs(a) <= 6 && fabs(b) <= 6 && secant(t, a, b) != 0 && (l->level > 1 ? fabs(bowl(t, start)) <= top : a < b);
	} while (!fits);
	t[RA_M] = secant(t, t[RA_A], t[RA_B]);
	/* p[]: where B is, then A when it moves too */
	if (l->play) l->p[0] = t[RA_H] + 2, l->p[1] = t[RA_H] + 1;
	else l->p[0] = start;
}

static void ra_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) p[0] = t[RA_B] - t[RA_A], p[1] = bowl(t, t[RA_B]) - bowl(t, t[RA_A]), p[2] = t[RA_M];
	else p[0] = t[RA_B];
}

static double ra_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level == 1) return lab_cells_error(l);
	return l->p[0] == l->t[RA_B] ? 0 : 1 + fabs(l->p[0] - l->t[RA_B]);
}

static void ra_draw(const Lab *l, LabView *v)
{
	UI           *ui = v->ui;
	const double *t  = l->t;
	bool          one = l->level == 1 && !l->play;
	double        a = l->play ? l->p[1] : t[RA_A], b = one || (v->reveal && !l->play) ? t[RA_B] : l->p[0];
	double        ya = bowl(t, a), yb = bowl(t, b), m = secant(t, a, b), chord[2] = { m, ya - m * a };
	Rect          whole = v->plot.box;
	if (one) v->plot.box.w = whole.w * 2 / 3;
	lab_plot_square(v, one ? 52 : 73);
	plot_axes(ui, &v->plot, "x", "y");
	if (!one && !l->play) { /* the direction to reach */
		double goal[2] = { t[RA_M], ya - t[RA_M] * a };
		plot_curve(ui, &v->plot, line_at, goal, dp(ui, 5), dp(ui, 22), GRAY_DARK);
	}
	plot_curve(ui, &v->plot, bowl, t, dp(ui, 6), 0, GRAY_BLACK);
	if (one || l->play || v->reveal || l->shown) plot_curve(ui, &v->plot, line_at, chord, dp(ui, 4), 0, GRAY_MID);
	if (one || l->play) { /* run, then rise */
		canvas_dashed_line(ui->c, plot_x(&v->plot, a), plot_y(&v->plot, ya), plot_x(&v->plot, b), plot_y(&v->plot, ya), (float) dp(ui, 4), (float) dp(ui, 10), GRAY_DARK);
		canvas_dashed_line(ui->c, plot_x(&v->plot, b), plot_y(&v->plot, ya), plot_x(&v->plot, b), plot_y(&v->plot, yb), (float) dp(ui, 4), (float) dp(ui, 10), GRAY_DARK);
	}
	if (l->play && !v->locked) lab_handle(v, 1, a, ya);
	else canvas_disc(ui->c, plot_x(&v->plot, a), plot_y(&v->plot, ya), (float) dp(ui, 14), GRAY_BLACK);
	if (!one && !v->reveal) lab_handle(v, 0, b, yb);
	else canvas_disc(ui->c, plot_x(&v->plot, b), plot_y(&v->plot, yb), (float) dp(ui, 14), GRAY_BLACK);
	lab_text(v, a, ya, 0, ya < 0 ? 48 : -48, FONT_SERIF_ITALIC, "A");
	lab_text(v, b, yb, 0, yb < 0 ? 48 : -48, FONT_SERIF_ITALIC, "B");
	char tex[96];
	if (l->play) {
		if (a == b) snprintf(tex, sizeof tex, "$\\frac{\\Delta y}{\\Delta x} = \\frac{0}{0}$");
		else snprintf(tex, sizeof tex, "$\\frac{\\Delta y}{\\Delta x} = \\frac{%g}{%g} = %.3g$", yb - ya, b - a, m);
		lab_math(v, tex);
	} else if (!one) {
		snprintf(tex, sizeof tex, "$\\frac{\\Delta y}{\\Delta x} = %g$", t[RA_M]);
		lab_math(v, tex);
	}
	if (!one) return;
	double right[LAB_P];
	ra_solve(l, right);
	v->plot.box = whole;
	lab_plot_page(v);
	static const char *name[] = { "$\\Delta x =$", "$\\Delta y =$", "$\\frac{\\Delta y}{\\Delta x} =$" };
	for (int k = 0; k < 3; k++) {
		double y = 130 + 150 * k;
		lab_label(v, 850, y, name[k]);
		lab_cell(v, l, k, lab_box(v, 1010, y, 170, 92), right[k]);
	}
}

static void ra_drag(Lab *l, int spot, double x, double y) { l->p[spot] = lab_snap(x, &l->def->params[spot]); }

const LabDef LAB_RATE = {
	.id = "rate", .levels = 2, .height = 600, .params = { { "b", -6, 6, 0.5 }, { "a", -6, 6, 0.5 } }, .nparams = ra_nparams, .cells = ra_cells,
	.make = ra_make, .solve = ra_solve, .error = ra_error, .draw = ra_draw, .drag = ra_drag,
};

/* ---- growth ------------------------------------------------------------------ */

enum { GB, GA };                       /* p[] */
enum { GR_B, GR_A, GR_X1, GR_X2 };     /* t[] */

static double power(const void *arg, double x) { return ((const double *) arg)[1] * pow(((const double *) arg)[0], x); }

static int gr_nparams(const Lab *l) { return l->level == 1 && !l->play ? 1 : 2; }

static void gr_make(Lab *l, uint32_t *rng)
{
	static const double easy[] = { 0.25, 0.5, 0.75, 1.25, 1.5, 1.75, 2, 2.5, 3 }, clean[] = { 0.5, 1.5, 2, 3 };
	double             *t      = l->t;
	do {
		t[GR_B] = l->level == 3 ? clean[lab_rand(rng, 0, (int) MB_ARRAY_LEN(clean) - 1)] : easy[lab_rand(rng, 0, (int) MB_ARRAY_LEN(easy) - 1)];
		t[GR_A] = l->level == 1 ? 1 : l->level == 2 ? lab_rand(rng, 1, 8) * 0.5 : lab_rand(rng, 1, 6);
		t[GR_X1] = lab_rand(rng, 0, 1);
		t[GR_X2] = t[GR_X1] + lab_rand(rng, 1, 2);
		if (l->level == 3 && t[GR_X1] == 0 && t[GR_X2] == 1) t[GR_X1] = -1; /* not a and ab themselves */
	} while (power(t, 1) > 7.6 || (l->level == 3 && (power(t, t[GR_X1]) > 7.6 || power(t, t[GR_X2]) > 7.6 || power(t, t[GR_X2]) < 0.2)));
	l->p[GB] = l->play ? 2 : 1;
	l->p[GA] = 1;
}

static void gr_solve(const Lab *l, double *p) { p[GB] = l->t[GR_B], p[GA] = l->t[GR_A]; }

static double gr_error(const Lab *l)
{
	double e = fabs(l->p[GB] - l->t[GR_B]) + fabs(l->p[GA] - l->t[GR_A]);
	return l->play ? 2 : e < 1e-6 ? 0 : 1 + e;
}

static void gr_draw(const Lab *l, LabView *v)
{
	UI  *ui     = v->ui;
	bool points = blind(l), hidden = points && !l->shown && !v->reveal;
	lab_plot(v, -4.4, 5.4, -0.9, 8.6);
	plot_axes(ui, &v->plot, "x", "y");
	if (!l->play && (!points || v->reveal)) plot_curve(ui, &v->plot, power, &l->t[GR_B], dp(ui, 6), v->reveal ? 0 : dp(ui, 22), v->reveal ? GRAY_BLACK : GRAY_DARK);
	if (!hidden) plot_curve(ui, &v->plot, power, &l->p[GB], dp(ui, 6), 0, v->reveal ? GRAY_MID : GRAY_BLACK);
	for (int k = 0; points && k < 2; k++) {
		double x = l->t[GR_X1 + k], y = power(&l->t[GR_B], x);
		char   name[32], a[12], b[12];
		plot_number(a, sizeof a, x);
		plot_number(b, sizeof b, round(y * 1000) / 1000);
		snprintf(name, sizeof name, "(%s, %s)", a, b);
		canvas_disc(ui->c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(ui, 14), GRAY_BLACK);
		lab_text(v, x, y, 100, -30, FONT_SERIF, name);
	}
	const double *q = v->reveal && !l->play ? &l->t[GR_B] : &l->p[GB];
	char          tex[64], a[24] = "";
	if (q[1] != 1) snprintf(a, sizeof a, "%g \\times ", q[1]);
	snprintf(tex, sizeof tex, "$y = %s%g^x$", a, q[0]);
	lab_math(v, tex);
	if (points || v->reveal) return;
	lab_handle(v, GB, 1, power(&l->p[GB], 1));
	if (gr_nparams(l) > 1) lab_handle(v, GA, 0, l->p[GA]);
}

static void gr_drag(Lab *l, int spot, double x, double y)
{
	const LabParam *q = l->def->params;
	if (spot == GB) l->p[GB] = lab_snap(y / l->p[GA], &q[GB]);
	else l->p[GA] = lab_snap(y, &q[GA]);
}

const LabDef LAB_GROWTH = {
	.id = "growth", .levels = 3, .height = 600, .params = { { "b", 0.25, 3.5, 0.25 }, { "a", 0.5, 8, 0.5 } }, .nparams = gr_nparams,
	.make = gr_make, .solve = gr_solve, .error = gr_error, .draw = gr_draw, .drag = gr_drag,
};
