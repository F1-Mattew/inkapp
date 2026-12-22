/* ui.c - see ui.h */
#include "ui.h"

#include <math.h>
#include <stdlib.h>

void ui_begin(UI *ui)
{
	ui->nhits = 0;
}

void ui_hit(UI *ui, int id, Rect r)
{
	if (ui->nhits < UI_MAX_HITS) {
		UiHit h               = { id, r };
		ui->hits[ui->nhits++] = h;
	}
}

int ui_hit_test(const UI *ui, int x, int y)
{
	/* last registered wins: overlays are drawn after what they cover */
	for (int i = ui->nhits - 1; i >= 0; i--)
		if (rect_contains(ui->hits[i].r, x, y)) return ui->hits[i].id;
	return 0;
}

Rect ui_hit_rect(const UI *ui, int id)
{
	for (int i = ui->nhits - 1; i >= 0; i--)
		if (ui->hits[i].id == id) return ui->hits[i].r;
	return rect_make(0, 0, 0, 0);
}

void ui_button(UI *ui, int id, Rect r, const char *label, ButtonStyle st)
{
	Canvas *c       = ui->c;
	bool    pressed = id && ui->pressed == id && st != BTN_DISABLED;
	int     rad     = dp(ui, 18);
	int     bw      = dp(ui, 4);
	uint8_t fill, text;
	switch (st) {
	case BTN_PRIMARY:
		fill = GRAY_BLACK;
		text = GRAY_WHITE;
		canvas_round_rect(c, r, rad, fill, 0, 0);
		break;
	case BTN_SECONDARY:
		fill = GRAY_WHITE;
		text = GRAY_BLACK;
		canvas_round_rect(c, r, rad, fill, bw, GRAY_BLACK);
		break;
	case BTN_QUIET:
		fill = GRAY_WHITE;
		text = GRAY_BLACK;
		canvas_round_rect(c, r, rad, fill, dp(ui, 2), GRAY_MID);
		break;
	default:
		fill = GRAY_WHITE;
		text = GRAY_MID;
		canvas_round_rect(c, r, rad, fill, dp(ui, 2), GRAY_LIGHT);
		break;
	}
	if (pressed) {
		/* pressed = inverted, the classic e-ink feedback */
		canvas_round_rect(c, r, rad, st == BTN_PRIMARY ? GRAY_DARK : GRAY_BLACK, 0, 0);
		text = GRAY_WHITE;
	}
	FontStyle f   = FONT_SANS_BOLD;
	int       px  = dp(ui, FS_LABEL);
	char     *lab = text_ellipsize(f, px, label, r.w - dp(ui, 24));
	draw_text_centered(c, f, px, r, lab, text);
	free(lab);
	if (id && st != BTN_DISABLED) ui_hit(ui, id, r);
}

void ui_icon_button(UI *ui, int id, Rect r, Icon icon, bool selected, bool enabled)
{
	Canvas *c       = ui->c;
	bool    pressed = enabled && ui->pressed == id;
	int     rad     = dp(ui, 16);
	Rect    box     = rect_inset(r, dp(ui, 8));
	uint8_t v       = enabled ? GRAY_BLACK : GRAY_LIGHT;
	if (selected || pressed) {
		canvas_round_rect(c, box, rad, GRAY_BLACK, 0, 0);
		v = GRAY_WHITE;
	}
	int  isz = MB_MIN(box.w, box.h) * 6 / 10;
	Rect ir  = rect_make(box.x + (box.w - isz) / 2, box.y + (box.h - isz) / 2, isz, isz);
	ui_icon(c, icon, ir, v);
	if (enabled) ui_hit(ui, id, r);
}

/* Icons are drawn with strokes on a 24x24 grid scaled into r. */
typedef struct {
	Canvas *c;
	Rect    r;
	float   s, t;
	uint8_t v;
} Pen;

static float PX(const Pen *p, float x) { return p->r.x + x * p->s; }
static float PY(const Pen *p, float y) { return p->r.y + y * p->s; }
static void  L(const Pen *p, float x0, float y0, float x1, float y1) { canvas_line(p->c, PX(p, x0), PY(p, y0), PX(p, x1), PY(p, y1), p->t, p->v); }
static void  arc(const Pen *p, float cx, float cy, float rad, float a0, float a1)
{
	int   n  = 16;
	float px = cx + rad * cosf(a0), py = cy + rad * sinf(a0);
	for (int i = 1; i <= n; i++) {
		float a = a0 + (a1 - a0) * i / n;
		float x = cx + rad * cosf(a), y = cy + rad * sinf(a);
		L(p, px, py, x, y);
		px = x;
		py = y;
	}
}

static void star(const Pen *p, bool filled)
{
	float cx = 12, cy = 12.8f, ro = 11, ri = 4.6f;
	float xs[10], ys[10];
	for (int i = 0; i < 10; i++) {
		float a = -1.5707963f + i * 0.6283185f;
		float rr = i % 2 ? ri : ro;
		xs[i]    = cx + rr * cosf(a);
		ys[i]    = cy + rr * sinf(a);
	}
	if (filled) {
		/* scanline fill of the star polygon */
		int y0 = (int) PY(p, 1), y1 = (int) PY(p, 24);
		for (int y = y0; y <= y1; y++) {
			float yy = (y + 0.5f - p->r.y) / p->s;
			float xi[10];
			int   n = 0;
			for (int i = 0; i < 10; i++) {
				int   j  = (i + 1) % 10;
				float ya = ys[i], yb = ys[j];
				if ((ya <= yy && yb > yy) || (yb <= yy && ya > yy)) xi[n++] = xs[i] + (yy - ya) * (xs[j] - xs[i]) / (yb - ya);
			}
			for (int a = 0; a < n; a++)
				for (int b = a + 1; b < n; b++)
					if (xi[b] < xi[a]) {
						float t = xi[a];
						xi[a]   = xi[b];
						xi[b]   = t;
					}
			for (int k = 0; k + 1 < n; k += 2) canvas_hline(p->c, (int) PX(p, xi[k]), (int) PX(p, xi[k + 1]), y, 1, p->v);
		}
	}
	for (int i = 0; i < 10; i++) L(p, xs[i], ys[i], xs[(i + 1) % 10], ys[(i + 1) % 10]);
}

void ui_icon(Canvas *c, Icon icon, Rect r, uint8_t v)
{
	Pen p = { c, r, r.w / 24.0f, MB_MAX(2.0f, r.w / 12.0f), v };
	switch (icon) {
	case ICON_BACK: L(&p, 15, 4, 7, 12); L(&p, 7, 12, 15, 20); break;
	case ICON_PREV: L(&p, 15, 4, 7, 12); L(&p, 7, 12, 15, 20); break;
	case ICON_NEXT: L(&p, 9, 4, 17, 12); L(&p, 17, 12, 9, 20); break;
	case ICON_CHEVRON_UP: L(&p, 4, 16, 12, 8); L(&p, 12, 8, 20, 16); break;
	case ICON_CHEVRON_DOWN: L(&p, 4, 8, 12, 16); L(&p, 12, 16, 20, 8); break;
	case ICON_CLOSE:
	case ICON_CROSS: L(&p, 5, 5, 19, 19); L(&p, 19, 5, 5, 19); break;
	case ICON_CHECK: L(&p, 3, 13, 9, 19); L(&p, 9, 19, 21, 5); break;
	case ICON_PLUS: L(&p, 12, 4, 12, 20); L(&p, 4, 12, 20, 12); break;
	case ICON_PEN:
		L(&p, 5, 19, 17, 7); L(&p, 17, 7, 20, 4); L(&p, 4, 20, 5, 19);
		L(&p, 15, 5, 19, 9); L(&p, 7, 17, 4, 20);
		break;
	case ICON_ERASER:
		L(&p, 9, 20, 3, 14); L(&p, 3, 14, 13, 4); L(&p, 13, 4, 21, 12); L(&p, 21, 12, 13, 20);
		L(&p, 13, 20, 9, 20); L(&p, 8, 9, 16, 17); L(&p, 13, 20, 21, 20);
		break;
	case ICON_UNDO:
		arc(&p, 12, 13, 7, -2.6f, 1.6f);
		L(&p, 5.3f, 9.5f, 4, 4); L(&p, 5.3f, 9.5f, 10.5f, 8.5f);
		break;
	case ICON_REDO:
		arc(&p, 12, 13, 7, 1.54f, 5.74f);
		L(&p, 18.7f, 9.5f, 20, 4); L(&p, 18.7f, 9.5f, 13.5f, 8.5f);
		break;
	case ICON_TRASH:
		L(&p, 4, 6, 20, 6); L(&p, 9, 6, 10, 3); L(&p, 10, 3, 14, 3); L(&p, 14, 3, 15, 6);
		L(&p, 6, 6, 7, 21); L(&p, 7, 21, 17, 21); L(&p, 17, 21, 18, 6);
		L(&p, 10, 10, 10, 17); L(&p, 14, 10, 14, 17);
		break;
	case ICON_BULB:
		arc(&p, 12, 9.5f, 6, 2.3f, 7.1f);
		L(&p, 8, 14, 9, 17); L(&p, 16, 14, 15, 17); L(&p, 9, 17, 15, 17); L(&p, 9.5f, 20, 14.5f, 20);
		break;
	case ICON_STAR: star(&p, true); break;
	case ICON_STAR_EMPTY: star(&p, false); break;
	case ICON_BACKSPACE:
		L(&p, 8, 5, 21, 5); L(&p, 21, 5, 21, 19); L(&p, 21, 19, 8, 19); L(&p, 8, 19, 2, 12); L(&p, 2, 12, 8, 5);
		L(&p, 11, 9, 17, 15); L(&p, 17, 9, 11, 15);
		break;
	case ICON_FLAME:
		L(&p, 12, 2, 17, 10); arc(&p, 12, 15, 6, -0.6f, 3.74f); L(&p, 12, 2, 7, 10);
		break;
	case ICON_LASSO: /* a dashed loop with a tail, as on the Kobo notebook */
		for (int k = 0; k < 8; k++) arc(&p, 12, 9.5f, 8, k * 0.785f, k * 0.785f + 0.45f);
		L(&p, 9, 17, 8, 20); L(&p, 8, 20, 10, 22);
		break;
	}
}

void ui_stars(Canvas *c, int x, int y, int size, int filled, int total)
{
	for (int i = 0; i < total; i++)
		ui_icon(c, i < filled ? ICON_STAR : ICON_STAR_EMPTY, rect_make(x + i * (size + size / 5), y, size, size), i < filled ? GRAY_BLACK : GRAY_MID);
}

void ui_progress(Canvas *c, Rect r, int done, int total)
{
	if (total <= 0) return;
	int gap = MB_MAX(4, r.h);
	int w   = (r.w - gap * (total - 1)) / total;
	if (w < 6) { /* too many segments: plain bar */
		canvas_fill_rect(c, r, GRAY_LIGHT);
		canvas_fill_rect(c, rect_make(r.x, r.y, r.w * done / total, r.h), GRAY_BLACK);
		return;
	}
	for (int i = 0; i < total; i++) {
		Rect s = rect_make(r.x + i * (w + gap), r.y, w, r.h);
		canvas_fill_rect(c, s, i < done ? GRAY_BLACK : GRAY_LIGHT);
	}
}
