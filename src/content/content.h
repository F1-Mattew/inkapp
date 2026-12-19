/*
 * content.h - courses, lessons and items, loaded from plain-text files.
 *
 * A course is a folder containing `course.txt` and one `.lesson` file per
 * lesson. The format is documented in docs/content-format.md; the parser
 * reports precise "file:line: message" errors so that contributors can fix
 * mistakes quickly (run `mathbook --check content/`).
 */
#ifndef MB_CONTENT_H
#define MB_CONTENT_H

#include "../core/expr.h"
#include "../core/util.h"

typedef enum {
	ITEM_READ,   /* an explanation card */
	ITEM_STEPS,  /* a worked example revealed one step at a time */
	ITEM_CHOICE, /* multiple choice */
	ITEM_NUMBER, /* type a number on a keypad */
	ITEM_WRITE,  /* work it out on paper, then compare with the solution */
} ItemKind;

typedef enum {
	FIG_CURVE,     /* y = f(x) */
	FIG_TANGENT,   /* tangent to f at x0 */
	FIG_POINTS,    /* scatter plot */
	FIG_POINT,     /* one highlighted point with an optional label */
	FIG_LINE,      /* y = a + b x */
	FIG_RESIDUALS, /* vertical gaps between the points and the line y = a + b x */
	FIG_VLINE,     /* dashed vertical guide */
	FIG_HLINE,     /* dashed horizontal guide */
} FigCmdKind;

typedef struct {
	FigCmdKind kind;
	Expr      *expr;  /* curve, tangent */
	double    *xy;    /* points: x0,y0,x1,y1,... */
	int        npts;
	double     a, b;  /* line/residuals: intercept, slope; tangent: a = x0; point: (a, b) */
	char      *label;
} FigCmd;

typedef struct {
	double  xmin, xmax, ymin, ymax;
	char   *xlabel, *ylabel;
	int     height; /* in pixels at 300 dpi */
	FigCmd *cmds;
	int     ncmds;
} Figure;

typedef struct {
	char *text;
	bool  correct;
} Choice;

typedef struct {
	ItemKind kind;
	char    *id;
	int      line;      /* source line, for error messages */
	char    *title;     /* optional heading */
	char    *text;      /* card body or exercise question */
	Figure  *figure;
	char   **steps;     /* worked-example steps, or the solution of an exercise */
	int      nsteps;
	Choice  *choices;
	int      nchoices;
	char    *answer;    /* ITEM_NUMBER: expression as written */
	double   answer_value;
	double   tolerance;
	char   **hints;
	int      nhints;
	char    *why;       /* shown after answering */
} Item;

typedef struct {
	char *id;      /* unique inside its course */
	char *title;
	char *summary;
	int   minutes;
	char *path;
	Item *items;
	int   nitems;
} Lesson;

typedef struct {
	char *title;
	int   first; /* index of its first lesson */
	int   count;
} Unit;

typedef struct {
	char   *id;
	char   *title;
	char   *subtitle;
	char   *dir;
	Unit   *units;
	int     nunits;
	Lesson *lessons;
	int     nlessons;
} Course;

typedef struct {
	Course *courses;
	int     ncourses;
} Library;

/* Error list filled by the loaders. */
typedef struct {
	char **msgs;
	int    n;
} ContentErrors;

void content_errors_add(ContentErrors *e, const char *file, int line, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
void content_errors_free(ContentErrors *e);

/* Parse one lesson from text (used by tests) or from a file. */
bool lesson_parse(Lesson *out, const char *text, const char *filename, ContentErrors *errs);
bool course_load(Course *out, const char *dir, ContentErrors *errs);
/* Load every course found in sub-folders of root. */
bool library_load(Library *lib, const char *root, ContentErrors *errs);
void library_free(Library *lib);
void course_free(Course *c);
void lesson_free(Lesson *l);

bool item_is_exercise(const Item *it);
const char *item_kind_name(ItemKind k);
/* Is `input` an acceptable answer to a number item? */
bool item_check_number(const Item *it, const char *input);

#endif
