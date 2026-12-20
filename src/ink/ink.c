/* ink.c - see ink.h */
#include "ink.h"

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
	free(op->idx);
	op->idx = NULL;
	op->n   = 0;
}

static void page_free(InkPage *pg)
{
	for (int i = 0; i < pg->n; i++) free(pg->strokes[i].pts);
	free(pg->strokes);
	for (int i = 0; i < pg->nundo; i++) op_free(&pg->undo[i]);
	for (int i = 0; i < pg->nredo; i++) op_free(&pg->redo[i]);
	free(pg->undo);
	free(pg->redo);
	op_free(&pg->pending_erase);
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

float ink_point_width(const Stroke *s, const InkPoint *p)
{
	if (s->kind == INK_HIGHLIGHTER) return s->width; /* a felt tip: same width everywhere */
	float k = 0.6f + 0.8f * (p->p / 255.0f);
	return MB_MAX(1.5f, s->width * k);
}

Stroke *ink_stroke_begin(InkDoc *d, int width) { return ink_stroke_begin_kind(d, width, INK_PEN); }

Stroke *ink_stroke_begin_kind(InkDoc *d, int width, InkKind kind)
{
	InkPage *pg = ink_page(d);
	if (pg->n == pg->cap) {
		pg->cap     = pg->cap ? pg->cap * 2 : 64;
		pg->strokes = xrealloc(pg->strokes, (size_t) pg->cap * sizeof(Stroke));
	}
	Stroke *s = &pg->strokes[pg->n++];
	memset(s, 0, sizeof *s);
	s->width = (uint8_t) MB_CLAMP(width, 1, 100);
	s->kind  = (uint8_t) kind;
	return s;
}

Rect ink_stroke_add(InkDoc *d, int x, int y, int pressure)
{
	InkPage *pg = ink_page(d);
	if (pg->n == 0) return rect_make(0, 0, 0, 0);
	Stroke *s = &pg->strokes[pg->n - 1];
	if (s->n == s->cap) {
		s->cap = s->cap ? s->cap * 2 : 64;
		s->pts = xrealloc(s->pts, (size_t) s->cap * sizeof(InkPoint));
	}
	InkPoint pt = { (int16_t) x, (int16_t) y, (uint8_t) MB_CLAMP(pressure, 0, 255) };
	s->pts[s->n++] = pt;
	int  r   = s->width + 2;
	Rect dot = rect_make(x - r, y - r, 2 * r + 1, 2 * r + 1);
	s->bbox  = s->n == 1 ? dot : rect_union(s->bbox, dot);
	Rect seg = dot;
	if (s->n > 1) {
		InkPoint *q = &s->pts[s->n - 2];
		seg         = rect_union(seg, rect_make(q->x - r, q->y - r, 2 * r + 1, 2 * r + 1));
	}
	return seg;
}

Rect ink_stroke_replace(InkDoc *d, const InkPoint *pts, int n)
{
	InkPage *pg = ink_page(d);
	if (pg->n == 0 || n <= 0) return rect_make(0, 0, 0, 0);
	Stroke *s   = &pg->strokes[pg->n - 1];
	Rect    old = s->bbox;
	s->n        = 0;
	for (int i = 0; i < n; i++) ink_stroke_add(d, pts[i].x, pts[i].y, pts[i].p);
	return rect_union(old, s->bbox);
}

void ink_stroke_end(InkDoc *d)
{
	InkPage *pg = ink_page(d);
	if (pg->n == 0) return;
	InkOp op = { INK_OP_ADD, xmalloc(sizeof(int)), 1 };
	op.idx[0] = pg->n - 1;
	push_op(&pg->undo, &pg->nundo, op);
	clear_redo(pg);
	d->dirty = true;
}

static float seg_dist2(float px, float py, float ax, float ay, float bx, float by)
{
	float dx = bx - ax, dy = by - ay;
	float l2 = dx * dx + dy * dy;
	float t  = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
	t        = MB_CLAMP(t, 0.0f, 1.0f);
	float qx = ax + t * dx - px, qy = ay + t * dy - py;
	return qx * qx + qy * qy;
}

/* Does the eraser path (segment e0-e1, radius r) touch the stroke? */
static bool stroke_hit(const Stroke *s, float ex0, float ey0, float ex1, float ey1, float r)
{
	Rect er = rect_make((int) (MB_MIN(ex0, ex1) - r), (int) (MB_MIN(ey0, ey1) - r), (int) (fabsf(ex1 - ex0) + 2 * r + 1),
	                    (int) (fabsf(ey1 - ey0) + 2 * r + 1));
	if (rect_empty(rect_intersect(er, s->bbox))) return false;
	float rr = r + s->width / 2.0f;
	rr *= rr;
	for (int i = 0; i < s->n; i++) {
		const InkPoint *p = &s->pts[i];
		/* sample the eraser segment against stroke points and stroke segments */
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
			InkOp *op = &pg->pending_erase;
			op->kind  = INK_OP_HIDE;
			op->idx   = xrealloc(op->idx, (size_t) (op->n + 1) * sizeof(int));
			op->idx[op->n++] = i;
		}
	}
	return dirty;
}

void ink_erase_end(InkDoc *d)
{
	InkPage *pg = ink_page(d);
	if (pg->pending_erase.n == 0) return;
	push_op(&pg->undo, &pg->nundo, pg->pending_erase);
	memset(&pg->pending_erase, 0, sizeof pg->pending_erase);
	clear_redo(pg);
	d->dirty = true;
}

Rect ink_clear_page(InkDoc *d)
{
	InkPage *pg    = ink_page(d);
	InkOp    op    = { INK_OP_HIDE, NULL, 0 };
	Rect     dirty = { 0, 0, 0, 0 };
	for (int i = 0; i < pg->n; i++) {
		if (pg->strokes[i].hidden) continue;
		pg->strokes[i].hidden = true;
		op.idx                = xrealloc(op.idx, (size_t) (op.n + 1) * sizeof(int));
		op.idx[op.n++]        = i;
		dirty                 = rect_union(dirty, pg->strokes[i].bbox);
	}
	if (op.n) {
		push_op(&pg->undo, &pg->nundo, op);
		clear_redo(pg);
		d->dirty = true;
	}
	return dirty;
}

/* Apply (forward=true) or revert an operation. */
static Rect apply(InkPage *pg, const InkOp *op, bool forward)
{
	Rect dirty = { 0, 0, 0, 0 };
	for (int i = 0; i < op->n; i++) {
		Stroke *s = &pg->strokes[op->idx[i]];
		/* ADD forward = visible; HIDE forward = hidden */
		bool hide = (op->kind == INK_OP_ADD) ? !forward : forward;
		s->hidden = hide;
		dirty     = rect_union(dirty, s->bbox);
	}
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

static void render_segment(const Stroke *s, int i, Canvas *c)
{
	const InkPoint *b = &s->pts[i];
	const InkPoint *a = i > 0 ? &s->pts[i - 1] : b;
	float           w = (ink_point_width(s, a) + ink_point_width(s, b)) / 2.0f;
	if (s->kind == INK_HIGHLIGHTER) canvas_line_darken(c, a->x, a->y, b->x, b->y, w, INK_HIGHLIGHT_GRAY);
	else if (i == 0) canvas_disc(c, b->x, b->y, w / 2.0f, GRAY_BLACK);
	else canvas_line(c, a->x, a->y, b->x, b->y, w, GRAY_BLACK);
}

static void render_stroke(const Stroke *s, Canvas *c)
{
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
			if (s->hidden || s->n == 0 || (s->kind == INK_HIGHLIGHTER) != (pass == 0)) continue;
			if (rect_empty(rect_intersect(s->bbox, area))) continue;
			render_stroke(s, c);
		}
	c->clip = old;
}

void ink_render_last_segment(const Stroke *s, Canvas *c)
{
	if (s->n == 0) return;
	render_segment(s, s->n - 1, c);
}

/* ---- file format --------------------------------------------------------------
 * "MBINK1\n" then little-endian: u16 pages; per page: u32 strokes;
 * per stroke: u8 width, u32 points, points as (i16 x, i16 y, u8 p).
 * "MBINK2\n": same, with a u8 kind (InkKind) before each stroke's width.
 */

static void put_u8(StrBuf *b, unsigned v) { char c = (char) v; sb_appendn(b, &c, 1); }
static void put_u16(StrBuf *b, unsigned v) { put_u8(b, v & 0xFF); put_u8(b, (v >> 8) & 0xFF); }
static void put_u32(StrBuf *b, uint32_t v) { put_u16(b, v & 0xFFFF); put_u16(b, v >> 16); }

bool ink_save(const InkDoc *d, const char *path)
{
	StrBuf b = { 0 };
	sb_append(&b, "MBINK2\n");
	/* drop trailing empty pages, but keep at least one */
	int npages = d->npages;
	put_u16(&b, (unsigned) npages);
	for (int p = 0; p < npages; p++) {
		const InkPage *pg = &d->pages[p];
		uint32_t       n  = 0;
		for (int i = 0; i < pg->n; i++) n += !pg->strokes[i].hidden && pg->strokes[i].n > 0;
		put_u32(&b, n);
		for (int i = 0; i < pg->n; i++) {
			const Stroke *s = &pg->strokes[i];
			if (s->hidden || s->n == 0) continue;
			put_u8(&b, s->kind);
			put_u8(&b, s->width);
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
	int version = len >= 9 && !memcmp(data, "MBINK1\n", 7) ? 1 : len >= 9 && !memcmp(data, "MBINK2\n", 7) ? 2 : 0;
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
			int      kind = version >= 2 ? (int) get_u8(&r) : INK_PEN;
			int      w    = (int) get_u8(&r);
			if (kind != INK_PEN && kind != INK_HIGHLIGHTER) {
				r.bad = true;
				break;
			}
			uint32_t np = get_u32(&r);
			if (np > 100000) {
				r.bad = true;
				break;
			}
			ink_stroke_begin_kind(d, w, (InkKind) kind);
			for (uint32_t k = 0; k < np && !r.bad; k++) {
				int x  = (int16_t) get_u16(&r);
				int y  = (int16_t) get_u16(&r);
				int pr = (int) get_u8(&r);
				ink_stroke_add(d, x, y, pr);
			}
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
