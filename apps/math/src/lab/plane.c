/* plane.c - see plane.h */
#include "plane.h"

#include <math.h>
#include <stdio.h>

void plane_tex(char *buf, size_t n, const double *m, const double *vec)
{
	int k = snprintf(buf, n, "\\mat{%g & %g \\\\ %g & %g}", m[0], m[1], m[2], m[3]);
	if (vec) snprintf(buf + k, n - (size_t) k, "\\,\\mat{%g \\\\ %g}", vec[0], vec[1]);
}

void plane_matrix(LabView *v, const double *m, const double *vec)
{
	char in[140], tex[150];
	plane_tex(in, sizeof in, m, vec);
	snprintf(tex, sizeof tex, "$%s$", in);
	lab_math(v, tex);
}

/* A line through the images of (x0, y0) and (x1, y1) */
static void image_line(LabView *v, const double *m, const double *o, double x0, double y0, double x1, double y1, int w, bool dashed, uint8_t shade)
{
	const Plot *p = &v->plot;
	double      A[2], B[2], ox = o ? o[0] : 0, oy = o ? o[1] : 0;
	plane_apply(m, x0, y0, A);
	plane_apply(m, x1, y1, B);
	float X0 = plot_x(p, A[0] + ox), Y0 = plot_y(p, A[1] + oy), X1 = plot_x(p, B[0] + ox), Y1 = plot_y(p, B[1] + oy);
	if (dashed) canvas_dashed_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, w), (float) dp(v->ui, 12), shade);
	else canvas_line(v->ui->c, X0, Y0, X1, Y1, (float) dp(v->ui, w), shade);
}

void plane_grid(LabView *v)
{
	const Plot *p = &v->plot;
	Canvas     *c = v->ui->c;
	for (int k = -12; k <= 12; k++) {
		if (k > p->xmin && k < p->xmax) canvas_vline(c, (int) plot_x(p, k), p->box.y, p->box.y + p->box.h, dp(v->ui, k ? 1 : 3), k ? GRAY_LIGHT : GRAY_DARK);
		if (k > p->ymin && k < p->ymax) canvas_hline(c, p->box.x, p->box.x + p->box.w, (int) plot_y(p, k), dp(v->ui, k ? 1 : 3), k ? GRAY_LIGHT : GRAY_DARK);
	}
}

void plane_moved(LabView *v, const double *m, const double *o, uint8_t shade)
{
	/* the lines that cross the view: its corner, seen from the moved grid */
	double det = fabs(plane_det(m)), hx = v->plot.xmax + (o ? fabs(o[0]) : 0), hy = v->plot.ymax + (o ? fabs(o[1]) : 0);
	int    nu = 8, nv = 8;
	if (det > 0) {
		nu = (int) MB_MIN(40, (fabs(m[3]) * hx + fabs(m[1]) * hy) / det) + 1;
		nv = (int) MB_MIN(40, (fabs(m[2]) * hx + fabs(m[0]) * hy) / det) + 1;
	}
	for (int k = -nu; k <= nu; k++) image_line(v, m, o, k, -nv, k, nv, 2, false, shade);
	for (int k = -nv; k <= nv; k++) image_line(v, m, o, -nu, k, nu, k, 2, false, shade);
}

/* The F tells a turn from a flip. */
void plane_letter(LabView *v, const double *m, const double *o, bool dashed, uint8_t shade)
{
	static const double sq[][4] = { { 0, 0, 1, 0 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 0, 0 } };
	static const double f[][4]  = { { .3, .15, .3, .85 }, { .3, .85, .75, .85 }, { .3, .52, .62, .52 } };
	for (int i = 0; i < 4; i++) image_line(v, m, o, sq[i][0], sq[i][1], sq[i][2], sq[i][3], 4, dashed, shade);
	for (int i = 0; i < 3; i++) image_line(v, m, o, f[i][0], f[i][1], f[i][2], f[i][3], dashed ? 4 : 9, false, shade);
}

void plane_name(LabView *v, double x, double y, const char *name) { lab_text(v, x, y, x < 0 ? -44 : 44, y < 0 ? 30 : -30, FONT_SERIF_ITALIC, name); }

void plane_part(LabView *v, Rect whole, int k, int n, double top, double unit)
{
	int gap = dp(v->ui, 16), w = (whole.w - gap * (n - 1)) / n, h = (int) (whole.h * top);
	v->plot.box = rect_make(whole.x + k * (w + gap), whole.y + h, w, whole.h - h);
	lab_plot_square(v, unit);
}
