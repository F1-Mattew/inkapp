/*
 * functions.c - labs on functions.
 *
 * match-curve: put y = a f(x - h) + k onto the dashed curve.
 *   1: h and k; 2: a too; 3: another f, and your curve shows only once checked.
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
