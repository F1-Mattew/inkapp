/* plot.c - see plot.h */
#include "plot.h"

#include <math.h>
#include <stdio.h>

static double nice_step(double range)
{
	double raw = range / 6.0;
	double mag = pow(10, floor(log10(raw)));
	double r   = raw / mag;
	return (r < 1.5 ? 1 : r < 3.5 ? 2 : r < 7.5 ? 5 : 10) * mag;
}

void plot_number(char *buf, size_t n, double v)
{
	if (fabs(v) < 1e-9) v = 0;
	if (fabs(v - round(v)) < 1e-9) snprintf(buf, n, "%.0f", v);
	else snprintf(buf, n, "%g", v);
	/* use a proper minus sign */
	if (buf[0] == '-') {
		char tmp[64];
		snprintf(tmp, sizeof tmp, "\xE2\x88\x92%s", buf + 1);
		snprintf(buf, n, "%s", tmp);
	}
}

void plot_axes(UI *ui, const Plot *p, const char *xlabel, const char *ylabel)
{
	Canvas *c   = ui->c;
	int     lpx = dp(ui, FS_SMALL);
	/* grid ticks and labels */
	double xs = nice_step(p->xmax - p->xmin), ys = nice_step(p->ymax - p->ymin);
	double ax_y = (p->ymin <= 0 && p->ymax >= 0) ? 0 : p->ymin; /* where the x axis sits */
	double ax_x = (p->xmin <= 0 && p->xmax >= 0) ? 0 : p->xmin;
	char   buf[64];
	for (double t = ceil(p->xmin / xs) * xs; t <= p->xmax + 1e-9; t += xs) {
		float X = plot_x(p, t);
		canvas_vline(c, (int) X, p->box.y, p->box.y + p->box.h, 1, GRAY_FAINT);
		canvas_vline(c, (int) X, (int) plot_y(p, ax_y) - dp(ui, 6), (int) plot_y(p, ax_y) + dp(ui, 6), dp(ui, 2), GRAY_DARK);
		plot_number(buf, sizeof buf, t);
		if (fabs(t - ax_x) > 1e-9 || ax_x != 0) {
			float tw = text_width(FONT_SANS, lpx, buf);
			draw_text(c, FONT_SANS, lpx, X - tw / 2, (int) plot_y(p, ax_y) + lpx + dp(ui, 8), buf, GRAY_DARK);
		}
	}
	for (double t = ceil(p->ymin / ys) * ys; t <= p->ymax + 1e-9; t += ys) {
		float Y = plot_y(p, t);
		canvas_hline(c, p->box.x, p->box.x + p->box.w, (int) Y, 1, GRAY_FAINT);
		canvas_hline(c, (int) plot_x(p, ax_x) - dp(ui, 6), (int) plot_x(p, ax_x) + dp(ui, 6), (int) Y, dp(ui, 2), GRAY_DARK);
		plot_number(buf, sizeof buf, t);
		if (fabs(t - ax_y) > 1e-9 || ax_y != 0) {
			float tw = text_width(FONT_SANS, lpx, buf);
			draw_text(c, FONT_SANS, lpx, plot_x(p, ax_x) - tw - dp(ui, 12), (int) Y + lpx * 35 / 100, buf, GRAY_DARK);
		}
	}
	/* axes with arrows */
	int   at = dp(ui, 3);
	float X0 = (float) p->box.x, X1 = (float) (p->box.x + p->box.w), Ya = plot_y(p, ax_y);
	float Y0 = (float) (p->box.y + p->box.h), Y1 = (float) p->box.y, Xa = plot_x(p, ax_x);
	canvas_line(c, X0, Ya, X1 + dp(ui, 10), Ya, at, GRAY_BLACK);
	canvas_line(c, X1 + dp(ui, 10), Ya, X1 - dp(ui, 6), Ya - dp(ui, 10), at, GRAY_BLACK);
	canvas_line(c, X1 + dp(ui, 10), Ya, X1 - dp(ui, 6), Ya + dp(ui, 10), at, GRAY_BLACK);
	canvas_line(c, Xa, Y0, Xa, Y1 - dp(ui, 10), at, GRAY_BLACK);
	canvas_line(c, Xa, Y1 - dp(ui, 10), Xa - dp(ui, 10), Y1 + dp(ui, 6), at, GRAY_BLACK);
	canvas_line(c, Xa, Y1 - dp(ui, 10), Xa + dp(ui, 10), Y1 + dp(ui, 6), at, GRAY_BLACK);
	if (xlabel) {
		float tw = text_width(FONT_SERIF_ITALIC, lpx, xlabel);
		draw_text(c, FONT_SERIF_ITALIC, lpx, X1 - tw, (int) Ya - dp(ui, 16), xlabel, GRAY_BLACK);
	}
	if (ylabel) draw_text(c, FONT_SERIF_ITALIC, lpx, Xa + dp(ui, 16), (int) Y1 + lpx, ylabel, GRAY_BLACK);
}

/* the x closest to the edge of the domain between a, where f has a value, and b, where it has none */
static double domain_edge(double (*f)(const void *arg, double x), const void *arg, double a, double b)
{
	for (int k = 0; k < 16; k++) {
		double m = (a + b) / 2;
		if (isfinite(f(arg, m))) a = m;
		else b = m;
	}
	return a;
}

void plot_curve(UI *ui, const Plot *p, double (*f)(const void *arg, double x), const void *arg, int width, int dash, uint8_t v)
{
	double yr = p->ymax - p->ymin, lo = p->ymin - 10 * yr, hi = p->ymax + 10 * yr;
	int    n = 400;
	double xq = 0, yq = NAN; /* the point before */
	double len = 0;          /* along the curve, for the dashes */
	for (int k = 0; k <= n; k++) {
		double xv = p->xmin + (p->xmax - p->xmin) * k / n, yv = f(arg, xv);
		double xa = xq, ya = yq, xb = xv, yb = yv;
		/* a curve such as sqrt(1 - x^2) goes on to the very end of its domain */
		if (k && isfinite(yq) && !isfinite(yv)) yb = f(arg, xb = domain_edge(f, arg, xq, xv));
		if (k && !isfinite(yq) && isfinite(yv)) ya = f(arg, xa = domain_edge(f, arg, xv, xq));
		if (k && ya > lo && ya < hi && yb > lo && yb < hi) { /* false for a NaN */
			float Xa = plot_x(p, xa), Ya = plot_y(p, ya), Xb = plot_x(p, xb), Yb = plot_y(p, yb);
			len += MB_MIN(hypotf(Xb - Xa, Yb - Ya), (float) (2 * dash));
			if (!dash || (int) (len / dash) % 2 == 0) canvas_line(ui->c, Xa, Ya, Xb, Yb, (float) width, v);
		}
		xq = xv;
		yq = yv;
	}
}
