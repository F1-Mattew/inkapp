/*
 * vectors.c - labs on arrows of the plane.
 *
 * combine: reach the point with s u + t v.
 *   1: whole numbers; 2: halves; 3: only the numbers, the path shows once checked.
 * dot: 1: the two products and their sum, three cells; 2: u.v, both lengths
 *   and the cosine; 3: drag v until u.v is the number asked.
 *   Exploring: both arrows move, with the shadow of v on u.
 * projection: 1: drag the point of the line that is closest to v; 2: u.v,
 *   u.u, their ratio t and the point t u, five cells.
 *   Exploring: the distance is shown.
 * eigen: 1: drag v until A v has the same direction; 2: A v shows only once
 *   checked; 3: sum, product and the two eigenvalues, four cells.
 */
#include "labs.h"
#include "plane.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double dot2(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1]; }
static double cross2(const double *a, const double *b) { return a[0] * b[1] - a[1] * b[0]; }

/* An arrow from the origin with its name */
static void arrow(LabView *v, const double *u, const char *name, int w, uint8_t shade)
{
	lab_arrow(v, 0, 0, u[0], u[1], w, shade);
	plane_name(v, u[0], u[1], name);
}

/* The whole line that carries u */
static void carrier(LabView *v, const double *u, uint8_t shade)
{
	double k = 20 / MB_MAX(0.1, hypot(u[0], u[1]));
	canvas_dashed_line(v->ui->c, plot_x(&v->plot, -k * u[0]), plot_y(&v->plot, -k * u[1]), plot_x(&v->plot, k * u[0]), plot_y(&v->plot, k * u[1]), (float) dp(v->ui, 3), (float) dp(v->ui, 14), shade);
}

/* From the foot h to the tip v, with the small square of a right angle at h if there is one */
static void drop(LabView *v, const double *u, const double *h, const double *tip)
{
	const Plot *p = &v->plot;
	canvas_dashed_line(v->ui->c, plot_x(p, h[0]), plot_y(p, h[1]), plot_x(p, tip[0]), plot_y(p, tip[1]), (float) dp(v->ui, 4), (float) dp(v->ui, 10), GRAY_DARK);
	double d[2] = { tip[0] - h[0], tip[1] - h[1] }, n = hypot(d[0], d[1]), m = hypot(u[0], u[1]);
	if (n < 0.4 || m == 0 || fabs(dot2(u, d)) > 1e-6) return;
	double a[2] = { u[0] / m * .28, u[1] / m * .28 }, b[2] = { d[0] / n * .28, d[1] / n * .28 };
	float  X[3] = { plot_x(p, h[0] + a[0]), plot_x(p, h[0] + a[0] + b[0]), plot_x(p, h[0] + b[0]) };
	float  Y[3] = { plot_y(p, h[1] + a[1]), plot_y(p, h[1] + a[1] + b[1]), plot_y(p, h[1] + b[1]) };
	canvas_line(v->ui->c, X[0], Y[0], X[1], Y[1], (float) dp(v->ui, 4), GRAY_BLACK);
	canvas_line(v->ui->c, X[1], Y[1], X[2], Y[2], (float) dp(v->ui, 4), GRAY_BLACK);
}

/* Under the formula in the top left corner */
static bool behind(const double *u) { return u[0] < 1 && u[1] >= 2; }

/* ---- combine ----------------------------------------------------------------------- */

enum { CB_U, CB_V = 2, CB_S = 4, CB_T }; /* t[]: the two arrows, then the right s and t */

static bool cb_blind(const Lab *l) { return l->level >= 3 && !l->play; }

static void cb_point(const Lab *l, double s, double t, double *w)
{
	for (int i = 0; i < 2; i++) w[i] = s * l->t[CB_U + i] + t * l->t[CB_V + i];
}

static void cb_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, w[2], a[2], half;
	bool    fits;
	do {
		half = l->level == 2 ? 0.5 : 1;
		for (int i = 0; i < 4; i++) t[i] = lab_rand(rng, -3, 3);
		t[CB_S] = half * lab_rand_nz(rng, -3, 3);
		t[CB_T] = half * lab_rand_nz(rng, -3, 3);
		cb_point(l, t[CB_S], 0, a);
		cb_point(l, t[CB_S], t[CB_T], w);
		fits = fabs(cross2(t + CB_U, t + CB_V)) >= 2 && fabs(w[0]) <= 6 && fabs(w[1]) <= 3 && fabs(a[0]) <= 6 && fabs(a[1]) <= 3 && hypot(w[0], w[1]) >= 1;
		if (l->level == 2 && t[CB_S] == round(t[CB_S]) && t[CB_T] == round(t[CB_T])) fits = false;
		if (w[0] < -2 && w[1] > 2) fits = false; /* the ring would touch the formula */
		if (l->level == 3 && (behind(t + CB_U) || behind(t + CB_V) || behind(a) || behind(w))) fits = false;
	} while (!fits);
	if (l->play) t[0] = 2, t[1] = 1, t[2] = -1, t[3] = 1;
	l->p[0] = l->play ? 1 : 0;
	l->p[1] = l->play ? 2 : 0;
}

static void   cb_solve(const Lab *l, double *p) { p[0] = l->t[CB_S], p[1] = l->t[CB_T]; }
static double cb_error(const Lab *l)
{
	double e = fabs(l->p[0] - l->t[CB_S]) + fabs(l->p[1] - l->t[CB_T]);
	return l->play || e > 1e-6 ? 2 : 0;
}

static int cb_nparams(const Lab *l) { return 2; }

static void cb_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	bool          answer = v->reveal && !l->play, path = !cb_blind(l) || l->shown || v->reveal || v->locked;
	double        s = answer ? t[CB_S] : l->p[0], q = answer ? t[CB_T] : l->p[1], a[2], w[2], goal[2];
	cb_point(l, s, 0, a);
	cb_point(l, s, q, w);
	cb_point(l, t[CB_S], t[CB_T], goal);
	lab_plot_square(v, 84);
	plane_grid(v);
	if (!l->play) { /* a ring around the place to reach */
		float X = plot_x(&v->plot, goal[0]), Y = plot_y(&v->plot, goal[1]);
		canvas_disc(v->ui->c, X, Y, (float) dp(v->ui, 38), GRAY_BLACK);
		canvas_disc(v->ui->c, X, Y, (float) dp(v->ui, 32), GRAY_WHITE);
		lab_text(v, goal[0], goal[1], goal[0] < 0 ? -64 : 64, 0, FONT_SERIF_ITALIC, "w");
	}
	arrow(v, t + CB_U, "u", 10, GRAY_MID);
	arrow(v, t + CB_V, "v", 10, GRAY_MID);
	if (path) {
		lab_arrow(v, 0, 0, a[0], a[1], 6, GRAY_BLACK);
		lab_arrow(v, a[0], a[1], w[0], w[1], 6, GRAY_BLACK);
	}
	if (path && !answer) lab_handle(v, 0, w[0], w[1]);
	char tex[240];
	if (cb_blind(l)) snprintf(tex, sizeof tex, "$u = \\mat{%g \\\\ %g} \\quad v = \\mat{%g \\\\ %g} \\quad w = \\mat{%g \\\\ %g}$", t[0], t[1], t[2], t[3], goal[0], goal[1]);
	else snprintf(tex, sizeof tex, "$%g\\,u %c %g\\,v$", s, q < 0 ? '-' : '+', fabs(q));
	lab_math(v, tex);
}

static void cb_drag(Lab *l, int spot, double x, double y)
{
	const double *t = l->t;
	double        w[2] = { x, y }, d = cross2(t + CB_U, t + CB_V);
	l->p[0] = lab_snap(cross2(w, t + CB_V) / d, &l->def->params[0]);
	l->p[1] = lab_snap(cross2(t + CB_U, w) / d, &l->def->params[1]);
}

const LabDef LAB_COMBINE = {
	.id = "combine", .levels = 3, .height = 600, .params = { { "s", -3, 3, 0.5 }, { "t", -3, 3, 0.5 } }, .nparams = cb_nparams,
	.make = cb_make, .solve = cb_solve, .error = cb_error, .draw = cb_draw, .drag = cb_drag,
};

/* ---- dot ------------------------------------------------------------------------------ */

enum { DT_U, DT_V = 2, DT_K = 4 }; /* t[]: the two arrows, then the number to reach */

static bool dt_drags(const Lab *l) { return l->play || l->level == 3; }
static int  dt_nparams(const Lab *l) { return dt_drags(l) ? 2 : 0; }
static int  dt_cells(const Lab *l) { return dt_drags(l) ? 0 : l->level == 1 ? 3 : 4; }

static void dt_make(Lab *l, uint32_t *rng)
{
	static const int whole[][2] = { { 3, 4 }, { 4, 3 }, { 3, 0 }, { 0, 3 }, { 4, 0 }, { 0, 4 }, { 5, 0 }, { 0, 2 }, { 2, 0 } }; /* whole lengths */
	double          *t = l->t;
	do {
		for (int k = 0; k < 4; k += 2) {
			if (l->level == 2) {
				const int *w = whole[lab_rand(rng, 0, k ? 8 : 1)];
				t[k] = w[0] * (lab_rand(rng, 0, 1) ? 1 : -1), t[k + 1] = w[1] * (lab_rand(rng, 0, 1) ? 1 : -1);
			} else t[k] = lab_rand(rng, l->level == 1 ? -4 : -2, l->level == 1 ? 4 : 2), t[k + 1] = lab_rand_nz(rng, -3, 3);
		}
		if (l->level == 3) {
			t[1] = lab_rand(rng, -2, 2);
			if (lab_rand(rng, 0, 1)) t[2] = -t[1], t[3] = t[0]; /* half of the time: a right angle */
		}
		t[DT_K] = dot2(t + DT_U, t + DT_V);
	} while (cross2(t + DT_U, t + DT_V) == 0 || (l->level == 1 && (!t[0] || !t[2])) || (l->level == 3 && (behind(t + DT_U) || behind(t + DT_V))));
	/* p[]: v, then u when exploring */
	l->p[0] = l->play ? 1 : lab_rand_nz(rng, -3, 3), l->p[1] = l->play ? 2 : lab_rand(rng, -2, 1);
	l->p[2] = 3, l->p[3] = 1;
}

static void dt_solve(const Lab *l, double *p)
{
	const double *u = l->t + DT_U, *w = l->t + DT_V;
	if (l->level == 1) p[0] = u[0] * w[0], p[1] = u[1] * w[1], p[2] = l->t[DT_K];
	else if (l->level == 2) p[0] = l->t[DT_K], p[1] = hypot(u[0], u[1]), p[2] = hypot(w[0], w[1]), p[3] = p[0] / (p[1] * p[2]);
	else p[0] = w[0], p[1] = w[1];
}

static double dt_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level != 3) return lab_cells_error(l);
	double e = fabs(dot2(l->t + DT_U, l->p) - l->t[DT_K]);
	return e < 1e-6 && (l->p[0] || l->p[1]) ? 0 : 2 + e; /* any arrow with the right product */
}

static void dt_draw(const Lab *l, LabView *v)
{
	const double *t = l->t, *u = l->play ? l->p + 2 : t + DT_U, *w = dt_drags(l) && (l->play || !v->reveal) ? l->p : t + DT_V;
	Rect          whole = v->plot.box, clip = v->ui->c->clip;
	char          tex[200];
	if (!dt_drags(l)) v->plot.box.w = whole.w * 3 / 5;
	lab_plot_square(v, dt_drags(l) ? 92 : 64);
	canvas_set_clip(v->ui->c, rect_intersect(v->plot.box, clip));
	plane_grid(v);
	double k = dot2(u, w) / MB_MAX(1e-9, dot2(u, u)), foot[2] = { k * u[0], k * u[1] };
	if (l->play && (u[0] || u[1])) { /* the shadow of v on the line of u */
		carrier(v, u, GRAY_MID);
		drop(v, u, foot, w);
		canvas_line(v->ui->c, plot_x(&v->plot, 0), plot_y(&v->plot, 0), plot_x(&v->plot, foot[0]), plot_y(&v->plot, foot[1]), (float) dp(v->ui, 22), GRAY_LIGHT);
	}
	if (l->level == 3 && !l->play && v->locked) { /* all the right answers: a line across u */
		double at = t[DT_K] / dot2(u, u), n = 12 / hypot(u[0], u[1]);
		canvas_dashed_line(v->ui->c, plot_x(&v->plot, at * u[0] - n * u[1]), plot_y(&v->plot, at * u[1] + n * u[0]), plot_x(&v->plot, at * u[0] + n * u[1]), plot_y(&v->plot, at * u[1] - n * u[0]), (float) dp(v->ui, 5), (float) dp(v->ui, 14), GRAY_DARK);
	}
	arrow(v, u, "u", 9, GRAY_BLACK);
	arrow(v, w, "v", 9, GRAY_BLACK);
	canvas_set_clip(v->ui->c, clip);
	if (dt_drags(l)) {
		if (l->play) lab_handle(v, 1, u[0], u[1]);
		lab_handle(v, 0, w[0], w[1]);
		double both = hypot(u[0], u[1]) * hypot(w[0], w[1]);
		if (!l->play) snprintf(tex, sizeof tex, "$u = \\mat{%g \\\\ %g} \\qquad u \\cdot v = %g$", u[0], u[1], t[DT_K]);
		else if (both > 0) snprintf(tex, sizeof tex, "$u \\cdot v = %g \\qquad \\theta = %.0f\\degree$", dot2(u, w), acos(MB_CLAMP(dot2(u, w) / both, -1, 1)) * 180 / 3.14159265358979);
		else snprintf(tex, sizeof tex, "$u \\cdot v = 0$");
		lab_math(v, tex);
		return;
	}
	static const char *name[2][4] = { { "$u_1 v_1 =$", "$u_2 v_2 =$", "$u \\cdot v =$" }, { "$u \\cdot v =$", "$\\|u\\| =$", "$\\|v\\| =$", "$\\cos \\theta =$" } };
	double right[LAB_P];
	dt_solve(l, right);
	v->plot.box = whole;
	lab_plot_page(v);
	snprintf(tex, sizeof tex, "$u = \\mat{%g \\\\ %g} \\quad v = \\mat{%g \\\\ %g}$", t[0], t[1], t[2], t[3]);
	lab_label(v, 895, 80, tex);
	int    n   = dt_cells(l);
	double gap = n == 3 ? 122 : 104;
	for (int c = 0; c < n; c++) {
		lab_label(v, 800, 200 + gap * c, name[l->level - 1][c]);
		lab_cell(v, l, c, lab_box(v, 980, 200 + gap * c, 180, 88), right[c]);
	}
}

static void dt_drag(Lab *l, int spot, double x, double y)
{
	l->p[2 * spot]     = lab_snap(x, &l->def->params[0]);
	l->p[2 * spot + 1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_DOT = {
	.id = "dot", .levels = 3, .height = 600, .params = { { "x", -6, 6, 1 }, { "y", -3, 3, 1 } }, .nparams = dt_nparams, .cells = dt_cells,
	.make = dt_make, .solve = dt_solve, .error = dt_error, .draw = dt_draw, .drag = dt_drag,
};

/* ---- projection ------------------------------------------------------------------------ */

enum { PJ_U, PJ_V = 2, PJ_T = 4 }; /* t[]: the two arrows, and how many times u */

static int pj_nparams(const Lab *l) { return l->play || l->level == 1 ? 1 : 0; }
static int pj_cells(const Lab *l) { return !l->play && l->level == 2 ? 5 : 0; }

static void pj_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, q;
	do {
		t[0] = lab_rand(rng, -3, 3), t[1] = lab_rand(rng, -2, 2);
		t[2] = lab_rand(rng, -5, 5), t[3] = lab_rand(rng, -3, 3);
		q       = MB_MAX(1, dot2(t, t));
		t[PJ_T] = dot2(t, t + PJ_V) / q;
	} while ((!t[0] && !t[1]) || cross2(t, t + PJ_V) == 0 || t[PJ_T] * 4 != round(t[PJ_T] * 4) || !t[PJ_T] || fabs(t[PJ_T]) > 3 || q == 1);
	if (l->play) t[0] = 2, t[1] = 1, t[2] = 1, t[3] = 3, t[PJ_T] = 1;
	l->p[0] = l->play ? 2 : 0; /* where the point is, in times u; then v when exploring */
	l->p[1] = t[2], l->p[2] = t[3];
}

static void pj_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) p[0] = t[PJ_T];
	else p[0] = dot2(t, t + PJ_V), p[1] = dot2(t, t), p[2] = t[PJ_T], p[3] = t[PJ_T] * t[0], p[4] = t[PJ_T] * t[1];
}

static double pj_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level == 2) return lab_cells_error(l);
	double e = fabs(l->p[0] - l->t[PJ_T]);
	return e < 1e-6 ? 0 : 1 + e;
}

static void pj_draw(const Lab *l, LabView *v)
{
	const double *t = l->t, *u = t + PJ_U, *w = l->play ? l->p + 1 : t + PJ_V;
	bool          drags = l->play || l->level == 1, answer = v->reveal && !l->play;
	Rect          whole = v->plot.box, clip = v->ui->c->clip;
	double        k = drags && !answer ? l->p[0] : t[PJ_T], h[2] = { k * u[0], k * u[1] };
	char          tex[200];
	if (!drags) v->plot.box.w = whole.w * 3 / 5;
	lab_plot_square(v, drags ? 84 : 64);
	canvas_set_clip(v->ui->c, rect_intersect(v->plot.box, clip));
	plane_grid(v);
	carrier(v, u, GRAY_DARK);
	if (drags || answer || v->locked) {
		canvas_line(v->ui->c, plot_x(&v->plot, 0), plot_y(&v->plot, 0), plot_x(&v->plot, h[0]), plot_y(&v->plot, h[1]), (float) dp(v->ui, 22), GRAY_LIGHT);
		drop(v, u, h, w);
	}
	arrow(v, u, "u", 9, GRAY_BLACK);
	arrow(v, w, "v", 9, GRAY_BLACK);
	canvas_set_clip(v->ui->c, clip);
	if (drags) {
		if (l->play) lab_handle(v, 1, w[0], w[1]);
		lab_handle(v, 0, h[0], h[1]);
		if (l->play) {
			snprintf(tex, sizeof tex, "$\\|v - %g\\,u\\| = %.2f$", k, hypot(w[0] - h[0], w[1] - h[1]));
			lab_math(v, tex);
		}
		return;
	}
	static const char *name[] = { "$u \\cdot v =$", "$u \\cdot u =$", "$t =$", "$t\\,u =$" };
	double right[LAB_P];
	pj_solve(l, right);
	v->plot.box = whole;
	lab_plot_page(v);
	snprintf(tex, sizeof tex, "$u = \\mat{%g \\\\ %g} \\quad v = \\mat{%g \\\\ %g}$", t[0], t[1], t[2], t[3]);
	lab_label(v, 895, 70, tex);
	for (int c = 0; c < 5; c++) {
		double y = 180 + 96 * MB_MIN(c, 3);
		if (c < 4) lab_label(v, c == 3 ? 745 : 800, y, name[c]);
		lab_cell(v, l, c, lab_box(v, c < 3 ? 980 : 880 + 150 * (c - 3), y, c < 3 ? 180 : 138, 84), right[c]);
	}
}

static void pj_drag(Lab *l, int spot, double x, double y)
{
	double w[2] = { x, y };
	if (spot) l->p[1] = MB_CLAMP(round(x), -5, 5), l->p[2] = MB_CLAMP(round(y), -3, 3);
	else l->p[0] = lab_snap(dot2(w, l->t) / dot2(l->t, l->t), &l->def->params[0]);
}

const LabDef LAB_PROJECTION = {
	.id = "projection", .levels = 2, .height = 600, .params = { { "t", -3, 3, 0.25 } }, .nparams = pj_nparams, .cells = pj_cells,
	.make = pj_make, .solve = pj_solve, .error = pj_error, .draw = pj_draw, .drag = pj_drag,
};

/* ---- eigen ------------------------------------------------------------------------------- */

enum { EI_L = 4, EI_V = 6 }; /* t[]: A, the two eigenvalues, smaller first, and one eigenvector */

static bool ei_blind(const Lab *l) { return l->level == 2 && !l->play; }
static int  ei_nparams(const Lab *l) { return l->play || l->level < 3 ? 2 : 0; }
static int  ei_cells(const Lab *l) { return !l->play && l->level == 3 ? 4 : 0; }

/* A small whole v with A v = k v, never in the corner of the formula; false if there is none in the view */
static bool eigenvector(const double *A, double k, double *w)
{
	for (int y = 0; y <= 3; y++)
		for (int x = -3; x <= 3; x++)
			if ((x || y) && (A[0] - k) * x + A[1] * y == 0 && A[2] * x + (A[3] - k) * y == 0) {
				w[0] = x < 0 ? -x : x, w[1] = x < 0 ? -y : y;
				return true;
			}
	return false;
}

static void ei_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, tr, d, root, first[2], second[2], image[2];
	bool    fits;
	do {
		for (int i = 0; i < 4; i++) t[i] = lab_rand(rng, l->level == 3 ? -4 : -2, l->level == 3 ? 5 : 3);
		tr = t[0] + t[3], d = plane_det(t), root = tr * tr - 4 * d;
		fits = root > 0 && sqrt(root) == round(sqrt(root)) && d != 0 && (t[1] || t[2]);
		if (!fits) continue;
		t[EI_L] = (tr - sqrt(root)) / 2, t[EI_L + 1] = (tr + sqrt(root)) / 2;
		fits = eigenvector(t, t[EI_L], first) && eigenvector(t, t[EI_L + 1], second);
		/* no direction on an axis, it would show at once, and one that is not a diagonal */
		if (l->level == 3) fits = fits && t[0] && t[3];
		fits = fits && t[1] && t[2] && (fabs(first[0]) != fabs(first[1]) || fabs(second[0]) != fabs(second[1]));
		memcpy(t + EI_V, fabs(second[0]) != fabs(second[1]) ? second : first, sizeof first);
		plane_apply(t, t[EI_V], t[EI_V + 1], image);
		if (behind(image)) t[EI_V] = -t[EI_V], t[EI_V + 1] = -t[EI_V + 1]; /* the other way round is as good */
	} while (!fits);
	if (l->play) {
		static const double A[] = { 2, 1, 1, 2, 1, 3, 1, 1 };
		memcpy(t, A, sizeof A);
	}
	/* p[]: v */
	do {
		l->p[0] = l->play ? 2 : lab_rand_nz(rng, -3, 3), l->p[1] = l->play ? 0 : lab_rand(rng, -2, 1);
		plane_apply(t, l->p[0], l->p[1], image);
	} while (fabs(image[0]) > 8 || fabs(image[1]) > 4);
}

static void ei_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level < 3) p[0] = t[EI_V], p[1] = t[EI_V + 1];
	else p[0] = t[0] + t[3], p[1] = plane_det(t), p[2] = t[EI_L], p[3] = t[EI_L + 1];
}

static double ei_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level == 3) return lab_cells_error(l);
	double image[2];
	plane_apply(l->t, l->p[0], l->p[1], image);
	double e = fabs(cross2(l->p, image));
	return e < 1e-6 && (l->p[0] || l->p[1]) ? 0 : 2 + e; /* any arrow that keeps its direction */
}

static void ei_draw(const Lab *l, LabView *v)
{
	const double *t = l->t, *w = v->reveal && !l->play ? t + EI_V : l->p;
	char          tex[240], a[80];
	plane_tex(a, sizeof a, t, NULL);
	if (l->level < 3 || l->play) {
		double image[2];
		bool   seen = !ei_blind(l) || l->shown || v->locked || v->reveal;
		plane_apply(t, w[0], w[1], image);
		lab_plot_square(v, 60);
		plane_grid(v);
		if (w[0] || w[1]) carrier(v, w, GRAY_MID);
		if (seen) {
			lab_arrow(v, 0, 0, image[0], image[1], 14, GRAY_MID);
			double k = MB_MIN(1, MB_MIN(8 / MB_MAX(1, fabs(image[0])), 3.6 / MB_MAX(1, fabs(image[1])))); /* the name stays in view */
			lab_text(v, k * image[0], k * image[1], image[0] < 0 ? -48 : 48, image[1] < 0 ? 26 : -26, FONT_SERIF_ITALIC, "Av");
		}
		lab_arrow(v, 0, 0, w[0], w[1], 8, GRAY_BLACK);
		lab_text(v, w[0], w[1], w[0] < 0 ? 36 : -36, w[1] < 0 ? 34 : -34, FONT_SERIF_ITALIC, "v");
		lab_handle(v, 0, w[0], w[1]);
		double n = dot2(w, w);
		if (!seen || !n || (!l->play && !v->locked)) snprintf(tex, sizeof tex, "$A = %s$", a);
		else if (fabs(cross2(w, image)) < 1e-9) snprintf(tex, sizeof tex, "$A = %s \\qquad A v = %g\\,v$", a, dot2(w, image) / n);
		else snprintf(tex, sizeof tex, "$A = %s \\qquad A v = \\mat{%g \\\\ %g}$", a, image[0], image[1]);
		lab_math(v, tex);
		return;
	}
	double right[LAB_P];
	ei_solve(l, right);
	lab_plot_page(v);
	snprintf(tex, sizeof tex, "$A = \\mat{a & b \\\\ c & d} = %s$", a);
	lab_label(v, 540, 100, tex);
	lab_label(v, 380, 250, "$\\lambda_1 + \\lambda_2 = a + d =$");
	lab_cell(v, l, 0, lab_box(v, 780, 250, 180, 92), right[0]);
	lab_label(v, 380, 365, "$\\lambda_1 \\times \\lambda_2 = ad - bc =$");
	lab_cell(v, l, 1, lab_box(v, 780, 365, 180, 92), right[1]);
	lab_label(v, 230, 485, "$\\lambda_1 =$");
	lab_cell(v, l, 2, lab_box(v, 390, 485, 180, 92), right[2]);
	lab_label(v, 540, 485, "$<$");
	lab_label(v, 640, 485, "$\\lambda_2 =$");
	lab_cell(v, l, 3, lab_box(v, 800, 485, 180, 92), right[3]);
}

static void ei_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_EIGEN = {
	.id = "eigen", .levels = 3, .height = 600, .params = { { "x", -3, 3, 1 }, { "y", -3, 3, 1 } }, .nparams = ei_nparams, .cells = ei_cells,
	.make = ei_make, .solve = ei_solve, .error = ei_error, .draw = ei_draw, .drag = ei_drag,
};
