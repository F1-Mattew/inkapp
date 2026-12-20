/* ink.c - see ink.h */
#include "ink.h"
#include "../gfx/math.h"

#include "../gfx/palette.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

InkDoc *ink_new(void)
{
	InkDoc *d = xcalloc(1, sizeof *d);
	d->pages  = xcalloc(1, sizeof(InkPage));
	d->npages = 1;
	return d;
}

static void op_free(InkOp *op)
{
	free(op->add);
	free(op->hide);
	memset(op, 0, sizeof *op);
}

static void page_free(InkPage *pg)
{
	for (int i = 0; i < pg->n; i++) {
		free(pg->strokes[i].pts);
		free(pg->strokes[i].tex);
	}
	free(pg->strokes);
	for (int i = 0; i < pg->nundo; i++) op_free(&pg->undo[i]);
	for (int i = 0; i < pg->nredo; i++) op_free(&pg->redo[i]);
	free(pg->undo);
	free(pg->redo);
	op_free(&pg->pending);
}

void ink_free(InkDoc *d)
{
	if (!d) return;
	for (int i = 0; i < d->npages; i++) page_free(&d->pages[i]);
	free(d->pages);
	free(d);
}

InkPage *ink_page(InkDoc *d) { return &d->pages[d->cur]; }

bool ink_add_page(InkDoc *d)
{
	if (d->npages >= INK_MAX_PAGES) return false;
	d->pages = xrealloc(d->pages, (size_t) (d->npages + 1) * sizeof(InkPage));
	memset(&d->pages[d->npages], 0, sizeof(InkPage));
	d->cur = d->npages++;
	return true;
}

bool ink_is_empty(const InkDoc *d)
{
	for (int p = 0; p < d->npages; p++)
		for (int i = 0; i < d->pages[p].n; i++)
			if (!d->pages[p].strokes[i].hidden) return false;
	return true;
}

/* ---- undo stack ------------------------------------------------------------- */

static void list_push(int **list, int *n, int v)
{
	*list        = xrealloc(*list, (size_t) (*n + 1) * sizeof(int));
	(*list)[(*n)++] = v;
}

static void push_op(InkOp **stack, int *n, InkOp op)
{
	*stack = xrealloc(*stack, (size_t) (*n + 1) * sizeof(InkOp));
	(*stack)[(*n)++] = op;
}

static void clear_redo(InkPage *pg)
{
	for (int i = 0; i < pg->nredo; i++) op_free(&pg->redo[i]);
	pg->nredo = 0;
}

static void commit(InkDoc *d, InkOp op)
{
	InkPage *pg = ink_page(d);
	if (op.nadd == 0 && op.nhide == 0) return;
	push_op(&pg->undo, &pg->nundo, op);
	clear_redo(pg);
	d->dirty = true;
}

/* Apply (forward) or revert an operation. Adds first, then hides: a piece
 * added and erased again in the same gesture ends up hidden either way. */
static Rect apply(InkPage *pg, const InkOp *op, bool forward)
{
	Rect dirty = { 0, 0, 0, 0 };
	if (forward) {
		for (int i = 0; i < op->nadd; i++) pg->strokes[op->add[i]].hidden = false;
		for (int i = 0; i < op->nhide; i++) pg->strokes[op->hide[i]].hidden = true;
	} else {
		for (int i = 0; i < op->nhide; i++) pg->strokes[op->hide[i]].hidden = false;
		for (int i = 0; i < op->nadd; i++) pg->strokes[op->add[i]].hidden = true;
	}
	for (int i = 0; i < op->nadd; i++) dirty = rect_union(dirty, pg->strokes[op->add[i]].bbox);
	for (int i = 0; i < op->nhide; i++) dirty = rect_union(dirty, pg->strokes[op->hide[i]].bbox);
	return dirty;
}

Rect ink_undo(InkDoc *d)
{
	InkPage *pg = ink_page(d);
	if (!pg->nundo) return rect_make(0, 0, 0, 0);
	InkOp op = pg->undo[--pg->nundo];
	Rect  r  = apply(pg, &op, false);
	push_op(&pg->redo, &pg->nredo, op);
	d->dirty = true;
	return r;
}

Rect ink_redo(InkDoc *d)
{
	InkPage *pg = ink_page(d);
	if (!pg->nredo) return rect_make(0, 0, 0, 0);
	InkOp op = pg->redo[--pg->nredo];
	Rect  r  = apply(pg, &op, true);
	push_op(&pg->undo, &pg->nundo, op);
	d->dirty = true;
	return r;
}

bool ink_can_undo(const InkDoc *d) { return d->pages[d->cur].nundo > 0; }
bool ink_can_redo(const InkDoc *d) { return d->pages[d->cur].nredo > 0; }

/* ---- strokes -------------------------------------------------------------------- */

/* Pressure response of the Kobo notebook pens: a power-4 curve that never
 * goes below 30% of the nominal width. */
static float pressure_factor(float pn)
{
	float q = 1.0f - pn;
	return 0.3f + 0.7f * (1.0f - q * q * q * q);
}

float ink_seg_width(const Stroke *s, const InkPoint *a, const InkPoint *b)
{
	float w  = s->width;
	float pn = (a->p + b->p) / 510.0f;
	switch (s->pen) {
	case INK_BALLPOINT:
	case INK_HIGHLIGHTER: break;
	case INK_FOUNTAIN: w *= pressure_factor(pn); break;
	case INK_CALLIGRAPHY: {
		/* a flat nib held at 45 degrees: thin along the nib, wide across it */
		float dx = (float) (b->x - a->x), dy = (float) (b->y - a->y);
		float k  = 0.6f;
		if (dx != 0 || dy != 0) k = 0.2f + 0.8f * fabsf(sinf(atan2f(dy, dx) + (float) M_PI / 4));
		w *= k * pressure_factor(pn) * 1.4f;
		break;
	}
	case INK_BRUSH: w *= 0.15f + 1.35f * pn * sqrtf(pn); break;
	}
	return MB_MAX(1.5f, w);
}

Stroke *ink_stroke_begin(InkDoc *d, int width) { return ink_stroke_begin_pen(d, width, INK_FOUNTAIN, 0); }

static Stroke *new_stroke(InkPage *pg)
{
	if (pg->n == pg->cap) {
		pg->cap     = pg->cap ? pg->cap * 2 : 64;
		pg->strokes = xrealloc(pg->strokes, (size_t) pg->cap * sizeof(Stroke));
	}
	Stroke *s = &pg->strokes[pg->n++];
	memset(s, 0, sizeof *s);
	return s;
}

Stroke *ink_stroke_begin_pen(InkDoc *d, int width, InkPen pen, int color)
{
	Stroke *s = new_stroke(ink_page(d));
	s->width  = (uint8_t) MB_CLAMP(width, 1, 255);
	s->pen    = (uint8_t) (pen < INK_PEN_COUNT ? pen : INK_FOUNTAIN);
	s->color  = (uint8_t) MB_CLAMP(color, 0, PEN_COLOR_COUNT - 1);
	return s;
}

/* The widest a stroke can get (brush and calligraphy go past the nominal width). */
static int reach(const Stroke *s) { return (int) ceilf(s->width * 1.5f / 2.0f) + 2; }

static Rect point_add(Stroke *s, int x, int y, int pressure)
{
	if (s->n == s->cap) {
		s->cap = s->cap ? s->cap * 2 : 64;
		s->pts = xrealloc(s->pts, (size_t) s->cap * sizeof(InkPoint));
	}
	InkPoint pt = { (int16_t) x, (int16_t) y, (uint8_t) MB_CLAMP(pressure, 0, 255) };
	s->pts[s->n++] = pt;
	int  r   = reach(s);
	Rect dot = rect_make(x - r, y - r, 2 * r + 1, 2 * r + 1);
	s->bbox  = s->n == 1 ? dot : rect_union(s->bbox, dot);
	Rect seg = dot;
	if (s->n > 1) {
		InkPoint *q = &s->pts[s->n - 2];
		seg         = rect_union(seg, rect_make(q->x - r, q->y - r, 2 * r + 1, 2 * r + 1));
	}
	return seg;
}

Rect ink_stroke_add(InkDoc *d, int x, int y, int pressure)
{
	InkPage *pg = ink_page(d);
	if (pg->n == 0) return rect_make(0, 0, 0, 0);
	return point_add(&pg->strokes[pg->n - 1], x, y, pressure);
}

Rect ink_stroke_replace(InkDoc *d, const InkPoint *pts, int n)
{
	InkPage *pg = ink_page(d);
	if (pg->n == 0 || n <= 0) return rect_make(0, 0, 0, 0);
	Stroke *s   = &pg->strokes[pg->n - 1];
	Rect    old = s->bbox;
	s->n        = 0;
	for (int i = 0; i < n; i++) point_add(s, pts[i].x, pts[i].y, pts[i].p);
	return rect_union(old, s->bbox);
}

void ink_stroke_end(InkDoc *d)
{
	InkPage *pg = ink_page(d);
	if (pg->n == 0) return;
	InkOp op = { 0 };
	list_push(&op.add, &op.nadd, pg->n - 1);
	commit(d, op);
}

/* ---- converted handwriting ----------------------------------------------------- */

/* A formula's box is exactly its two points. */
static void text_box(Stroke *s)
{
	if (s->n < 2) return;
	s->bbox = rect_make(s->pts[0].x, s->pts[0].y, s->pts[1].x - s->pts[0].x + 1, s->pts[1].y - s->pts[0].y + 1);
}

bool ink_text_size(const char *tex, int px, int *w, int *h)
{
	MathNode *m = math_parse(tex, NULL);
	if (!m) return false;
	MathBox b = math_layout(m, px, true);
	math_free(m);
	*w = b.w;
	*h = b.asc + b.desc;
	return b.w > 0;
}

Rect ink_convert(InkDoc *d, const int *idx, int n, const char *tex, int px, int x, int cy)
{
	Rect dirty = { 0, 0, 0, 0 };
	int  w, h;
	px = MB_CLAMP(px, 12, 255);
	if (!tex || !tex[0] || !ink_text_size(tex, px, &w, &h)) return dirty;
	InkPage *pg = ink_page(d);
	InkOp    op = { 0 };
	for (int i = 0; i < n; i++) {
		Stroke *s = &pg->strokes[idx[i]];
		if (s->hidden) continue;
		s->hidden = true;
		dirty     = rect_union(dirty, s->bbox);
		list_push(&op.hide, &op.nhide, idx[i]);
	}
	Stroke *t = new_stroke(pg);
	t->pen    = INK_TEXT;
	t->width  = (uint8_t) px;
	t->tex    = xstrdup(tex);
	point_add(t, x, cy - h / 2, 0);
	point_add(t, x + w - 1, cy - h / 2 + h - 1, 0);
	text_box(t);
	dirty = rect_union(dirty, t->bbox);
	list_push(&op.add, &op.nadd, pg->n - 1);
	commit(d, op);
	return dirty;
}

/* ---- erasers -------------------------------------------------------------------- */

static float seg_dist2(float px, float py, float ax, float ay, float bx, float by)
{
	float dx = bx - ax, dy = by - ay;
	float l2 = dx * dx + dy * dy;
	float t  = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
	t        = MB_CLAMP(t, 0.0f, 1.0f);
	float qx = ax + t * dx - px, qy = ay + t * dy - py;
	return qx * qx + qy * qy;
}

static Rect eraser_rect(int x0, int y0, int x1, int y1, int r)
{
	return rect_make(MB_MIN(x0, x1) - r, MB_MIN(y0, y1) - r, abs(x1 - x0) + 2 * r + 1, abs(y1 - y0) + 2 * r + 1);
}

/* Does the eraser path (segment e0-e1, radius r) touch the stroke? */
static bool stroke_hit(const Stroke *s, float ex0, float ey0, float ex1, float ey1, float r)
{
	if (rect_empty(rect_intersect(eraser_rect((int) ex0, (int) ey0, (int) ex1, (int) ey1, (int) r + 1), s->bbox))) return false;
	if (s->pen == INK_TEXT) return true; /* a formula is erased as a whole */
	float rr = r + s->width / 2.0f;
	rr *= rr;
	for (int i = 0; i < s->n; i++) {
		const InkPoint *p = &s->pts[i];
		if (seg_dist2(p->x, p->y, ex0, ey0, ex1, ey1) <= rr) return true;
		if (i > 0) {
			const InkPoint *q = &s->pts[i - 1];
			if (seg_dist2(ex1, ey1, q->x, q->y, p->x, p->y) <= rr) return true;
		}
	}
	return false;
}

Rect ink_erase_segment(InkDoc *d, int x0, int y0, int x1, int y1, int radius)
{
	InkPage *pg    = ink_page(d);
	Rect     dirty = { 0, 0, 0, 0 };
	for (int i = 0; i < pg->n; i++) {
		Stroke *s = &pg->strokes[i];
		if (s->hidden) continue;
		if (stroke_hit(s, (float) x0, (float) y0, (float) x1, (float) y1, (float) radius)) {
			s->hidden = true;
			dirty     = rect_union(dirty, s->bbox);
			list_push(&pg->pending.hide, &pg->pending.nhide, i);
		}
	}
	return dirty;
}

Rect ink_erase_precise(InkDoc *d, int x0, int y0, int x1, int y1, int radius)
{
	InkPage *pg    = ink_page(d);
	Rect     dirty = { 0, 0, 0, 0 };
	float    rr    = (float) radius * (float) radius;
	int      n     = pg->n; /* pieces added below are not looked at again in this call */
	for (int i = 0; i < n; i++) {
		Stroke *s = &pg->strokes[i];
		if (s->hidden || !stroke_hit(s, (float) x0, (float) y0, (float) x1, (float) y1, (float) radius)) continue;
		if (s->pen == INK_TEXT) {
			s->hidden = true;
			dirty     = rect_union(dirty, s->bbox);
			list_push(&pg->pending.hide, &pg->pending.nhide, i);
			continue;
		}
		/* keep the runs of points outside the eraser as new strokes */
		bool *gone = xcalloc((size_t) s->n, sizeof(bool));
		int   ngone = 0;
		for (int k = 0; k < s->n; k++)
			if (seg_dist2(s->pts[k].x, s->pts[k].y, (float) x0, (float) y0, (float) x1, (float) y1) <= rr) gone[k] = true, ngone++;
		if (ngone == 0) { /* only a segment between two points was touched: cut there */
			for (int k = 1; k < s->n; k++)
				if (seg_dist2((float) x1, (float) y1, s->pts[k - 1].x, s->pts[k - 1].y, s->pts[k].x, s->pts[k].y) <= rr) {
					gone[k] = true;
					break;
				}
		}
		dirty = rect_union(dirty, s->bbox);
		s->hidden = true;
		list_push(&pg->pending.hide, &pg->pending.nhide, i);
		for (int k = 0; k < s->n;) {
			if (gone[k]) {
				k++;
				continue;
			}
			int e = k;
			while (e < s->n && !gone[e]) e++;
			/* new_stroke may move the strokes array: look s up again */
			int     from  = k, to = e;
			Stroke *piece = new_stroke(pg);
			s             = &pg->strokes[i];
			piece->width  = s->width;
			piece->pen    = s->pen;
			piece->color  = s->color;
			for (int q = from; q < to; q++) point_add(piece, s->pts[q].x, s->pts[q].y, s->pts[q].p);
			list_push(&pg->pending.add, &pg->pending.nadd, pg->n - 1);
			k = e;
		}
		free(gone);
	}
	return dirty;
}

void ink_erase_end(InkDoc *d)
{
	InkPage *pg = ink_page(d);
	InkOp    op = pg->pending;
	memset(&pg->pending, 0, sizeof pg->pending);
	if (op.nadd == 0 && op.nhide == 0) return;
	commit(d, op);
}

Rect ink_clear_page(InkDoc *d)
{
	InkPage *pg    = ink_page(d);
	InkOp    op    = { 0 };
	Rect     dirty = { 0, 0, 0, 0 };
	for (int i = 0; i < pg->n; i++) {
		if (pg->strokes[i].hidden) continue;
		pg->strokes[i].hidden = true;
		list_push(&op.hide, &op.nhide, i);
		dirty = rect_union(dirty, pg->strokes[i].bbox);
	}
	commit(d, op);
	return dirty;
}

/* ---- lasso -------------------------------------------------------------------------- */

static bool point_in_poly(const InkPoint *poly, int n, float x, float y)
{
	bool in = false;
	for (int i = 0, j = n - 1; i < n; j = i++) {
		float xi = poly[i].x, yi = poly[i].y, xj = poly[j].x, yj = poly[j].y;
		if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
	}
	return in;
}

int ink_select(const InkDoc *d, const InkPoint *poly, int n, int **out)
{
	const InkPage *pg  = &d->pages[d->cur];
	int            cnt = 0;
	*out               = NULL;
	if (n < 3) return 0;
	for (int i = 0; i < pg->n; i++) {
		const Stroke *s = &pg->strokes[i];
		if (s->hidden || s->n == 0) continue;
		if (s->pen == INK_TEXT) {
			if (point_in_poly(poly, n, s->bbox.x + s->bbox.w / 2.0f, s->bbox.y + s->bbox.h / 2.0f)) list_push(out, &cnt, i);
			continue;
		}
		int inside = 0;
		for (int k = 0; k < s->n; k++) inside += point_in_poly(poly, n, s->pts[k].x, s->pts[k].y);
		if (inside * 2 >= s->n) list_push(out, &cnt, i); /* mostly inside */
	}
	return cnt;
}

Rect ink_selection_bbox(const InkDoc *d, const int *sel, int n)
{
	const InkPage *pg = &d->pages[d->cur];
	Rect           r  = { 0, 0, 0, 0 };
	for (int i = 0; i < n; i++) r = rect_union(r, pg->strokes[sel[i]].bbox);
	return r;
}

Rect ink_transform(InkDoc *d, int *sel, int n, float scale, int cx, int cy, int dx, int dy)
{
	InkPage *pg    = ink_page(d);
	InkOp    op    = { 0 };
	Rect     dirty = { 0, 0, 0, 0 };
	for (int i = 0; i < n; i++) {
		Stroke *piece = new_stroke(pg);
		Stroke *s     = &pg->strokes[sel[i]];
		piece->width  = (uint8_t) MB_CLAMP((int) lroundf(s->width * scale), 1, 255);
		piece->pen    = s->pen;
		piece->color  = s->color;
		for (int k = 0; k < s->n; k++) {
			float x = cx + (s->pts[k].x - cx) * scale + dx, y = cy + (s->pts[k].y - cy) * scale + dy;
			point_add(piece, (int) lroundf(x), (int) lroundf(y), s->pts[k].p);
		}
		if (s->pen == INK_TEXT) {
			piece->tex = xstrdup(s->tex);
			text_box(piece);
		}
		s->hidden = true;
		dirty     = rect_union(rect_union(dirty, s->bbox), piece->bbox);
		list_push(&op.hide, &op.nhide, sel[i]);
		list_push(&op.add, &op.nadd, pg->n - 1);
		sel[i] = pg->n - 1;
	}
	commit(d, op);
	return dirty;
}

Rect ink_delete(InkDoc *d, const int *sel, int n)
{
	InkPage *pg    = ink_page(d);
	InkOp    op    = { 0 };
	Rect     dirty = { 0, 0, 0, 0 };
	for (int i = 0; i < n; i++) {
		Stroke *s = &pg->strokes[sel[i]];
		if (s->hidden) continue;
		s->hidden = true;
		dirty     = rect_union(dirty, s->bbox);
		list_push(&op.hide, &op.nhide, sel[i]);
	}
	commit(d, op);
	return dirty;
}

/* ---- rendering ------------------------------------------------------------------------ */

static void render_segment(const Stroke *s, int i, Canvas *c)
{
	const InkPoint *b = &s->pts[i];
	const InkPoint *a = i > 0 ? &s->pts[i - 1] : b;
	float           w = ink_seg_width(s, a, b);
	if (s->pen == INK_HIGHLIGHTER)
		canvas_ink_line(c, a->x, a->y, b->x, b->y, w, hl_color_gray(s->color), hl_color_tint(s->color), true);
	else
		canvas_ink_line(c, a->x, a->y, b->x, b->y, w, pen_color_gray(s->color), pen_color_tint(s->color), false);
}

void ink_render_stroke(const Stroke *s, Canvas *c)
{
	if (s->pen == INK_TEXT) {
		if (s->n < 2 || !s->tex) return;
		MathNode *m = math_parse(s->tex, NULL);
		if (!m) return;
		MathBox b = math_layout(m, s->width, true);
		math_draw(c, m, s->pts[0].x, s->pts[0].y + b.asc, pen_color_gray(s->color));
		math_free(m);
		return;
	}
	if (s->n == 1) {
		render_segment(s, 0, c);
		return;
	}
	for (int i = 1; i < s->n; i++) render_segment(s, i, c);
}

void ink_render(const InkPage *pg, Canvas *c, Rect area)
{
	Rect old = c->clip;
	canvas_set_clip(c, rect_intersect(area, old));
	/* highlighter first, so that it stays under the pen */
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < pg->n; i++) {
			const Stroke *s = &pg->strokes[i];
			if (s->hidden || s->n == 0 || (s->pen == INK_HIGHLIGHTER) != (pass == 0)) continue;
			if (rect_empty(rect_intersect(s->bbox, area))) continue;
			ink_render_stroke(s, c);
		}
	c->clip = old;
}

void ink_render_last_segment(const Stroke *s, Canvas *c)
{
	if (s->n == 0) return;
	render_segment(s, s->n - 1, c);
}

/* ---- file format -----------------------------------------------------------------------
 * "MBINK4\n" then little-endian: u16 pages; per page: u32 strokes;
 * per stroke: u8 pen (InkPen), u8 colour, u8 width, [INK_TEXT only: u16
 * length, LaTeX bytes], u32 points, points as (i16 x, i16 y, u8 p).
 * Older files still load: "MBINK3\n" (the same without formulas), "MBINK2\n" (u8 kind 0 = pen, 1 = highlighter, then
 * width) and "MBINK1\n" (width only); their pens become fountain pens.
 */

static void put_u8(StrBuf *b, unsigned v) { char c = (char) v; sb_appendn(b, &c, 1); }
static void put_u16(StrBuf *b, unsigned v) { put_u8(b, v & 0xFF); put_u8(b, (v >> 8) & 0xFF); }
static void put_u32(StrBuf *b, uint32_t v) { put_u16(b, v & 0xFFFF); put_u16(b, v >> 16); }

bool ink_save(const InkDoc *d, const char *path)
{
	StrBuf b = { 0 };
	sb_append(&b, "MBINK4\n");
	put_u16(&b, (unsigned) d->npages);
	for (int p = 0; p < d->npages; p++) {
		const InkPage *pg = &d->pages[p];
		uint32_t       n  = 0;
		for (int i = 0; i < pg->n; i++) n += !pg->strokes[i].hidden && pg->strokes[i].n > 0;
		put_u32(&b, n);
		for (int i = 0; i < pg->n; i++) {
			const Stroke *s = &pg->strokes[i];
			if (s->hidden || s->n == 0) continue;
			put_u8(&b, s->pen);
			put_u8(&b, s->color);
			put_u8(&b, s->width);
			if (s->pen == INK_TEXT) {
				size_t tl = s->tex ? strlen(s->tex) : 0;
				if (tl > 0xFFFF) tl = 0xFFFF;
				put_u16(&b, (unsigned) tl);
				sb_appendn(&b, s->tex ? s->tex : "", tl);
			}
			put_u32(&b, (uint32_t) s->n);
			for (int k = 0; k < s->n; k++) {
				put_u16(&b, (uint16_t) s->pts[k].x);
				put_u16(&b, (uint16_t) s->pts[k].y);
				put_u8(&b, s->pts[k].p);
			}
		}
	}
	bool ok = file_write_atomic(path, b.data, b.len);
	sb_free(&b);
	return ok;
}

typedef struct {
	const unsigned char *p, *end;
	bool                 bad;
} Reader;
static unsigned get_u8(Reader *r)
{
	if (r->p >= r->end) {
		r->bad = true;
		return 0;
	}
	return *r->p++;
}
static unsigned get_u16(Reader *r) { unsigned a = get_u8(r); return a | (get_u8(r) << 8); }
static uint32_t get_u32(Reader *r) { uint32_t a = get_u16(r); return a | ((uint32_t) get_u16(r) << 16); }

InkDoc *ink_load(const char *path)
{
	size_t len;
	char  *data = file_read_all(path, &len);
	if (!data) return NULL;
	int version = 0;
	if (len >= 9 && !memcmp(data, "MBINK1\n", 7)) version = 1;
	if (len >= 9 && !memcmp(data, "MBINK2\n", 7)) version = 2;
	if (len >= 9 && !memcmp(data, "MBINK3\n", 7)) version = 3;
	if (len >= 9 && !memcmp(data, "MBINK4\n", 7)) version = 4;
	if (!version) {
		free(data);
		return NULL;
	}
	Reader   r      = { (const unsigned char *) data + 7, (const unsigned char *) data + len, false };
	unsigned npages = get_u16(&r);
	if (npages < 1 || npages > INK_MAX_PAGES) {
		free(data);
		return NULL;
	}
	InkDoc *d = ink_new();
	for (unsigned p = 0; p < npages && !r.bad; p++) {
		if (p > 0) ink_add_page(d);
		uint32_t ns = get_u32(&r);
		for (uint32_t i = 0; i < ns && !r.bad; i++) {
			int pen = INK_FOUNTAIN, color = 0;
			if (version == 2) {
				unsigned kind = get_u8(&r);
				if (kind > 1) r.bad = true;
				pen = kind == 1 ? INK_HIGHLIGHTER : INK_FOUNTAIN;
			} else if (version >= 3) {
				pen   = (int) get_u8(&r);
				color = (int) get_u8(&r);
				if ((pen >= INK_PEN_COUNT && !(version >= 4 && pen == INK_TEXT)) || color >= PEN_COLOR_COUNT) r.bad = true;
			}
			int   w   = (int) get_u8(&r);
			char *tex = NULL;
			if (pen == INK_TEXT) {
				unsigned tl = get_u16(&r);
				if (r.end - r.p < (long) tl) r.bad = true;
				else {
					tex = xstrndup((const char *) r.p, tl);
					r.p += tl;
				}
			}
			uint32_t np = get_u32(&r);
			if (r.bad || np > 100000) {
				free(tex);
				r.bad = true;
				break;
			}
			Stroke *st = ink_stroke_begin_pen(d, w, (InkPen) pen, color);
			if (pen == INK_TEXT) {
				st->pen = INK_TEXT;
				st->tex = tex;
			}
			for (uint32_t k = 0; k < np && !r.bad; k++) {
				int x  = (int16_t) get_u16(&r);
				int y  = (int16_t) get_u16(&r);
				int pr = (int) get_u8(&r);
				ink_stroke_add(d, x, y, pr);
			}
			if (pen == INK_TEXT) text_box(&ink_page(d)->strokes[ink_page(d)->n - 1]);
		}
	}
	free(data);
	if (r.bad) {
		ink_free(d);
		return NULL;
	}
	d->cur   = 0;
	d->dirty = false;
	return d;
}
