/*
 * math.h - a small TeX-like formula engine.
 *
 * Content authors write formulas with a familiar LaTeX subset, for example
 *   \hat{b}_1 = \frac{\sum (x_i - \bar{x})(y_i - \bar{y})}{\sum (x_i - \bar{x})^2}
 * The engine parses the formula into a tree, lays it out into boxes and
 * draws it with the app fonts. See docs/content-format.md for the full list
 * of supported commands.
 */
#ifndef MB_MATH_H
#define MB_MATH_H

#include "canvas.h"

typedef struct MathNode MathNode;

typedef struct {
	int w;    /* advance width */
	int asc;  /* height above the baseline */
	int desc; /* depth below the baseline */
} MathBox;

/* Parse a formula. On error returns NULL and, if err is not NULL, sets *err
 * to a newly allocated message. */
MathNode *math_parse(const char *tex, char **err);
void      math_free(MathNode *n);
/* Lay out at a pixel size; display=true for stand-alone formulas ($$...$$). */
MathBox math_layout(MathNode *n, int px, bool display);
/* Draw a laid-out formula with its baseline at (x, baseline). */
void math_draw(Canvas *c, const MathNode *n, int x, int baseline, uint8_t v);

#endif
