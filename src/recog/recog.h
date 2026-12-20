/*
 * recog.h - handwriting recognition for maths, fully offline and in C.
 *
 * The Kobo Advanced Notebook converts handwriting with MyScript, a licensed
 * engine we cannot use. This is our own, much smaller engine:
 *
 *   1. features.c   turns a group of strokes into a fixed-size feature
 *                   vector (stroke direction maps, ink map, shape numbers);
 *   2. classify.c   a small neural network (weights in model_data.h, trained
 *                   offline with tools/recog/train.py on CROHME) gives the
 *                   probability of each symbol, plus a "junk" class for
 *                   groups of strokes that are not one symbol;
 *   3. segment.c    groups the strokes of an expression into symbols by
 *                   dynamic programming over the writing order;
 *   4. layout.c     reads the 2-D layout (superscripts, subscripts,
 *                   fractions, square roots) and writes LaTeX that the
 *                   formula engine (gfx/math.c) can typeset.
 *
 * Coordinates are in any unit: everything is normalised by the size of the
 * writing.
 */
#ifndef MB_RECOG_H
#define MB_RECOG_H

#include <stdbool.h>

typedef struct {
	float x, y;
} RPoint;

typedef struct {
	const RPoint *pts;
	int           n;
} RStroke;

/* ---- features ---- */
#define RECOG_GRID   16 /* ink map */
#define RECOG_DGRID  8  /* direction maps (4 orientations) */
#define RECOG_NEXTRA 8
#define RECOG_NFEAT  (RECOG_GRID * RECOG_GRID + 4 * RECOG_DGRID * RECOG_DGRID + RECOG_NEXTRA)

/* Reference size of a piece of writing: the median stroke height. */
float recog_ref_height(const RStroke *s, int ns);
/* Features of one symbol made of strokes s[0..ns-1]; ref = recog_ref_height
 * of the whole expression. Returns RECOG_NFEAT. */
int recog_features(const RStroke *s, int ns, float ref, float *out);

/* ---- classifier ---- */
int         recog_class_count(void);
const char *recog_class_name(int k); /* LaTeX token, "junk" for the junk class */
int         recog_junk_class(void);
/* Fills probs[recog_class_count()] and returns the most likely class. */
int recog_classify(const float *feat, float *probs);

/* ---- expressions ---- */
#define RECOG_MAX_GROUP 4 /* strokes per symbol */

typedef struct {
	int   cls;
	float prob;
	int   alt; /* second choice, used with the context (a digit next to digits) */
	float alt_prob;
	float x0, y0, x1, y1;
	int   strokes[RECOG_MAX_GROUP];
	int   ns;
} RSymbol;

/* Groups strokes (in writing order) into symbols. Returns the count written
 * to out (at most max). */
int recog_segment(const RStroke *s, int ns, RSymbol *out, int max);
/* LaTeX for recognised symbols (malloc'ed). */
char *recog_layout(const RSymbol *sym, int n);
/* Whole pipeline: strokes to LaTeX (malloc'ed, "" when nothing is found). */
char *recog_expression(const RStroke *s, int ns);

/* ---- text ---- */
/* One line of handwritten text: its characters and the strokes it used. */
typedef struct {
	char  *text;     /* UTF-8, malloc'ed */
	int   *strokes;  /* indices into the strokes given, malloc'ed */
	int    nstrokes;
	float  height;   /* typical height of a tall letter, in input units */
} RTextLine;

/* Print handwriting (separate letters, not joined-up writing) to text,
 * line by line. Uses the same symbol classifier, limited to letters, digits
 * and punctuation. Returns the number of lines written to out. */
int  recog_text(const RStroke *s, int ns, RTextLine *out, int max);
void recog_text_free(RTextLine *lines, int n);

#endif
