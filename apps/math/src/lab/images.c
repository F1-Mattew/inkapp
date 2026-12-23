/*
 * images.c - what a convolutional network does to a small picture.
 *
 * convolution:  slide the kernel, multiply what is under it, add up.
 * which-kernel: a picture and what came out of it: which kernel was it?
 * pooling:      keep one number for each 2 x 2 block, the largest or the mean.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* A table of numbers: top left corner and size of a square, in view units. */
typedef struct {
	double x, y, w, h;
	int    cols, rows;
} Grid;

static Rect grid_box(const LabView *v, const Grid *g, int col, int row) { return lab_box(v, g->x + (col + 0.5) * g->w, g->y + (row + 0.5) * g->h, g->w, g->h); }

static void draw_grid(LabView *v, const Grid *g)
{
	Canvas *c = v->ui->c;
	float   w = (float) dp(v->ui, 2);
	for (int i = 0; i <= g->cols; i++) {
		float X = plot_x(&v->plot, g->x + i * g->w);
		canvas_line(c, X, plot_y(&v->plot, g->y), X, plot_y(&v->plot, g->y + g->rows * g->h), w, GRAY_MID);
	}
	for (int j = 0; j <= g->rows; j++) {
		float Y = plot_y(&v->plot, g->y + j * g->h);
		canvas_line(c, plot_x(&v->plot, g->x), Y, plot_x(&v->plot, g->x + g->cols * g->w), Y, w, GRAY_MID);
	}
}

/* The sign of a convolution. */
static void star(LabView *v, double x, double y) { draw_text_centered(v->ui->c, FONT_SERIF, dp(v->ui, FS_HEADING), lab_box(v, x, y + 10, 40, 60), "*", GRAY_BLACK); }

static void frame(LabView *v, const Grid *g, int col, int row, int n)
{
	Rect a = grid_box(v, g, col, row), b = grid_box(v, g, col + n - 1, row + n - 1);
	canvas_stroke_rect(v->ui->c, rect_make(a.x - 3, a.y - 3, b.x + b.w - a.x + 6, b.y + b.h - a.y + 6), dp(v->ui, 7), GRAY_BLACK);
}

/* ---- convolution ---------------------------------------------------------------------- */

/* t[]: a 5 x 5 image, a 3 x 3 kernel, which outputs are blank */
enum { IMAGE = 0, KERNEL = 25, BLANKS = 34 };
static const Grid IN = { 16, 70, 84, 84, 5, 5 }, KER = { 500, 154, 84, 84, 3, 3 }, OUT = { 812, 136, 104, 96, 3, 3 };

static int cv_cells(const Lab *l) { return l->play ? 0 : l->level == 1 ? 2 : 4; }

static double conv(const Lab *l, int col, int row)
{
	double s = 0;
	for (int j = 0; j < 3; j++)
		for (int i = 0; i < 3; i++) s += l->t[IMAGE + (row + j) * 5 + col + i] * l->t[KERNEL + j * 3 + i];
	return s;
}

static void cv_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	int     used = 0;
	for (int i = 0; i < 25; i++) t[IMAGE + i] = lab_rand(rng, 0, 3);
	for (int i = 0; i < 9; i++) t[KERNEL + i] = 0;
	/* 3 or 4 ones at first, then some of them negative */
	for (int n = lab_rand(rng, 3, 4) + (l->level > 1); used < n;) {
		int k = lab_rand(rng, 0, 8);
		if (t[KERNEL + k] != 0) continue;
		t[KERNEL + k] = l->level > 1 && used < 2 ? -1 : 1;
		used++;
	}
	unsigned taken = 0;
	for (int k = 0; k < cv_cells(l);) {
		int o = lab_rand(rng, 0, 8);
		if (taken >> o & 1) continue;
		taken |= 1u << o;
		t[BLANKS + k++] = o;
	}
	l->p[0] = l->p[1] = 0; /* where the window is, when there is nothing to fill */
}

static void cv_solve(const Lab *l, double *p)
{
	for (int k = 0; k < cv_cells(l); k++) p[k] = conv(l, (int) l->t[BLANKS + k] % 3, (int) l->t[BLANKS + k] / 3);
}
static double cv_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

static void cv_draw(const Lab *l, LabView *v)
{
	lab_plot_page(v);
	/* the window: under the pen, or where the current cell looks (first level only) */
	int at = l->play ? (int) (l->p[1] * 3 + l->p[0]) : l->level > 1 ? -1 : (int) l->t[BLANKS + MB_MAX(l->cell - 1, 0)];
	if (at >= 0)
		for (int j = 0; j < 3; j++)
			for (int i = 0; i < 3; i++) canvas_fill_rect(v->ui->c, grid_box(v, &IN, at % 3 + i, at / 3 + j), GRAY_LIGHT);
	draw_grid(v, &IN);
	draw_grid(v, &KER);
	draw_grid(v, &OUT);
	for (int i = 0; i < 25; i++) lab_number(v, grid_box(v, &IN, i % 5, i / 5), l->t[IMAGE + i], FONT_SERIF, GRAY_BLACK);
	for (int i = 0; i < 9; i++) lab_number(v, grid_box(v, &KER, i % 3, i / 3), l->t[KERNEL + i], FONT_SERIF_BOLD, GRAY_BLACK);
	star(v, 468, 280);
	lab_label(v, 782, 280, "$=$");
	int blank[9] = { 0 };
	for (int k = 0; k < cv_cells(l); k++) blank[(int) l->t[BLANKS + k]] = k + 1;
	for (int o = 0; o < 9; o++) {
		Rect r = grid_box(v, &OUT, o % 3, o / 3);
		if (blank[o]) lab_cell(v, l, blank[o] - 1, rect_inset(r, dp(v->ui, 3)), conv(l, o % 3, o / 3));
		else lab_number(v, r, conv(l, o % 3, o / 3), o == at ? FONT_SERIF_BOLD : FONT_SERIF, GRAY_BLACK);
	}
	if (at < 0) return;
	frame(v, &IN, at % 3, at / 3, 3);
	if (!l->play) return;
	frame(v, &OUT, at % 3, at / 3, 1);
	Rect a = grid_box(v, &IN, at % 3, at / 3);
	lab_spot(v, 0, rect_make(a.x, a.y, 3 * a.w, 3 * a.h), true);
}

static void cv_drag(Lab *l, int spot, double x, double y)
{
	l->p[0] = MB_CLAMP(round((x - IN.x) / IN.w - 1.5), 0, 2);
	l->p[1] = MB_CLAMP(round((y - IN.y) / IN.h - 1.5), 0, 2);
}

const LabDef LAB_CONVOLUTION = {
	.id = "convolution", .levels = 2, .height = 580, .cells = cv_cells, .make = cv_make, .solve = cv_solve, .error = cv_error, .draw = cv_draw, .drag = cv_drag,
};

/* ---- which-kernel ------------------------------------------------------------------------ */

#define PIC 12 /* pixels on a side; the result has 2 less */
#define RES (PIC - 2)

static const int KERNELS[8][9] = {
	{ 1, 0, -1, 1, 0, -1, 1, 0, -1 },    /* right edges */
	{ -1, 0, 1, -1, 0, 1, -1, 0, 1 },    /* left edges */
	{ 1, 1, 1, 0, 0, 0, -1, -1, -1 },    /* bottom edges */
	{ -1, -1, -1, 0, 0, 0, 1, 1, 1 },    /* top edges */
	{ 1, 1, 1, 1, 1, 1, 1, 1, 1 },       /* blur */
	{ 0, 0, 0, 0, 1, 0, 0, 0, 0 },       /* the same picture */
	{ 0, -1, 0, -1, 4, -1, 0, -1, 0 },   /* the outline */
	{ 0, 0, 0, 0, 0, 0, 0, 0, 1 },       /* moved up and to the left */
};

/* t[]: the shape and its place, the kernel used */
enum { SHAPE, LEFT, TOP, WIDE, HIGH, USED };

static int pixel(const Lab *l, int col, int row)
{
	int x = col - (int) l->t[LEFT], y = row - (int) l->t[TOP], w = (int) l->t[WIDE], h = (int) l->t[HIGH];
	if (x < 0 || y < 0 || x >= w || y >= h) return 0;
	switch ((int) l->t[SHAPE]) {
	case 0: return 1;                                                /* a block */
	case 1: return x < 2 || y >= h - 2;                              /* an L */
	case 2: return y < 2 || (x >= w / 2 - 1 && x < w / 2 + 1);       /* a T */
	default: return x < 2 || y < 2 || x >= w - 2 || y >= h - 2;      /* a frame */
	}
}

/* After the ReLU, as a shade from 0 to 1. */
static void result(const Lab *l, int kernel, float out[RES][RES])
{
	float most = 0;
	for (int r = 0; r < RES; r++)
		for (int c = 0; c < RES; c++) {
			int s = 0;
			for (int i = 0; i < 9; i++) s += KERNELS[kernel][i] * pixel(l, c + i % 3, r + i / 3);
			out[r][c] = (float) MB_MAX(s, 0);
			most      = MB_MAX(most, out[r][c]);
		}
	for (int i = 0; i < RES * RES; i++) (&out[0][0])[i] /= most > 0 ? most : 1;
}

static void wk_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	t[SHAPE]  = l->play ? 0 : l->level == 1 ? lab_rand(rng, 0, 1) : lab_rand(rng, 2, 3);
	t[WIDE]   = lab_rand(rng, 6, 8);
	t[HIGH]   = lab_rand(rng, 6, 8);
	t[LEFT]   = lab_rand(rng, 1, PIC - 1 - (int) t[WIDE]);
	t[TOP]    = lab_rand(rng, 1, PIC - 1 - (int) t[HIGH]);
	t[USED]   = lab_rand(rng, 0, 7);
	l->p[0]   = l->play ? 1 : lab_rand(rng, 1, 8);
}
static int    wk_nparams(const Lab *l) { return 1; }
static void   wk_solve(const Lab *l, double *p) { p[0] = l->t[USED] + 1; }
static double wk_error(const Lab *l) { return l->play ? 2 : l->p[0] == l->t[USED] + 1 ? 0 : 9; }

static void draw_picture(LabView *v, const Grid *g, const float *shade)
{
	for (int i = 0; i < g->cols * g->rows; i++) {
		Rect r = grid_box(v, g, i % g->cols, i / g->cols);
		/* cells share their edges: no white gaps */
		Rect n = grid_box(v, g, i % g->cols + 1, i / g->cols + 1);
		canvas_fill_rect(v->ui->c, rect_make(r.x, r.y, n.x - r.x, n.y - r.y), (uint8_t) (GRAY_WHITE - shade[i] * (GRAY_WHITE - GRAY_BLACK)));
	}
	Rect a = grid_box(v, g, 0, 0), b = grid_box(v, g, g->cols, g->rows);
	canvas_stroke_rect(v->ui->c, rect_make(a.x - 2, a.y - 2, b.x - a.x + 4, b.y - a.y + 4), dp(v->ui, 2), GRAY_MID);
}

static void wk_draw(const Lab *l, LabView *v)
{
	static const Grid pic = { 16, 60, 32, 32, PIC, PIC }, ker = { 450, 126, 84, 84, 3, 3 }, res = { 752, 72, 36, 36, RES, RES };
	float in[PIC][PIC], out[RES][RES];
	lab_plot_page(v);
	for (int i = 0; i < PIC * PIC; i++) in[i / PIC][i % PIC] = (float) pixel(l, i % PIC, i / PIC);
	int chosen = (int) (v->reveal ? l->t[USED] : l->p[0] - 1);
	result(l, l->play ? chosen : (int) l->t[USED], out);
	draw_picture(v, &pic, &in[0][0]);
	draw_picture(v, &res, &out[0][0]);
	draw_grid(v, &ker);
	for (int i = 0; i < 9; i++) lab_number(v, grid_box(v, &ker, i % 3, i / 3), KERNELS[chosen][i], FONT_SERIF_BOLD, GRAY_BLACK);
	star(v, 425, 252);
	lab_label(v, 727, 252, "$=$");
}

const LabDef LAB_WHICH_KERNEL = {
	.id = "which-kernel", .levels = 2, .height = 520, .params = { { "k", 1, 8, 1 } }, .nparams = wk_nparams, .make = wk_make, .solve = wk_solve, .error = wk_error, .draw = wk_draw,
};

/* ---- pooling -------------------------------------------------------------------------------- */

static const Grid PIN = { 80, 66, 106, 106, 4, 4 }, POUT = { 752, 158, 130, 120, 2, 2 };

static int  po_cells(const Lab *l) { return l->play ? 0 : 4; }
static void po_solve(const Lab *l, double *p)
{
	for (int k = 0; k < 4; k++) {
		double most = 0, sum = 0;
		for (int i = 0; i < 4; i++) {
			double x = l->t[(k / 2 * 2 + i / 2) * 4 + k % 2 * 2 + i % 2];
			most     = MB_MAX(most, x);
			sum += x;
		}
		p[k] = l->level == 1 ? most : sum / 4;
	}
}

static void po_make(Lab *l, uint32_t *rng)
{
	double q[4];
	bool   halves; /* means that end in .25 are tiring, and teach nothing more */
	do {
		for (int i = 0; i < 16; i++) l->t[i] = lab_rand(rng, 0, 9);
		po_solve(l, q);
		halves = true;
		for (int k = 0; k < 4; k++) halves &= q[k] * 2 == floor(q[k] * 2);
	} while (!halves);
}

static void po_draw(const Lab *l, LabView *v)
{
	double right[LAB_P];
	lab_plot_page(v);
	po_solve(l, right);
	draw_grid(v, &PIN);
	for (int i = 0; i < 16; i++) lab_number(v, grid_box(v, &PIN, i % 4, i / 4), l->t[i], FONT_SERIF, GRAY_BLACK);
	for (int k = 0; k < 4; k++) frame(v, &PIN, k % 2 * 2, k / 2 * 2, 2);
	lab_arrow(v, 550, 278, 710, 278, 5, GRAY_BLACK);
	lab_label(v, 625, 225, l->level == 1 ? "$\\max$" : "$\\frac{1}{4} \\sum$");
	for (int k = 0; k < 4; k++) {
		Rect r = rect_inset(grid_box(v, &POUT, k % 2, k / 2), dp(v->ui, 3));
		if (l->play) lab_number(v, r, right[k], FONT_SERIF, GRAY_BLACK);
		else lab_cell(v, l, k, r, right[k]);
	}
	if (l->play) draw_grid(v, &POUT);
}

const LabDef LAB_POOLING = {
	.id = "pooling", .levels = 2, .height = 580, .cells = po_cells, .make = po_make, .solve = po_solve, .error = lab_cells_error, .draw = po_draw,
};
