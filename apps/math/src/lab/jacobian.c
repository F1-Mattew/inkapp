/*
 * jacobian.c - functions that take several numbers and give several.
 *
 * jacobian: 1: the four partial derivatives of F(x, y) at a point; 2: a layer
 *   then an activation, four cells; 3: a small step h, J h and F(p + h).
 *   Exploring: a small square and its image, next to the image J gives.
 */
#include "labs.h"
#include "plane.h"

#include <math.h>
#include <stdio.h>

/* t[]: 1: two formulas, each a kind and two numbers, then the point; 2: W, then
 * the two slopes of the activation; 3: J, F(p) and h */
enum { JA_X = 6, JA_Y, JA_D = 4, JA_F = 4, JA_H = 6 };
enum { F_XX_Y, F_XY, F_X_YY, F_COUNT };

static int ja_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int ja_cells(const Lab *l) { return l->play ? 0 : 4; }

static void ja_solve(const Lab *l, double *p)
{
	const double *t = l->t, x = t[JA_X], y = t[JA_Y];
	if (l->level == 1) {
		for (int r = 0; r < 2; r++) {
			const double *f = t + 3 * r;
			switch ((int) f[0]) {
			case F_XX_Y: p[2 * r] = 2 * f[1] * x, p[2 * r + 1] = f[2]; break;
			case F_XY: p[2 * r] = f[1] * y, p[2 * r + 1] = f[1] * x; break;
			default: p[2 * r] = f[1], p[2 * r + 1] = 2 * f[2] * y;
			}
		}
	} else if (l->level == 2) {
		for (int i = 0; i < 4; i++) p[i] = t[JA_D + i / 2] * t[i];
	} else {
		plane_apply(t, t[JA_H], t[JA_H + 1], p);
		p[2] = t[JA_F] + p[0], p[3] = t[JA_F + 1] + p[1];
	}
}

static void ja_make(Lab *l, uint32_t *rng)
{
	static const double act[] = { 0, 1, 0.5, 0.25, 0.1 };
	double             *t = l->t;
	if (l->play) {
		l->p[0] = 1, l->p[1] = 1;
		return;
	}
	if (l->level == 1) {
		do
			for (int r = 0; r < 2; r++) t[3 * r] = lab_rand(rng, 0, F_COUNT - 1), t[3 * r + 1] = lab_rand_nz(rng, -4, 4), t[3 * r + 2] = lab_rand_nz(rng, -4, 4);
		while (t[0] == t[3]);
		t[JA_X] = lab_rand_nz(rng, -3, 3), t[JA_Y] = lab_rand_nz(rng, -3, 3);
		return;
	}
	for (int i = 0; i < 4; i++) t[i] = lab_rand_nz(rng, -5, 5);
	if (l->level == 2) {
		int a = lab_rand(rng, 0, 4), b = (a + lab_rand(rng, 1, 4)) % 5;
		t[JA_D] = act[a], t[JA_D + 1] = act[b];
		return;
	}
	for (int i = 0; i < 2; i++) t[JA_F + i] = lab_rand(rng, -9, 9), t[JA_H + i] = 0.1 * lab_rand(rng, -3, 3);
	if (!t[JA_H] && !t[JA_H + 1]) t[JA_H] = 0.1;
}

static double ja_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* The function to explore: it bends the grid */
static void bend(double x, double y, double *out) { out[0] = x + 0.18 * y * y - 0.6, out[1] = y - 0.18 * x * x + 0.6; }

static void bent_line(LabView *v, double x0, double y0, double x1, double y1, int w, uint8_t shade)
{
	double a[2], b[2];
	int    n = (int) (hypot(x1 - x0, y1 - y0) * 5) + 1;
	bend(x0, y0, a);
	for (int i = 1; i <= n; i++) {
		bend(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, b);
		canvas_line(v->ui->c, plot_x(&v->plot, a[0]), plot_y(&v->plot, a[1]), plot_x(&v->plot, b[0]), plot_y(&v->plot, b[1]), (float) dp(v->ui, w), shade);
		a[0] = b[0], a[1] = b[1];
	}
}

static void formula(char *buf, size_t n, const double *f)
{
	static const char *const what[F_COUNT][2] = { { "x^2", "y" }, { "xy", "" }, { "x", "y^2" } };
	int                      k = (int) f[0];
	lab_sum(buf, n, f + 1, what[k], k == F_XY ? 1 : 2);
}

static void ja_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	Rect          whole = v->plot.box, clip = v->ui->c->clip;
	char          tex[260], a[60], b[60];
	double        right[LAB_P];
	static const double corner[5][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { 0, 0 } };
	if (l->play) {
		double x = l->p[0], y = l->p[1], J[4] = { 1, 0.36 * y, -0.36 * x, 1 }, F[2];
		for (int k = 0; k < 2; k++) {
			plane_part(v, whole, k, 2, 0, 92);
			canvas_set_clip(v->ui->c, rect_intersect(v->plot.box, clip));
			for (int i = -3; k && i <= 3; i++) {
				bent_line(v, i, -3, i, 3, i ? 2 : 4, i ? GRAY_MID : GRAY_DARK);
				bent_line(v, -3, i, 3, i, i ? 2 : 4, i ? GRAY_MID : GRAY_DARK);
			}
			if (!k) plane_grid(v);
			bend(x, y, F);
			for (int i = 0; i < 4; i++) {
				const double *p = corner[i], *q = corner[i + 1];
				if (!k) canvas_line(v->ui->c, plot_x(&v->plot, x + p[0]), plot_y(&v->plot, y + p[1]), plot_x(&v->plot, x + q[0]), plot_y(&v->plot, y + q[1]), (float) dp(v->ui, 8), GRAY_BLACK);
				else {
					double A[2], B[2];
					bent_line(v, x + p[0], y + p[1], x + q[0], y + q[1], 8, GRAY_BLACK);
					plane_apply(J, p[0], p[1], A), plane_apply(J, q[0], q[1], B);
					canvas_dashed_line(v->ui->c, plot_x(&v->plot, F[0] + A[0]), plot_y(&v->plot, F[1] + A[1]), plot_x(&v->plot, F[0] + B[0]), plot_y(&v->plot, F[1] + B[1]), (float) dp(v->ui, 6), (float) dp(v->ui, 14), GRAY_DARK);
				}
			}
			if (k) snprintf(tex, sizeof tex, "$J = \\mat{1 & %.2g \\\\ %.2g & 1}$", J[1], J[2]);
			else snprintf(tex, sizeof tex, "$(%g, %g)$", x, y);
			lab_math(v, tex);
			canvas_set_clip(v->ui->c, clip);
			if (!k) lab_handle(v, 0, x, y);
			else canvas_disc(v->ui->c, plot_x(&v->plot, F[0]), plot_y(&v->plot, F[1]), (float) dp(v->ui, 16), GRAY_BLACK);
		}
		return;
	}
	ja_solve(l, right);
	lab_plot_page(v);
	if (l->level < 3) {
		if (l->level == 1) {
			formula(a, sizeof a, t);
			formula(b, sizeof b, t + 3);
			snprintf(tex, sizeof tex, "$F(x, y) = \\mat{%s \\\\ %s}$", a, b);
			lab_label(v, 540, 100, tex);
			snprintf(tex, sizeof tex, "$J(%g, %g) =$", t[JA_X], t[JA_Y]);
		} else {
			plane_tex(a, sizeof a, t, NULL);
			snprintf(tex, sizeof tex, "$W = %s \\qquad \\phi'(z_1) = %g \\qquad \\phi'(z_2) = %g$", a, t[JA_D], t[JA_D + 1]);
			lab_label(v, 540, 100, tex);
			snprintf(tex, sizeof tex, "$J =$");
		}
		lab_label(v, 290, 350, tex);
		for (int k = 0; k < 4; k++) lab_cell(v, l, k, lab_box(v, 520 + 210 * (k % 2), 296 + 108 * (k / 2), 190, 92), right[k]);
		return;
	}
	plane_tex(a, sizeof a, t, NULL);
	snprintf(tex, sizeof tex, "$F(p) = \\mat{%g \\\\ %g} \\qquad J = %s \\qquad h = \\mat{%g \\\\ %g}$", t[JA_F], t[JA_F + 1], a, t[JA_H], t[JA_H + 1]);
	lab_label(v, 540, 100, tex);
	lab_label(v, 210, 350, "$J h =$");
	lab_label(v, 660, 350, "$F(p + h) \\approx$");
	for (int k = 0; k < 4; k++) lab_cell(v, l, k, lab_box(v, k < 2 ? 380 : 880, 296 + 108 * (k % 2), 190, 92), right[k]);
}

static void ja_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_JACOBIAN = {
	.id = "jacobian", .levels = 3, .height = 580, .params = { { "x", -2.5, 1.5, 0.25 }, { "y", -2.5, 1.5, 0.25 } }, .nparams = ja_nparams, .cells = ja_cells,
	.make = ja_make, .solve = ja_solve, .error = ja_error, .draw = ja_draw, .drag = ja_drag,
};
