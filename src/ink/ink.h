/*
 * ink.h - handwriting on scratch pages: strokes, eraser, undo/redo, files.
 *
 * This reproduces the parts of the Kobo notebook that matter for doing
 * maths by hand: a pen with pressure, a stroke eraser (the stylus eraser
 * end or button, or the eraser tool), undo/redo, clear page and several
 * pages per exercise.
 *
 * Erasing hides strokes instead of deleting them, so undo is trivial and
 * stroke indices never move. Hidden strokes are dropped when saving.
 */
#ifndef MB_INK_H
#define MB_INK_H

#include "../gfx/canvas.h"

typedef struct {
	int16_t x, y;
	uint8_t p; /* pressure 0..255 */
} InkPoint;

typedef struct {
	InkPoint *pts;
	int       n, cap;
	uint8_t   width; /* nominal width in pixels */
	bool      hidden;
	Rect      bbox;
} Stroke;

typedef enum { INK_OP_ADD, INK_OP_HIDE } InkOpKind;

typedef struct {
	InkOpKind kind;
	int      *idx;
	int       n;
} InkOp;

typedef struct {
	Stroke *strokes;
	int     n, cap;
	InkOp  *undo, *redo;
	int     nundo, nredo;
	InkOp   pending_erase; /* strokes hidden by the eraser gesture in progress */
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
Stroke *ink_stroke_begin(InkDoc *d, int width);
Rect    ink_stroke_add(InkDoc *d, int x, int y, int pressure);
void    ink_stroke_end(InkDoc *d);

/* Erasing: one gesture (pen down..up) is one undo step. Returns the dirty area. */
Rect ink_erase_segment(InkDoc *d, int x0, int y0, int x1, int y1, int radius);
void ink_erase_end(InkDoc *d);

Rect ink_clear_page(InkDoc *d);
Rect ink_undo(InkDoc *d);
Rect ink_redo(InkDoc *d);
bool ink_can_undo(const InkDoc *d);
bool ink_can_redo(const InkDoc *d);

/* Render all visible strokes that intersect `area`. */
void ink_render(const InkPage *pg, Canvas *c, Rect area);
/* Render only the last segment of a stroke (fast path while writing). */
void ink_render_last_segment(const Stroke *s, Canvas *c);
float ink_point_width(const Stroke *s, const InkPoint *p);

bool    ink_save(const InkDoc *d, const char *path);
InkDoc *ink_load(const char *path); /* NULL if the file is missing or invalid */

#endif
