/*
 * shape.h - shape recognition for hand-drawn strokes.
 *
 * Like the Kobo notebook: draw a shape, keep the pen pressed for a moment,
 * and the stroke snaps to a clean line, angle, triangle, rectangle, ellipse
 * or circle. Pure geometry, no state: easy to test.
 */
#ifndef MB_SHAPE_H
#define MB_SHAPE_H

#include "ink.h"

typedef enum {
	SHAPE_NONE = 0,
	SHAPE_LINE,     /* a straight segment (snapped to horizontal/vertical/45 degrees when close) */
	SHAPE_POLYLINE, /* an open path of 2 to 4 straight segments, such as the axes of a graph */
	SHAPE_TRIANGLE,
	SHAPE_RECT,     /* axis-aligned rectangle */
	SHAPE_QUAD,     /* any other four-sided shape */
	SHAPE_ELLIPSE,
	SHAPE_CIRCLE,
} ShapeKind;

/* Recognise the stroke. On success returns the kind and sets *out to a new
 * array of *nout points (free it with free()); otherwise returns SHAPE_NONE. */
ShapeKind shape_recognize(const InkPoint *pts, int n, InkPoint **out, int *nout);

const char *shape_name(ShapeKind k);

#endif
