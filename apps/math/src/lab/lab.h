/*
 * lab.h - interactive exercises: drag, step and tap instead of typing.
 *
 * A lab is one kind of problem ("move the curve onto the dashed one"). A
 * problem is a lab + a level + a seed: the same three always give the same
 * problem, so a session replays exactly and there is no list of exercises
 * to run out of.
 *
 * What the learner sets is a few numbers, p[]. They change by dragging a
 * handle in the view, with the -/+ steppers under it, or by typing into the
 * cells of the view (a cell not filled yet is NAN). The lab draws the
 * view from p[] and says how far p[] is from right. Everything else (tries,
 * hints, scores, the course to fall back on) is the lesson screen's job.
 *
 * Views hold numbers and one-letter names only, never words, so they need no
 * translation. Labs know nothing of the app: they are tested on their own.
 */
#ifndef MB_LAB_H
#define MB_LAB_H

#include "plot.h"

#define LAB_P     6
#define LAB_T     40
#define LAB_SPOTS 16

typedef struct LabDef LabDef;

typedef struct {
	const LabDef *def;
	int           level; /* 1..def->levels */
	uint32_t      seed;
	bool          play;  /* no question: move things and look */
	bool          shown; /* a blind problem just checked: show what the answer gives */
	double        p[LAB_P]; /* what the learner sets */
	double        t[LAB_T]; /* the problem, made from the seed */
	int           cell;     /* the cell being typed into + 1, 0 = none */
	char          typing[12];
	unsigned      wrong;    /* cells found wrong by the last check, and not touched since */
} Lab;

/* One adjustable number, with -/+ buttons under the view. */
typedef struct {
	const char *name; /* one letter */
	double      min, max, step;
} LabParam;

/* Something in the view that answers to the pen or the finger. */
typedef struct {
	int  id;
	bool drag; /* else a tap */
	Rect r;
} LabSpot;

typedef struct {
	UI     *ui;
	Plot    plot;
	bool    reveal; /* show the right answer */
	bool    locked; /* answered: nothing can be moved */
	LabSpot spots[LAB_SPOTS];
	int     nspots;
} LabView;

struct LabDef {
	const char *id;     /* named by "lab:" in lesson files and in data/mastery.txt: never change it */
	int         levels;
	int         height; /* of the view, at 300 dpi */
	LabParam    params[LAB_P];
	int  (*nparams)(const Lab *l); /* how many of params[] can be stepped */
	int  (*cells)(const Lab *l);   /* how many of p[] are typed; NULL: none */
	void (*show)(const Lab *l, int param, char *buf, size_t n); /* its value as text; NULL: the number */
	void (*make)(Lab *l, uint32_t *rng);          /* t[] and the starting p[] */
	void (*solve)(const Lab *l, double *p);       /* a right answer */
	double (*error)(const Lab *l);                /* 0 = exact, up to 1 = accepted */
	void (*draw)(const Lab *l, LabView *v);       /* also registers the spots */
	void (*drag)(Lab *l, int spot, double x, double y); /* to this place, in plot units */
	void (*tap)(Lab *l, int spot);
};

/* The labs, by id. */
extern const LabDef *const LABS[];
extern const int           LAB_COUNT;
const LabDef              *lab_find(const char *id); /* NULL if unknown */

void lab_param_text(const Lab *l, int param, char *buf, size_t n);

void lab_new(Lab *l, const LabDef *def, int level, uint32_t seed, bool play);
bool lab_right(const Lab *l);
bool lab_step(Lab *l, int param, int dir); /* one step up or down; false at the end of the range */

int      lab_cells(const Lab *l);
int      lab_blank(const Lab *l);       /* the next empty cell after the current one, -1 if none */
unsigned lab_wrong_cells(const Lab *l); /* one bit per cell */
double   lab_cells_error(const Lab *l); /* .error of a lab with cells */

/* The lab as one line of text, to save it; false if the text is not one. */
void lab_save(const Lab *l, char *buf, size_t n);
bool lab_load(Lab *l, const char *text);

/* Draw the view in r. Fills v, whose spots then answer lab_spot_at(). */
void lab_draw(const Lab *l, LabView *v, UI *ui, Rect r, bool reveal, bool locked);
int  lab_spot_at(const LabView *v, int x, int y); /* index of the nearest spot, -1 if none */
/* The nearest one, or the handle meant among those that touch it: put down at
 * x, y, the pen went dx, dy, and pulls the one on that side. */
int  lab_spot_pulled(const LabView *v, int x, int y, int dx, int dy);
bool lab_spots_touch(const LabView *v, int spot); /* another handle touches this one */

/* ---- for the labs ------------------------------------------------------- */

int    lab_rand(uint32_t *rng, int lo, int hi); /* lo..hi, both included */
int    lab_rand_nz(uint32_t *rng, int lo, int hi); /* the same, never 0 */
double lab_snap(double v, const LabParam *p);
void   lab_plot(LabView *v, double xmin, double xmax, double ymin, double ymax);
void   lab_plot_square(LabView *v, double unit); /* same unit on both axes, origin in the middle */
void   lab_handle(LabView *v, int id, double x, double y); /* a round grip, 9 mm to the finger */
void   lab_tap_spot(LabView *v, int id, double x, double y);
void   lab_spot(LabView *v, int id, Rect r, bool drag); /* on screen */
/* For labs made of boxes and numbers: one unit = one dp, y goes down. */
void   lab_plot_page(LabView *v);
Rect   lab_box(const LabView *v, double cx, double cy, double w, double h); /* on screen */
void   lab_number(LabView *v, Rect r, double value, FontStyle f, uint8_t shade);
void   lab_label(LabView *v, double cx, double cy, const char *tex); /* centred */
void   lab_cell(LabView *v, const Lab *l, int k, Rect r, double right); /* p[k], to type; right = its value */
void   lab_arrow(LabView *v, double x0, double y0, double x1, double y1, int width, uint8_t shade);
void   lab_text(LabView *v, double x, double y, int dx, int dy, FontStyle f, const char *text); /* on white, offset in dp */
void   lab_math(LabView *v, const char *tex); /* a formula in the top left corner */
/* c0 what0 + c1 what1 + ... as one writes it: "3x^2 - x + 1". An empty what is for a number alone. */
void   lab_sum(char *buf, size_t n, const double *c, const char *const *what, int count);
/* Lines of equal height of f, from lo by step, n of them. */
void   lab_contours(LabView *v, double (*f)(const Lab *l, double x, double y), const Lab *l, double lo, double step, int n);

#endif
