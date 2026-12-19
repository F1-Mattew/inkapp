/* figure.h - draws the small plots attached to items (curves, scatter plots, tangents). */
#ifndef MB_FIGURE_H
#define MB_FIGURE_H

#include "../content/content.h"
#include "../ui/ui.h"

/* Draw the figure centred in a box of width w at (x, y). Returns the height used. */
int figure_draw(UI *ui, const Figure *f, int x, int y, int w);
int figure_height(const UI *ui, const Figure *f);

#endif
