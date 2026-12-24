/*
 * derivatives.c - labs on the slope of a curve y = f(x). f is a polynomial.
 *
 * secant: 1: the rate over a step of 1, of 0.1, then the slope, three cells;
 *   2: the rate as a formula in h. Exploring: drag B towards A.
 * tangent: turn the line until it touches the curve at A.
 *   1: a parabola; 2: a cubic, quarter slopes.
 * slope-curve: tap the curve of the slopes, among four.
 *   1: one or two flat places; 2: more, or a flat place without a turn.
 *   Exploring: drag the point, the slopes are drawn under the curve.
 * minimum: 1: only f' is drawn, put the point where f is lowest; 2: a
 *   parabola, four cells; 3: a cubic, six cells.
 *   Exploring: a curve with two hollows.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* t[0..4]: f(x) = t0 + t1 x + ... + t4 x^4 */
#define DEG 5

static double poly(const void *arg, double x)
{
	const double *c = arg;
	return c[0] + x * (c[1] + x * (c[2] + x * (c[3] + x * c[4])));
}
static void derive(const double *c, double *d)
{
	for (int i = 0; i + 1 < DEG; i++) d[i] = (i + 1) * c[i + 1];
	d[DEG - 1] = 0;
}
static void integrate(const double *d, double *c)
{
	for (int i = DEG - 1; i > 0; i--) c[i] = d[i - 1] / i;
	c[0] = 0;
}
static double slope_at(const double *c, double x)
{
	double d[DEG];
	derive(c, d);
	return poly(d, x);
}
/* s (x - z0)(x - z1)... */
static void from_zeros(double *c, double s, const double *z, int n)
{
	memset(c, 0, DEG * sizeof *c);
	c[0] = s;
	for (int k = 0; k < n; k++)
		for (int i = DEG - 1; i >= 0; i--) c[i] = (i ? c[i - 1] : 0) - z[k] * c[i];
}
/* The curve of f(x - h) */
static void slide(double *c, double h)
{
	double r[DEG] = { 0 };
	for (int k = DEG - 1; k >= 0; k--) {
		for (int i = DEG - 1; i >= 0; i--) r[i] = (i ? r[i - 1] : 0) - h * r[i];
		r[0] += c[k];
	}
	memcpy(c, r, sizeof r);
}
static void poly_tex(char *buf, size_t n, const double *c)
{
	static const char *const x[DEG] = { "x^4", "x^3", "x^2", "x", "" };
	double                   down[DEG];
	for (int i = 0; i < DEG; i++) down[i] = c[DEG - 1 - i];
	lab_sum(buf, n, down, x, DEG);
}

static void disc(LabView *v, double x, double y, int r) { canvas_disc(v->ui->c, plot_x(&v->plot, x), plot_y(&v->plot, y), (float) dp(v->ui, r), GRAY_BLACK); }
static void dashes(LabView *v, double x0, double y0, double x1, double y1)
{
	canvas_dashed_line(v->ui->c, plot_x(&v->plot, x0), plot_y(&v->plot, y0), plot_x(&v->plot, x1), plot_y(&v->plot, y1), (float) dp(v->ui, 3), (float) dp(v->ui, 10), GRAY_DARK);
}

/* A piece of the tangent at x, as long on screen whatever its slope */
static void touch(LabView *v, const double *c, double x, int half, int width, uint8_t shade)
{
	const Plot *p  = &v->plot;
	float       X  = plot_x(p, x), Y = plot_y(p, poly(c, x)), dx = plot_x(p, x + 1) - X, dy = plot_y(p, poly(c, x) + slope_at(c, x)) - Y;
	float       k  = (float) dp(v->ui, half) / hypotf(dx, dy);
	canvas_line(v->ui->c, X - k * dx, Y - k * dy, X + k * dx, Y + k * dy, (float) dp(v->ui, width), shade);
}

/* ---- secant ----------------------------------------------------------------------- */

enum { SE_A = DEG }; /* t[] */

static int se_nparams(const Lab *l) { return l->play ? 1 : 0; }
static int se_cells(const Lab *l) { return l->play ? 0 : 3; }

static void se_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	memset(t, 0, sizeof l->t);
	if (l->play) {
		t[2] = 0.5, t[0] = -1.5, t[SE_A] = 1;
		l->p[0] = 2;
		return;
	}
	bool cubic = l->level == 2 && lab_rand(rng, 0, 1);
	t[SE_A]    = lab_rand_nz(rng, -3, 3);
	t[1]       = lab_rand(rng, -4, 4);
	if (cubic) t[3] = 1;
	else t[2] = lab_rand(rng, 0, 3) ? lab_rand(rng, 1, 3) : -1;
}

static void se_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	double        a = t[SE_A], m = slope_at(t, a);
	if (l->level == 1) p[0] = poly(t, a + 1) - poly(t, a), p[1] = (poly(t, a + 0.1) - poly(t, a)) / 0.1;
	else p[0] = m, p[1] = t[2] + 3 * t[3] * a;
	p[2] = m;
}

static double se_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void se_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	double        a = t[SE_A];
	char          tex[200], f[80];
	if (l->play) {
		double h = l->p[0], b = a + h, m = h ? (poly(t, b) - poly(t, a)) / h : slope_at(t, a), chord[DEG] = { poly(t, a) - m * a, m };
		lab_plot_square(v, 84);
		plot_axes(ui, &v->plot, "x", "y");
		plot_curve(ui, &v->plot, poly, t, dp(ui, 6), 0, GRAY_BLACK);
		plot_curve(ui, &v->plot, poly, chord, dp(ui, h ? 4 : 8), 0, GRAY_MID);
		if (h) {
			dashes(v, a, poly(t, a), b, poly(t, a));
			dashes(v, b, poly(t, a), b, poly(t, b));
		}
		disc(v, a, poly(t, a), 14);
		lab_text(v, a, poly(t, a), 10, 50, FONT_SERIF_ITALIC, "A");
		lab_handle(v, 0, b, poly(t, b));
		lab_text(v, b, poly(t, b), -40, -40, FONT_SERIF_ITALIC, "B");
		if (h) snprintf(tex, sizeof tex, "$\\frac{f(1 + h) - f(1)}{h} = %.4g$", m);
		else snprintf(tex, sizeof tex, "$f'(1) = %.4g$", m);
		lab_math(v, tex);
		return;
	}
	double right[LAB_P];
	se_solve(l, right);
	lab_plot_page(v);
	poly_tex(f, sizeof f, t);
	snprintf(tex, sizeof tex, "$f(x) = %s$", f);
	lab_label(v, 540, 60, tex);
	if (l->level == 1) {
		for (int k = 0; k < 2; k++) {
			double h = k ? 0.1 : 1;
			snprintf(tex, sizeof tex, "$\\frac{f(%g) - f(%g)}{%g} =$", a + h, a, h);
			lab_label(v, 430, 180 + 130 * k, tex);
			lab_cell(v, l, k, lab_box(v, 730, 180 + 130 * k, 200, 92), right[k]);
		}
	} else {
		snprintf(tex, sizeof tex, "$\\frac{f(%g + h) - f(%g)}{h} =$", a, a);
		lab_label(v, 220, 230, tex);
		lab_cell(v, l, 0, lab_box(v, 520, 230, 180, 92), right[0]);
		lab_label(v, 640, 230, "$+$");
		lab_cell(v, l, 1, lab_box(v, 760, 230, 180, 92), right[1]);
		lab_label(v, t[3] ? 930 : 880, 230, t[3] ? "$h + h^2$" : "$h$");
	}
	snprintf(tex, sizeof tex, "$f'(%g) =$", a);
	lab_label(v, l->level == 1 ? 460 : 330, 440, tex);
	lab_cell(v, l, 2, lab_box(v, l->level == 1 ? 730 : 520, 440, l->level == 1 ? 200 : 180, 92), right[2]);
}

static void se_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap(x - l->t[SE_A], &l->def->params[0]); }

const LabDef LAB_SECANT = {
	.id = "secant", .levels = 2, .height = 580, .params = { { "h", -4, 2, 0.1 } }, .nparams = se_nparams, .cells = se_cells,
	.make = se_make, .solve = se_solve, .error = se_error, .draw = se_draw, .drag = se_drag,
};

/* ---- tangent ---------------------------------------------------------------------------- */

enum { TA_A = DEG }; /* t[] */
#define REACH 2.2 /* from A to the handle, in units */

static int ta_nparams(const Lab *l) { return 1; }

static void ta_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, m, y, a;
	do {
		memset(t, 0, sizeof l->t);
		double h = lab_rand(rng, -2, 2), s = lab_rand(rng, 0, 1) ? 1 : -1;
		a = lab_rand(rng, -4, 4);
		if (l->level == 1) t[2] = s * (lab_rand(rng, 0, 1) ? 0.5 : 0.25);
		else {
			double r = lab_rand(rng, 2, 3);
			t[3] = s / 12, t[1] = -s * r * r / 4;
		}
		slide(t, h);
		t[0] += 0.5 * lab_rand(rng, -4, 4);
		m = slope_at(t, a), y = poly(t, a);
	} while (fabs(m) > 3 || fabs(y) > 2 || (l->level == 1 && !m));
	t[TA_A] = a;
	l->p[0] = m > 0 ? -1 : 1;
}

static void   ta_solve(const Lab *l, double *p) { p[0] = slope_at(l->t, l->t[TA_A]); }
static double ta_error(const Lab *l) { return l->play ? 2 : fabs(l->p[0] - slope_at(l->t, l->t[TA_A])) / 0.26; }

static void ta_draw(const Lab *l, LabView *v)
{
	UI           *ui = v->ui;
	const double *t  = l->t;
	double        a = t[TA_A], y = poly(t, a), good = slope_at(t, a), m = l->p[0];
	lab_plot_square(v, 84);
	plot_axes(ui, &v->plot, "x", "y");
	plot_curve(ui, &v->plot, poly, t, dp(ui, 6), 0, GRAY_BLACK);
	double line[DEG] = { y - m * a, m }, answer[DEG] = { y - good * a, good };
	plot_curve(ui, &v->plot, poly, line, dp(ui, v->reveal ? 3 : 5), v->reveal ? dp(ui, 14) : 0, GRAY_MID);
	if (v->reveal) plot_curve(ui, &v->plot, poly, answer, dp(ui, 6), 0, GRAY_DARK);
	disc(v, a, y, 14);
	lab_text(v, a, y, good * a > 0 ? -40 : 40, 44, FONT_SERIF_ITALIC, "A");
	double n = hypot(1, m);
	if (!v->reveal) lab_handle(v, 0, a + REACH / n, y + REACH * m / n);
}

static void ta_drag(Lab *l, int spot, double x, double y)
{
	double dx = x - l->t[TA_A], dy = y - poly(l->t, l->t[TA_A]);
	if (dx < 0.05) dx = 0.05; /* the handle stays on the right of A */
	l->p[0] = lab_snap(dy / dx, &l->def->params[0]);
}

const LabDef LAB_TANGENT = {
	.id = "tangent", .levels = 2, .height = 600, .params = { { "m", -4, 4, 0.25 } }, .nparams = ta_nparams,
	.make = ta_make, .solve = ta_solve, .error = ta_error, .draw = ta_draw, .drag = ta_drag,
};

/* ---- slope-curve -------------------------------------------------------------------------- */

/* t[]: f, the part of it that is drawn, and which of the four pictures is which */
enum { SC_LO = DEG, SC_HI, SC_ORDER, SC_Z = SC_ORDER + 4, SC_NZ = SC_Z + 3 };
enum { SC_RIGHT, SC_UPSIDE_DOWN, SC_ASIDE, SC_ITSELF };

static void range_of(const double *c, double lo, double hi, double *min, double *max)
{
	*min = *max = poly(c, lo);
	for (int i = 1; i <= 60; i++) {
		double y = poly(c, lo + (hi - lo) * i / 60);
		*min = MB_MIN(*min, y), *max = MB_MAX(*max, y);
	}
}

static void candidate(const Lab *l, int which, double *c)
{
	const double *t = l->t;
	double        lo, hi;
	if (which == SC_ITSELF) {
		memcpy(c, t, DEG * sizeof *c);
		range_of(c, t[SC_LO], t[SC_HI], &lo, &hi);
		c[0] -= (lo + hi) / 2;
		return;
	}
	derive(t, c);
	if (which == SC_ASIDE) slide(c, 1.4);
	for (int i = 0; which == SC_UPSIDE_DOWN && i < DEG; i++) c[i] = -c[i];
}

static int sc_nparams(const Lab *l) { return l->play ? 1 : 0; }

static void sc_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, d[DEG], z[3], s = lab_rand(rng, 0, 1) ? 1 : -1;
	memset(t, 0, sizeof l->t);
	if (l->play) {
		t[1] = 1.5, t[3] = -1.0 / 18, t[SC_LO] = -6, t[SC_HI] = 6;
		l->p[0] = -5;
		return;
	}
	int n = l->level == 1 ? lab_rand(rng, 1, 2) : 3;
	z[0]  = lab_rand(rng, -3, 0);
	for (int i = 1; i < n; i++) z[i] = z[i - 1] + 2;
	if (n == 3 && lab_rand(rng, 0, 1)) { /* touches zero without crossing it */
		int twice = lab_rand(rng, 0, 1);
		z[0] = lab_rand(rng, -2, 0), z[2] = z[0] + 2.5;
		z[1] = twice ? z[2] : z[0];
	}
	from_zeros(d, s, z, n);
	integrate(d, t);
	t[SC_LO] = z[0] - (n == 1 ? 3 : 1.1), t[SC_HI] = z[n - 1] + (n == 1 ? 3 : 1.1);
	t[SC_NZ] = n;
	memcpy(t + SC_Z, z, (size_t) n * sizeof *z);
	for (int i = 0; i < 4; i++) t[SC_ORDER + i] = i;
	for (int i = 3; i > 0; i--) {
		int    j = lab_rand(rng, 0, i);
		double x = t[SC_ORDER + i];
		t[SC_ORDER + i] = t[SC_ORDER + j], t[SC_ORDER + j] = x;
	}
	l->p[0] = -1;
}

static void sc_solve(const Lab *l, double *p)
{
	for (int i = 0; i < 4; i++)
		if (l->t[SC_ORDER + i] == SC_RIGHT) p[0] = i;
}
static double sc_error(const Lab *l)
{
	double p = -1;
	if (!l->play) sc_solve(l, &p);
	return !l->play && l->p[0] == p ? 0 : 9;
}

/* The two axes and the whole numbers, nothing written */
static void bare_axes(LabView *v, bool x_axis)
{
	Canvas     *c = v->ui->c;
	const Plot *p = &v->plot;
	for (int k = -12; k <= 12; k++)
		if (k > p->xmin && k < p->xmax) canvas_vline(c, (int) plot_x(p, k), p->box.y, p->box.y + p->box.h, dp(v->ui, k ? 1 : 3), k ? GRAY_LIGHT : GRAY_MID);
	if (x_axis) canvas_hline(c, p->box.x, p->box.x + p->box.w, (int) plot_y(p, 0), dp(v->ui, 3), GRAY_DARK);
}

/* A picture and, under it, its whole numbers */
static void picture(LabView *v, Rect r) { v->plot.box = rect_make(r.x, r.y, r.w, r.h - dp(v->ui, 34)); }

static void numbers_under(LabView *v)
{
	UI         *ui = v->ui;
	const Plot *p  = &v->plot;
	for (int k = (int) ceil(p->xmin); k <= p->xmax; k++) {
		char num[32];
		plot_number(num, sizeof num, k);
		int w = text_width(FONT_SANS, dp(ui, 26), num), x = (int) plot_x(p, k) - w / 2;
		x = MB_MAX(p->box.x + dp(ui, 4), MB_MIN(x, p->box.x + p->box.w - w - dp(ui, 4)));
		draw_text(ui->c, FONT_SANS, dp(ui, 26), (float) x, p->box.y + p->box.h + dp(ui, 27), num, GRAY_DARK);
	}
}

static void sc_draw(const Lab *l, LabView *v)
{
	UI           *ui = v->ui;
	const double *t  = l->t;
	Rect          whole = v->plot.box, clip = ui->c->clip;
	double        lo, hi, d[DEG];
	char          tex[60];
	if (l->play) {
		double x = l->p[0], m = slope_at(t, x);
		derive(t, d);
		v->plot.box.h = whole.h / 2 - dp(ui, 6);
		lab_plot(v, -6.2, 6.2, -4, 4);
		canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
		bare_axes(v, true);
		plot_curve(ui, &v->plot, poly, t, dp(ui, 6), 0, GRAY_BLACK);
		touch(v, t, x, 150, 6, GRAY_MID);
		lab_text(v, 5.6, 3, 0, 0, FONT_SERIF_ITALIC, "f");
		canvas_set_clip(ui->c, clip);
		lab_handle(v, 0, x, poly(t, x));
		float X = plot_x(&v->plot, x);
		v->plot.box.y = whole.y + whole.h / 2 + dp(ui, 6);
		lab_plot(v, -6.2, 6.2, -5, 3);
		canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
		bare_axes(v, true);
		for (int i = 0; i < 200; i++) { /* the slopes met so far */
			double a = -6 + (x + 6) * i / 200, b = -6 + (x + 6) * (i + 1) / 200;
			canvas_line(ui->c, plot_x(&v->plot, a), plot_y(&v->plot, poly(d, a)), plot_x(&v->plot, b), plot_y(&v->plot, poly(d, b)), (float) dp(ui, 6), GRAY_BLACK);
		}
		canvas_line(ui->c, X, plot_y(&v->plot, 0), X, plot_y(&v->plot, m), (float) dp(ui, 9), GRAY_MID);
		disc(v, x, m, 14);
		snprintf(tex, sizeof tex, "$f'(%g) = %.2g$", x, fabs(m) < 0.005 ? 0 : m);
		lab_math(v, tex);
		canvas_set_clip(ui->c, clip);
		return;
	}
	/* f on the left, the four pictures beside it, all of one width so that the places can be compared */
	bool over = v->locked || v->reveal;
	int  level_dots = dp(ui, 48); /* in the corner */
	whole.y += level_dots, whole.h -= level_dots;
	int  gap = dp(ui, 20), w = (whole.w - 2 * gap) / 3, h = (whole.h - gap) / 2;
	picture(v, rect_make(whole.x, whole.y + (whole.h - h) / 2, w, h));
	range_of(t, t[SC_LO], t[SC_HI], &lo, &hi);
	lab_plot(v, t[SC_LO], t[SC_HI], lo - 0.12 * (hi - lo), hi + 0.12 * (hi - lo));
	canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
	bare_axes(v, false);
	for (int i = 0; over && i < (int) t[SC_NZ]; i++) dashes(v, t[SC_Z + i], v->plot.ymin, t[SC_Z + i], v->plot.ymax);
	plot_curve(ui, &v->plot, poly, t, dp(ui, 8), 0, GRAY_BLACK);
	canvas_set_clip(ui->c, clip);
	numbers_under(v);
	v->plot.box.y -= dp(ui, 84);
	lab_math(v, "$f$");
	for (int i = 0; i < 4; i++) {
		int  which = (int) t[SC_ORDER + i];
		Rect box   = rect_make(whole.x + (1 + i % 2) * (w + gap), whole.y + i / 2 * (h + gap), w, h);
		bool mine = l->p[0] == i, good = over && which == SC_RIGHT;
		canvas_round_rect(ui->c, rect_inset(box, -dp(ui, 5)), dp(ui, 10), GRAY_WHITE, dp(ui, good || (mine && !v->reveal) ? 8 : 2), good || (mine && !v->reveal) ? GRAY_BLACK : GRAY_MID);
		picture(v, rect_inset(box, dp(ui, 4)));
		candidate(l, which, d);
		if (which == SC_ITSELF) range_of(d, t[SC_LO], t[SC_HI], &lo, &hi);
		else { /* one scale for f' and its imitations */
			double real[DEG];
			derive(t, real);
			range_of(real, t[SC_LO], t[SC_HI], &lo, &hi);
		}
		hi = 1.15 * MB_MAX(fabs(lo), fabs(hi));
		lab_plot(v, t[SC_LO], t[SC_HI], -hi, hi);
		canvas_set_clip(ui->c, rect_intersect(v->plot.box, clip));
		bare_axes(v, true);
		for (int k = 0; good && k < (int) t[SC_NZ]; k++) dashes(v, t[SC_Z + k], -hi, t[SC_Z + k], hi);
		plot_curve(ui, &v->plot, poly, d, dp(ui, 8), 0, over && !good ? GRAY_MID : GRAY_BLACK);
		if (mine && v->reveal) canvas_line(ui->c, (float) box.x, (float) (box.y + box.h), (float) (box.x + box.w), (float) box.y, (float) dp(ui, 4), GRAY_BLACK);
		canvas_set_clip(ui->c, clip);
		numbers_under(v);
		lab_spot(v, i, box, false);
	}
}

static void sc_tap(Lab *l, int spot) { l->p[0] = spot; }
static void sc_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap(x, &l->def->params[0]); }

const LabDef LAB_SLOPE_CURVE = {
	.id = "slope-curve", .levels = 2, .height = 768, .params = { { "x", -6, 6, 0.5 } }, .nparams = sc_nparams,
	.make = sc_make, .solve = sc_solve, .error = sc_error, .draw = sc_draw, .drag = sc_drag, .tap = sc_tap,
};

/* ---- minimum -------------------------------------------------------------------------------- */

enum { MI_X = DEG, MI_OTHER }; /* t[]: f, where it is lowest, and on level 3 the other flat place */

static int mi_nparams(const Lab *l) { return l->play || l->level == 1 ? 1 : 0; }
static int mi_cells(const Lab *l) { return l->play || l->level == 1 ? 0 : l->level == 2 ? 4 : 6; }

static void mi_make(Lab *l, uint32_t *rng)
{
	double *t = l->t, d[DEG], z[3], lo, hi;
	memset(t, 0, sizeof l->t);
	if (l->play) { /* two hollows, the right one is deeper */
		z[0] = -4, z[1] = -1, z[2] = 4;
		from_zeros(d, 0.04, z, 3);
		integrate(d, t);
		t[0] = 1.5;
		l->p[0] = -5;
		return;
	}
	if (l->level == 1) {
		int n = lab_rand(rng, 2, 3), low = 1; /* + - +, or the reverse: only one is a hollow */
		z[0]  = lab_rand(rng, -5, -1);
		for (int i = 1; i < n; i++) z[i] = z[i - 1] + lab_rand(rng, 2, n == 2 ? 5 : 3);
		double s = -1;
		if (n == 2) low = lab_rand(rng, 0, 1), s = low ? 1 : -1;
		from_zeros(d, s, z, n);
		range_of(d, z[0], z[n - 1], &lo, &hi);
		for (int i = 0; i < DEG; i++) d[i] *= 2.2 / MB_MAX(fabs(lo), fabs(hi));
		integrate(d, t);
		t[MI_X] = z[low];
		l->p[0] = z[low] > 0 ? -5.5 : 5.5;
		return;
	}
	if (l->level == 2) {
		double a = lab_rand(rng, 1, 3), x = 0.5 * lab_rand_nz(rng, -8, 8);
		t[2] = a, t[1] = -2 * a * x, t[0] = lab_rand(rng, -9, 9);
		t[MI_X] = x;
		return;
	}
	double r, q;
	do r = lab_rand(rng, -4, 2), q = r + 2 * lab_rand(rng, 1, 2);
	while (q > 4);
	t[3] = 1, t[2] = -1.5 * (r + q), t[1] = 3 * r * q, t[0] = lab_rand(rng, -5, 5);
	t[MI_X] = q, t[MI_OTHER] = r;
}

static void mi_solve(const Lab *l, double *p)
{
	const double *t = l->t;
	if (l->level == 1) p[0] = t[MI_X];
	else if (l->level == 2) p[0] = 2 * t[2], p[1] = t[1], p[2] = t[MI_X], p[3] = poly(t, t[MI_X]);
	else p[0] = 3 * t[3], p[1] = 2 * t[2], p[2] = t[1], p[3] = t[MI_OTHER], p[4] = t[MI_X], p[5] = poly(t, t[MI_X]);
}

static double mi_error(const Lab *l)
{
	if (l->play) return 2;
	if (l->level > 1) return lab_cells_error(l);
	double e = fabs(l->p[0] - l->t[MI_X]);
	return e < 1e-6 ? 0 : 1 + e;
}

static void mi_draw(const Lab *l, LabView *v)
{
	UI           *ui = v->ui;
	const double *t  = l->t;
	char          tex[160], f[90];
	if (l->play) {
		double x = l->p[0], m = slope_at(t, x);
		lab_plot_square(v, 73);
		plot_axes(ui, &v->plot, "x", "y");
		plot_curve(ui, &v->plot, poly, t, dp(ui, 6), 0, GRAY_BLACK);
		touch(v, t, x, 170, 6, GRAY_MID);
		lab_handle(v, 0, x, poly(t, x));
		snprintf(tex, sizeof tex, "$f(%g) = %.2f \\qquad f'(%g) = %.2f$", x, poly(t, x), x, fabs(m) < 0.005 ? 0 : m);
		lab_math(v, tex);
		return;
	}
	if (l->level == 1) {
		double d[DEG], x = v->reveal ? t[MI_X] : l->p[0];
		derive(t, d);
		lab_plot(v, -6.5, 6.5, -3.4, 3.4);
		plot_axes(ui, &v->plot, "x", NULL);
		plot_curve(ui, &v->plot, poly, d, dp(ui, 6), 0, GRAY_BLACK);
		if (v->locked || v->reveal) { /* f itself, its lowest point just under the axis */
			double c[DEG], lo, hi;
			memcpy(c, t, sizeof c);
			range_of(c, t[MI_X] - 2.5, t[MI_X] + 2.5, &lo, &hi);
			double k = 2.4 / MB_MAX(0.1, hi - lo), base = poly(c, t[MI_X]);
			c[0] -= base;
			for (int i = 0; i < DEG; i++) c[i] *= k;
			c[0] -= 1.5;
			plot_curve(ui, &v->plot, poly, c, dp(ui, 5), dp(ui, 16), GRAY_DARK);
			dashes(v, t[MI_X], 0, t[MI_X], -1.5);
			lab_text(v, t[MI_X], -1.5, 0, 44, FONT_SERIF_ITALIC, "f");
		}
		lab_handle(v, 0, x, 0);
		lab_math(v, "$f'$");
		return;
	}
	double right[LAB_P];
	mi_solve(l, right);
	lab_plot_page(v);
	poly_tex(f, sizeof f, t);
	snprintf(tex, sizeof tex, "$f(x) = %s$", f);
	lab_label(v, 540, 60, tex);
	lab_label(v, 190, 190, "$f'(x) =$");
	if (l->level == 2) {
		lab_cell(v, l, 0, lab_box(v, 390, 190, 180, 92), right[0]);
		lab_label(v, 525, 190, "$x \\;+$");
		lab_cell(v, l, 1, lab_box(v, 670, 190, 180, 92), right[1]);
		lab_label(v, 280, 330, "$f'(x) = 0 \\quad x =$");
		lab_cell(v, l, 2, lab_box(v, 540, 330, 180, 92), right[2]);
		lab_label(v, 350, 460, "$\\min f =$");
		lab_cell(v, l, 3, lab_box(v, 540, 460, 180, 92), right[3]);
		return;
	}
	lab_cell(v, l, 0, lab_box(v, 370, 190, 150, 92), right[0]);
	lab_label(v, 505, 190, "$x^2 +$");
	lab_cell(v, l, 1, lab_box(v, 640, 190, 150, 92), right[1]);
	lab_label(v, 765, 190, "$x \\;+$");
	lab_cell(v, l, 2, lab_box(v, 900, 190, 150, 92), right[2]);
	lab_label(v, 260, 340, "$f'(x) = 0 \\quad x_1 =$");
	lab_cell(v, l, 3, lab_box(v, 520, 340, 150, 92), right[3]);
	lab_label(v, 690, 340, "$< \\quad x_2 =$");
	lab_cell(v, l, 4, lab_box(v, 860, 340, 150, 92), right[4]);
	lab_label(v, 400, 480, "$f(x_2) =$");
	lab_cell(v, l, 5, lab_box(v, 590, 480, 180, 92), right[5]);
}

static void mi_drag(Lab *l, int spot, double x, double y) { l->p[0] = lab_snap(x, &l->def->params[0]); }

const LabDef LAB_MINIMUM = {
	.id = "minimum", .levels = 3, .height = 580, .params = { { "x", -6, 6, 0.5 } }, .nparams = mi_nparams, .cells = mi_cells,
	.make = mi_make, .solve = mi_solve, .error = mi_error, .draw = mi_draw, .drag = mi_drag,
};
