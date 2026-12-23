/*
 * rules.c - labs on computing derivatives.
 *
 * rules: 1: a polynomial, three cells; 2: x^2, ln x and 1/x at a point, term
 *   by term; 3: a product, five cells beside its rectangle.
 *   Exploring: both sides of the rectangle grow for a time h.
 * chain: 1: two functions in a row, four cells; 2: three, six cells.
 *   Exploring: a small step on x, stretched by each function.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- rules ----------------------------------------------------------------------- */

/* t[]: 1: the coefficients of x^3, x^2, x, 1; 2: of x^2, ln x, 1/x; then x.
 * 3: u = a x + b, v = c x + d or c x^2 + d */
enum { RU_X = 4, RU_POW };

static int ru_nparams(const Lab *l) { return l->play ? 1 : 0; }
static int ru_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 3 : l->level == 2 ? 4 : 5; }

static void ru_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	double        x = t[RU_X];
	if (l->level == 1) p[0] = 3 * t[0], p[1] = 2 * t[1], p[2] = t[2];
	else if (l->level == 2) p[0] = 2 * t[0] * x, p[1] = t[1] / x, p[2] = -t[2] / (x * x), p[3] = p[0] + p[1] + p[2];
	else {
		bool sq = t[RU_POW] == 2;
		p[0] = t[0] * x + t[1], p[1] = t[2] * (sq ? x * x : x) + t[3];
		p[2] = t[0], p[3] = sq ? 2 * t[2] * x : t[2];
		p[4] = p[2] * p[1] + p[0] * p[3];
	}
}

static void ru_make(Lab *l, uint32_t *rng)
{
	static const double at[] = { 1, 2, 5 };
	double             *t = l->t, r[LAB_P];
	bool                fits;
	do {
		fits = true;
		for (int i = 0; i < 4; i++) t[i] = lab_rand(rng, -6, 6);
		t[RU_X] = at[lab_rand(rng, 0, 2)];
		if (l->level == 1) fits = t[0] && t[1] && t[2];
		else if (l->level == 2) fits = t[0] && t[1] && t[2];
		else { /* both sides are positive and grow: they are drawn */
			t[RU_X] = lab_rand(rng, 1, 3), t[RU_POW] = lab_rand(rng, 1, 2);
			ru_solve(l, r);
			fits = t[0] && t[2] && r[0] >= 2 && r[0] <= 9 && r[1] >= 2 && r[1] <= 9 && r[2] >= 1 && r[2] <= 4 && r[3] >= 1 && r[3] <= 6;
		}
	} while (!fits);
	l->p[0] = 1; /* exploring: h */
}

static double ru_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* The rectangle u v, and what is added when u and v grow by du and dv. x, y: its bottom left corner, on the page. */
static void rectangle(LabView *v, double x, double y, double k, double u, double w, double du, double dv)
{
	Canvas *c = v->ui->c;
	struct { double x, y, w, h; uint8_t shade; } part[] = { { 0, 0, u, w, GRAY_WHITE }, { u, 0, du, w, GRAY_LIGHT }, { 0, w, u, dv, GRAY_LIGHT }, { u, w, du, dv, GRAY_MID } };
	for (int i = 0; i < 4; i++) {
		if (part[i].w <= 0 || part[i].h <= 0) continue;
		float X0 = plot_x(&v->plot, x + k * part[i].x), X1 = plot_x(&v->plot, x + k * (part[i].x + part[i].w));
		float Y1 = plot_y(&v->plot, y - k * part[i].y), Y0 = plot_y(&v->plot, y - k * (part[i].y + part[i].h));
		canvas_fill_rect(c, rect_make((int) X0, (int) Y0, (int) (X1 - X0), (int) (Y1 - Y0)), part[i].shade);
		float s = (float) dp(v->ui, i ? 3 : 5);
		canvas_line(c, X0, Y0, X1, Y0, s, GRAY_BLACK), canvas_line(c, X0, Y1, X1, Y1, s, GRAY_BLACK);
		canvas_line(c, X0, Y0, X0, Y1, s, GRAY_BLACK), canvas_line(c, X1, Y0, X1, Y1, s, GRAY_BLACK);
	}
	lab_label(v, x + k * u / 2, y - 34, "$u$");
	lab_label(v, x + 30, y - k * w / 2, "$v$");
}

static void ru_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	char          tex[240], a[100];
	double        right[LAB_P];
	lab_plot_page(v);
	if (l->play) { /* u = 4, u' = 2, v = 3, v' = 1 */
		double h = l->p[0];
		rectangle(v, 60, 530, 92, 4, 3, 2 * h, h);
		lab_handle(v, 0, 60 + 92 * (4 + 2 * h), 530 - 92 * (3 + h));
		lab_label(v, 880, 90, "$u = 4 + 2h$");
		lab_label(v, 880, 170, "$v = 3 + h$");
		snprintf(tex, sizeof tex, "$\\Delta(uv) = %.3g$", (4 + 2 * h) * (3 + h) - 12);
		lab_label(v, 880, 300, tex);
		if (h > 0) snprintf(tex, sizeof tex, "$\\frac{\\Delta(uv)}{h} = %.4g$", 10 + 2 * h);
		else snprintf(tex, sizeof tex, "$(uv)' = 10$");
		lab_label(v, 880, 410, tex);
		return;
	}
	ru_solve(l, right);
	if (l->level == 1) {
		static const char *const x[] = { "x^3", "x^2", "x", "" };
		lab_sum(a, sizeof a, t, x, 4);
		snprintf(tex, sizeof tex, "$f(x) = %s$", a);
		lab_label(v, 540, 130, tex);
		lab_label(v, 190, 330, "$f'(x) =$");
		lab_cell(v, l, 0, lab_box(v, 370, 330, 150, 96), right[0]);
		lab_label(v, 505, 330, "$x^2 +$");
		lab_cell(v, l, 1, lab_box(v, 640, 330, 150, 96), right[1]);
		lab_label(v, 765, 330, "$x \\;+$");
		lab_cell(v, l, 2, lab_box(v, 900, 330, 150, 96), right[2]);
		return;
	}
	if (l->level == 2) {
		static const char *const x[] = { "x^2", "\\,\\ln x" };
		lab_sum(a, sizeof a, t, x, 2);
		snprintf(tex, sizeof tex, "$f(x) = %s %c \\frac{%g}{x} \\qquad x = %g$", a, t[2] < 0 ? '-' : '+', fabs(t[2]), t[RU_X]);
		lab_label(v, 540, 80, tex);
		for (int k = 0; k < 3; k++) {
			double x0 = 220 + 320 * k;
			if (k < 2) {
				lab_sum(a, sizeof a, t + k, x + k, 1);
				snprintf(tex, sizeof tex, "$(%s)'$", a);
			} else if (t[2] < 0) snprintf(tex, sizeof tex, "$\\left(-\\frac{%g}{x}\\right)'$", -t[2]);
			else snprintf(tex, sizeof tex, "$\\left(\\frac{%g}{x}\\right)'$", t[2]);
			lab_label(v, x0, 200, tex);
			lab_cell(v, l, k, lab_box(v, x0, 305, 190, 92), right[k]);
			if (k) lab_label(v, x0 - 160, 305, "$+$");
		}
		snprintf(tex, sizeof tex, "$f'(%g) =$", t[RU_X]);
		lab_label(v, 370, 460, tex);
		lab_cell(v, l, 3, lab_box(v, 570, 460, 200, 92), right[3]);
		return;
	}
	static const char *const one[] = { "x", "" }, *const two[] = { "x^2", "" };
	lab_sum(a, sizeof a, t, one, 2);
	snprintf(tex, sizeof tex, "$u = %s$", a);
	lab_label(v, 170, 60, tex);
	lab_sum(a, sizeof a, t + 2, t[RU_POW] == 2 ? two : one, 2);
	snprintf(tex, sizeof tex, "$v = %s$", a);
	lab_label(v, 540, 60, tex);
	snprintf(tex, sizeof tex, "$x = %g$", t[RU_X]);
	lab_label(v, 850, 60, tex);
	double k = 330 / MB_MAX(right[0] + 0.35 * right[2], right[1] + 0.35 * right[3]);
	rectangle(v, 60, 530, k, right[0], right[1], 0.35 * right[2], 0.35 * right[3]);
	static const char *const name[] = { "$u =$", "$v =$", "$u' =$", "$v' =$", "$(uv)' =$" };
	for (int i = 0; i < 5; i++) {
		double x = i == 4 ? 790 : 640 + 270 * (i / 2), y = i == 4 ? 460 : 190 + 125 * (i % 2);
		lab_label(v, x - (i == 4 ? 165 : 125), y, name[i]);
		lab_cell(v, l, i, lab_box(v, x, y, 150, 92), right[i]);
	}
}

static void ru_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap(((x - 60) / 92 - 4) / 2, &l->def->params[0]); }

const LabDef LAB_RULES = {
	.id = "rules", .levels = 3, .height = 580, .params = { { "h", 0, 1, 0.1 } }, .nparams = ru_nparams, .cells = ru_cells,
	.make = ru_make, .solve = ru_solve, .error = ru_error, .draw = ru_draw, .drag = ru_drag,
};

/* ---- chain ------------------------------------------------------------------------------ */

/* t[]: one function after the other, each a kind and two numbers, then x */
enum { CH_KIND, CH_A, CH_B, CH_SIZE, CH_X = 3 * CH_SIZE };
enum { G_LINE, G_SQUARE, G_CUBE, G_ROOT, G_LOG, G_INVERSE, G_EXP, G_COUNT };

static double go(const double *g, double z)
{
	double a = g[CH_A], b = g[CH_B];
	switch ((int) g[CH_KIND]) {
	case G_SQUARE: return a * z * z + b;
	case G_CUBE: return z * z * z;
	case G_ROOT: return sqrt(z);
	case G_LOG: return a * log(z);
	case G_INVERSE: return a / z;
	case G_EXP: return a * exp(z);
	default: return a * z + b;
	}
}
static double go_slope(const double *g, double z)
{
	double a = g[CH_A];
	switch ((int) g[CH_KIND]) {
	case G_SQUARE: return 2 * a * z;
	case G_CUBE: return 3 * z * z;
	case G_ROOT: return 0.5 / sqrt(z);
	case G_LOG: return a / z;
	case G_INVERSE: return -a / (z * z);
	case G_EXP: return a * exp(z);
	default: return a;
	}
}
static void go_tex(char *buf, size_t n, const double *g, char z)
{
	char              what[24] = "";
	const char *const parts[]  = { what, "" };
	switch ((int) g[CH_KIND]) {
	case G_SQUARE: snprintf(what, sizeof what, "%c^2", z); break;
	case G_CUBE: snprintf(buf, n, "%c^3", z); return;
	case G_ROOT: snprintf(buf, n, "\\sqrt{%c}", z); return;
	case G_LOG: snprintf(what, sizeof what, "\\,\\ln %c", z); break;
	case G_INVERSE: snprintf(buf, n, "\\frac{%g}{%c}", g[CH_A], z); return;
	case G_EXP: snprintf(what, sizeof what, "e^%c", z); break;
	default: snprintf(what, sizeof what, "%c", z);
	}
	lab_sum(buf, n, g + CH_A, parts, 2);
}

static int links(const Lab *l) { return l->level == 1 ? 2 : 3; }
static int ch_nparams(const Lab *l) { return l->play ? 2 : 0; }
static int ch_cells(const Lab *l) { return l->play ? 0 : 2 * links(l); }

/* The values in between, the slope of each function, then their product */
static void ch_solve(const Lab *l, double *p)
{
	int    n = links(l);
	double z = l->t[CH_X], all = 1;
	for (int i = 0; i < n; i++) {
		const double *g = l->t + i * CH_SIZE;
		p[n - 1 + i]    = go_slope(g, z);
		all *= p[n - 1 + i];
		z = go(g, z);
		if (i < n - 1) p[i] = z;
	}
	p[2 * n - 1] = all;
}

static bool short_number(double x) { return isfinite(x) && fabs(x) <= 60 && x != 0 && fabs(x * 100 - round(x * 100)) < 1e-6; }

static void ch_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, r[LAB_P];
	bool    fits;
	do {
		for (int i = 0; i < 3; i++) {
			double *g  = t + i * CH_SIZE;
			g[CH_KIND] = i == 1 ? lab_rand(rng, G_SQUARE, G_COUNT - 1) : lab_rand(rng, 0, 2) ? G_LINE : G_SQUARE;
			g[CH_A]    = i == 1 ? lab_rand(rng, 1, 3) : lab_rand_nz(rng, -4, 4);
			g[CH_B]    = i == 1 || i == 2 ? 0 : lab_rand(rng, -5, 5);
		}
		t[CH_X] = lab_rand(rng, -3, 3);
		ch_solve(l, r);
		fits = true;
		for (int i = 0; i < 2 * links(l); i++) fits = fits && (short_number(r[i]) || (r[i] == 0 && i < links(l) - 1));
		if (l->level == 1) fits = fits && t[CH_KIND] == G_LINE;
		else fits = fits && t[2 * CH_SIZE + CH_KIND] != t[CH_KIND]; /* one line and one square around it */
		fits = fits && !(t[CH_KIND] == G_LINE && t[CH_A] == 1);
	} while (!fits);
	l->p[0] = 1, l->p[1] = 0.5; /* exploring: x and the step */
}

static double ch_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void ch_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	char          tex[120], f[60];
	lab_plot_page(v);
	if (l->play) { /* u = 2x - 1, y = u^2 / 4 on three rulers */
		static const char *const name[] = { "$x$", "$u = 2x - 1$", "$y = \\frac{1}{4} u^2$" };
		double x = l->p[0], h = l->p[1], a[3] = { x, 2 * x - 1, 0 }, b[3] = { x + h, 2 * (x + h) - 1, 0 };
		a[2] = a[1] * a[1] / 4, b[2] = b[1] * b[1] / 4;
		const double cx = 400, unit = 56, row[3] = { 130, 300, 470 };
		for (int i = 0; i < 3; i++) {
			float Y = plot_y(&v->plot, row[i]);
			canvas_line(ui->c, plot_x(&v->plot, cx - 7 * unit), Y, plot_x(&v->plot, cx + 7 * unit), Y, (float) dp(ui, 3), GRAY_DARK);
			for (int k = -6; k <= 6; k++) {
				float X = plot_x(&v->plot, cx + k * unit);
				canvas_line(ui->c, X, Y - (float) dp(ui, k ? 8 : 16), X, Y + (float) dp(ui, k ? 8 : 16), (float) dp(ui, 3), GRAY_DARK);
			}
			if (i < 2) {
				canvas_line(ui->c, plot_x(&v->plot, cx + a[i] * unit), Y, plot_x(&v->plot, cx + a[i + 1] * unit), plot_y(&v->plot, row[i + 1]), (float) dp(ui, 3), GRAY_MID);
				canvas_line(ui->c, plot_x(&v->plot, cx + b[i] * unit), Y, plot_x(&v->plot, cx + b[i + 1] * unit), plot_y(&v->plot, row[i + 1]), (float) dp(ui, 3), GRAY_MID);
			}
		}
		for (int i = 0; i < 3; i++) {
			float Y = plot_y(&v->plot, row[i]), X0 = plot_x(&v->plot, cx + a[i] * unit), X1 = plot_x(&v->plot, cx + b[i] * unit);
			canvas_line(ui->c, X0, Y, X1, Y, (float) dp(ui, 16), GRAY_BLACK);
			lab_label(v, i ? 130 : 40, row[i] - 48, name[i]);
		}
		canvas_line(ui->c, plot_x(&v->plot, cx + x * unit), plot_y(&v->plot, row[0]), plot_x(&v->plot, cx + x * unit), plot_y(&v->plot, row[0] - 66), (float) dp(ui, 4), GRAY_BLACK);
		lab_handle(v, 0, cx + x * unit, row[0] - 66); /* above, not to hide the step */
		double du = b[1] - a[1], dy = b[2] - a[2];
		snprintf(tex, sizeof tex, "$\\frac{\\Delta u}{\\Delta x} = %.3g$", du / h);
		lab_label(v, 970, 195, tex);
		snprintf(tex, sizeof tex, "$\\frac{\\Delta y}{\\Delta u} = %.3g$", dy / du);
		lab_label(v, 970, 345, tex);
		snprintf(tex, sizeof tex, "$\\frac{\\Delta y}{\\Delta x} = %.3g$", dy / h);
		lab_label(v, 970, 495, tex);
		return;
	}
	static const char names[2][5] = { "xuy", "xuvy" };
	const char       *z = names[l->level - 1];
	int               n = links(l);
	double            right[LAB_P], gap = n == 2 ? 400 : 300, x0 = n == 2 ? 150 : 100;
	ch_solve(l, right);
	for (int i = 0; i <= n; i++) { /* the values, from left to right */
		double x = x0 + gap * i;
		if (i == 0) snprintf(tex, sizeof tex, "$x = %g$", t[CH_X]);
		else snprintf(tex, sizeof tex, "$%c$", z[i]);
		lab_label(v, x, i == 0 || i == n ? 195 : 118, tex);
		if (i > 0 && i < n) lab_cell(v, l, i - 1, lab_box(v, x, 195, 150, 88), right[i - 1]);
		if (i == n) continue;
		lab_arrow(v, x + (i ? 85 : 75), 195, x + gap - (i == n - 1 ? 40 : 85), 195, 5, GRAY_DARK);
		go_tex(f, sizeof f, t + i * CH_SIZE, z[i]);
		snprintf(tex, sizeof tex, "$%c = %s$", z[i + 1], f);
		lab_label(v, x + gap / 2, 50, tex);
		snprintf(tex, sizeof tex, "$\\frac{d%c}{d%c}$", z[i + 1], z[i]);
		lab_label(v, x + gap / 2, 275, tex);
		lab_cell(v, l, n - 1 + i, lab_box(v, x + gap / 2, 362, 160, 88), right[n - 1 + i]);
	}
	lab_label(v, 420, 490, "$\\frac{dy}{dx} =$");
	lab_cell(v, l, 2 * n - 1, lab_box(v, 590, 490, 190, 92), right[2 * n - 1]);
}

static void ch_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap((x - 400) / 56, &l->def->params[0]); }

const LabDef LAB_CHAIN = {
	.id = "chain", .levels = 2, .height = 580, .params = { { "x", -2, 2, 0.25 }, { "h", 0.1, 0.8, 0.1 } }, .nparams = ch_nparams, .cells = ch_cells,
	.make = ch_make, .solve = ch_solve, .error = ch_error, .draw = ch_draw, .drag = ch_drag,
};
