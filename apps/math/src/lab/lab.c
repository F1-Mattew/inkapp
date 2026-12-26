/* lab.c - see lab.h */
#include "lab.h"
#include "gfx/richtext.h"
#include "labs.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const LabDef *const LABS[] = { &LAB_AREA, &LAB_SUM, &LAB_MACHINE, &LAB_MATCH_LINE, &LAB_RATE, &LAB_MATCH_CURVE, &LAB_GROWTH, &LAB_LOGS,
	                           &LAB_FREQUENCIES, &LAB_CASES, &LAB_BALANCE, &LAB_SPREAD, &LAB_BELL, &LAB_BELL_AREA,
	                           &LAB_COMBINE, &LAB_DOT, &LAB_PROJECTION, &LAB_MATRIX_GRID, &LAB_MATRIX_POINT, &LAB_COMPOSE,
	                           &LAB_DETERMINANT, &LAB_INVERSE, &LAB_EIGEN, &LAB_LAYER,
	                           &LAB_SECANT, &LAB_TANGENT, &LAB_SLOPE_CURVE, &LAB_MINIMUM, &LAB_RULES, &LAB_CHAIN,
	                           &LAB_PARTIAL, &LAB_GRADIENT_ARROW, &LAB_STEEPEST, &LAB_DIRECTIONAL, &LAB_JACOBIAN,
	                           &LAB_FIT_LINE, &LAB_DESCENT_STEP, &LAB_DESCENT_RATE, &LAB_BATCH, &LAB_MOMENTUM, &LAB_ADAM,
	                           &LAB_GRAPH_FORWARD, &LAB_GRAPH_BACKWARD, &LAB_GRAPH_MISTAKE,
	                           &LAB_NEURON, &LAB_RELU, &LAB_SOFTMAX, &LAB_TRAIN, &LAB_OVERFIT,
	                           &LAB_CONVOLUTION, &LAB_WHICH_KERNEL, &LAB_POOLING };
const int LAB_COUNT = (int) MB_ARRAY_LEN(LABS);

const LabDef *lab_find(const char *id)
{
	for (int i = 0; i < LAB_COUNT; i++)
		if (!strcmp(LABS[i]->id, id)) return LABS[i];
	return NULL;
}

/* ---- problems -------------------------------------------------------------- */

static uint32_t rand_next(uint32_t *s) /* xorshift32 */
{
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s;
}
int lab_rand(uint32_t *rng, int lo, int hi) { return lo + (int) (rand_next(rng) >> 8) % (hi - lo + 1); }
int lab_rand_nz(uint32_t *rng, int lo, int hi)
{
	int v;
	do v = lab_rand(rng, lo, hi);
	while (v == 0);
	return v;
}

void lab_new(Lab *l, const LabDef *def, int level, uint32_t seed, bool play)
{
	*l = (Lab) { .def = def, .level = MB_CLAMP(level, 1, def->levels), .seed = seed, .play = play };
	uint32_t rng = seed * 2654435761u + (uint32_t) l->level * 40503u;
	if (!rng) rng = 1;
	for (int i = 0; i < 4; i++) rand_next(&rng);
	do {
		def->make(l, &rng);
		for (int i = 0; i < lab_cells(l); i++) l->p[i] = NAN;
	} while (!play && lab_right(l)); /* never start on the answer */
}

bool lab_right(const Lab *l) { return l->def->error(l) <= 1.0; }

double lab_snap(double v, const LabParam *p)
{
	v = p->min + round((v - p->min) / p->step) * p->step;
	v = MB_CLAMP(v, p->min, p->max);
	return fabs(v) < 1e-9 ? 0 : v;
}

bool lab_step(Lab *l, int param, int dir)
{
	const LabParam *q   = &l->def->params[param];
	double          old = l->p[param];
	l->p[param]         = lab_snap(old + dir * q->step, q);
	return fabs(l->p[param] - old) > q->step / 2;
}

void lab_param_text(const Lab *l, int param, char *buf, size_t n)
{
	if (l->def->show) l->def->show(l, param, buf, n);
	else plot_number(buf, n, l->p[param]);
}

/* ---- cells ------------------------------------------------------------------ */

int lab_cells(const Lab *l) { return l->def && l->def->cells ? l->def->cells(l) : 0; }

int lab_blank(const Lab *l)
{
	int n = lab_cells(l);
	for (int i = 0; i < n; i++)
		if (isnan(l->p[(l->cell + i) % n])) return (l->cell + i) % n;
	return -1;
}

unsigned lab_wrong_cells(const Lab *l)
{
	double   p[LAB_P];
	unsigned w = 0;
	l->def->solve(l, p);
	for (int i = 0; i < lab_cells(l); i++)
		if (!(fabs(l->p[i] - p[i]) < 0.006)) w |= 1u << i; /* also true for NAN */
	return w;
}

double lab_cells_error(const Lab *l) { return lab_wrong_cells(l) ? 2 : 0; }

/* ---- saving ----------------------------------------------------------------- */

/* "id level seed play p0 p1 ..." */
void lab_save(const Lab *l, char *buf, size_t n)
{
	size_t len = (size_t) snprintf(buf, n, "%s %d %u %d", l->def->id, l->level, l->seed, l->play);
	for (int i = 0; i < LAB_P && len < n; i++) len += (size_t) snprintf(buf + len, n - len, " %.6g", l->p[i]);
}

bool lab_load(Lab *l, const char *text)
{
	char     id[64];
	int      level, play, used = 0;
	unsigned seed;
	if (sscanf(text, "%63s %d %u %d%n", id, &level, &seed, &play, &used) != 4) return false;
	const LabDef *d = lab_find(id);
	if (!d) return false;
	lab_new(l, d, level, seed, play != 0);
	for (int i = 0; i < LAB_P; i++) {
		char  *end;
		double v = strtod(text + used, &end);
		const LabParam *q = &d->params[i];
		if (end == text + used) return false;
		/* wild numbers come from a damaged file; NaN is an empty cell */
		if (isnan(v) ? i >= lab_cells(l) : fabs(v) > 1e6) return false;
		if (q->max > q->min) v = MB_CLAMP(v, q->min, q->max);
		l->p[i] = v;
		used    = (int) (end - text);
	}
	return true;
}

/* ---- view -------------------------------------------------------------------- */

void lab_draw(const Lab *l, LabView *v, UI *ui, Rect r, bool reveal, bool locked)
{
	*v       = (LabView) { .ui = ui, .reveal = reveal, .locked = locked };
	v->plot.box = rect_inset(r, dp(ui, 14));
	Rect old = ui->c->clip;
	canvas_round_rect(ui->c, r, dp(ui, 14), GRAY_WHITE, dp(ui, 2), GRAY_LIGHT);
	canvas_set_clip(ui->c, rect_intersect(rect_inset(r, dp(ui, 4)), old));
	l->def->draw(l, v);
	/* the level, as dots in the top right corner */
	int n = l->play ? 0 : l->def->levels;
	if (n > 1) canvas_fill_rect(ui->c, rect_make(r.x + r.w - dp(ui, 22) - n * dp(ui, 30), r.y + dp(ui, 10), n * dp(ui, 30) + dp(ui, 12), dp(ui, 40)), GRAY_WHITE);
	for (int i = 0; n > 1 && i < n; i++) {
		float x = (float) (r.x + r.w - dp(ui, 30) - (l->def->levels - 1 - i) * dp(ui, 30)), y = (float) (r.y + dp(ui, 30));
		canvas_disc(ui->c, x, y, (float) dp(ui, 9), GRAY_DARK);
		if (i >= l->level) canvas_disc(ui->c, x, y, (float) dp(ui, 6), GRAY_WHITE);
	}
	ui->c->clip = old;
}

#define GRIP   24 /* radius of a round handle, with its white edge */
#define UNSURE 30 /* 2.5 mm: a handle nearer to the pen than the others by this much is the one meant */

int lab_spot_at(const LabView *v, int x, int y)
{
	int  best = -1;
	long bd   = 0;
	for (int i = 0; i < v->nspots; i++) {
		Rect r = v->spots[i].r;
		if (!rect_contains(r, x, y)) continue;
		long dx = x - (r.x + r.w / 2), dy = y - (r.y + r.h / 2), d = dx * dx + dy * dy;
		if (best < 0 || d < bd) best = i, bd = d;
	}
	return best;
}

static double from_centre(const LabSpot *s, int x, int y) { return hypot(s->r.x + s->r.w / 2 - x, s->r.y + s->r.h / 2 - y); }

/* Another handle is about as near to the pen as this one: nobody aims that well. */
static bool as_near(const LabView *v, int spot, int other, int x, int y)
{
	const LabSpot *a = &v->spots[spot], *b = &v->spots[other];
	return spot != other && a->drag && b->drag && rect_contains(b->r, x, y) &&
	       from_centre(b, x, y) - from_centre(a, x, y) < dp(v->ui, UNSURE);
}

bool lab_spot_unsure(const LabView *v, int spot, int x, int y)
{
	for (int i = 0; i < v->nspots; i++)
		if (as_near(v, spot, i, x, y)) return true;
	return false;
}

int lab_spot_pulled(const LabView *v, int x, int y, int dx, int dy)
{
	int  near = lab_spot_at(v, x, y), best = near;
	long far  = 0;
	for (int i = 0; near >= 0 && i < v->nspots; i++) {
		if (!as_near(v, near, i, x, y)) continue;
		const Rect *a = &v->spots[near].r, *b = &v->spots[i].r;
		long along = (long) (b->x - a->x) * dx + (long) (b->y - a->y) * dy;
		if (along > far) best = i, far = along;
	}
	return best;
}

void lab_plot(LabView *v, double xmin, double xmax, double ymin, double ymax)
{
	v->plot.xmin = xmin;
	v->plot.xmax = xmax;
	v->plot.ymin = ymin;
	v->plot.ymax = ymax;
}

void lab_plot_square(LabView *v, double unit)
{
	double hx = v->plot.box.w / (2.0 * dp(v->ui, (int) unit)), hy = v->plot.box.h / (2.0 * dp(v->ui, (int) unit));
	lab_plot(v, -hx, hx, -hy, hy);
}

void lab_plot_page(LabView *v)
{
	double u = dp(v->ui, 1000) / 1000.0;
	lab_plot(v, 0, v->plot.box.w / u, v->plot.box.h / u, 0);
}

void lab_spot(LabView *v, int id, Rect r, bool drag)
{
	if (v->nspots < LAB_SPOTS && !v->locked) v->spots[v->nspots++] = (LabSpot) { id, drag, r };
}

static void spot(LabView *v, int id, double x, double y, bool drag)
{
	int s = dp(v->ui, 130);
	lab_spot(v, id, rect_make((int) plot_x(&v->plot, x) - s / 2, (int) plot_y(&v->plot, y) - s / 2, s, s), drag);
}

void lab_handle(LabView *v, int id, double x, double y)
{
	Canvas *c = v->ui->c;
	float   X = plot_x(&v->plot, x), Y = plot_y(&v->plot, y);
	canvas_disc(c, X, Y, (float) dp(v->ui, GRIP), GRAY_WHITE);
	canvas_disc(c, X, Y, (float) dp(v->ui, 20), GRAY_BLACK);
	if (!v->locked) canvas_disc(c, X, Y, (float) dp(v->ui, 9), GRAY_WHITE);
	spot(v, id, x, y, true);
}

void lab_tap_spot(LabView *v, int id, double x, double y) { spot(v, id, x, y, false); }

void lab_arrow(LabView *v, double x0, double y0, double x1, double y1, int width, uint8_t shade)
{
	Canvas *c  = v->ui->c;
	float   X0 = plot_x(&v->plot, x0), Y0 = plot_y(&v->plot, y0), X1 = plot_x(&v->plot, x1), Y1 = plot_y(&v->plot, y1);
	float   dx = X1 - X0, dy = Y1 - Y0, len = sqrtf(dx * dx + dy * dy), w = (float) dp(v->ui, width);
	canvas_line(c, X0, Y0, X1, Y1, w, shade);
	if (len < 1) return;
	float h = MB_MIN((float) dp(v->ui, 30), len * 0.6f), ux = dx / len, uy = dy / len;
	canvas_line(c, X1, Y1, X1 - h * ux + h * 0.5f * uy, Y1 - h * uy - h * 0.5f * ux, w, shade);
	canvas_line(c, X1, Y1, X1 - h * ux - h * 0.5f * uy, Y1 - h * uy + h * 0.5f * ux, w, shade);
}

void lab_text(LabView *v, double x, double y, int dx, int dy, FontStyle f, const char *text)
{
	UI   *ui = v->ui;
	int   px = dp(ui, FS_LABEL);
	float w  = text_width(f, px, text), X = plot_x(&v->plot, x) + (float) dp(ui, dx) - w / 2;
	int   Y  = (int) plot_y(&v->plot, y) + dp(ui, dy) + px * 35 / 100;
	Rect  b  = rect_inset(v->plot.box, dp(ui, 8));
	X        = MB_CLAMP(X, (float) b.x, (float) (b.x + b.w) - w);
	Y        = MB_CLAMP(Y, b.y + px, b.y + b.h - dp(ui, 6));
	canvas_fill_rect(ui->c, rect_make((int) X - 3, Y - px * 8 / 10, (int) w + 6, px), GRAY_WHITE);
	draw_text(ui->c, f, px, X, Y, text, GRAY_BLACK);
}

void lab_math(LabView *v, const char *tex)
{
	UI       *ui = v->ui;
	RichStyle st = { .px = dp(ui, FS_BODY), .font = FONT_SERIF, .width = v->plot.box.w * 3 / 4 };
	RichText *rt = rich_layout(tex, st, NULL);
	if (!rt) return;
	int x = v->plot.box.x + dp(ui, 24), y = v->plot.box.y + dp(ui, 14);
	canvas_fill_rect(ui->c, rect_make(x - dp(ui, 8), y - dp(ui, 4), rich_width(rt) + dp(ui, 16), rich_height(rt) + dp(ui, 8)), GRAY_WHITE);
	rich_draw(ui->c, rt, x, y, GRAY_BLACK);
	rich_free(rt);
}

Rect lab_box(const LabView *v, double cx, double cy, double w, double h)
{
	int W = dp(v->ui, (int) w), H = dp(v->ui, (int) h);
	return rect_make((int) plot_x(&v->plot, cx) - W / 2, (int) plot_y(&v->plot, cy) - H / 2, W, H);
}

void lab_number(LabView *v, Rect r, double value, FontStyle f, uint8_t shade)
{
	char buf[24];
	plot_number(buf, sizeof buf, round(value * 1000) / 1000);
	draw_text_centered(v->ui->c, f, dp(v->ui, FS_BODY), r, buf, shade);
}

void lab_label(LabView *v, double cx, double cy, const char *tex)
{
	RichStyle st = { .px = dp(v->ui, FS_BODY), .font = FONT_SERIF, .width = v->plot.box.w };
	RichText *rt = rich_layout(tex, st, NULL);
	if (!rt) return;
	rich_draw(v->ui->c, rt, (int) plot_x(&v->plot, cx) - rich_width(rt) / 2, (int) plot_y(&v->plot, cy) - rich_height(rt) / 2, GRAY_BLACK);
	rich_free(rt);
}

void lab_cell(LabView *v, const Lab *l, int k, Rect r, double right)
{
	UI  *ui    = v->ui;
	bool on    = l->cell == k + 1 && !v->locked;
	bool miss  = v->reveal && !(fabs(l->p[k] - right) < 0.006); /* the learner had it wrong: stands out */
	bool wrong = !v->locked && (l->wrong >> k & 1);
	canvas_round_rect(ui->c, r, dp(ui, 12), GRAY_WHITE, dp(ui, on || miss ? 6 : 3), on || miss ? GRAY_BLACK : GRAY_MID);
	if (on && l->typing[0]) {
		char shown[24]; /* with a real minus sign */
		bool neg = l->typing[0] == '-';
		snprintf(shown, sizeof shown, "%s%s", neg ? "\xE2\x88\x92" : "", l->typing + neg);
		draw_text_centered(ui->c, FONT_SERIF, dp(ui, FS_BODY), r, shown, GRAY_BLACK);
	}
	else if (v->reveal) lab_number(v, r, right, miss ? FONT_SERIF_BOLD : FONT_SERIF, GRAY_BLACK);
	else if (!isnan(l->p[k])) lab_number(v, r, l->p[k], FONT_SERIF, wrong ? GRAY_MID : GRAY_BLACK);
	if (wrong) canvas_line(ui->c, (float) r.x + 6, (float) (r.y + r.h - 6), (float) (r.x + r.w - 6), (float) r.y + 6, (float) dp(ui, 4), GRAY_BLACK);
	int s = dp(ui, 130), w = MB_MAX(s, r.w), h = MB_MAX(s, r.h);
	lab_spot(v, k, rect_make(r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, w, h), false);
}

void lab_sum(char *buf, size_t n, const double *c, const char *const *what, int count)
{
	size_t k = 0;
	for (int i = 0; i < count && k < n; i++) {
		if (!c[i]) continue;
		const char *sign = c[i] < 0 ? (k ? " - " : "-") : k ? " + " : "";
		double      a    = fabs(c[i]);
		k += a == 1 && what[i][0] ? (size_t) snprintf(buf + k, n - k, "%s%s", sign, what[i]) : (size_t) snprintf(buf + k, n - k, "%s%g%s", sign, a, what[i]);
	}
	if (!k) snprintf(buf, n, "0");
}

/* Marching squares. Every other line is drawn stronger, like on a map. */
void lab_contours(LabView *v, double (*f)(const Lab *l, double x, double y), const Lab *l, double lo, double step, int n)
{
	enum { NX = 72, NY = 40 };
	static float g[NY + 1][NX + 1];
	const Plot  *p  = &v->plot;
	double       dx = (p->xmax - p->xmin) / NX, dy = (p->ymax - p->ymin) / NY;
	for (int j = 0; j <= NY; j++)
		for (int i = 0; i <= NX; i++) g[j][i] = (float) f(l, p->xmin + i * dx, p->ymin + j * dy);
	for (int k = 0; k < n; k++) {
		float   h  = (float) (lo + k * step);
		float   w  = (float) dp(v->ui, k % 2 ? 2 : 3);
		uint8_t sh = k % 2 ? GRAY_MID : GRAY_DARK;
		for (int j = 0; j < NY; j++)
			for (int i = 0; i < NX; i++) {
				/* where the line crosses each side of the cell */
				float a = g[j][i], b = g[j][i + 1], c = g[j + 1][i + 1], d = g[j + 1][i];
				float X[4], Y[4];
				int   m = 0;
				if ((a < h) != (b < h)) X[m] = (float) i + (h - a) / (b - a), Y[m++] = (float) j;
				if ((b < h) != (c < h)) X[m] = (float) i + 1, Y[m++] = (float) j + (h - b) / (c - b);
				if ((d < h) != (c < h)) X[m] = (float) i + (h - d) / (c - d), Y[m++] = (float) j + 1;
				if ((a < h) != (d < h)) X[m] = (float) i, Y[m++] = (float) j + (h - a) / (d - a);
				for (int q = 0; q + 1 < m; q += 2)
					canvas_line(v->ui->c, plot_x(p, p->xmin + X[q] * dx), plot_y(p, p->ymin + Y[q] * dy),
					            plot_x(p, p->xmin + X[q + 1] * dx), plot_y(p, p->ymin + Y[q + 1] * dy), w, sh);
			}
	}
}
