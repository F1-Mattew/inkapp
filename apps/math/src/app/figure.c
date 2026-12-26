/* figure.c - see figure.h */
#include "figure.h"
#include "../lab/plot.h"
#include "gfx/richtext.h"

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

/* A text with formulas, centred on (cx, cy), on white if asked. */
static void label_rich(UI *ui, const char *text, int cx, int cy, int width, bool white)
{
	RichStyle st = { .px = dp(ui, FS_LABEL), .font = FONT_SERIF, .width = width };
	RichText *rt = rich_layout(text, st, NULL);
	if (!rt) return;
	int w = rich_width(rt), h = rich_height(rt);
	if (white) canvas_fill_rect(ui->c, rect_make(cx - w / 2 - 4, cy - h / 2, w + 8, h), GRAY_WHITE);
	rich_draw(ui->c, rt, cx - w / 2, cy - h / 2, GRAY_BLACK);
	rich_free(rt);
}

/* A rectangle cut in columns and rows, with a formula on each piece and along its sides. */
static void draw_boxes(UI *ui, const Figure *f, Rect r)
{
	int    ml = f->nside[1] ? dp(ui, 130) : 0, mt = f->nside[0] ? dp(ui, 70) : dp(ui, 10), s = dp(ui, 4);
	double total[2] = { 0, 0 };
	for (int k = 0; k < 2; k++)
		for (int i = 0; i < f->nsize[k]; i++) total[k] += f->size[k][i];
	/* the same scale both ways: a square looks square */
	double unit = MB_MIN((r.w - 2 * ml) / total[0], (r.h - mt - dp(ui, 10)) / total[1]);
	double x0 = r.x + (r.w - unit * total[0]) / 2, y = r.y + mt;
	for (int j = 0; j < f->nsize[1]; j++) {
		double x = x0, bh = unit * f->size[1][j];
		if (f->nside[1]) label_rich(ui, f->side[1][j], (int) x0 - dp(ui, 65), (int) (y + bh / 2), dp(ui, 130), false);
		for (int i = 0; i < f->nsize[0]; i++) {
			double      bw    = unit * f->size[0][i];
			const char *text  = f->cells[j * f->nsize[0] + i];
			bool        shade = text[0] == '*';
			if (!j && f->nside[0]) label_rich(ui, f->side[0][i], (int) (x + bw / 2), r.y + mt / 2, (int) bw, false);
			canvas_round_rect(ui->c, rect_make((int) x - s / 2, (int) y - s / 2, (int) (x + bw) - (int) x + s, (int) (y + bh) - (int) y + s), 0, shade ? GRAY_LIGHT : GRAY_WHITE, s, GRAY_BLACK);
			label_rich(ui, text + shade, (int) (x + bw / 2), (int) (y + bh / 2), (int) bw, false);
			x += bw;
		}
		y += bh;
	}
}

/* A number line, and the hops on it from the first, just above it, to the last. */
static void draw_numbers(UI *ui, const Figure *f, Rect r)
{
	Canvas *c    = ui->c;
	int     px   = dp(ui, FS_SMALL), Y = r.y + r.h - px - dp(ui, 40);
	double  unit = (r.w - dp(ui, 100)) / (f->xmax - f->xmin), x0 = r.x + dp(ui, 50);
	char    buf[24];
	int     every = unit < dp(ui, 45) ? 2 : 1;
	canvas_line(c, (float) r.x, (float) Y, (float) (r.x + r.w), (float) Y, (float) dp(ui, 4), GRAY_BLACK);
	for (int v = (int) ceil(f->xmin); v <= f->xmax; v++) {
		int X = (int) (x0 + (v - f->xmin) * unit), t = dp(ui, v ? 10 : 18);
		canvas_vline(c, X, Y - t, Y + t, dp(ui, v ? 3 : 5), GRAY_BLACK);
		if (v % every) continue;
		plot_number(buf, sizeof buf, v);
		draw_text(c, v ? FONT_SANS : FONT_SANS_BOLD, px, (float) X - text_width(v ? FONT_SANS : FONT_SANS_BOLD, px, buf) / 2, Y + dp(ui, 22) + px, buf, GRAY_BLACK);
	}
	int room = (Y - r.y - dp(ui, 60)) / MB_MAX(1, f->ncmds);
	for (int i = 0, from = Y - dp(ui, 14); i < f->ncmds; i++) {
		const FigCmd *h = &f->cmds[i];
		float A = (float) (x0 + (h->a - f->xmin) * unit), B = (float) (x0 + (h->b - f->xmin) * unit), H = (float) (Y - dp(ui, 30) - (i + 1) * room + dp(ui, 30));
		float d = B > A ? 1.0f : -1.0f, tip = (float) dp(ui, 18), s = (float) dp(ui, 5);
		if (!i) canvas_disc(c, A, (float) Y, (float) dp(ui, 12), GRAY_BLACK);
		canvas_line(c, A, (float) from, A, H, (float) dp(ui, 3), GRAY_MID);
		canvas_line(c, A, H, B, H, s, GRAY_BLACK);
		canvas_line(c, B, H, B - d * tip, H - tip * 0.7f, s, GRAY_BLACK);
		canvas_line(c, B, H, B - d * tip, H + tip * 0.7f, s, GRAY_BLACK);
		if (i == f->ncmds - 1) {
			canvas_dashed_line(c, B, H, B, (float) Y, (float) dp(ui, 3), (float) dp(ui, 9), GRAY_MID);
			canvas_disc(c, B, (float) Y, (float) dp(ui, 12), GRAY_BLACK);
			canvas_disc(c, B, (float) Y, (float) dp(ui, 6), GRAY_WHITE);
		}
		if (h->label) label_rich(ui, h->label, (int) ((A + B) / 2), (int) H - dp(ui, 34), r.w, true);
		from = (int) H;
	}
}

int figure_draw(UI *ui, const Figure *f, int x, int y, int w)
{
	Canvas *c   = ui->c;
	int     h   = figure_height(ui, f);
	if (f->type != FIGURE_PLOT) {
		int  bw = MB_MIN(w, dp(ui, 1000));
		Rect r  = rect_make(x + (w - bw) / 2, y, bw, h);
		if (f->type == FIGURE_BOXES) draw_boxes(ui, f, r);
		else draw_numbers(ui, f, r);
		return h;
	}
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
		case FIG_HOP: break; /* of a number line only */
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
