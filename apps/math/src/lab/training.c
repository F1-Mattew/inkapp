/*
 * training.c - labs on training a network, and on not learning by heart.
 *
 * train: a real network, trained again at each change (net.h). 1: the fewest
 *   neurons that part the points. Exploring: neurons, learning rate, steps, data.
 * overfit: a polynomial fitted on the black points and judged on the white ones.
 *   1: the degree with the lowest error on the white points; 2: from the black
 *   points alone, the others show once checked. Exploring: degree and lambda.
 */
#include "labs.h"
#include "net.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---- train --------------------------------------------------------------------------- */

enum { TR_KIND, TR_VARIANT, TR_STEPS = 1000 };
static const double TR_RATES[] = { 0.03, 0.1, 0.3, 1, 3, 10 };
static const int    TR_TIMES[] = { 0, 10, 30, 100, 300, 1000, 3000 };
static int  tr_nparams(const Lab *l) { return l->play ? 4 : 1; }
static void tr_show(const Lab *l, int param, char *buf, size_t n)
{
	int i = (int) l->p[param];
	plot_number(buf, n, param == 1 ? TR_RATES[i] : param == 2 ? TR_TIMES[i] : i);
}

static void tr_solve(const Lab *l, double *p) { p[0] = net_need((int) l->t[TR_KIND]); }

static void tr_make(Lab *l, uint32_t *rng)
{
	int kind = lab_rand(rng, 0, 3);
	l->t[TR_KIND]    = kind;
	l->t[TR_VARIANT] = lab_rand(rng, 0, NET_VARIANTS - 1);
	l->p[0]          = lab_rand(rng, 1, 8);
	if (l->play) l->p[0] = 1, l->p[1] = 3, l->p[2] = 3, l->p[3] = 2;
}

static double tr_error(const Lab *l) { return l->play || l->p[0] != net_need((int) l->t[TR_KIND]) ? 2 : 0; }

static TinyNet shown_net; /* for the outline, whose heights are asked one by one */
static double  tr_height(const Lab *l, double x, double y) { return net_out(&shown_net, x, y); }

static void point(LabView *v, double x, double y, int r, bool full)
{
	float X = plot_x(&v->plot, x), Y = plot_y(&v->plot, y);
	canvas_disc(v->ui->c, X, Y, (float) dp(v->ui, r + 3), GRAY_WHITE);
	canvas_disc(v->ui->c, X, Y, (float) dp(v->ui, r), GRAY_BLACK);
	if (!full) canvas_disc(v->ui->c, X, Y, (float) dp(v->ui, r - 5), GRAY_WHITE);
}

static void tr_draw(const Lab *l, LabView *v)
{
	enum { NX = 66, NY = 50 };
	UI      *ui = v->ui;
	Canvas  *c  = ui->c;
	NetPoint p[NET_POINTS];
	char     tex[120], num[24];
	int      kind = l->play ? (int) l->p[3] - 1 : (int) l->t[TR_KIND], variant = l->play ? 0 : (int) l->t[TR_VARIANT];
	int      n = v->reveal ? net_need(kind) : (int) l->p[0], steps = l->play ? TR_TIMES[(int) l->p[2]] : TR_STEPS, done = 0;
	double   rate = l->play ? TR_RATES[(int) l->p[1]] : 1;
	Rect     whole = v->plot.box, clip = c->clip;
	int      count = net_points(kind, variant, p);

	/* right: the loss while it trains, with time on a scale 1, 10, 100, 1000 */
	v->plot.box = rect_make(whole.x + whole.w * 66 / 100, whole.y + dp(ui, 150), whole.w * 32 / 100, whole.h - dp(ui, 210));
	lab_plot(v, 0, 3.6, 0, 1);
	for (int k = 0; k <= 3; k++) {
		float X = plot_x(&v->plot, k);
		canvas_vline(c, (int) X, v->plot.box.y, v->plot.box.y + v->plot.box.h, dp(ui, 2), GRAY_LIGHT);
		snprintf(num, sizeof num, "%d", (int) lround(pow(10, k)));
		draw_text(c, FONT_SANS, dp(ui, FS_SMALL), X - text_width(FONT_SANS, dp(ui, FS_SMALL), num) / 2, v->plot.box.y + v->plot.box.h + dp(ui, 40), num, GRAY_DARK);
	}
	canvas_hline(c, v->plot.box.x, v->plot.box.x + v->plot.box.w, v->plot.box.y + v->plot.box.h, dp(ui, 3), GRAY_BLACK);
	canvas_vline(c, v->plot.box.x, v->plot.box.y, v->plot.box.y + v->plot.box.h, dp(ui, 3), GRAY_BLACK);
	canvas_set_clip(c, rect_intersect(v->plot.box, clip));
	net_start(&shown_net, n, kind, variant);
	double loss = net_loss(&shown_net, p, count);
	float  px = plot_x(&v->plot, 0), py = plot_y(&v->plot, MB_MIN(loss, 1.2));
	for (int k = 1; done < steps; k++) {
		int to = MB_CLAMP((int) lround(pow(10, k * 0.1)), done + 1, steps);
		net_train(&shown_net, p, count, rate, to - done);
		done = to;
		loss = net_loss(&shown_net, p, count);
		float X = plot_x(&v->plot, log10(done)), Y = plot_y(&v->plot, MB_MIN(loss, 1.2));
		canvas_line(c, px, py, X, Y, (float) dp(ui, 5), GRAY_BLACK);
		px = X, py = Y;
	}
	canvas_disc(c, px, py, (float) dp(ui, 10), GRAY_BLACK);
	canvas_set_clip(c, clip);
	v->plot.box = rect_make(whole.x + whole.w * 64 / 100, whole.y + dp(ui, 34), whole.w * 34 / 100, dp(ui, 100));
	snprintf(tex, sizeof tex, "$L = %.2f$ $\\quad %d / %d$", loss, count - net_errors(&shown_net, p, count), count);
	lab_math(v, tex);

	/* left: the points, and in grey where the network says "in" */
	v->plot.box = rect_make(whole.x, whole.y, whole.w * 62 / 100, whole.h);
	canvas_set_clip(c, rect_intersect(v->plot.box, clip));
	lab_plot(v, -3.35, 3.35, -2.75, 2.75);
	for (int j = 0; j < NY; j++)
		for (int i = 0; i < NX; i++) {
			int    X0 = v->plot.box.x + v->plot.box.w * i / NX, X1 = v->plot.box.x + v->plot.box.w * (i + 1) / NX;
			int    Y0 = v->plot.box.y + v->plot.box.h * j / NY, Y1 = v->plot.box.y + v->plot.box.h * (j + 1) / NY;
			double z  = net_out(&shown_net, plot_wx(&v->plot, (float) (X0 + X1) / 2), plot_wy(&v->plot, (float) (Y0 + Y1) / 2));
			if (z > 0) canvas_fill_rect(c, rect_make(X0, Y0, X1 - X0, Y1 - Y0), GRAY_LIGHT);
		}
	lab_contours(v, tr_height, l, 0, 1, 1);
	for (int i = 0; i < count; i++) {
		point(v, p[i].x, p[i].y, 14, p[i].in);
		if ((net_out(&shown_net, p[i].x, p[i].y) > 0) == p[i].in) continue;
		int s = dp(ui, 56);
		canvas_stroke_rect(c, rect_make((int) plot_x(&v->plot, p[i].x) - s / 2, (int) plot_y(&v->plot, p[i].y) - s / 2, s, s), dp(ui, 4), GRAY_BLACK);
	}
	canvas_set_clip(c, clip);
}

const LabDef LAB_TRAIN = {
	.id = "train", .levels = 1, .height = 640, .params = { { "n", 1, 8, 1 }, { "\xCE\xB7", 0, 5, 1 }, { "k", 0, 6, 1 }, { "D", 1, 5, 1 } }, .nparams = tr_nparams, .show = tr_show,
	.make = tr_make, .solve = tr_solve, .error = tr_error, .draw = tr_draw,
};

/* ---- overfit --------------------------------------------------------------------------- */

/* t[]: the heights of the black points, then of the white ones, then the best degree */
enum { OV_BLACK = 10, OV_WHITE = 9, OV_BEST = OV_BLACK + OV_WHITE, OV_MAX = 8 };
static const double OV_LAMBDA[] = { 0, 0.01, 0.1, 1, 10 };

static double black_x(int i) { return -4.5 + i; }
static double white_x(int i) { return -4 + i; }

/* Legendre polynomials: with them the equations stay well behaved up to degree 8. */
static void basis(double x, int degree, double *f)
{
	x /= 4.75;
	f[0] = 1, f[1] = x;
	for (int k = 2; k <= degree; k++) f[k] = ((2 * k - 1) * x * f[k - 1] - (k - 1) * f[k - 2]) / k;
}
typedef struct {
	int    degree;
	double c[OV_MAX + 1];
} Poly;

static double poly_at(const void *arg, double x)
{
	const Poly *q = arg;
	double      f[OV_MAX + 2], sum = 0;
	basis(x, q->degree, f);
	for (int k = 0; k <= q->degree; k++) sum += q->c[k] * f[k];
	return sum;
}

/* Least squares on the black points, with lambda times the sum of the squared coefficients. */
static Poly fit(const double *t, int degree, double lambda)
{
	Poly   q = { .degree = degree };
	int    n = degree + 1;
	double a[OV_MAX + 1][OV_MAX + 2] = { 0 }, f[OV_MAX + 2];
	for (int i = 0; i < OV_BLACK; i++) {
		basis(black_x(i), degree, f);
		for (int r = 0; r < n; r++) {
			for (int k = 0; k < n; k++) a[r][k] += f[r] * f[k];
			a[r][n] += f[r] * t[i];
		}
	}
	for (int r = 1; r < n; r++) a[r][r] += lambda;
	for (int k = 0; k < n; k++) /* elimination; no pivot needed, the matrix is positive */
		for (int r = k + 1; r < n; r++) {
			double m = a[r][k] / a[k][k];
			for (int j = k; j <= n; j++) a[r][j] -= m * a[k][j];
		}
	for (int r = n - 1; r >= 0; r--) {
		q.c[r] = a[r][n];
		for (int k = r + 1; k < n; k++) q.c[r] -= a[r][k] * q.c[k];
		q.c[r] /= a[r][r];
	}
	return q;
}

static double fit_error(const double *t, const Poly *q, bool white)
{
	double sum = 0;
	int    n   = white ? OV_WHITE : OV_BLACK;
	for (int i = 0; i < n; i++) {
		double e = poly_at(q, white ? white_x(i) : black_x(i)) - t[white ? OV_BLACK + i : i];
		sum += e * e;
	}
	return sum / n;
}

static int  ov_nparams(const Lab *l) { return l->play ? 2 : 1; }
static void ov_show(const Lab *l, int param, char *buf, size_t n) { plot_number(buf, n, param ? OV_LAMBDA[(int) l->p[1]] : l->p[0]); }

static void   ov_solve(const Lab *l, double *p) { p[0] = l->t[OV_BEST]; }
static double ov_error(const Lab *l) { return l->play || l->p[0] != l->t[OV_BEST] ? 2 : 0; }

static void ov_make(Lab *l, uint32_t *rng)
{
	double *t    = l->t;
	int     best = l->play ? 3 : lab_rand(rng, 1, 4);
	bool    fits;
	do {
		Poly q = { .degree = best };
		for (int k = 0; k <= best; k++) q.c[k] = lab_rand(rng, -10, 10) * (k == best ? 0.16 : 0.1);
		fits = fabs(q.c[best]) > 1;
		for (int i = 0; i < OV_BLACK + OV_WHITE; i++) {
			t[i] = poly_at(&q, i < OV_BLACK ? black_x(i) : white_x(i - OV_BLACK)) + lab_rand(rng, -11, 11) * 0.05;
			fits = fits && fabs(t[i]) < 2.5;
		}
		if (!fits) continue;
		double e[OV_MAX + 1];
		for (int d = 0; d <= OV_MAX; d++) {
			Poly r = fit(t, d, 0);
			e[d]   = fit_error(t, &r, true);
		}
		for (int d = 0; d <= OV_MAX; d++) fits = fits && (d == best || e[d] > 1.25 * e[best]);
		fits = fits && e[OV_MAX] > 4 * e[best];
	} while (!fits);
	t[OV_BEST] = best;
	l->p[0]    = l->play ? 1 : lab_rand(rng, 0, OV_MAX);
	l->p[1]    = 0;
}

static void ov_draw(const Lab *l, LabView *v)
{
	const double *t = l->t;
	UI           *ui = v->ui;
	bool          all = l->play || l->level == 1 || v->locked; /* the white points show */
	Poly          q = fit(t, (int) l->p[0], l->play ? OV_LAMBDA[(int) l->p[1]] : 0), best = fit(t, (int) t[OV_BEST], 0);
	lab_plot_square(v, 100);
	plot_axes(ui, &v->plot, "x", "y");
	if (v->reveal) plot_curve(ui, &v->plot, poly_at, &best, dp(ui, 5), dp(ui, 14), GRAY_BLACK);
	plot_curve(ui, &v->plot, poly_at, &q, dp(ui, 6), 0, v->reveal ? GRAY_MID : GRAY_BLACK);
	for (int i = 0; i < OV_BLACK; i++) point(v, black_x(i), t[i], 15, true);
	for (int i = 0; i < OV_WHITE && all; i++) point(v, white_x(i), t[OV_BLACK + i], 15, false);
	/* the mean squared error on each kind of point */
	int x = v->plot.box.x + dp(ui, 20), y = v->plot.box.y + dp(ui, 14), px = dp(ui, FS_BODY);
	canvas_fill_rect(ui->c, rect_make(x - dp(ui, 6), y - dp(ui, 4), dp(ui, all ? 390 : 200), dp(ui, 60)), GRAY_WHITE);
	for (int k = 0; k < (all ? 2 : 1); k++, x += dp(ui, 195)) {
		char num[24];
		canvas_disc(ui->c, (float) (x + dp(ui, 20)), (float) (y + dp(ui, 26)), (float) dp(ui, 15), GRAY_BLACK);
		if (k) canvas_disc(ui->c, (float) (x + dp(ui, 20)), (float) (y + dp(ui, 26)), (float) dp(ui, 10), GRAY_WHITE);
		snprintf(num, sizeof num, "%.2f", MB_MIN(fit_error(t, &q, k == 1), 99));
		draw_text(ui->c, FONT_SERIF, px, (float) (x + dp(ui, 48)), y + dp(ui, 26) + px * 35 / 100, num, GRAY_BLACK);
	}
}

const LabDef LAB_OVERFIT = {
	.id = "overfit", .levels = 2, .height = 580, .params = { { "d", 0, 8, 1 }, { "\xCE\xBB", 0, 4, 1 } }, .nparams = ov_nparams, .show = ov_show,
	.make = ov_make, .solve = ov_solve, .error = ov_error, .draw = ov_draw,
};
