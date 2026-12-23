/*
 * matrices.c - labs on matrices as moves of the plane.
 *
 * matrix-grid: drag the images of i and j.
 *   1: turns, flips and stretches; 2: any small matrix, onto the dashed F;
 *   3: the matrix is given in numbers, the grid shows only once checked.
 * matrix-point: put the point where the matrix sends v.
 *   1: the images of i and j are drawn; 2: only the numbers.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define UNIT 92 /* pixels per unit at 300 dpi */

/* The matrix, then the vector if there is one, in the top left corner */
static void write_matrix(LabView *v, const double *m, const double *vec)
{
	char tex[160], col[60] = "";
	if (vec) snprintf(col, sizeof col, "\\,\\mat{%g \\\\ %g}", vec[0], vec[1]);
	snprintf(tex, sizeof tex, "$\\mat{%g & %g \\\\ %g & %g}%s$", m[0], m[1], m[2], m[3], col);
	lab_math(v, tex);
}

/* A line through the images of (x0, y0) and (x1, y1) by m = {a, b, c, d} */
static void image_line(LabView *v, const double *m, double x0, double y0, double x1, double y1, int w, bool dashed, uint8_t shade)
{
	const Plot *p  = &v->plot;
	float       X0 = plot_x(p, m[0] * x0 + m[1] * y0), Y0 = plot_y(p, m[2] * x0 + m[3] * y0);
	float       X1 = plot_x(p, m[0] * x1 + m[1] * y1), Y1 = plot_y(p, m[2] * x1 + m[3] * y1);
	if (dashed) canvas_dashed_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, w), (float) dp(v->ui, 12), shade);
	else canvas_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, w), shade);
}

static void plain_grid(LabView *v)
{
	const Plot *p = &v->plot;
	Canvas     *c = v->ui->c;
	for (int k = -12; k <= 12; k++) {
		canvas_vline(c, (int) plot_x(p, k), p->box.y, p->box.y + p->box.h, dp(v->ui, k ? 1 : 3), k ? GRAY_LIGHT : GRAY_DARK);
		canvas_hline(c, p->box.x, p->box.x + p->box.w, (int) plot_y(p, k), dp(v->ui, k ? 1 : 3), k ? GRAY_LIGHT : GRAY_DARK);
	}
}

static void moved_grid(LabView *v, const double *m, uint8_t shade)
{
	/* the lines that cross the view: its corner, seen from the moved grid */
	double det = fabs(m[0] * m[3] - m[1] * m[2]), hx = v->plot.xmax, hy = v->plot.ymax;
	int    nu = 8, nv = 8;
	if (det > 0) {
		nu = (int) MB_MIN(40, (fabs(m[3]) * hx + fabs(m[1]) * hy) / det) + 1;
		nv = (int) MB_MIN(40, (fabs(m[2]) * hx + fabs(m[0]) * hy) / det) + 1;
	}
	for (int k = -nu; k <= nu; k++) image_line(v, m, k, -nv, k, nv, 2, false, shade);
	for (int k = -nv; k <= nv; k++) image_line(v, m, -nu, k, nu, k, 2, false, shade);
}

/* The unit square with an F in it: the F tells a turn from a flip. */
static void letter(LabView *v, const double *m, bool dashed, uint8_t shade)
{
	static const double sq[][4] = { { 0, 0, 1, 0 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 0, 0 } };
	static const double f[][4]  = { { .3, .15, .3, .85 }, { .3, .85, .75, .85 }, { .3, .52, .62, .52 } };
	for (int i = 0; i < 4; i++) image_line(v, m, sq[i][0], sq[i][1], sq[i][2], sq[i][3], 4, dashed, shade);
	for (int i = 0; i < 3; i++) image_line(v, m, f[i][0], f[i][1], f[i][2], f[i][3], dashed ? 4 : 9, false, shade);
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
	double e = 0;
	for (int i = 0; i < 4; i++) e += fabs(l->p[i] - l->t[i]);
	return e < 1e-6 ? 0 : 1 + e;
}

static void mg_draw(const Lab *l, LabView *v)
{
	bool          hidden = mg_blind(l) && !l->shown && !v->reveal;
	const double *m      = v->reveal && !l->play ? l->t : l->p;
	lab_plot_square(v, UNIT);
	plain_grid(v);
	if (!hidden) {
		moved_grid(v, m, GRAY_MID);
		letter(v, m, false, GRAY_BLACK);
	}
	if (!l->play && !mg_blind(l) && !v->reveal) letter(v, l->t, true, GRAY_BLACK);
	write_matrix(v, mg_blind(l) ? l->t : m, NULL);
	lab_arrow(v, 0, 0, m[0], m[2], 9, GRAY_BLACK);
	lab_arrow(v, 0, 0, m[1], m[3], 9, GRAY_BLACK);
	if (!v->locked || l->play) {
		lab_handle(v, 0, m[0], m[2]);
		lab_handle(v, 1, m[1], m[3]);
	}
	lab_text(v, m[0], m[2], m[0] < 0 ? -44 : 44, m[2] < 0 ? 30 : -30, FONT_SERIF_ITALIC, "i");
	lab_text(v, m[1], m[3], m[1] < 0 ? -44 : 44, m[3] < 0 ? 30 : -30, FONT_SERIF_ITALIC, "j");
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

static void mp_solve(const Lab *l, double *p)
{
	p[0] = l->t[0] * l->t[V1] + l->t[1] * l->t[V2];
	p[1] = l->t[2] * l->t[V1] + l->t[3] * l->t[V2];
}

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
	double e = hypot(l->p[0] - r[0], l->p[1] - r[1]);
	return e < 1e-6 ? 0 : 1 + e;
}

static void mp_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	double        r[2];
	mp_solve(l, r);
	lab_plot_square(v, UNIT);
	plain_grid(v);
	write_matrix(v, t, t + V1);
	if (l->level == 1 || v->reveal) {
		if (v->reveal) moved_grid(v, t, GRAY_LIGHT);
		lab_arrow(v, 0, 0, t[0], t[2], 8, GRAY_DARK);
		lab_arrow(v, 0, 0, t[1], t[3], 8, GRAY_DARK);
		lab_text(v, t[0], t[2], t[0] < 0 ? -34 : 34, t[2] < 0 ? 30 : -30, FONT_SERIF_ITALIC, "i");
		lab_text(v, t[1], t[3], t[1] < 0 ? -34 : 34, t[3] < 0 ? 30 : -30, FONT_SERIF_ITALIC, "j");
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
