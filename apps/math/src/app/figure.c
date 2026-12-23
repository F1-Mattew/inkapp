/* figure.c - see figure.h */
#include "figure.h"
#include "../lab/plot.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static double curve_value(const void *expr, double x) { return expr_eval(expr, x); }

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
	Plot    m   = { rect_make(px0 + ml, y + mt, pw - ml - mr, h - mt - mb), f->xmin, f->xmax, f->ymin, f->ymax };
	Rect    old = c->clip;

	plot_axes(ui, &m, f->xlabel, f->ylabel);

	canvas_set_clip(c, rect_intersect(rect_inset(m.box, -dp(ui, 12)), old));
	char          buf[64];
	const FigCmd *last_points = NULL;
	for (int i = 0; i < f->ncmds; i++) {
		const FigCmd *cmd = &f->cmds[i];
		switch (cmd->kind) {
		case FIG_CURVE: plot_curve(ui, &m, curve_value, cmd->expr, dp(ui, 5), 0, GRAY_BLACK); break;
		case FIG_TANGENT: {
			double h  = (f->xmax - f->xmin) * 1e-4;
			double x0 = cmd->a, y0 = expr_eval(cmd->expr, x0);
			double s  = (expr_eval(cmd->expr, x0 + h) - expr_eval(cmd->expr, x0 - h)) / (2 * h);
			double span = (f->xmax - f->xmin) * 0.22;
			canvas_line(c, plot_x(&m, x0 - span), plot_y(&m, y0 - s * span), plot_x(&m, x0 + span), plot_y(&m, y0 + s * span), dp(ui, 4), GRAY_DARK);
			canvas_disc(c, plot_x(&m, x0), plot_y(&m, y0), (float) dp(ui, 9), GRAY_BLACK);
			break;
		}
		case FIG_LINE:
			canvas_line(c, plot_x(&m, f->xmin), plot_y(&m, cmd->a + cmd->b * f->xmin), plot_x(&m, f->xmax), plot_y(&m, cmd->a + cmd->b * f->xmax), dp(ui, 4), GRAY_BLACK);
			break;
		case FIG_RESIDUALS:
			if (last_points)
				for (int k = 0; k < last_points->npts; k++) {
					double xv = last_points->xy[2 * k], yv = last_points->xy[2 * k + 1];
					canvas_dashed_line(c, plot_x(&m, xv), plot_y(&m, yv), plot_x(&m, xv), plot_y(&m, cmd->a + cmd->b * xv), (float) dp(ui, 3), (float) dp(ui, 9), GRAY_DARK);
				}
			break;
		case FIG_SQUARES:
			/* each gap as the side of a shaded square, drawn on the side away from
			 * the y axis; the points are drawn again on top */
			if (last_points) {
				for (int k = 0; k < last_points->npts; k++) {
					double xv = last_points->xy[2 * k], yv = last_points->xy[2 * k + 1];
					float  Yp = plot_y(&m, yv), Yl = plot_y(&m, cmd->a + cmd->b * xv), X = plot_x(&m, xv);
					int    side = (int) fabsf(Yp - Yl);
					if (side < 2) continue;
					bool left = X + side > m.box.x + m.box.w;
					Rect sq   = rect_make(left ? (int) X - side : (int) X, (int) fminf(Yp, Yl), side, side);
					canvas_round_rect(c, sq, 0, GRAY_LIGHT, dp(ui, 3), GRAY_DARK);
					/* its area in the corner: e^2 */
					double e = yv - (cmd->a + cmd->b * xv);
					plot_number(buf, sizeof buf, e * e);
					float tw = text_width(FONT_SANS_BOLD, lpx, buf);
					if (side > lpx * 3 / 2 && tw < side - dp(ui, 8))
						draw_text(c, FONT_SANS_BOLD, lpx, sq.x + (side - tw) / 2, sq.y + side / 2 + lpx * 35 / 100, buf, GRAY_BLACK);
				}
				for (int k = 0; k < last_points->npts; k++)
					canvas_disc(c, plot_x(&m, last_points->xy[2 * k]), plot_y(&m, last_points->xy[2 * k + 1]), (float) dp(ui, 9), GRAY_BLACK);
			}
			break;
		case FIG_POINTS:
			last_points = cmd;
			for (int k = 0; k < cmd->npts; k++) canvas_disc(c, plot_x(&m, cmd->xy[2 * k]), plot_y(&m, cmd->xy[2 * k + 1]), (float) dp(ui, 9), GRAY_BLACK);
			break;
		case FIG_POINT: {
			float X = plot_x(&m, cmd->a), Y = plot_y(&m, cmd->b);
			canvas_disc(c, X, Y, (float) dp(ui, 12), GRAY_BLACK);
			canvas_disc(c, X, Y, (float) dp(ui, 6), GRAY_WHITE);
			if (cmd->label) label_at(ui, cmd->label, X, Y, true);
			break;
		}
		case FIG_VLINE: {
			float X = plot_x(&m, cmd->a);
			canvas_dashed_line(c, X, (float) m.box.y, X, (float) (m.box.y + m.box.h), (float) dp(ui, 3), (float) dp(ui, 10), GRAY_MID);
			if (cmd->label) label_at(ui, cmd->label, X, (float) m.box.y + lpx, false);
			break;
		}
		case FIG_HLINE: {
			float Y = plot_y(&m, cmd->a);
			canvas_dashed_line(c, (float) m.box.x, Y, (float) (m.box.x + m.box.w), Y, (float) dp(ui, 3), (float) dp(ui, 10), GRAY_MID);
			if (cmd->label) label_at(ui, cmd->label, (float) (m.box.x + m.box.w) - dp(ui, 60), Y, true);
			break;
		}
		}
	}
	c->clip = old;
	return h;
}
