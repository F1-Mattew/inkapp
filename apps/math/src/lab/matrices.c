/*
 * matrices.c - labs on matrices as moves of the plane.
 *
 * matrix-grid: drag the images of i and j.
 *   1: turns, flips and stretches; 2: any small matrix, onto the dashed F;
 *   3: the matrix is given in numbers, the grid shows only once checked.
 * matrix-point: put the point where the matrix sends v.
 *   1: the images of i and j are drawn; 2: only the numbers.
 * compose: the product of two matrices, four cells.
 *   1: simple moves, with pictures; 2: any small matrices, AB or BA.
 *   Exploring: two moves out of six, in both orders.
 * determinant: 1: ad, bc and the difference, three cells; 2: drag the image
 *   of j to reach a given determinant; 3: det A, det B, det AB.
 * inverse: 1: which point lands there, read in the moved grid; 2: the
 *   inverse of a matrix of determinant 1 or -1; 3: of any determinant.
 * layer: Wx, then + b, then ReLU, six cells. 1: two inputs; 2: three.
 *   Exploring: the grid moved by W, then shifted by b.
 */
#include "labs.h"
#include "plane.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define UNIT 92 /* pixels per unit at 300 dpi */

/* 0 when all the numbers agree, more than 1 otherwise */
static double distance(const double *a, const double *b, int n)
{
	double e = 0;
	for (int i = 0; i < n; i++) e += fabs(a[i] - b[i]);
	return e < 1e-6 ? 0 : 1 + e;
}

/* ---- matrix-grid ------------------------------------------------------------ */

static bool mg_blind(const Lab *l) { return l->level >= 3 && !l->play; }
static int  mg_nparams(const Lab *l) { return mg_blind(l) ? 0 : 4; }

static void mg_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	do {
		if (l->level == 1) {
			double p = lab_rand_nz(rng, -2, 2), q = lab_rand_nz(rng, -2, 2);
			bool   turn = lab_rand(rng, 0, 1);
			t[0] = turn ? 0 : p, t[1] = turn ? q : 0;
			t[2] = turn ? p : 0, t[3] = turn ? 0 : q;
		} else {
			for (int i = 0; i < 4; i++) t[i] = lab_rand(rng, -2, 2);
		}
	} while (t[0] * t[3] == t[1] * t[2] || fabs(t[2] + t[3]) > 3 || (l->level > 1 && (t[0] == 0 || t[1] == 0) && (t[2] == 0 || t[3] == 0)));
	l->p[0] = l->p[3] = 1;
	l->p[1] = l->p[2] = 0;
}

static void copy4(const Lab *l, double *p) { memcpy(p, l->t, 4 * sizeof(double)); }

static double mg_error(const Lab *l)
{
	return distance(l->p, l->t, 4);
}

static void mg_draw(const Lab *l, LabView *v)
{
	bool          hidden = mg_blind(l) && !l->shown && !v->reveal;
	const double *m      = v->reveal && !l->play ? l->t : l->p;
	lab_plot_square(v, UNIT);
	plane_grid(v);
	if (!hidden) {
		plane_moved(v, m, NULL, GRAY_MID);
		plane_letter(v, m, NULL, false, GRAY_BLACK);
	}
	if (!l->play && !mg_blind(l) && !v->reveal) plane_letter(v, l->t, NULL, true, GRAY_BLACK);
	plane_matrix(v, mg_blind(l) ? l->t : m, NULL);
	lab_arrow(v, 0, 0, m[0], m[2], 9, GRAY_BLACK);
	lab_arrow(v, 0, 0, m[1], m[3], 9, GRAY_BLACK);
	if (!v->locked || l->play) {
		lab_handle(v, 0, m[0], m[2]);
		lab_handle(v, 1, m[1], m[3]);
	}
	plane_name(v, m[0], m[2], "i");
	plane_name(v, m[1], m[3], "j");
}

static void mg_drag(Lab *l, int spot, double x, double y)
{
	l->p[spot]     = lab_snap(x, &l->def->params[spot]);
	l->p[spot + 2] = lab_snap(y, &l->def->params[spot + 2]);
}

const LabDef LAB_MATRIX_GRID = {
	.id      = "matrix-grid",
	.levels  = 3,
	.height  = 600,
	.params  = { { "a", -3, 3, 1 }, { "b", -3, 3, 1 }, { "c", -3, 3, 1 }, { "d", -3, 3, 1 } },
	.nparams = mg_nparams,
	.make    = mg_make,
	.solve   = copy4,
	.error   = mg_error,
	.draw    = mg_draw,
	.drag    = mg_drag,
};

/* ---- matrix-point ------------------------------------------------------------- */

enum { V1 = 4, V2 };

static int mp_nparams(const Lab *l) { return 0; }

static void mp_solve(const Lab *l, double *p) { plane_apply(l->t, l->t[V1], l->t[V2], p); }

static void mp_make(Lab *l, uint32_t *rng)
{
	double r[2];
	do {
		for (int i = 0; i < 4; i++) l->t[i] = lab_rand(rng, -2, 2);
		l->t[V1] = lab_rand_nz(rng, l->level == 1 ? 1 : -3, l->level == 1 ? 2 : 3);
		l->t[V2] = lab_rand_nz(rng, l->level == 1 ? 1 : -2, 2);
		mp_solve(l, r);
	} while (l->t[0] * l->t[3] == l->t[1] * l->t[2] || fabs(r[0]) > 5 || fabs(r[1]) > 2 || fabs(l->t[2]) + fabs(l->t[3]) == 0);
	l->p[0] = l->t[V1]; /* starts on v itself */
	l->p[1] = l->t[V2];
}

static double mp_error(const Lab *l)
{
	double r[2];
	mp_solve(l, r);
	return distance(l->p, r, 2);
}

static void mp_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	double        r[2];
	plane_apply(t, t[V1], t[V2], r);
	lab_plot_square(v, UNIT);
	plane_grid(v);
	plane_matrix(v, t, t + V1);
	if (l->level == 1 || v->reveal) {
		if (v->reveal) plane_moved(v, t, NULL, GRAY_LIGHT);
		lab_arrow(v, 0, 0, t[0], t[2], 8, GRAY_DARK);
		lab_arrow(v, 0, 0, t[1], t[3], 8, GRAY_DARK);
		plane_name(v, t[0], t[2], "i");
		plane_name(v, t[1], t[3], "j");
	}
	if (v->reveal) {
		/* v1 times the image of i, then v2 times the image of j */
		double mx = t[V1] * t[0], my = t[V1] * t[2];
		lab_arrow(v, 0, 0, mx, my, 5, GRAY_BLACK);
		lab_arrow(v, mx, my, r[0], r[1], 5, GRAY_BLACK);
		lab_handle(v, 0, r[0], r[1]);
	} else {
		lab_handle(v, 0, l->p[0], l->p[1]);
	}
}

static void mp_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_MATRIX_POINT = {
	.id      = "matrix-point",
	.levels  = 2,
	.height  = 600,
	.params  = { { "x", -6, 6, 1 }, { "y", -3, 3, 1 } },
	.nparams = mp_nparams,
	.make    = mp_make,
	.solve   = mp_solve,
	.error   = mp_error,
	.draw    = mp_draw,
	.drag    = mp_drag,
};

/* ---- compose -------------------------------------------------------------------- */

enum { CO_A, CO_B = 4, CO_BA = 8 }; /* t[]: two matrices, and 1 when BA is asked instead of AB */

static const double MOVES[][4] = { { 0, -1, 1, 0 }, { -1, 0, 0, 1 }, { 2, 0, 0, 1 }, { 1, 1, 0, 1 }, { 0, 1, 1, 0 }, { 1, 0, 0, 2 } };

static int co_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int co_cells(const Lab *l) { return l->play ? 0 : 4; }

static void co_solve(const Lab *l, double *p)
{
	const double *A = l->t + CO_A, *B = l->t + CO_B;
	if (l->t[CO_BA]) plane_product(B, A, p);
	else plane_product(A, B, p);
}

static void co_make(Lab *l, uint32_t *rng)
{
	double *A = l->t + CO_A, *B = l->t + CO_B, ab[4], ba[4], big;
	do {
		if (l->level == 1) {
			memcpy(A, MOVES[lab_rand(rng, 0, 5)], sizeof MOVES[0]);
			memcpy(B, MOVES[lab_rand(rng, 0, 5)], sizeof MOVES[0]);
		} else {
			for (int i = 0; i < 8; i++) l->t[i] = lab_rand(rng, -3, 3);
		}
		plane_product(A, B, ab);
		plane_product(B, A, ba);
		big = 0;
		for (int i = 0; i < 4; i++) big = MB_MAX(big, MB_MAX(fabs(ab[i]), fabs(ba[i])));
	} while (!memcmp(ab, ba, sizeof ab) || !plane_det(ab) || big > 9);
	l->t[CO_BA] = l->level > 1 && lab_rand(rng, 0, 1);
	l->p[0] = 1, l->p[1] = 3;
}

static double co_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* A small plane with the F moved by m */
static void small_plane(LabView *v, Rect whole, int k, int n, double top, const double *m, const char *name)
{
	Rect clip = v->ui->c->clip;
	plane_part(v, whole, k, n, top, 52);
	canvas_set_clip(v->ui->c, rect_intersect(v->plot.box, clip));
	plane_grid(v);
	plane_letter(v, m, NULL, false, GRAY_BLACK);
	lab_math(v, name);
	canvas_set_clip(v->ui->c, clip);
}

static void co_draw(const Lab *l, LabView *v)
{
	static const double unit[4] = { 1, 0, 0, 1 };
	const double *A = l->play ? MOVES[(int) l->p[0] - 1] : l->t + CO_A, *B = l->play ? MOVES[(int) l->p[1] - 1] : l->t + CO_B;
	Rect          whole = v->plot.box;
	double        ab[4], ba[4];
	char          a[80], b[80], tex[200];
	plane_product(A, B, ab);
	plane_product(B, A, ba);
	plane_tex(a, sizeof a, A, NULL);
	plane_tex(b, sizeof b, B, NULL);
	if (l->play) {
		snprintf(tex, sizeof tex, "$AB = %s\\,%s$", a, b);
		small_plane(v, whole, 0, 2, 0, ab, tex);
		snprintf(tex, sizeof tex, "$BA = %s\\,%s$", b, a);
		small_plane(v, whole, 1, 2, 0, ba, tex);
		return;
	}
	if (l->level == 1) {
		small_plane(v, whole, 0, 3, 0.42, unit, "$1$");
		small_plane(v, whole, 1, 3, 0.42, B, "$B$");
		if (v->reveal || l->shown || v->locked) small_plane(v, whole, 2, 3, 0.42, ab, "$AB$");
	}
	double right[LAB_P], y = l->level == 1 ? 118 : 280;
	co_solve(l, right);
	v->plot.box = whole;
	lab_plot_page(v);
	if (l->level > 1) {
		snprintf(tex, sizeof tex, "$A = %s \\qquad B = %s$", a, b);
		lab_label(v, 540, 100, tex);
		lab_label(v, 330, y, l->t[CO_BA] ? "$BA =$" : "$AB =$");
	} else {
		snprintf(tex, sizeof tex, "$AB = %s\\,%s =$", a, b);
		lab_label(v, 330, y, tex);
	}
	double x = l->level == 1 ? 700 : 500;
	for (int k = 0; k < 4; k++) lab_cell(v, l, k, lab_box(v, x + (k % 2) * 170, y - 52 + (k / 2) * 104, 150, 90), right[k]);
}

const LabDef LAB_COMPOSE = {
	.id = "compose", .levels = 2, .height = 620, .params = { { "A", 1, 6, 1 }, { "B", 1, 6, 1 } }, .nparams = co_nparams, .cells = co_cells,
	.make = co_make, .solve = co_solve, .error = co_error, .draw = co_draw,
};

/* ---- determinant ------------------------------------------------------------------ */

enum { DE_K = 8 }; /* t[]: A, then B on level 3, and the determinant to reach */

static int de_nparams(const Lab *l) { return l->play || l->level == 2 ? 2 : 0; }
static int de_cells(const Lab *l) { return l->play || l->level == 2 ? 0 : 3; }

static void de_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	do {
		for (int i = 0; i < 8; i++) t[i] = lab_rand(rng, -3, 3);
		t[DE_K] = plane_det(t);
	} while (!t[DE_K] || fabs(t[DE_K]) > 9 || (l->level < 3 && fabs(t[2] + t[3]) > 3) || (l->level == 3 && (!plane_det(t + 4) || fabs(t[DE_K] * plane_det(t + 4)) > 60))
	         || (t[1] == 0 && t[2] == 0) || (l->level == 1 && (!t[1] || !t[2] || !t[0] || !t[3] || fabs(t[DE_K]) < 3)) || (l->level == 2 && !t[0] && !t[2]));
	if (l->play) t[0] = 2, t[1] = 0, t[2] = 0, t[3] = 1;
	/* p[]: the image of j, then the image of i when exploring */
	l->p[0] = l->play ? 1 : 0, l->p[1] = 1;
	l->p[2] = t[0], l->p[3] = t[2];
}

static void de_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) p[0] = t[0] * t[3], p[1] = t[1] * t[2], p[2] = t[DE_K];
	else if (l->level == 2) p[0] = t[1], p[1] = t[3];
	else p[0] = t[DE_K], p[1] = plane_det(t + 4), p[2] = p[0] * p[1];
}

static double de_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level != 2) return lab_cells_error(l);
	double d = l->t[0] * l->p[1] - l->p[0] * l->t[2] - l->t[DE_K]; /* any image of j with the right area */
	return fabs(d) < 1e-6 ? 0 : 1 + fabs(d);
}

static void de_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	Rect          whole = v->plot.box, clip = v->ui->c->clip;
	double        right[LAB_P];
	char          tex[200], a[80], b[80];
	de_solve(l, right);
	bool reach = l->level == 2 || l->play, answer = v->reveal && !l->play;
	if (l->level < 3 || l->play) {
		double m[4] = { l->play ? l->p[2] : t[0], reach && !answer ? l->p[0] : t[1], l->play ? l->p[3] : t[2], reach && !answer ? l->p[1] : t[3] };
		if (!reach) v->plot.box.w = whole.w * 3 / 5;
		lab_plot_square(v, reach ? 92 : 80);
		canvas_set_clip(v->ui->c, rect_intersect(v->plot.box, clip));
		plane_grid(v);
		/* the area, hatched along i */
		for (int k = 1; k < 24; k++) canvas_line(v->ui->c, plot_x(&v->plot, m[1] * k / 24), plot_y(&v->plot, m[3] * k / 24), plot_x(&v->plot, m[0] + m[1] * k / 24), plot_y(&v->plot, m[2] + m[3] * k / 24), (float) dp(v->ui, 3), GRAY_LIGHT);
		plane_letter(v, m, NULL, false, GRAY_DARK);
		lab_arrow(v, 0, 0, m[0], m[2], 9, GRAY_BLACK);
		lab_arrow(v, 0, 0, m[1], m[3], 9, GRAY_BLACK);
		plane_name(v, m[0], m[2], "i");
		plane_name(v, m[1], m[3], "j");
		canvas_set_clip(v->ui->c, clip);
		if (reach && !answer) lab_handle(v, 0, m[1], m[3]);
		if (l->play) lab_handle(v, 1, m[0], m[2]);
		plane_tex(a, sizeof a, m, NULL);
		if (l->play || (v->locked && reach)) snprintf(tex, sizeof tex, "$\\det %s = %g$", a, plane_det(m));
		else if (reach) snprintf(tex, sizeof tex, "$\\det A = %g$", t[DE_K]);
		else tex[0] = 0;
		if (tex[0]) lab_math(v, tex);
		if (reach) return;
	}
	v->plot.box = whole;
	lab_plot_page(v);
	plane_tex(a, sizeof a, t, NULL);
	if (l->level == 1) {
		static const char *name[] = { "$ad =$", "$bc =$", "$ad - bc =$" };
		snprintf(tex, sizeof tex, "$A = %s$", a);
		lab_label(v, 900, 90, tex);
		for (int k = 0; k < 3; k++) {
			lab_label(v, 800, 225 + 120 * k, name[k]);
			lab_cell(v, l, k, lab_box(v, 980, 225 + 120 * k, 170, 90), right[k]);
		}
	} else {
		static const char *name[] = { "$\\det A =$", "$\\det B =$", "$\\det(AB) =$" };
		plane_tex(b, sizeof b, t + 4, NULL);
		snprintf(tex, sizeof tex, "$A = %s \\qquad B = %s$", a, b);
		lab_label(v, 540, 100, tex);
		for (int k = 0; k < 3; k++) {
			lab_label(v, 430, 250 + 115 * k, name[k]);
			lab_cell(v, l, k, lab_box(v, 640, 250 + 115 * k, 180, 90), right[k]);
		}
	}
}

static void de_drag(Lab *l, int spot, double x, double y)
{
	l->p[2 * spot]     = lab_snap(x, &l->def->params[0]);
	l->p[2 * spot + 1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_DETERMINANT = {
	.id = "determinant", .levels = 3, .height = 600, .params = { { "b", -6, 6, 1 }, { "d", -3, 3, 1 } }, .nparams = de_nparams, .cells = de_cells,
	.make = de_make, .solve = de_solve, .error = de_error, .draw = de_draw, .drag = de_drag,
};

/* ---- inverse ------------------------------------------------------------------------ */

enum { IN_X = 4, IN_Y }; /* t[]: A, then the point that is looked for */

static int in_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int in_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 2 : l->level == 2 ? 4 : 5; }

static void in_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, d, w[2];
	bool    fits;
	do {
		int top = l->level == 1 ? 2 : l->level == 2 ? 4 : 5;
		for (int i = 0; i < 4; i++) t[i] = lab_rand(rng, -top, top);
		t[IN_X] = lab_rand_nz(rng, -3, 3), t[IN_Y] = lab_rand_nz(rng, -3, 3);
		d = plane_det(t);
		plane_apply(t, t[IN_X], t[IN_Y], w);
		if (l->level == 1) fits = d && fabs(d) <= 5 && fabs(w[0]) <= 4 && fabs(w[1]) <= 3 && (t[1] || t[2]) && !(t[0] == 0 && t[3] == 0);
		else if (l->level == 2) fits = fabs(d) == 1 && t[0] && t[1] && t[2] && t[3];
		else fits = (fabs(d) == 2 || fabs(d) == 4 || fabs(d) == 5) && t[0] && t[1] && t[2] && t[3];
	} while (!fits);
	if (l->play) t[0] = 2, t[1] = -1, t[2] = 1, t[3] = 1;
	l->p[0] = 3, l->p[1] = 0; /* exploring: where the point lands */
}

static void in_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	double        d = plane_det(t), *q = p;
	if (l->level == 1) {
		p[0] = t[IN_X], p[1] = t[IN_Y];
		return;
	}
	if (l->level == 3) *q++ = d;
	q[0] = t[3] / d, q[1] = -t[1] / d, q[2] = -t[2] / d, q[3] = t[0] / d;
}

static double in_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void in_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	Rect          whole = v->plot.box, clip = v->ui->c->clip;
	double        right[LAB_P], w[2];
	char          a[80], tex[220];
	in_solve(l, right);
	plane_tex(a, sizeof a, t, NULL);
	if (l->level == 1 || l->play) {
		if (l->play) w[0] = l->p[0], w[1] = l->p[1];
		else plane_apply(t, t[IN_X], t[IN_Y], w);
		double d = plane_det(t), x = (t[3] * w[0] - t[1] * w[1]) / d, y = (t[0] * w[1] - t[2] * w[0]) / d;
		if (!l->play) v->plot.box.w = whole.w * 2 / 3;
		lab_plot_square(v, l->play ? 92 : 73);
		canvas_set_clip(v->ui->c, rect_intersect(v->plot.box, clip));
		plane_grid(v);
		plane_moved(v, t, NULL, GRAY_MID);
		if (l->play || v->reveal || v->locked) { /* x steps along i, y along j */
			lab_arrow(v, 0, 0, x * t[0], x * t[2], 5, GRAY_BLACK);
			lab_arrow(v, x * t[0], x * t[2], w[0], w[1], 5, GRAY_BLACK);
		}
		lab_arrow(v, 0, 0, t[0], t[2], 9, GRAY_BLACK);
		lab_arrow(v, 0, 0, t[1], t[3], 9, GRAY_BLACK);
		plane_name(v, t[0], t[2], "i");
		plane_name(v, t[1], t[3], "j");
		canvas_set_clip(v->ui->c, clip);
		if (l->play) {
			lab_handle(v, 0, w[0], w[1]);
			snprintf(tex, sizeof tex, "$%s\\,\\mat{%.3g \\\\ %.3g} = \\mat{%g \\\\ %g}$", a, x + 0.0, y + 0.0, w[0], w[1]);
			lab_math(v, tex);
			return;
		}
		canvas_disc(v->ui->c, plot_x(&v->plot, w[0]), plot_y(&v->plot, w[1]), (float) dp(v->ui, 15), GRAY_BLACK);
		v->plot.box = whole;
		lab_plot_page(v);
		snprintf(tex, sizeof tex, "$%s\\mat{x \\\\ y} = \\mat{%g \\\\ %g}$", a, w[0], w[1]);
		lab_label(v, 945, 120, tex);
		for (int k = 0; k < 2; k++) {
			lab_label(v, 850, 280 + 130 * k, k ? "$y =$" : "$x =$");
			lab_cell(v, l, k, lab_box(v, 1000, 280 + 130 * k, 170, 92), right[k]);
		}
		return;
	}
	lab_plot_page(v);
	snprintf(tex, sizeof tex, "$A = %s$", a);
	lab_label(v, 300, l->level == 2 ? 180 : 130, tex);
	int first = 0;
	if (l->level == 3) {
		lab_label(v, 720, 130, "$\\det A =$");
		lab_cell(v, l, 0, lab_box(v, 900, 130, 170, 92), right[0]);
		first = 1;
	}
	double y = l->level == 2 ? 180 : 370, x = l->level == 2 ? 830 : 560;
	lab_label(v, x - 230, y, "$A^{-1} =$");
	for (int k = 0; k < 4; k++) lab_cell(v, l, first + k, lab_box(v, x - 45 + (k % 2) * 190, y - 54 + (k / 2) * 108, 172, 92), right[first + k]);
}

static void in_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_INVERSE = {
	.id = "inverse", .levels = 3, .height = 600, .params = { { "u", -6, 6, 1 }, { "v", -3, 3, 1 } }, .nparams = in_nparams, .cells = in_cells,
	.make = in_make, .solve = in_solve, .error = in_error, .draw = in_draw, .drag = in_drag,
};

/* ---- layer --------------------------------------------------------------------------- */

enum { LA_W, LA_X = 6, LA_B = 9 }; /* t[]: two rows of three weights, three inputs, two biases */

static int la_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int la_cells(const Lab *l) { return l->play ? 0 : 6; }

static void la_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	for (int r = 0; r < 2; r++) {
		p[r] = 0;
		for (int c = 0; c < 3; c++) p[r] += t[LA_W + 3 * r + c] * t[LA_X + c];
		p[2 + r] = p[r] + t[LA_B + r];
		p[4 + r] = MB_MAX(0, p[2 + r]);
	}
}

static void la_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, r[LAB_P];
	do {
		for (int i = 0; i < 6; i++) t[LA_W + i] = i % 3 == 2 && l->level == 1 ? 0 : lab_rand(rng, -3, 3);
		for (int c = 0; c < 3; c++) t[LA_X + c] = c == 2 && l->level == 1 ? 0 : lab_rand_nz(rng, -3, 3);
		for (int c = 0; c < 2; c++) t[LA_B + c] = lab_rand_nz(rng, -4, 4);
		la_solve(l, r);
	} while (fabs(r[0]) > 15 || fabs(r[1]) > 15 || (r[2] < 0) == (r[3] < 0) || !r[2] || !r[3] || (!t[0] && !t[1]) || (!t[3] && !t[4])); /* one neuron on, one off */
	l->p[0] = l->p[1] = 0;
}

static double la_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void la_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	char          tex[260];
	if (l->play) {
		static const double W[4] = { 2, -1, 1, 1 };
		const double       *b    = l->p;
		lab_plot_square(v, 73);
		plane_grid(v);
		plane_moved(v, W, b, GRAY_MID);
		plane_letter(v, W, b, false, GRAY_BLACK);
		if (b[0] || b[1]) lab_arrow(v, 0, 0, b[0], b[1], 6, GRAY_BLACK);
		lab_handle(v, 0, b[0], b[1]);
		snprintf(tex, sizeof tex, "$\\mat{2 & -1 \\\\ 1 & 1}\\,x + \\mat{%g \\\\ %g}$", b[0], b[1]);
		lab_math(v, tex);
		return;
	}
	double right[LAB_P];
	la_solve(l, right);
	lab_plot_page(v);
	if (l->level == 1) snprintf(tex, sizeof tex, "$W = \\mat{%g & %g \\\\ %g & %g} \\quad x = \\mat{%g \\\\ %g} \\quad b = \\mat{%g \\\\ %g}$", t[0], t[1], t[3], t[4], t[LA_X], t[LA_X + 1], t[LA_B], t[LA_B + 1]);
	else snprintf(tex, sizeof tex, "$W = \\mat{%g & %g & %g \\\\ %g & %g & %g} \\quad x = \\mat{%g \\\\ %g \\\\ %g} \\quad b = \\mat{%g \\\\ %g}$", t[0], t[1], t[2], t[3], t[4], t[5], t[LA_X], t[LA_X + 1], t[LA_X + 2], t[LA_B], t[LA_B + 1]);
	lab_label(v, 540, 100, tex);
	static const char *name[] = { "$Wx$", "$Wx + b$", "$\\max(0, Wx + b)$" };
	for (int k = 0; k < 6; k++) {
		double x = 220 + 340 * (k / 2), y = 335 + 108 * (k % 2);
		if (k % 2 == 0) lab_label(v, x, 245, name[k / 2]);
		lab_cell(v, l, k, lab_box(v, x, y, 190, 92), right[k]);
		if (k < 4) lab_arrow(v, x + 120, y, x + 220, y, 5, GRAY_DARK);
	}
}

static void la_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_LAYER = {
	.id = "layer", .levels = 2, .height = 560, .params = { { "a", -6, 6, 1 }, { "b", -3, 3, 1 } }, .nparams = la_nparams, .cells = la_cells,
	.make = la_make, .solve = la_solve, .error = la_error, .draw = la_draw, .drag = la_drag,
};
