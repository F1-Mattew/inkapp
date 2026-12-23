/*
 * plot.h - axes and coordinates, shared by the static figures of a lesson
 * (app/figure.c) and the interactive labs (lab.h).
 */
#ifndef MB_PLOT_H
#define MB_PLOT_H

#include "ui/ui.h"

typedef struct {
	Rect   box; /* the plotted area on screen */
	double xmin, xmax, ymin, ymax;
} Plot;

static inline float plot_x(const Plot *p, double x)
{
	return (float) (p->box.x + (x - p->xmin) / (p->xmax - p->xmin) * p->box.w);
}
static inline float plot_y(const Plot *p, double y)
{
	return (float) (p->box.y + p->box.h - (y - p->ymin) / (p->ymax - p->ymin) * p->box.h);
}
/* Back from the screen. */
static inline double plot_wx(const Plot *p, float x) { return p->xmin + (x - p->box.x) / p->box.w * (p->xmax - p->xmin); }
static inline double plot_wy(const Plot *p, float y) { return p->ymin + (p->box.y + p->box.h - y) / p->box.h * (p->ymax - p->ymin); }

void plot_number(char *buf, size_t n, double v); /* "%g" with a real minus sign */
/* Grid, ticks with numbers, and the two axes with arrows; labels may be NULL. */
void plot_axes(UI *ui, const Plot *p, const char *xlabel, const char *ylabel);
/* y = f(x) over the whole width, skipping what is undefined or far outside.
 * dash = length of the dashes in pixels, 0 for a plain line. */
void plot_curve(UI *ui, const Plot *p, double (*f)(const void *arg, double x), const void *arg, int width, int dash, uint8_t v);

#endif
