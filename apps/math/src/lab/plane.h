/*
 * plane.h - pictures of the plane shared by the labs on vectors and matrices.
 *
 * A matrix is four numbers m = {a, b, c, d}, the images of i and j are its
 * columns (a, c) and (b, d). o is where the origin lands, NULL if it stays.
 */
#ifndef MB_PLANE_H
#define MB_PLANE_H

#include "lab.h"

void plane_tex(char *buf, size_t n, const double *m, const double *vec); /* "\\mat{...}\\,\\mat{...}", vec may be NULL */
void plane_matrix(LabView *v, const double *m, const double *vec);       /* the same, in the top left corner */
void plane_grid(LabView *v);
void plane_moved(LabView *v, const double *m, const double *o, uint8_t shade); /* the grid after the move */
void plane_letter(LabView *v, const double *m, const double *o, bool dashed, uint8_t shade); /* the unit square with an F in it */
void plane_name(LabView *v, double x, double y, const char *name); /* beside the tip of an arrow */
void plane_part(LabView *v, Rect whole, int k, int n, double top, double unit); /* the k-th of n small planes side by side, top = 0..1 */

static inline double plane_det(const double *m) { return m[0] * m[3] - m[1] * m[2]; }
static inline void   plane_apply(const double *m, double x, double y, double *out) { out[0] = m[0] * x + m[1] * y, out[1] = m[2] * x + m[3] * y; }
static inline void   plane_product(const double *a, const double *b, double *ab) /* first b, then a */
{
	ab[0] = a[0] * b[0] + a[1] * b[2], ab[1] = a[0] * b[1] + a[1] * b[3];
	ab[2] = a[2] * b[0] + a[3] * b[2], ab[3] = a[2] * b[1] + a[3] * b[3];
}

#endif
