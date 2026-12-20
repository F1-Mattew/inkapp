/*
 * ink.h - handwriting on scratch pages: strokes, eraser, undo/redo, files.
 *
 * This mirrors the Kobo Advanced Notebook: five pens (ballpoint, fountain,
 * calligraphy, brush, highlighter) in five sizes and the notebook colours,
 * a stroke eraser and a precise eraser, a lasso to move, resize or delete,
 * undo/redo, clear page and several pages per exercise.
 *
 * Strokes are never deleted while a page is open: erasing hides them (and
 * the precise eraser adds the remaining pieces as new strokes), so undo is
 * trivial and stroke indexes never move. Hidden strokes are dropped when
 * saving.
 */
#ifndef MB_INK_H
#define MB_INK_H

#include "../gfx/canvas.h"

typedef struct {
	int16_t x, y;
	uint8_t p; /* pressure 0..255 */
} InkPoint;

/* The pens of the Kobo Advanced Notebook, in its menu order. */
typedef enum {
	INK_BALLPOINT = 0, /* constant width */
	INK_FOUNTAIN,      /* width follows pressure */
	INK_CALLIGRAPHY,   /* width follows pressure and direction (45 degree nib) */
	INK_BRUSH,         /* wide range of widths with pressure */
	INK_HIGHLIGHTER,   /* constant width, translucent, under the pen ink */
	INK_PEN_COUNT,
	INK_TEXT = 8 /* not a pen: handwriting converted to a typeset formula */
} InkPen;

typedef struct {
	InkPoint *pts;
	int       n, cap;
	uint8_t   width; /* nominal width in pixels */
	uint8_t   pen;   /* InkPen */
	uint8_t   color; /* pen colour (0..9) or highlighter colour (0..4), see palette.h */
	bool      hidden;
	Rect      bbox;
	char     *tex; /* INK_TEXT: the formula (LaTeX); pts[0], pts[1] = its box; width = font size */
} Stroke;

/* One undoable step: strokes that appeared and strokes that disappeared.
 * (Drawing adds one; the stroke eraser hides some; the precise eraser hides
 * strokes and adds the pieces that remain; moving with the lasso does both.) */
typedef struct {
	int *add, nadd;
	int *hide, nhide;
} InkOp;

typedef struct {
	Stroke *strokes;
	int     n, cap;
	InkOp  *undo, *redo;
	int     nundo, nredo;
	InkOp   pending; /* the eraser gesture in progress */
} InkPage;

typedef struct {
	InkPage *pages;
	int      npages;
	int      cur;
	bool     dirty; /* changed since load/save */
} InkDoc;

#define INK_MAX_PAGES 20

InkDoc  *ink_new(void);
void     ink_free(InkDoc *d);
InkPage *ink_page(InkDoc *d);
bool     ink_add_page(InkDoc *d); /* appends and switches to it */
bool     ink_is_empty(const InkDoc *d);

/* Drawing a stroke. Returns the dirty rect of the newest segment. */
Stroke *ink_stroke_begin(InkDoc *d, int width); /* fountain pen, black */
Stroke *ink_stroke_begin_pen(InkDoc *d, int width, InkPen pen, int color);
Rect    ink_stroke_add(InkDoc *d, int x, int y, int pressure);
/* Replace the points of the stroke in progress (shape recognition).
 * Returns the area to repaint (old and new shape). */
Rect    ink_stroke_replace(InkDoc *d, const InkPoint *pts, int n);
void    ink_stroke_end(InkDoc *d);

/* Erasing: one gesture (pen down..up) is one undo step. Returns the dirty area. */
/* Stroke eraser: hides every stroke the eraser path touches. */
Rect ink_erase_segment(InkDoc *d, int x0, int y0, int x1, int y1, int radius);
/* Precise eraser: removes only the parts of strokes under the eraser. */
Rect ink_erase_precise(InkDoc *d, int x0, int y0, int x1, int y1, int radius);
void ink_erase_end(InkDoc *d); /* ends the eraser gesture: one undo step */

/* Lasso: strokes mostly inside the closed polygon pts (n points). Returns the
 * count and fills *out (free it) with their indexes. */
int  ink_select(const InkDoc *d, const InkPoint *poly, int n, int **out);
Rect ink_selection_bbox(const InkDoc *d, const int *sel, int n);
/* Move/scale the selected strokes (scale around (cx, cy), then shift by dx, dy)
 * as one undoable step; sel is updated to the new strokes. Returns the area to repaint. */
Rect ink_transform(InkDoc *d, int *sel, int n, float scale, int cx, int cy, int dx, int dy);
Rect ink_delete(InkDoc *d, const int *sel, int n);

/* Converting handwriting: hide strokes idx[0..n-1] and put the formula
 * `tex` in their place, at font size px, left edge x, centred on cy, as one
 * undoable step. Returns the area to repaint, empty if tex cannot be typeset. */
Rect ink_convert(InkDoc *d, const int *idx, int n, const char *tex, int px, int x, int cy);
/* The box of a formula of font size px. */
bool ink_text_size(const char *tex, int px, int *w, int *h);

Rect ink_clear_page(InkDoc *d);
Rect ink_undo(InkDoc *d);
Rect ink_redo(InkDoc *d);
bool ink_can_undo(const InkDoc *d);
bool ink_can_redo(const InkDoc *d);

/* Render all visible strokes that intersect `area`. */
void ink_render(const InkPage *pg, Canvas *c, Rect area);
void ink_render_stroke(const Stroke *s, Canvas *c);
/* Render only the last segment of a stroke (fast path while writing). */
void ink_render_last_segment(const Stroke *s, Canvas *c);
/* Width of the segment a-b of stroke s (a == b for a dot). */
float ink_seg_width(const Stroke *s, const InkPoint *a, const InkPoint *b);
static inline float ink_point_width(const Stroke *s, const InkPoint *p) { return ink_seg_width(s, p, p); }

bool    ink_save(const InkDoc *d, const char *path);
InkDoc *ink_load(const char *path); /* NULL if the file is missing or invalid */

#endif
