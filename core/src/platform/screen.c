/* screen.c - see screen.h. Same algorithm as the Math Workbook's app.c. */
#include "screen.h"

#include "session.h"

#include <string.h>

void screen_init(Screen *s, const PlatformInfo *info)
{
	memset(s, 0, sizeof *s);
	s->info   = *info;
	s->canvas = canvas_new(info->width, info->height);
	s->shown  = canvas_new(info->width, info->height);
	screen_invalidate(s);
}

void screen_free(Screen *s)
{
	canvas_free(s->canvas);
	canvas_free(s->shown);
	s->canvas = s->shown = NULL;
}

void screen_invalidate(Screen *s)
{
	canvas_clear(s->shown, 0x80); /* matches nothing an app draws in full: everything is sent */
	s->want_full = true;
}

void screen_present(Screen *s, Rect r, RefreshMode mode)
{
	r = rect_intersect(r, rect_make(0, 0, s->canvas->w, s->canvas->h));
	if (rect_empty(r)) return;
	session_present(s->canvas, r, mode);
	canvas_copy_rect(s->shown, s->canvas, r);
	if (mode == REFRESH_FAST) s->fast_debt = rect_union(s->fast_debt, r);
	else if (rect_contains(r, s->fast_debt.x, s->fast_debt.y) &&
	         rect_contains(r, s->fast_debt.x + s->fast_debt.w - 1, s->fast_debt.y + s->fast_debt.h - 1))
		s->fast_debt = rect_make(0, 0, 0, 0);
}

static bool row_changed(const Screen *s, int y)
{
	size_t w = (size_t) s->canvas->w, o = (size_t) y * w;
	return memcmp(s->canvas->px + o, s->shown->px + o, w) || memcmp(s->canvas->tint + o, s->shown->tint + o, w);
}

/* Bounding columns of the changes in rows [y0, y1). */
static Rect changed_cols(const Screen *s, int y0, int y1)
{
	int w = s->canvas->w, x0 = w, x1 = -1;
	for (int y = y0; y < y1; y++) {
		if (!row_changed(s, y)) continue;
		const uint8_t *p = s->canvas->px + (size_t) y * w, *q = s->shown->px + (size_t) y * w;
		const uint8_t *pt = s->canvas->tint + (size_t) y * w, *qt = s->shown->tint + (size_t) y * w;
		int            l = 0, r = w - 1;
		while (l < x0 && p[l] == q[l] && pt[l] == qt[l]) l++;
		while (r > x1 && p[r] == q[r] && pt[r] == qt[r]) r--;
		x0 = MB_MIN(x0, l);
		x1 = MB_MAX(x1, r);
	}
	return x1 < 0 ? rect_make(0, 0, 0, 0) : rect_make(x0, y0, x1 - x0 + 1, y1 - y0);
}

void screen_update(Screen *s, RefreshMode mode)
{
	if (s->want_full) {
		mode         = REFRESH_FULL;
		s->want_full = false;
	}
	if (mode == REFRESH_FULL) {
		screen_present(s, rect_make(0, 0, s->canvas->w, s->canvas->h), REFRESH_FULL);
		s->fast_debt = rect_make(0, 0, 0, 0);
		return;
	}
	int h = s->canvas->h, gap_limit = 60 * s->info.dpi / 300;
	int band_start = -1, last_changed = -1;
	for (int y = 0; y <= h; y++) {
		if (y < h && row_changed(s, y)) {
			if (band_start < 0) band_start = y;
			last_changed = y;
		} else if (band_start >= 0 && (y == h || y - last_changed > gap_limit)) {
			screen_present(s, changed_cols(s, band_start, last_changed + 1), mode);
			band_start = -1;
		}
	}
	if (mode != REFRESH_FAST && !rect_empty(s->fast_debt)) {
		Rect debt    = s->fast_debt;
		s->fast_debt = rect_make(0, 0, 0, 0);
		screen_present(s, debt, mode);
	}
}
