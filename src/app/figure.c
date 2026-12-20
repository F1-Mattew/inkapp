/* figure.c - see figure.h */
#include "figure.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	Rect   plot;
	double xmin, xmax, ymin, ymax;
} Map;

static float mx(const Map *m, double x) { return (float) (m->plot.x + (x - m->xmin) / (m->xmax - m->xmin) * m->plot.w); }
static float my(const Map *m, double y) { return (float) (m->plot.y + m->plot.h - (y - m->ymin) / (m->ymax - m->ymin) * m->plot.h); }

static double nice_step(double range)
{
	double raw = range / 6.0;
	double mag = pow(10, floor(log10(raw)));
	double r   = raw / mag;
	return (r < 1.5 ? 1 : r < 3.5 ? 2 : r < 7.5 ? 5 : 10) * mag;
}

static void fmt_num(char *buf, size_t n, double v)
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

int figure_height(const UI *ui, const Figure *f) { return dp(ui, f->height); }

static void label_at(UI *ui, const char *text, float x, float y, bool above)
{
	int   px = dp(ui, FS_SMALL);
	float w  = text_width(FONT_SERIF_ITALIC, px, text);
	int   bl = (int) (above ? y - dp(ui, 14) : y + px + dp(ui, 6));
	/* white halo so labels stay readable over lines */
	canvas_fill_rect(ui->c, rect_make((int) (x - w / 2 - 4), bl - px * 8 / 10, (int) w + 8, px), GRAY_WHITE);
	draw_text(ui->c, FONT_SERIF_ITALIC, px, x - w / 2, bl, text, GRAY_BLACK);
}

int figure_draw(UI *ui, const Figure *f, int x, int y, int w)
{
	Canvas *c   = ui->c;
	int     h   = figure_height(ui, f);
	int     lpx = dp(ui, FS_SMALL);
	int     ml  = dp(ui, 70), mb = dp(ui, 56), mt = dp(ui, 20), mr = dp(ui, 30);
	int     pw  = MB_MIN(w, dp(ui, 1000));
	int     px0 = x + (w - pw) / 2;
	Map     m   = { rect_make(px0 + ml, y + mt, pw - ml - mr, h - mt - mb), f->xmin, f->xmax, f->ymin, f->ymax };
	Rect    old = c->clip;

	/* grid ticks and labels */
	double xs = nice_step(f->xmax - f->xmin), ys = nice_step(f->ymax - f->ymin);
	double ax_y = (f->ymin <= 0 && f->ymax >= 0) ? 0 : f->ymin; /* where the x axis sits */
	double ax_x = (f->xmin <= 0 && f->xmax >= 0) ? 0 : f->xmin;
	char   buf[64];
	for (double t = ceil(f->xmin / xs) * xs; t <= f->xmax + 1e-9; t += xs) {
		float X = mx(&m, t);
		canvas_vline(c, (int) X, m.plot.y, m.plot.y + m.plot.h, 1, GRAY_FAINT);
		canvas_vline(c, (int) X, (int) my(&m, ax_y) - dp(ui, 6), (int) my(&m, ax_y) + dp(ui, 6), dp(ui, 2), GRAY_DARK);
		fmt_num(buf, sizeof buf, t);
		if (fabs(t - ax_x) > 1e-9 || ax_x != 0) {
			float tw = text_width(FONT_SANS, lpx, buf);
			draw_text(c, FONT_SANS, lpx, X - tw / 2, (int) my(&m, ax_y) + lpx + dp(ui, 8), buf, GRAY_DARK);
		}
	}
	for (double t = ceil(f->ymin / ys) * ys; t <= f->ymax + 1e-9; t += ys) {
		float Y = my(&m, t);
		canvas_hline(c, m.plot.x, m.plot.x + m.plot.w, (int) Y, 1, GRAY_FAINT);
		canvas_hline(c, (int) mx(&m, ax_x) - dp(ui, 6), (int) mx(&m, ax_x) + dp(ui, 6), (int) Y, dp(ui, 2), GRAY_DARK);
		fmt_num(buf, sizeof buf, t);
		if (fabs(t - ax_y) > 1e-9 || ax_y != 0) {
			float tw = text_width(FONT_SANS, lpx, buf);
			draw_text(c, FONT_SANS, lpx, mx(&m, ax_x) - tw - dp(ui, 12), (int) Y + lpx * 35 / 100, buf, GRAY_DARK);
		}
	}
	/* axes with arrows */
	int   at = dp(ui, 3);
	float X0 = (float) m.plot.x, X1 = (float) (m.plot.x + m.plot.w), Ya = my(&m, ax_y);
	float Y0 = (float) (m.plot.y + m.plot.h), Y1 = (float) m.plot.y, Xa = mx(&m, ax_x);
	canvas_line(c, X0, Ya, X1 + dp(ui, 10), Ya, at, GRAY_BLACK);
	canvas_line(c, X1 + dp(ui, 10), Ya, X1 - dp(ui, 6), Ya - dp(ui, 10), at, GRAY_BLACK);
	canvas_line(c, X1 + dp(ui, 10), Ya, X1 - dp(ui, 6), Ya + dp(ui, 10), at, GRAY_BLACK);
	canvas_line(c, Xa, Y0, Xa, Y1 - dp(ui, 10), at, GRAY_BLACK);
	canvas_line(c, Xa, Y1 - dp(ui, 10), Xa - dp(ui, 10), Y1 + dp(ui, 6), at, GRAY_BLACK);
	canvas_line(c, Xa, Y1 - dp(ui, 10), Xa + dp(ui, 10), Y1 + dp(ui, 6), at, GRAY_BLACK);
	if (f->xlabel) {
		float tw = text_width(FONT_SERIF_ITALIC, lpx, f->xlabel);
		draw_text(c, FONT_SERIF_ITALIC, lpx, X1 - tw, (int) Ya - dp(ui, 16), f->xlabel, GRAY_BLACK);
	}
	if (f->ylabel) draw_text(c, FONT_SERIF_ITALIC, lpx, Xa + dp(ui, 16), (int) Y1 + lpx, f->ylabel, GRAY_BLACK);

	canvas_set_clip(c, rect_intersect(rect_inset(m.plot, -dp(ui, 12)), old));
	const FigCmd *last_points = NULL;
	for (int i = 0; i < f->ncmds; i++) {
		const FigCmd *cmd = &f->cmds[i];
		switch (cmd->kind) {
		case FIG_CURVE: {
			int   n  = 400;
			float px = 0, py = 0;
			bool  have = false;
			for (int k = 0; k <= n; k++) {
				double xv = f->xmin + (f->xmax - f->xmin) * k / n;
				double yv = expr_eval(cmd->expr, xv);
				bool   ok = isfinite(yv) && yv > f->ymin - 10 * (f->ymax - f->ymin) && yv < f->ymax + 10 * (f->ymax - f->ymin);
				float  X = mx(&m, xv), Y = my(&m, yv);
				if (ok && have) canvas_line(c, px, py, X, Y, dp(ui, 5), GRAY_BLACK);
				have = ok;
				px   = X;
				py   = Y;
			}
			break;
		}
		case FIG_TANGENT: {
			double h  = (f->xmax - f->xmin) * 1e-4;
			double x0 = cmd->a, y0 = expr_eval(cmd->expr, x0);
			double s  = (expr_eval(cmd->expr, x0 + h) - expr_eval(cmd->expr, x0 - h)) / (2 * h);
			double span = (f->xmax - f->xmin) * 0.22;
			canvas_line(c, mx(&m, x0 - span), my(&m, y0 - s * span), mx(&m, x0 + span), my(&m, y0 + s * span), dp(ui, 4), GRAY_DARK);
			canvas_disc(c, mx(&m, x0), my(&m, y0), (float) dp(ui, 9), GRAY_BLACK);
			break;
		}
		case FIG_LINE:
			canvas_line(c, mx(&m, f->xmin), my(&m, cmd->a + cmd->b * f->xmin), mx(&m, f->xmax), my(&m, cmd->a + cmd->b * f->xmax), dp(ui, 4), GRAY_BLACK);
			break;
		case FIG_RESIDUALS:
			if (last_points)
				for (int k = 0; k < last_points->npts; k++) {
					double xv = last_points->xy[2 * k], yv = last_points->xy[2 * k + 1];
					canvas_dashed_line(c, mx(&m, xv), my(&m, yv), mx(&m, xv), my(&m, cmd->a + cmd->b * xv), (float) dp(ui, 3), (float) dp(ui, 9), GRAY_DARK);
				}
			break;
		case FIG_SQUARES:
			/* each gap as the side of a shaded square, drawn on the side away from
			 * the y axis; the points are drawn again on top */
			if (last_points) {
				for (int k = 0; k < last_points->npts; k++) {
					double xv = last_points->xy[2 * k], yv = last_points->xy[2 * k + 1];
					float  Yp = my(&m, yv), Yl = my(&m, cmd->a + cmd->b * xv), X = mx(&m, xv);
					int    side = (int) fabsf(Yp - Yl);
					if (side < 2) continue;
					bool left = X + side > m.plot.x + m.plot.w;
					Rect sq   = rect_make(left ? (int) X - side : (int) X, (int) fminf(Yp, Yl), side, side);
					canvas_round_rect(c, sq, 0, GRAY_LIGHT, dp(ui, 3), GRAY_DARK);
					/* its area in the corner: e^2 */
					double e = yv - (cmd->a + cmd->b * xv);
					fmt_num(buf, sizeof buf, e * e);
					float tw = text_width(FONT_SANS_BOLD, lpx, buf);
					if (side > lpx * 3 / 2 && tw < side - dp(ui, 8))
						draw_text(c, FONT_SANS_BOLD, lpx, sq.x + (side - tw) / 2, sq.y + side / 2 + lpx * 35 / 100, buf, GRAY_BLACK);
				}
				for (int k = 0; k < last_points->npts; k++)
					canvas_disc(c, mx(&m, last_points->xy[2 * k]), my(&m, last_points->xy[2 * k + 1]), (float) dp(ui, 9), GRAY_BLACK);
			}
			break;
		case FIG_POINTS:
			last_points = cmd;
			for (int k = 0; k < cmd->npts; k++) canvas_disc(c, mx(&m, cmd->xy[2 * k]), my(&m, cmd->xy[2 * k + 1]), (float) dp(ui, 9), GRAY_BLACK);
			break;
		case FIG_POINT: {
			float X = mx(&m, cmd->a), Y = my(&m, cmd->b);
			canvas_disc(c, X, Y, (float) dp(ui, 12), GRAY_BLACK);
			canvas_disc(c, X, Y, (float) dp(ui, 6), GRAY_WHITE);
			if (cmd->label) label_at(ui, cmd->label, X, Y, true);
			break;
		}
		case FIG_VLINE: {
			float X = mx(&m, cmd->a);
			canvas_dashed_line(c, X, (float) m.plot.y, X, (float) (m.plot.y + m.plot.h), (float) dp(ui, 3), (float) dp(ui, 10), GRAY_MID);
			if (cmd->label) label_at(ui, cmd->label, X, (float) m.plot.y + lpx, false);
			break;
		}
		case FIG_HLINE: {
			float Y = my(&m, cmd->a);
			canvas_dashed_line(c, (float) m.plot.x, Y, (float) (m.plot.x + m.plot.w), Y, (float) dp(ui, 3), (float) dp(ui, 10), GRAY_MID);
			if (cmd->label) label_at(ui, cmd->label, (float) (m.plot.x + m.plot.w) - dp(ui, 60), Y, true);
			break;
		}
		}
	}
	c->clip = old;
	return h;
}
