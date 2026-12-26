/*
 * content.h - courses, lessons and items, loaded from plain-text files.
 *
 * A course is a folder containing `course.txt` and one `.lesson` file per
 * lesson. The format is documented in docs/content-format.md; the parser
 * reports precise "file:line: message" errors so that contributors can fix
 * mistakes quickly (run `mathlab --check content/`).
 */
#ifndef MB_CONTENT_H
#define MB_CONTENT_H

#include "../expr/expr.h"
#include "../lab/lab.h"
#include "util/util.h"

/* Languages. Course files are written in English; a translation of
 * `03-foo.lesson` lives next to it in `03-foo.fr.lesson`, and of course.txt
 * in `course.fr.txt` (see docs/content-format.md, "Translations"). */
typedef enum { LANG_EN, LANG_FR, LANG_COUNT } Lang;
extern const char *const LANG_CODES[LANG_COUNT]; /* "en", "fr" */

typedef enum {
	ITEM_READ,   /* an explanation card */
	ITEM_STEPS,  /* a worked example revealed one step at a time */
	ITEM_CHOICE, /* multiple choice */
	ITEM_NUMBER, /* type a number on a keypad */
	ITEM_WRITE,  /* work it out on paper, then compare with the solution */
	ITEM_PLAY,   /* a lab to explore: move things and look, no question */
	ITEM_LAB,    /* a lab as an exercise (lab/lab.h): a new problem each time */
	ITEM_ASK,    /* what did you see? No right answer; with a lab to try, or something to do */
} ItemKind;

typedef enum {
	FIG_CURVE,     /* y = f(x) */
	FIG_TANGENT,   /* tangent to f at x0 */
	FIG_POINTS,    /* scatter plot */
	FIG_POINT,     /* one highlighted point with an optional label */
	FIG_LINE,      /* y = a + b x */
	FIG_RESIDUALS, /* vertical gaps between the points and the line y = a + b x */
	FIG_SQUARES,   /* a square on each of those gaps: its area is the squared error */
	FIG_VLINE,     /* dashed vertical guide */
	FIG_HLINE,     /* dashed horizontal guide */
	FIG_HOP,       /* number line: an arrow from a to b */
} FigCmdKind;

typedef struct {
	FigCmdKind kind;
	Expr      *expr;  /* curve, tangent */
	double    *xy;    /* points: x0,y0,x1,y1,... */
	int        npts;
	double     a, b;  /* line/residuals: intercept, slope; tangent: a = x0; point: (a, b) */
	char      *label;
} FigCmd;

#define FIG_BOXES 8 /* columns, or rows, of a cut rectangle */

typedef enum { FIGURE_PLOT, FIGURE_BOXES, FIGURE_NUMBERS } FigureType;

typedef struct {
	FigureType type;
	/* boxes: a rectangle cut in pieces; its sides and its pieces carry formulas */
	double  size[2][FIG_BOXES]; /* widths of the columns, heights of the rows */
	int     nsize[2];
	char  **side[2];            /* above the columns, left of the rows */
	int     nside[2];
	char  **cells;              /* row by row; a leading '*' shades the piece */
	int     ncells;
	/* plot, and number line from xmin to xmax */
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
	const LabDef *lab;  /* ITEM_PLAY, ITEM_LAB */
	int      level;     /* ITEM_LAB: 1 = the easiest */
	char   **hints;
	int      nhints;
	char    *why;       /* shown after answering */
	char    *see;       /* "course-id/lesson-id": the full course to fall back on (NULL: the lesson's) */
} Item;

typedef struct Lesson {
	char *id;      /* unique inside its course */
	char *title;
	char *summary;
	int   minutes;
	char *path;
	char *see;     /* "course-id/lesson-id": the full course that covers this lesson in depth */
	Item *items;
	int   nitems;
	struct Lesson *tr[LANG_COUNT]; /* translations, same items in the same order (NULL: none) */
} Lesson;

typedef struct {
	char *title;
	char *tr_title[LANG_COUNT];
	int   first; /* index of its first lesson */
	int   count;
} Unit;

/* The two sides of Math Lab ("kind:" in course.txt):
 *   full   theory and many exercises, one chapter per topic;
 *   short  one idea per lesson; its "see:" links point at the full side;
 * and
 *   check  no maths: tries the app on this tablet, step by step (debug version only). */
typedef enum { COURSE_FULL, COURSE_SHORT, COURSE_CHECK } CourseKind;

typedef struct {
	char   *id;
	char   *title;
	char   *subtitle;
	char   *tr_title[LANG_COUNT], *tr_subtitle[LANG_COUNT];
	char   *dir;
	Unit   *units;
	int     nunits;
	Lesson *lessons;
	int     nlessons;
	CourseKind kind;
	int     order; /* courses are listed by increasing order, then by folder name */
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
void library_remove_kind(Library *lib, CourseKind kind);
void library_free(Library *lib);
/* Find the lesson a "course-id/lesson-id" reference names. */
bool library_find(const Library *lib, const char *ref, int *course, int *lesson);
/* The full-course reference for an item: its own, or else its lesson's (NULL: none). */
const char *item_see(const Lesson *l, const Item *it);
void course_free(Course *c);
void lesson_free(Lesson *l);

/* Text in a language, falling back to English where there is no translation. */
const Lesson *lesson_in(const Lesson *l, Lang lang);
bool          lesson_has(const Lesson *l, Lang lang); /* English, or a translation exists */
const char   *course_title_in(const Course *c, Lang lang);
const char   *course_subtitle_in(const Course *c, Lang lang);
const char   *unit_title_in(const Unit *u, Lang lang);
Lang          lang_from_code(const char *code); /* LANG_COUNT if unknown */

bool item_is_exercise(const Item *it);
const char *item_kind_name(ItemKind k);
/* Is `input` an acceptable answer to a number item? */
bool item_check_number(const Item *it, const char *input);

#endif
