/*
 * neurons.c - labs on what one neuron, two neurons and an output layer do.
 *
 * neuron: z = w1 x + w2 y + b. 1: move the border so that the black points are
 *   on the side z > 0; 2: where the border meets the axes, and z at a point,
 *   three cells. Exploring: turn w, shift b.
 * relu: phi(z) = max(0, z). 1: read w and b on the drawing of phi(w x + b), two
 *   cells; 2: a broken line made of two neurons, four cells. Exploring: both
 *   neurons and their sum.
 * softmax: 1: from e^z to probabilities, four cells; 2: the slopes p - y and
 *   the score after one step, four cells. Exploring: three scores and T.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>

/* ---- neuron ------------------------------------------------------------------------ */

/* t[]: 1: eight points and their class, then w and b; 2: w, b, then a point */
enum { NE_POINTS = 8, NE_W = 3 * NE_POINTS, NE_B = NE_W + 2, NE_AT };

static int ne_nparams(const Lab *l) { return l->play || l->level == 1 ? 3 : 0; }
static int ne_cells(const Lab *l) { return !l->play && l->level == 2 ? 3 : 0; }

static void ne_solve(const Lab *l, double *p)
{
	const double *w = l->t + NE_W;
	if (l->level == 1) p[0] = w[0], p[1] = w[1], p[2] = w[2];
	else p[0] = -w[2] / w[0], p[1] = -w[2] / w[1], p[2] = w[0] * w[3] + w[1] * w[4] + w[2];
}

static bool short_number(double x) { return fabs(x) <= 60 && fabs(x * 100 - round(x * 100)) < 1e-6; }

static void ne_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, *w = t + NE_W, r[LAB_P];
	bool    fits;
	if (l->level == 2 && !l->play) {
		do {
			w[0] = lab_rand_nz(rng, -4, 4), w[1] = lab_rand_nz(rng, -4, 4), w[2] = lab_rand_nz(rng, -8, 8);
			w[3] = lab_rand(rng, -4, 4), w[4] = lab_rand(rng, -2, 2);
			ne_solve(l, r);
			fits = fabs(w[0]) != fabs(w[1]) && short_number(r[0]) && short_number(r[1]) && fabs(r[0]) <= 5 && fabs(r[1]) <= 2.5 && r[2] && w[3] && w[4];
		} while (!fits);
		return;
	}
	l->p[0] = 1.5, l->p[1] = 1, l->p[2] = 0;
	if (!l->play) l->p[0] = lab_rand_nz(rng, -1, 1) * 1.5, l->p[1] = lab_rand_nz(rng, -1, 1);
	do {
		int in = 0;
		w[0] = lab_rand(rng, -6, 6) * 0.5, w[1] = lab_rand(rng, -5, 5) * 0.5, w[2] = lab_rand(rng, -8, 8) * 0.5;
		double len = hypot(w[0], w[1]);
		fits       = len >= 1.4 && len <= 3 && fabs(w[2]) / len < 2;
		for (int i = 0; fits && i < NE_POINTS; i++) {
			double *q = t + 3 * i, d;
			int     tries = 0;
			bool    good;
			do { /* near the border, but never on it */
				q[0] = lab_rand(rng, -20, 20) * 0.25, q[1] = lab_rand(rng, -9, 9) * 0.25;
				d    = (w[0] * q[0] + w[1] * q[1] + w[2]) / len;
				good = fabs(d) > 0.45 && fabs(d) < 2.2 && (d > 0) == (i < NE_POINTS / 2) && hypot(q[0] - l->p[0], q[1] - l->p[1]) > 0.6;
				for (int j = 0; j < i; j++) good = good && hypot(q[0] - t[3 * j], q[1] - t[3 * j + 1]) > 0.8;
			} while (!good && tries++ < 300);
			fits = good;
			q[2] = d > 0;
			in += d > 0;
		}
		fits = fits && in == NE_POINTS / 2;
	} while (!fits);
}

static double ne_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level == 2) return lab_cells_error(l);
	int wrong = 0;
	for (int i = 0; i < NE_POINTS; i++) {
		const double *q = l->t + 3 * i;
		wrong += (l->p[0] * q[0] + l->p[1] * q[1] + l->p[2] > 1e-9) != (q[2] > 0);
	}
	return wrong ? 1 + wrong : 0;
}

static double ne_z(const Lab *l, double x, double y) { return l->p[0] * x + l->p[1] * y + l->p[2]; }

/* The side z > 0 in grey, its border, and w as an arrow. */
static void draw_side(LabView *v, const double *w)
{
	Canvas     *c = v->ui->c;
	const Plot *p = &v->plot;
	if (!w[0] && !w[1]) return;
	for (int Y = p->box.y; Y < p->box.y + p->box.h; Y += 2) {
		double y = plot_wy(p, (float) Y + 1), rest = w[1] * y + w[2], a = p->xmin, b = p->xmax;
		if (w[0] > 0) a = MB_MAX(a, -rest / w[0]);
		else if (w[0] < 0) b = MB_MIN(b, -rest / w[0]);
		else if (rest <= 0) continue;
		if (a < b) canvas_fill_rect(c, rect_make((int) plot_x(p, a), Y, (int) (plot_x(p, b) - plot_x(p, a)), 2), GRAY_LIGHT);
	}
}
static void draw_border(LabView *v, const double *w, int width, int dash)
{
	const Plot *p = &v->plot;
	double      n2 = w[0] * w[0] + w[1] * w[1], x = -w[2] * w[0] / n2, y = -w[2] * w[1] / n2, k = 20 / sqrt(n2);
	if (!n2) return;
	float X0 = plot_x(p, x - k * w[1]), Y0 = plot_y(p, y + k * w[0]), X1 = plot_x(p, x + k * w[1]), Y1 = plot_y(p, y - k * w[0]);
	if (dash) canvas_dashed_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, width), (float) dp(v->ui, dash), GRAY_BLACK);
	else canvas_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, width), GRAY_BLACK);
}

static void ne_draw(const Lab *l, LabView *v)
{
	const double *t = l->t, *w = t + NE_W;
	UI           *ui = v->ui;
	char          tex[120], a[60];
	Rect          whole = v->plot.box, clip = ui->c->clip;
	if (l->level == 2 && !l->play) {
		static const char *const x[] = { "x", "y", "" };
		double                   right[LAB_P];
		ne_solve(l, right);
		v->plot.box = rect_make(whole.x + whole.w * 11 / 20, whole.y, whole.w * 9 / 20, whole.h);
		canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
		lab_plot(v, -5.5, 5.5, -5.94, 5.94);
		if (v->locked) draw_side(v, w);
		plot_axes(ui, &v->plot, "x", "y");
		if (v->locked) draw_border(v, w, 6, 0);
		canvas_disc(ui->c, plot_x(&v->plot, w[3]), plot_y(&v->plot, w[4]), (float) dp(ui, 14), GRAY_BLACK);
		lab_text(v, w[3], w[4], 0, w[4] > 0 ? -44 : 48, FONT_SERIF_ITALIC, "P");
		canvas_set_clip(ui->c, clip);
		v->plot.box = whole;
		lab_plot_page(v);
		lab_sum(a, sizeof a, w, x, 3);
		snprintf(tex, sizeof tex, "$z = %s$", a);
		lab_label(v, 300, 60, tex);
		static const char *const name[] = { "$z = 0,\\; y = 0:\\quad x =$", "$z = 0,\\; x = 0:\\quad y =$", "" };
		for (int k = 0; k < 3; k++) {
			if (k == 2) snprintf(tex, sizeof tex, "$P = (%g, %g):\\quad z =$", w[3], w[4]);
			lab_label(v, 210, 180 + 135 * k, k == 2 ? tex : name[k]);
			lab_cell(v, l, k, lab_box(v, 500, 180 + 135 * k, 170, 92), right[k]);
		}
		return;
	}
	lab_plot_square(v, 100);
	draw_side(v, l->p);
	plot_axes(ui, &v->plot, "x", "y");
	if (l->play) lab_contours(v, ne_z, l, -12, 1, 25);
	draw_border(v, l->p, 7, 0);
	if (v->reveal) draw_border(v, w, 6, 18);
	for (int i = 0; i < NE_POINTS && !l->play; i++) {
		float X = plot_x(&v->plot, t[3 * i]), Y = plot_y(&v->plot, t[3 * i + 1]);
		canvas_disc(ui->c, X, Y, (float) dp(ui, 19), GRAY_BLACK);
		if (!t[3 * i + 2]) canvas_disc(ui->c, X, Y, (float) dp(ui, 14), GRAY_WHITE);
	}
	double len = hypot(l->p[0], l->p[1]);
	if (len > 0.3) lab_arrow(v, 0, 0, l->p[0] * (1 - 0.3 / len), l->p[1] * (1 - 0.3 / len), 8, GRAY_BLACK);
	lab_handle(v, 0, l->p[0], l->p[1]);
}

static void ne_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = lab_snap(x, &l->def->params[0]);
	l->p[1] = lab_snap(y, &l->def->params[1]);
}

const LabDef LAB_NEURON = {
	.id = "neuron", .levels = 2, .height = 580, .params = { { "w\xE2\x82\x81", -3, 3, 0.5 }, { "w\xE2\x82\x82", -2.5, 2.5, 0.5 }, { "b", -6, 6, 0.5 } },
	.nparams = ne_nparams, .cells = ne_cells, .make = ne_make, .solve = ne_solve, .error = ne_error, .draw = ne_draw, .drag = ne_drag,
};

/* ---- relu ---------------------------------------------------------------------------- */

/* t[]: 1: w, b; 2: a1, c1, a2, c2 of a1 phi(x - c1) + a2 phi(x - c2) */

static int re_nparams(const Lab *l) { return l->play ? 4 : 0; }
static int re_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 2 : 4; }

static double relu(double z) { return z > 0 ? z : 0; }

static void re_solve(const Lab *l, double *p)
{
	for (int i = 0; i < re_cells(l); i++) p[i] = l->t[i];
}

static void re_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	if (l->play) {
		l->p[0] = 1, l->p[1] = -3, l->p[2] = -1.5, l->p[3] = 0;
		return;
	}
	if (l->level == 1) {
		t[0] = lab_rand_nz(rng, -4, 4) * 0.5;
		t[1] = -t[0] * lab_rand_nz(rng, -6, 6) * 0.5;
		return;
	}
	bool fits;
	do {
		t[0] = lab_rand_nz(rng, -4, 4) * 0.5, t[2] = lab_rand_nz(rng, -8, 8) * 0.5;
		t[1] = lab_rand(rng, -5, 1), t[3] = lab_rand(rng, -2, 3);
		double top = t[0] * (t[3] - t[1]), slope = t[0] + t[2];
		/* the second kink is in the picture, and two squares after it the line still is */
		fits = t[3] - t[1] >= 2 && fabs(top) <= 2.5 && fabs(top + 2 * slope) <= 2.8;
	} while (!fits);
}

static double re_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static double one_relu(const void *arg, double x)
{
	const double *t = arg;
	return relu(t[0] * x + t[1]);
}
static double shifted(const void *arg, double x)
{
	const double *t = arg;
	return t[0] * relu(x - t[1]);
}
static double two_relus(const void *arg, double x)
{
	const double *t = arg;
	return shifted(t, x) + shifted(t + 2, x);
}

static void re_draw(const Lab *l, LabView *v)
{
	UI    *ui = v->ui;
	Rect   whole = v->plot.box, clip = ui->c->clip;
	double right[LAB_P] = { 0 };
	if (l->play) {
		lab_plot_square(v, 100);
		plot_axes(ui, &v->plot, "x", "y");
		plot_curve(ui, &v->plot, shifted, l->p, dp(ui, 5), dp(ui, 16), GRAY_DARK);
		plot_curve(ui, &v->plot, shifted, l->p + 2, dp(ui, 5), dp(ui, 7), GRAY_DARK);
		plot_curve(ui, &v->plot, two_relus, l->p, dp(ui, 9), 0, GRAY_BLACK);
		lab_math(v, "$y = a_1\\,\\varphi(x - c_1) + a_2\\,\\varphi(x - c_2)$");
		return;
	}
	re_solve(l, right);
	v->plot.box.h = dp(ui, 560);
	canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
	lab_plot_square(v, 100);
	plot_axes(ui, &v->plot, "x", "y");
	plot_curve(ui, &v->plot, l->level == 1 ? one_relu : two_relus, l->t, dp(ui, 8), 0, GRAY_BLACK);
	canvas_set_clip(ui->c, clip);
	v->plot.box = whole;
	lab_plot_page(v);
	double y = 640;
	if (l->level == 1) {
		lab_label(v, 290, y, "$y = \\max(0,$");
		lab_cell(v, l, 0, lab_box(v, 480, y, 150, 92), right[0]);
		lab_label(v, 600, y, "$x \\;+$");
		lab_cell(v, l, 1, lab_box(v, 725, y, 150, 92), right[1]);
		lab_label(v, 820, y, "$)$");
		return;
	}
	lab_label(v, 45, y, "$y =$");
	for (int k = 0; k < 2; k++) {
		double x = 155 + 520 * k;
		if (k) lab_label(v, x - 95, y, "$+$");
		lab_cell(v, l, 2 * k, lab_box(v, x, y, 140, 92), right[2 * k]);
		lab_label(v, x + 145, y, "$\\varphi(x \\,-$");
		lab_cell(v, l, 2 * k + 1, lab_box(v, x + 290, y, 140, 92), right[2 * k + 1]);
		lab_label(v, x + 380, y, "$)$");
	}
}

const LabDef LAB_RELU = {
	.id = "relu", .levels = 2, .height = 720,
	.params = { { "a\xE2\x82\x81", -2, 2, 0.5 }, { "c\xE2\x82\x81", -5, 5, 1 }, { "a\xE2\x82\x82", -4, 4, 0.5 }, { "c\xE2\x82\x82", -5, 5, 1 } },
	.nparams = re_nparams, .cells = re_cells, .make = re_make, .solve = re_solve, .error = re_error, .draw = re_draw,
};

/* ---- softmax --------------------------------------------------------------------------- */

/* t[]: 1: e^z for three classes; 2: three probabilities, the right class, its score, the rate */
enum { SO_CLASS = 3, SO_SCORE, SO_RATE };

static int so_nparams(const Lab *l) { return l->play ? 4 : 0; }
static int so_cells(const Lab *l) { return l->play ? 0 : 4; }

static void so_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) {
		p[0] = t[0] + t[1] + t[2];
		for (int i = 0; i < 3; i++) p[i + 1] = t[i] / p[0];
		return;
	}
	for (int i = 0; i < 3; i++) p[i] = t[i] - (i == (int) t[SO_CLASS]);
	p[3] = t[SO_SCORE] - t[SO_RATE] * p[(int) t[SO_CLASS]];
}

static void so_make(Lab *l, uint32_t *rng)
{
	static const int sums[] = { 4, 5, 10, 20, 25 };
	double          *t = l->t;
	if (l->level == 1) {
		int sum = sums[lab_rand(rng, 0, 4)];
		do t[0] = lab_rand(rng, 1, sum - 2), t[1] = lab_rand(rng, 1, sum - 2), t[2] = sum - t[0] - t[1];
		while (t[2] < 1);
	} else {
		int a = lab_rand(rng, 1, 17), b = lab_rand(rng, 1, 18 - a);
		t[0] = a * 0.05, t[1] = b * 0.05, t[2] = (20 - a - b) * 0.05;
		t[SO_CLASS] = lab_rand(rng, 0, 2);
		t[SO_SCORE] = lab_rand(rng, -20, 30) * 0.1;
		t[SO_RATE]  = lab_rand(rng, 1, 4) * 0.5;
	}
	l->p[0] = 2, l->p[1] = 1, l->p[2] = 0, l->p[3] = 1;
}

static double so_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void so_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	char          tex[200];
	double        right[LAB_P] = { 0 };
	lab_plot_page(v);
	if (l->play) {
		double e[3], sum = 0;
		for (int i = 0; i < 3; i++) e[i] = exp(l->p[i] / l->p[3]), sum += e[i];
		for (int i = 0; i < 3; i++) {
			double x = 200 + 370 * i, p = e[i] / sum;
			int    h = dp(ui, (int) (300 * p));
			Rect   r = lab_box(v, x, 260, 150, 300);
			canvas_fill_rect(ui->c, rect_make(r.x, r.y + r.h - h, r.w, h), GRAY_MID);
			canvas_hline(ui->c, r.x - dp(ui, 30), r.x + r.w + dp(ui, 30), r.y + r.h, dp(ui, 4), GRAY_BLACK);
			snprintf(tex, sizeof tex, "$p_%d = %.2f$", i + 1, p);
			lab_label(v, x, 410 - 300 * p - 45, tex);
			snprintf(tex, sizeof tex, "$e^{z_%d / T} = %.3g$", i + 1, e[i]);
			lab_label(v, x, 480, tex);
		}
		return;
	}
	so_solve(l, right);
	if (l->level == 1) {
		for (int i = 0; i < 3; i++) {
			snprintf(tex, sizeof tex, "$e^{z_%d} = %g$", i + 1, t[i]);
			lab_label(v, 290 + 290 * i, 80, tex);
			snprintf(tex, sizeof tex, "$p_%d$", i + 1);
			lab_label(v, 290 + 290 * i, 370, tex);
			lab_cell(v, l, i + 1, lab_box(v, 290 + 290 * i, 455, 180, 92), right[i + 1]);
		}
		lab_label(v, 420, 220, "$e^{z_1} + e^{z_2} + e^{z_3} =$");
		lab_cell(v, l, 0, lab_box(v, 730, 220, 180, 92), right[0]);
		return;
	}
	lab_label(v, 130, 80, "$p$"), lab_label(v, 130, 160, "$y$"), lab_label(v, 130, 280, "$p - y$");
	for (int i = 0; i < 3; i++) {
		double x = 350 + 260 * i;
		lab_number(v, lab_box(v, x, 80, 180, 80), t[i], FONT_SERIF, GRAY_BLACK);
		lab_number(v, lab_box(v, x, 160, 180, 80), i == (int) t[SO_CLASS], i == (int) t[SO_CLASS] ? FONT_SERIF_BOLD : FONT_SERIF, GRAY_BLACK);
		lab_cell(v, l, i, lab_box(v, x, 280, 180, 92), right[i]);
	}
	int k = (int) t[SO_CLASS] + 1;
	snprintf(tex, sizeof tex, "$z_%d = %g \\qquad \\eta = %g \\qquad z_%d - \\eta\\,(p_%d - y_%d) =$", k, t[SO_SCORE], t[SO_RATE], k, k, k);
	lab_label(v, 430, 455, tex);
	lab_cell(v, l, 3, lab_box(v, 940, 455, 180, 92), right[3]);
}

const LabDef LAB_SOFTMAX = {
	.id = "softmax", .levels = 2, .height = 580,
	.params = { { "z\xE2\x82\x81", -3, 5, 0.5 }, { "z\xE2\x82\x82", -3, 5, 0.5 }, { "z\xE2\x82\x83", -3, 5, 0.5 }, { "T", 0.5, 5, 0.5 } },
	.nparams = so_nparams, .cells = so_cells, .make = so_make, .solve = so_solve, .error = so_error, .draw = so_draw,
};
