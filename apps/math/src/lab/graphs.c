/*
 * graphs.c - a small network as a chain of operations, with the value on
 * every wire (above) and the slope of the loss for that wire (below).
 *
 * graph-forward:  fill the values, from the input to the loss.
 * graph-backward: fill the slopes, from the loss back to the weights.
 * graph-mistake:  every slope is filled in, one step was done wrong and the
 *                 following ones build on it: tap the first wrong one.
 */
#include "labs.h"

#include <math.h>
#include <stdio.h>

/* Two networks: L = (w x + b - t)^2, and L = (w2 max(0, w1 x) - t)^2 */
enum { NET_LINE, NET_RELU };
enum { OP_MUL, OP_ADD, OP_RELU, OP_SUB, OP_SQUARE };
#define MAX_OPS   5
#define MAX_CELLS 6

typedef struct {
	int         n;                 /* operations; wire i goes into operation i, wire n is the loss */
	int         op[MAX_OPS];
	const char *side[MAX_OPS];     /* what comes from below, NULL if nothing */
	const char *wire[MAX_OPS + 1];
	const char *formula;
	int         ncells;            /* slopes, in the order they are found: wire i, or side i as -1 - i */
	int         cell[MAX_CELLS];
} Net;

static const Net NETS[] = {
	[NET_LINE] = { 4, { OP_MUL, OP_ADD, OP_SUB, OP_SQUARE }, { "w", "b", "t" }, { "x", "u", "y", "e", "L" }, "$L = (wx + b - t)^2$", 5, { 3, 2, -2, 1, -1 } },
	[NET_RELU] = { 5, { OP_MUL, OP_RELU, OP_MUL, OP_SUB, OP_SQUARE }, { "w_1", NULL, "w_2", "t" }, { "x", "u", "h", "y", "e", "L" },
	               "$L = (w_2 \\max(0, w_1 x) - t)^2$", 6, { 4, 3, -3, 2, 1, -1 } },
};

/* t[] */
enum { NET, INPUT, SIDE, BAD = SIDE + MAX_OPS, BAD_VALUE };

typedef struct {
	const Net *net;
	double     side[MAX_OPS], val[MAX_OPS + 1];
	double     slope[MAX_CELLS]; /* as net->cell[] */
} Graph;

static double slope_of(const Graph *g, int cell)
{
	if (cell == g->net->n) return 1;
	for (int i = 0; i < g->net->ncells; i++)
		if (g->net->cell[i] == cell) return g->slope[i];
	return NAN;
}

/* bad: the cell where a wrong value was written, -1 if none */
static Graph graph(const Lab *l, int bad, double bad_value)
{
	Graph g = { .net = &NETS[(int) l->t[NET]] };
	for (int i = 0; i < g.net->n; i++) g.side[i] = l->t[SIDE + i];
	if (l->play) g.side[0] = l->p[0], g.side[1] = l->p[1];
	g.val[0] = l->t[INPUT];
	for (int i = 0; i < g.net->n; i++) {
		double v = g.val[i], s = g.side[i];
		switch (g.net->op[i]) {
		case OP_MUL: g.val[i + 1] = v * s; break;
		case OP_ADD: g.val[i + 1] = v + s; break;
		case OP_RELU: g.val[i + 1] = MB_MAX(v, 0); break;
		case OP_SUB: g.val[i + 1] = v - s; break;
		case OP_SQUARE: g.val[i + 1] = v * v; break;
		}
	}
	for (int k = 0; k < g.net->ncells; k++) {
		int    c = g.net->cell[k], i = c < 0 ? -1 - c : c; /* the operation it enters */
		double out = slope_of(&g, i + 1), v = g.val[i], local = 1;
		switch (g.net->op[i]) {
		case OP_MUL: local = c < 0 ? v : g.side[i]; break;
		case OP_RELU: local = v > 0; break;
		case OP_SQUARE: local = 2 * v; break;
		default: break; /* + and - pass the slope on (the slope for t is never asked) */
		}
		g.slope[k] = k == bad ? bad_value : local == 0 ? 0 : out * local;
	}
	return g;
}

/* ---- drawing ---------------------------------------------------------------------- */

enum { Y_NAME = 112, Y_VALUE = 172, Y_WIRE = 250, Y_SLOPE = 338, Y_SIDE = 420, Y_SIDE_SLOPE = 498, RADIUS = 42 };

static double wire_x(const LabView *v, const Net *n, int i) /* middle of wire i; operation i is right of it */
{
	double slot = (v->plot.xmax - 2.0 * RADIUS * n->n) / (n->n + 1);
	return slot / 2 + i * (slot + 2 * RADIUS);
}

static double op_x(const LabView *v, const Net *n, int i) { return (wire_x(v, n, i) + wire_x(v, n, i + 1)) / 2; }

static Rect value_box(const LabView *v, const Net *n, int i) { return lab_box(v, wire_x(v, n, i), Y_VALUE, 108, 66); }

static Rect slope_box(const LabView *v, const Net *n, int cell)
{
	if (cell < 0) return lab_box(v, op_x(v, n, -1 - cell), Y_SIDE_SLOPE, 108, 70);
	return lab_box(v, wire_x(v, n, cell), Y_SLOPE, 108, 70);
}

/* The wires, the operations, and what is known at the bottom. */
static void draw_net(LabView *v, const Graph *g)
{
	static const char *signs[] = { "$\\times$", "$+$", "", "$-$", "$x^2$" };
	const Net *n = g->net;
	Canvas    *c = v->ui->c;
	lab_plot_page(v);
	float line = (float) dp(v->ui, 4);
	lab_arrow(v, 0, Y_WIRE, v->plot.xmax - 4, Y_WIRE, 4, GRAY_DARK);
	for (int i = 0; i <= n->n; i++) {
		char tex[24];
		snprintf(tex, sizeof tex, "$%s$", n->wire[i]);
		lab_label(v, wire_x(v, n, i), Y_NAME, tex);
	}
	for (int i = 0; i < n->n; i++) {
		double x = op_x(v, n, i);
		Rect   r = lab_box(v, x, Y_WIRE, 2 * RADIUS, 2 * RADIUS);
		if (n->side[i]) {
			char tex[48], num[24];
			canvas_line(c, plot_x(&v->plot, x), plot_y(&v->plot, Y_WIRE), plot_x(&v->plot, x), plot_y(&v->plot, Y_SIDE - 26), line, GRAY_DARK);
			plot_number(num, sizeof num, g->side[i]);
			snprintf(tex, sizeof tex, "$%s = %s$", n->side[i], num);
			lab_label(v, x, Y_SIDE, tex);
		}
		canvas_round_rect(c, r, r.w / 2, GRAY_WHITE, dp(v->ui, 4), GRAY_BLACK);
		if (n->op[i] != OP_RELU) {
			lab_label(v, x, Y_WIRE, n->op[i] == OP_SQUARE ? "$\\cdot^2$" : signs[n->op[i]]);
			continue;
		}
		/* the bent line of the ReLU */
		float X = (float) (r.x + r.w / 2), Y = (float) (r.y + r.h * 6 / 10), s = (float) r.w * 0.28f;
		canvas_line(c, X - s, Y, X, Y, line, GRAY_BLACK);
		canvas_line(c, X, Y, X + s, Y - s, line, GRAY_BLACK);
	}
	lab_math(v, n->formula);
}

static void draw_values(LabView *v, const Graph *g, int from, int to)
{
	for (int i = from; i <= to; i++) lab_number(v, value_box(v, g->net, i), g->val[i], FONT_SERIF, GRAY_BLACK);
}

/* The start of the way back: the loss changes as fast as itself. */
static void draw_slope_row(LabView *v, const Graph *g)
{
	const Net *n = g->net;
	lab_label(v, wire_x(v, n, 0), Y_SLOPE, "$\\frac{\\partial L}{\\partial \\ldots}$");
	lab_number(v, slope_box(v, n, n->n), 1, FONT_SERIF, GRAY_BLACK);
}

/* ---- problems ------------------------------------------------------------------------ */

static void make_graph(Lab *l, int net, uint32_t *rng)
{
	double *t = l->t;
	t[NET]    = net;
	int sign  = lab_rand(rng, 0, 1) ? 1 : -1;
	t[INPUT]  = sign * lab_rand(rng, 2, 3);
	double y;
	if (net == NET_LINE) {
		t[SIDE]     = lab_rand_nz(rng, -3, 3);
		t[SIDE + 1] = lab_rand_nz(rng, -4, 4);
		y           = t[INPUT] * t[SIDE] + t[SIDE + 1];
	} else {
		bool on     = lab_rand(rng, 0, 3) > 0; /* the neuron is off one time in four */
		t[SIDE]     = (on ? sign : -sign) * lab_rand(rng, 1, 3);
		t[SIDE + 1] = 0;
		do t[SIDE + 2] = lab_rand_nz(rng, -3, 3);
		while (t[SIDE + 2] == 1);
		y = MB_MAX(t[INPUT] * t[SIDE], 0) * t[SIDE + 2];
	}
	t[net == NET_LINE ? SIDE + 2 : SIDE + 3] = y - lab_rand_nz(rng, -3, 3);
}

/* To play with, both graphs have the weight and the bias on steppers. */
#define PLAY_PARAMS { { "w", -4, 4, 0.5 }, { "b", -6, 6, 0.5 } }
static int    play_nparams(const Lab *l) { return l->play ? 2 : 0; }
static double fill_error(const Lab *l) { return l->play ? 2 : lab_cells_error(l); }

/* ---- graph-forward: the cells are the values after the input */

static void gf_make(Lab *l, uint32_t *rng)
{
	make_graph(l, l->level == 1 || l->play ? NET_LINE : NET_RELU, rng);
	if (l->play) l->p[0] = 1, l->p[1] = 0;
}
static int  gf_cells(const Lab *l) { return l->play ? 0 : NETS[(int) l->t[NET]].n; }
static void gf_solve(const Lab *l, double *p)
{
	Graph g = graph(l, -1, 0);
	for (int i = 0; i < g.net->n; i++) p[i] = g.val[i + 1];
}
static void gf_draw(const Lab *l, LabView *v)
{
	Graph g = graph(l, -1, 0);
	draw_net(v, &g);
	draw_values(v, &g, 0, l->play ? g.net->n : 0);
	for (int i = 0; i < gf_cells(l); i++) lab_cell(v, l, i, value_box(v, g.net, i + 1), g.val[i + 1]);
}

const LabDef LAB_GRAPH_FORWARD = {
	.id = "graph-forward", .levels = 2, .height = 490, .params = PLAY_PARAMS, .nparams = play_nparams, .cells = gf_cells,
	.make = gf_make, .solve = gf_solve, .error = fill_error, .draw = gf_draw,
};

/* ---- graph-backward: the cells are the slopes; the first level gives the first one */

static int given(const Lab *l) { return l->level == 1 ? 1 : 0; }

static void gb_make(Lab *l, uint32_t *rng)
{
	make_graph(l, l->level < 3 || l->play ? NET_LINE : NET_RELU, rng);
	if (l->play) l->p[0] = 1, l->p[1] = 0;
}
static int  gb_cells(const Lab *l) { return l->play ? 0 : NETS[(int) l->t[NET]].ncells - given(l); }
static void gb_solve(const Lab *l, double *p)
{
	Graph g = graph(l, -1, 0);
	for (int k = given(l); k < g.net->ncells; k++) p[k - given(l)] = g.slope[k];
}

static void gb_draw(const Lab *l, LabView *v)
{
	Graph g = graph(l, -1, 0);
	draw_net(v, &g);
	draw_values(v, &g, 0, g.net->n);
	draw_slope_row(v, &g);
	for (int k = 0; k < g.net->ncells; k++) {
		Rect r = slope_box(v, g.net, g.net->cell[k]);
		if (l->play || k < given(l)) lab_number(v, r, g.slope[k], FONT_SERIF_BOLD, GRAY_BLACK);
		else lab_cell(v, l, k - given(l), r, g.slope[k]);
	}
}

const LabDef LAB_GRAPH_BACKWARD = {
	.id = "graph-backward", .levels = 3, .height = 570, .params = PLAY_PARAMS, .nparams = play_nparams, .cells = gb_cells,
	.make = gb_make, .solve = gb_solve, .error = fill_error, .draw = gb_draw,
};

/* ---- graph-mistake */

/* What people write at cell k by mistake. */
static double mistake(const Graph *g, int k, bool other)
{
	int    c = g->net->cell[k], i = c < 0 ? -1 - c : c;
	double out = slope_of(g, i + 1), v = g->val[i], s = g->side[i];
	switch (g->net->op[i]) {
	case OP_MUL: return other ? out + (c < 0 ? v : s) : out * (c < 0 ? s : v); /* added; multiplied by itself */
	case OP_ADD: return out * s;                                               /* treated like a product */
	case OP_RELU: return v > 0 ? out * v : out;                                /* multiplied by the value; not switched off */
	case OP_SUB: return -out;
	default: return other ? v : v * v; /* the 2 forgotten; not differentiated */
	}
}

static void gm_make(Lab *l, uint32_t *rng)
{
	double *t = l->t;
	bool    seen;
	do {
		make_graph(l, l->level == 1 ? NET_LINE : NET_RELU, rng);
		Graph g      = graph(l, -1, 0);
		int   k      = lab_rand(rng, 0, g.net->ncells - 1);
		t[BAD]       = k;
		t[BAD_VALUE] = mistake(&g, k, lab_rand(rng, 0, 1));
		seen         = fabs(t[BAD_VALUE] - g.slope[k]) > 0.5;
	} while (!seen);
	l->p[0] = -1;
}
static int    gm_none(const Lab *l) { return 0; }
static void   gm_solve(const Lab *l, double *p) { p[0] = l->t[BAD]; }
static double gm_error(const Lab *l) { return l->p[0] == l->t[BAD] ? 0 : 9; }
static void   gm_tap(Lab *l, int spot) { l->p[0] = spot; }

static void gm_draw(const Lab *l, LabView *v)
{
	/* once answered, the slopes are corrected and the mistake stays black */
	int   bad = (int) l->t[BAD];
	Graph g   = graph(l, v->locked ? -1 : bad, l->t[BAD_VALUE]);
	draw_net(v, &g);
	draw_values(v, &g, 0, g.net->n);
	draw_slope_row(v, &g);
	for (int k = 0; k < g.net->ncells; k++) {
		Rect r  = slope_box(v, g.net, g.net->cell[k]);
		bool on = k == (v->locked ? bad : (int) l->p[0]);
		canvas_round_rect(v->ui->c, r, dp(v->ui, 12), on ? GRAY_BLACK : GRAY_WHITE, dp(v->ui, 3), on ? GRAY_BLACK : GRAY_MID);
		lab_number(v, r, g.slope[k], FONT_SERIF, on ? GRAY_WHITE : GRAY_BLACK);
		int s = dp(v->ui, 130);
		lab_spot(v, k, rect_make(r.x + (r.w - s) / 2, r.y + (r.h - s) / 2, s, s), false);
	}
}

const LabDef LAB_GRAPH_MISTAKE = {
	.id = "graph-mistake", .levels = 2, .height = 570, .nparams = gm_none, .make = gm_make, .solve = gm_solve, .error = gm_error, .draw = gm_draw, .tap = gm_tap,
};
