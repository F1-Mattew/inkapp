/*
 * notebook.c - the scratch paper under each question, modelled on the Kobo
 * Advanced Notebook (firmware 4.46) so that it feels the same:
 *
 *   - tools in the toolbar: pen, lasso, eraser, then undo and redo;
 *   - tapping the active pen opens the pen menu: ballpoint, fountain pen,
 *     calligraphy, brush and highlighter, five sizes each, ten pen colours
 *     and five highlighter colours;
 *   - tapping the active eraser opens the eraser menu: whole stroke or
 *     precise, and clear page;
 *   - the stylus: the eraser end erases with the chosen eraser, holding the
 *     button draws with the highlighter, the tip uses the toolbar tool;
 *   - draw a shape and keep the pen still: it snaps to a clean shape;
 *   - scribble over ink to erase it;
 *   - lasso: circle strokes, then drag them, resize them with the corner
 *     handle, or delete them;
 *   - swipe the paper with a finger to change page;
 *   - double-tap handwriting with a finger (or lasso it) to select it, then
 *     tap Formula or Text to turn it into a typeset formula or into text,
 *     with our own recogniser (recog/).
 *
 * The settings are kept in data/notebook.txt, like the notebook keeps them.
 */
#include "app.h"
#include "strings.h"
#include "gfx/palette.h"
#include "ink/shape.h"
#include "recog/recog.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Sizes of the Kobo notebook, at 300 dpi: pens 0.4/0.6/0.8/1.0/1.5 mm,
 * highlighter 2/4/6/8/10 mm. Eraser radius 2.5 mm. */
static const int PEN_SIZES[NB_SIZES] = { 5, 7, 9, 12, 18 };
static const int HL_SIZES[NB_SIZES]  = { 24, 47, 71, 94, 118 };
#define ERASER_RADIUS 30
#define HOLD_MS 600

/* ---- settings --------------------------------------------------------------------- */

static void defaults(NbSettings *s)
{
	*s = (NbSettings) { .tool = NB_PEN, .pen = INK_BALLPOINT, .size = { 1, 1, 1, 1, 4 }, .color = 0, .hl_color = 0,
		                .erase_mode = ERASE_STROKE };
}

void nb_settings_load(App *a)
{
	NbSettings *s = &a->nb;
	defaults(s);
	char *path = path_join(a->data_dir, "notebook.txt");
	char *data = file_read_all(path, NULL);
	free(path);
	if (!data) return;
	for (char *line = strtok(data, "\n"); line; line = strtok(NULL, "\n")) {
		int v[5];
		if (sscanf(line, "tool %d", &v[0]) == 1 && v[0] >= 0 && v[0] <= NB_ERASER) s->tool = v[0];
		else if (sscanf(line, "pen %d", &v[0]) == 1 && v[0] >= 0 && v[0] < INK_PEN_COUNT) s->pen = v[0];
		else if (sscanf(line, "size %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5) {
			for (int i = 0; i < 5; i++)
				if (v[i] >= 0 && v[i] < NB_SIZES) s->size[i] = v[i];
		} else if (sscanf(line, "color %d", &v[0]) == 1 && v[0] >= 0 && v[0] < PEN_COLOR_COUNT) s->color = v[0];
		else if (sscanf(line, "highlight %d", &v[0]) == 1 && v[0] >= 0 && v[0] < HL_COLOR_COUNT) s->hl_color = v[0];
		else if (sscanf(line, "eraser %d", &v[0]) == 1 && (v[0] == ERASE_STROKE || v[0] == ERASE_PRECISE)) s->erase_mode = v[0];
	}
	if (s->tool == NB_LASSO) s->tool = NB_PEN; /* like the notebook, start with a pen */
	free(data);
}

void nb_settings_save(App *a)
{
	const NbSettings *s = &a->nb;
	char *txt  = xasprintf("tool %d\npen %d\nsize %d %d %d %d %d\ncolor %d\nhighlight %d\neraser %d\n", s->tool, s->pen,
	                       s->size[0], s->size[1], s->size[2], s->size[3], s->size[4], s->color, s->hl_color, s->erase_mode);
	char *path = path_join(a->data_dir, "notebook.txt");
	file_write_atomic(path, txt, strlen(txt));
	free(path);
	free(txt);
}

static int pen_width(App *a, int pen)
{
	int i = a->nb.size[pen];
	return dp(&a->ui, pen == INK_HIGHLIGHTER ? HL_SIZES[i] : PEN_SIZES[i]);
}
static int pen_color(App *a, int pen) { return pen == INK_HIGHLIGHTER ? a->nb.hl_color : a->nb.color; }

/* ---- selection ------------------------------------------------------------------------ */

static void sel_clear(Run *r)
{
	free(r->sel);
	r->sel  = NULL;
	r->nsel = 0;
	r->drag = 0;
}

void nb_item_reset(App *a)
{
	Run *r = &a->run;
	r->menu     = MENU_NONE;
	r->lassoing = false;
	r->nloop    = 0;
	r->swiping  = false;
	sel_clear(r);
}

void nb_free(App *a)
{
	Run *r = &a->run;
	sel_clear(r);
	free(r->loop);
	r->loop     = NULL;
	r->loop_cap = r->nloop = 0;
}

/* ---- the paper layer ------------------------------------------------------------------- */

void nb_layer_paint(App *a, Rect area)
{
	Run    *r = &a->run;
	Canvas *L = r->layer;
	area      = rect_intersect(area, r->writable);
	if (rect_empty(area)) return;
	canvas_set_clip(L, area);
	canvas_fill_rect(L, area, GRAY_WHITE);
	/* dot grid, 5 mm apart, anchored to the writing area */
	int sp = dp(&a->ui, 60), d = MB_MAX(2, dp(&a->ui, 3));
	int gx0 = r->writable.x + sp / 2, gy0 = r->writable.y + sp / 2;
	int y0 = gy0 + ((area.y - gy0 + sp - 1) / sp) * sp;
	if (area.y < gy0) y0 = gy0;
	for (int y = y0; y < area.y + area.h; y += sp)
		for (int x = gx0; x < area.x + area.w; x += sp)
			if (x >= area.x) canvas_fill_rect(L, rect_make(x - d / 2, y - d / 2, d, d), GRAY_LIGHT);
	ink_render(ink_page(r->ink), L, area);
	canvas_reset_clip(L);
}

void nb_layer_rebuild(App *a)
{
	nb_layer_paint(a, a->run.writable);
	a->run.layer_valid = true;
}

static void ink_flush(App *a)
{
	Run *r = &a->run;
	if (rect_empty(r->ink_dirty)) return;
	Rect d = rect_intersect(r->ink_dirty, r->scratch);
	/* black pen ink on paper comes out right with the fast waveform; the
	 * lasso loop crosses other ink, which then needs a proper refresh */
	if (r->lassoing) app_present_rect(a, d, REFRESH_FAST);
	else app_present_ink(a, d);
	r->ink_dirty  = rect_make(0, 0, 0, 0);
	r->last_flush = time_ms();
}

/* Repaint part of the paper (after erasing, a shape, a move...). */
static void repaint_area(App *a, Rect area)
{
	Run *r = &a->run;
	nb_layer_paint(a, area);
	Rect vis = rect_intersect(area, r->scratch);
	canvas_copy_rect(a->canvas, r->layer, vis);
	app_present_rect(a, vis, REFRESH_UI);
}

static void draw_point(App *a, int x, int y, int pressure)
{
	Run     *r  = &a->run;
	Rect     d  = ink_stroke_add(r->ink, x, y, pressure);
	InkPage *pg = ink_page(r->ink);
	Stroke  *s  = &pg->strokes[pg->n - 1];
	canvas_set_clip(r->layer, r->writable);
	ink_render_last_segment(s, r->layer);
	canvas_reset_clip(r->layer);
	canvas_set_clip(a->canvas, r->scratch);
	ink_render_last_segment(s, a->canvas);
	canvas_reset_clip(a->canvas);
	r->ink_dirty = rect_union(r->ink_dirty, d);
}

/* ---- toolbar ------------------------------------------------------------------------------ */

/* A dot of the current pen colour and size in the corner of the pen button. */
static void pen_badge(App *a, int x, int y, int s)
{
	UI     *ui  = &a->ui;
	int     pen = a->nb.pen;
	float   rad = (float) (dp(ui, 7) + a->nb.size[pen] * dp(ui, 2));
	float   cx = (float) (x + s - dp(ui, 26)), cy = (float) (y + s - dp(ui, 26));
	canvas_disc(a->canvas, cx, cy, rad + dp(ui, 3), GRAY_WHITE);
	uint8_t g = pen == INK_HIGHLIGHTER ? hl_color_gray(a->nb.hl_color) : pen_color_gray(a->nb.color);
	uint8_t t = pen == INK_HIGHLIGHTER ? hl_color_tint(a->nb.hl_color) : pen_color_tint(a->nb.color);
	canvas_ink_line(a->canvas, cx, cy, cx, cy, 2 * rad, g, t, false);
}

int nb_draw_tools(App *a, int x, int y, int s)
{
	UI  *ui = &a->ui;
	Run *r  = &a->run;
	ui_icon_button(ui, ID_TOOL_PEN, rect_make(x, y, s, s), ICON_PEN, a->nb.tool == NB_PEN, true);
	pen_badge(a, x, y, s);
	x += s;
	ui_icon_button(ui, ID_TOOL_LASSO, rect_make(x, y, s, s), ICON_LASSO, a->nb.tool == NB_LASSO, true);
	x += s;
	ui_icon_button(ui, ID_TOOL_ERASER, rect_make(x, y, s, s), ICON_ERASER, a->nb.tool == NB_ERASER, true);
	x += s;
	ui_icon_button(ui, ID_UNDO, rect_make(x, y, s, s), ICON_UNDO, false, ink_can_undo(r->ink));
	x += s;
	ui_icon_button(ui, ID_REDO, rect_make(x, y, s, s), ICON_REDO, false, ink_can_redo(r->ink));
	return x + s;
}

/* ---- menus --------------------------------------------------------------------------------- */

static Rect option_box(Canvas *c, UI *ui, Rect r, bool selected)
{
	canvas_round_rect(c, r, dp(ui, 14), GRAY_WHITE, selected ? dp(ui, 5) : dp(ui, 2), selected ? GRAY_BLACK : GRAY_LIGHT);
	return r;
}

/* A short wavy sample stroke drawn with a pen, as in the notebook's pen menu. */
static void pen_sample(App *a, Rect box, int pen, int width, int color)
{
	Stroke   s   = { 0 };
	InkPoint pts[48];
	s.pts   = pts;
	s.pen   = (uint8_t) pen;
	s.color = (uint8_t) color;
	s.width = (uint8_t) MB_MIN(width, box.h / 3);
	for (int i = 0; i < 48; i++) {
		float t = i / 47.0f;
		pts[i]  = (InkPoint) { (int16_t) (box.x + box.w * (0.15f + 0.7f * t)),
			                   (int16_t) (box.y + box.h / 2 + sinf(t * 6.2832f) * box.h * 0.18f),
			                   (uint8_t) (60 + 190 * sinf(t * 3.1416f)) };
	}
	s.n = 48;
	Rect old = a->canvas->clip;
	canvas_set_clip(a->canvas, rect_inset(box, dp(&a->ui, 6)));
	ink_render_stroke(&s, a->canvas);
	a->canvas->clip = old;
}

static Rect menu_panel(App *a, int h)
{
	Run *r      = &a->run;
	int  bottom = r->writable.y + r->writable.h - dp(&a->ui, 10);
	int  m      = dp(&a->ui, 16);
	return rect_make(m, bottom - h, a->canvas->w - 2 * m, h);
}

static void draw_pen_menu(App *a)
{
	UI     *ui  = &a->ui;
	Canvas *c   = a->canvas;
	int     pad = dp(ui, 20), row_label = dp(ui, 44);
	int     h_types = dp(ui, 170), h_sizes = dp(ui, 110), h_colors = dp(ui, 100);
	Rect    p   = menu_panel(a, pad + row_label + h_types + row_label + h_sizes + row_label + h_colors + pad);
	canvas_round_rect(c, p, dp(ui, 24), GRAY_WHITE, dp(ui, 3), GRAY_BLACK);
	ui_hit(ui, ID_MENU_BG, p);
	int pen = a->nb.pen, y = p.y + pad, fs = dp(ui, FS_SMALL);
	int inner_w = p.w - 2 * pad;

	/* pens */
	draw_text(c, FONT_SANS_BOLD, fs, (float) (p.x + pad), (float) (y + fs), S.pen_title, GRAY_DARK);
	y += row_label;
	int gap = dp(ui, 12), bw = (inner_w - 4 * gap) / 5;
	for (int i = 0; i < INK_PEN_COUNT; i++) {
		Rect b = option_box(c, ui, rect_make(p.x + pad + i * (bw + gap), y, bw, h_types), i == pen);
		pen_sample(a, rect_make(b.x, b.y, b.w, b.h - dp(ui, 44)), i, pen_width(a, i), pen_color(a, i));
		char *lab = text_ellipsize(FONT_SANS, fs, S.pen_names[i], b.w - dp(ui, 12));
		draw_text_centered(c, FONT_SANS, fs, rect_make(b.x, b.y + b.h - dp(ui, 50), b.w, dp(ui, 44)), lab, GRAY_BLACK);
		free(lab);
		ui_hit(ui, ID_PEN_TYPE_BASE + i, b);
	}
	y += h_types;

	/* sizes */
	draw_text(c, FONT_SANS_BOLD, fs, (float) (p.x + pad), (float) (y + fs + dp(ui, 8)), S.size_title, GRAY_DARK);
	y += row_label;
	for (int i = 0; i < NB_SIZES; i++) {
		Rect  b  = option_box(c, ui, rect_make(p.x + pad + i * (bw + gap), y, bw, h_sizes), i == a->nb.size[pen]);
		float cx = b.x + b.w / 2.0f, cy = b.y + b.h / 2.0f;
		if (pen == INK_HIGHLIGHTER) {
			float t = (float) MB_MIN(dp(ui, HL_SIZES[i]) * 0.6f, b.h - dp(ui, 24));
			canvas_ink_line(c, cx - b.w * 0.3f, cy, cx + b.w * 0.3f, cy, t, hl_color_gray(a->nb.hl_color),
			                hl_color_tint(a->nb.hl_color), true);
		} else {
			float d = (float) dp(ui, PEN_SIZES[i]) * 1.6f;
			canvas_ink_line(c, cx, cy, cx, cy, d, pen_color_gray(a->nb.color), pen_color_tint(a->nb.color), false);
		}
		ui_hit(ui, ID_PEN_SIZE_BASE + i, b);
	}
	y += h_sizes;

	/* colours */
	draw_text(c, FONT_SANS_BOLD, fs, (float) (p.x + pad), (float) (y + fs + dp(ui, 8)), S.color_title, GRAY_DARK);
	y += row_label;
	int n   = pen == INK_HIGHLIGHTER ? HL_COLOR_COUNT : PEN_COLOR_COUNT;
	int cur = pen == INK_HIGHLIGHTER ? a->nb.hl_color : a->nb.color;
	int cw  = inner_w / PEN_COLOR_COUNT;
	for (int i = 0; i < n; i++) {
		Rect  b   = rect_make(p.x + pad + i * cw, y, cw, h_colors);
		float cx  = b.x + b.w / 2.0f, cy = b.y + b.h / 2.0f, rad = dp(ui, 30);
		if (i == cur) canvas_disc(c, cx, cy, rad + dp(ui, 10), GRAY_BLACK), canvas_disc(c, cx, cy, rad + dp(ui, 5), GRAY_WHITE);
		uint8_t g = pen == INK_HIGHLIGHTER ? hl_color_gray(i) : pen_color_gray(i);
		uint8_t t = pen == INK_HIGHLIGHTER ? hl_color_tint(i) : pen_color_tint(i);
		canvas_disc(c, cx, cy, rad + 1, GRAY_MID); /* thin outline so pale colours show on white */
		canvas_ink_line(c, cx, cy, cx, cy, 2 * rad - 2, g, t, false);
		ui_hit(ui, ID_PEN_COLOR_BASE + i, b);
	}
}

static void draw_eraser_menu(App *a)
{
	UI     *ui  = &a->ui;
	Canvas *c   = a->canvas;
	int     pad = dp(ui, 20), fs = dp(ui, FS_SMALL), bh = dp(ui, 130);
	Rect    p   = menu_panel(a, pad + dp(ui, 44) + bh + pad + dp(ui, 96) + pad);
	canvas_round_rect(c, p, dp(ui, 24), GRAY_WHITE, dp(ui, 3), GRAY_BLACK);
	ui_hit(ui, ID_MENU_BG, p);
	int y = p.y + pad;
	draw_text(c, FONT_SANS_BOLD, fs, (float) (p.x + pad), (float) (y + fs), S.eraser_title, GRAY_DARK);
	y += dp(ui, 44);
	int         gap    = dp(ui, 16), bw = (p.w - 2 * pad - gap) / 2;
	const char *labs[] = { S.erase_stroke, S.erase_precise };
	for (int i = 0; i < 2; i++) {
		Rect b = option_box(c, ui, rect_make(p.x + pad + i * (bw + gap), y, bw, bh), a->nb.erase_mode == i);
		/* picture: a stroke, either gone entirely or with a gap */
		float y0 = b.y + dp(ui, 40), x0 = b.x + dp(ui, 40), x1 = b.x + b.w - dp(ui, 40);
		if (i == ERASE_STROKE) canvas_dashed_line(c, x0, y0, x1, y0, (float) dp(ui, 5), (float) dp(ui, 10), GRAY_LIGHT);
		else {
			canvas_line(c, x0, y0, x0 + (x1 - x0) * 0.4f, y0, (float) dp(ui, 5), GRAY_BLACK);
			canvas_line(c, x0 + (x1 - x0) * 0.6f, y0, x1, y0, (float) dp(ui, 5), GRAY_BLACK);
		}
		draw_text_centered(c, FONT_SANS, dp(ui, FS_LABEL), rect_make(b.x, b.y + b.h - dp(ui, 66), b.w, dp(ui, 56)), labs[i],
		                   GRAY_BLACK);
		ui_hit(ui, i == ERASE_STROKE ? ID_ERASE_STROKE : ID_ERASE_PRECISE, b);
	}
	y += bh + pad;
	ui_button(ui, ID_CLEAR, rect_make(p.x + pad, y, p.w - 2 * pad, dp(ui, 96)), S.clear_page, BTN_SECONDARY);
}

static Rect sel_frame(App *a) { return rect_inset(a->run.sel_box, -dp(&a->ui, 14)); }
static Rect sel_handle(App *a)
{
	Rect f = sel_frame(a);
	int  h = dp(&a->ui, 44);
	return rect_make(f.x + f.w - h / 2, f.y + f.h - h / 2, h, h);
}

static void dashed_rect(Canvas *c, Rect f, float w, float dash, uint8_t v)
{
	canvas_dashed_line(c, f.x, f.y, f.x + f.w, f.y, w, dash, v);
	canvas_dashed_line(c, f.x + f.w, f.y, f.x + f.w, f.y + f.h, w, dash, v);
	canvas_dashed_line(c, f.x + f.w, f.y + f.h, f.x, f.y + f.h, w, dash, v);
	canvas_dashed_line(c, f.x, f.y + f.h, f.x, f.y, w, dash, v);
}

static void draw_selection(App *a)
{
	UI     *ui = &a->ui;
	Canvas *c  = a->canvas;
	Run    *r  = &a->run;
	Rect    f  = sel_frame(a);
	canvas_set_clip(c, r->scratch);
	dashed_rect(c, f, (float) dp(ui, 3), (float) dp(ui, 12), GRAY_BLACK);
	Rect hd = sel_handle(a);
	canvas_fill_rect(c, hd, GRAY_BLACK);
	canvas_fill_rect(c, rect_inset(hd, dp(ui, 6)), GRAY_WHITE);
	canvas_reset_clip(c);
	/* actions above the frame (or below when there is no room) */
	int  bw = dp(ui, 200), bh = dp(ui, 84), gap = dp(ui, 12);
	int  by = f.y - bh - gap;
	if (by < r->scratch.y) by = MB_MIN(f.y + f.h + gap, r->scratch.y + r->scratch.h - bh);
	/* convert to a formula or to text, delete, done */
	int  bx = MB_CLAMP(f.x, dp(ui, 10), c->w - 4 * bw - 3 * gap - dp(ui, 10));
	bool any = false;
	InkPage *pg = ink_page(r->ink);
	for (int i = 0; i < r->nsel; i++) any |= pg->strokes[r->sel[i]].pen != INK_TEXT && pg->strokes[r->sel[i]].pen != INK_HIGHLIGHTER;
	ui_button(ui, ID_SEL_CONVERT, rect_make(bx, by, bw, bh), S.to_formula, any ? BTN_SECONDARY : BTN_DISABLED);
	ui_button(ui, ID_SEL_TEXT, rect_make(bx + bw + gap, by, bw, bh), r->reading ? S.reading : S.to_text, any && !r->reading ? BTN_SECONDARY : BTN_DISABLED);
	ui_button(ui, ID_SEL_DELETE, rect_make(bx + 2 * (bw + gap), by, bw, bh), S.delete_, BTN_SECONDARY);
	ui_button(ui, ID_SEL_DONE, rect_make(bx + 3 * (bw + gap), by, bw, bh), S.done, BTN_PRIMARY);
}

void nb_draw_overlay(App *a)
{
	Run *r = &a->run;
	if (r->nsel > 0 && !r->drag) draw_selection(a);
	if (r->menu == MENU_PEN) draw_pen_menu(a);
	else if (r->menu == MENU_ERASER) draw_eraser_menu(a);
}

/* ---- converting handwriting ------------------------------------------------------------------ */

/* Can this stroke be converted? (pen ink only: not highlighter, not a formula) */
static bool convertible(const Stroke *s) { return !s->hidden && s->n > 0 && s->pen != INK_HIGHLIGHTER && s->pen != INK_TEXT; }

static RStroke *to_rstrokes(const InkPage *pg, const int *idx, int n, int *out_n)
{
	RStroke *rs = xcalloc((size_t) (n ? n : 1), sizeof(RStroke));
	int      m  = 0;
	for (int i = 0; i < n; i++) {
		const Stroke *s = &pg->strokes[idx[i]];
		if (!convertible(s)) continue;
		RPoint *p = xcalloc((size_t) s->n, sizeof(RPoint));
		for (int k = 0; k < s->n; k++) p[k] = (RPoint){ s->pts[k].x, s->pts[k].y };
		rs[m].pts = p;
		rs[m].n   = s->n;
		m++;
	}
	*out_n = m;
	return rs;
}

static int cmp_int(const void *a, const void *b) { return *(const int *) a - *(const int *) b; }

bool nb_convert(App *a, const int *sel, int n)
{
	Run     *r  = &a->run;
	InkPage *pg = ink_page(r->ink);
	if (n <= 0) return false;
	/* writing order = stroke order */
	int *idx = xcalloc((size_t) n, sizeof(int));
	int  m   = 0;
	for (int i = 0; i < n; i++)
		if (convertible(&pg->strokes[sel[i]])) idx[m++] = sel[i];
	qsort(idx, (size_t) m, sizeof(int), cmp_int);
	int      ns;
	RStroke *rs  = to_rstrokes(pg, idx, m, &ns);
	char    *tex = ns ? recog_expression(rs, ns) : xstrdup("");
	float    ref = recog_ref_height(rs, ns);
	LOG_INFO("convert: %d strokes -> \"%s\"", ns, tex);
	int tw, th;
	if (tex[0] && !ink_text_size(tex, 40, &tw, &th)) {
		/* the line model wrote something the formula engine cannot typeset
		 * (a matrix, a blackboard letter...): use the symbol engine */
		free(tex);
		tex = recog_expression_symbols(rs, ns);
		LOG_INFO("convert: not typeset, symbol engine -> \"%s\"", tex);
	}
	for (int i = 0; i < ns; i++) free((void *) rs[i].pts);
	free(rs);
	bool ok = false;
	if (tex[0]) {
		Rect box = { 0, 0, 0, 0 };
		for (int i = 0; i < m; i++) box = rect_union(box, pg->strokes[idx[i]].bbox);
		/* a digit is about 0.7 em: keep the size of the handwriting */
		int  px = MB_CLAMP((int) lroundf(ref / 0.7f), dp(&a->ui, 28), dp(&a->ui, 140));
		Rect d  = ink_convert(r->ink, idx, m, tex, px, box.x, box.y + box.h / 2);
		ok      = !rect_empty(d);
		if (ok) {
			r->layer_valid = false;
			app_refresh(a, REFRESH_UI);
		}
	}
	free(tex);
	free(idx);
	return ok;
}

bool nb_convert_text(App *a, const int *sel, int n)
{
	Run     *r  = &a->run;
	InkPage *pg = ink_page(r->ink);
	if (n <= 0) return false;
	int *idx = xcalloc((size_t) n, sizeof(int));
	int  m   = 0;
	for (int i = 0; i < n; i++)
		if (convertible(&pg->strokes[sel[i]])) idx[m++] = sel[i];
	qsort(idx, (size_t) m, sizeof(int), cmp_int);
	r->reading = true;
	app_refresh(a, REFRESH_UI);
	r->reading = false;
	int       ns;
	RStroke  *rs = to_rstrokes(pg, idx, m, &ns);
	RTextLine lines[32];
	int       nl = ns ? recog_text(rs, ns, lines, 32) : 0;
	for (int i = 0; i < ns; i++) free((void *) rs[i].pts);
	free(rs);
	bool ok = false;
	for (int l = 0; l < nl; l++) {
		LOG_INFO("convert to text: line %d, %d strokes -> \"%s\"", l + 1, lines[l].nstrokes, lines[l].text);
		if (!lines[l].text[0]) continue;
		int *li  = xcalloc((size_t) lines[l].nstrokes, sizeof(int));
		Rect box = { 0, 0, 0, 0 };
		for (int k = 0; k < lines[l].nstrokes; k++) {
			li[k] = idx[lines[l].strokes[k]];
			box   = rect_union(box, pg->strokes[li[k]].bbox);
		}
		char *tex = xasprintf("\\text{%s}", lines[l].text);
		/* a tall letter is about 0.7 em: keep the size of the handwriting */
		int px = MB_CLAMP((int) lroundf(lines[l].height / 0.7f), dp(&a->ui, 28), dp(&a->ui, 140));
		ok |= !rect_empty(ink_convert(r->ink, li, lines[l].nstrokes, tex, px, box.x, box.y + box.h / 2));
		free(tex);
		free(li);
	}
	recog_text_free(lines, nl);
	free(idx);
	if (ok) {
		r->layer_valid = false;
		app_refresh(a, REFRESH_UI);
	}
	return ok;
}

/* The writing around (x, y): strokes near the point, then everything close
 * to those (on the same line, or just above or below as in a fraction). */
static bool convert_at(App *a, int x, int y)
{
	InkPage *pg = ink_page(a->run.ink);
	int     *all = xcalloc((size_t) (pg->n ? pg->n : 1), sizeof(int));
	int      na  = 0;
	for (int i = 0; i < pg->n; i++)
		if (convertible(&pg->strokes[i])) all[na++] = i;
	int      nrs;
	RStroke *rs  = to_rstrokes(pg, all, na, &nrs);
	float    ref = recog_ref_height(rs, nrs);
	for (int i = 0; i < nrs; i++) free((void *) rs[i].pts);
	free(rs);
	bool *in   = xcalloc((size_t) (na ? na : 1), sizeof(bool));
	int   nin  = 0;
	int   near = dp(&a->ui, 40);
	for (int i = 0; i < na; i++)
		if (rect_contains(rect_inset(pg->strokes[all[i]].bbox, -near), x, y)) in[i] = true, nin++;
	int gx = (int) (ref * 1.2f) + dp(&a->ui, 8), gy = (int) (ref * 0.5f) + dp(&a->ui, 4);
	int space = (int) (ref * 2.2f); /* between two words, side by side */
	for (bool grew = nin > 0; grew;) {
		grew = false;
		for (int i = 0; i < na; i++) {
			if (in[i]) continue;
			Rect b      = pg->strokes[all[i]].bbox;
			Rect around = rect_make(b.x - gx, b.y - gy, b.w + 2 * gx, b.h + 2 * gy);
			Rect beside = rect_make(b.x - space, b.y, b.w + 2 * space, b.h);
			for (int j = 0; j < na; j++)
				if (in[j] && (!rect_empty(rect_intersect(around, pg->strokes[all[j]].bbox)) ||
				              !rect_empty(rect_intersect(beside, pg->strokes[all[j]].bbox)))) {
					in[i] = true;
					nin++;
					grew = true;
					break;
				}
		}
	}
	int *sel = xcalloc((size_t) (nin ? nin : 1), sizeof(int));
	int  k   = 0;
	for (int i = 0; i < na; i++)
		if (in[i]) sel[k++] = all[i];
	/* select it: the selection offers Formula and Text */
	Run *r = &a->run;
	sel_clear(r);
	r->sel  = sel;
	r->nsel = k;
	if (k) r->sel_box = ink_selection_bbox(r->ink, r->sel, r->nsel);
	free(in);
	free(all);
	if (k) app_refresh(a, REFRESH_UI);
	return k > 0;
}

/* ---- taps ----------------------------------------------------------------------------------- */

static void set_tool(App *a, int tool)
{
	Run *r = &a->run;
	if (a->nb.tool == tool) {
		/* tapping the active tool opens (or closes) its menu */
		NbMenu m = tool == NB_PEN ? MENU_PEN : tool == NB_ERASER ? MENU_ERASER : MENU_NONE;
		r->menu  = r->menu == m ? MENU_NONE : m;
		return;
	}
	a->nb.tool = tool;
	r->menu    = MENU_NONE;
	nb_settings_save(a);
}

bool nb_tap(App *a, int id)
{
	Run *r = &a->run;
	bool menu_id = id == ID_MENU_BG || id == ID_ERASE_STROKE || id == ID_ERASE_PRECISE || id == ID_CLEAR ||
	               (id >= ID_PEN_TYPE_BASE && id < ID_PEN_COLOR_BASE + PEN_COLOR_COUNT);
	bool tool_id = id == ID_TOOL_PEN || id == ID_TOOL_ERASER;
	if (r->menu != MENU_NONE && !menu_id && !tool_id) r->menu = MENU_NONE; /* a tap elsewhere closes the menu */
	if (id != ID_SEL_DELETE && id != ID_SEL_DONE && id != ID_SEL_CONVERT && id != ID_SEL_TEXT && r->nsel && id != 0) sel_clear(r);

	switch (id) {
	case ID_TOOL_PEN: set_tool(a, NB_PEN); return true;
	case ID_TOOL_LASSO: set_tool(a, NB_LASSO); return true;
	case ID_TOOL_ERASER: set_tool(a, NB_ERASER); return true;
	case ID_MENU_BG: return true;
	case ID_ERASE_STROKE:
	case ID_ERASE_PRECISE:
		a->nb.erase_mode = id == ID_ERASE_STROKE ? ERASE_STROKE : ERASE_PRECISE;
		r->menu          = MENU_NONE;
		nb_settings_save(a);
		return true;
	case ID_CLEAR:
		ink_clear_page(r->ink);
		r->menu        = MENU_NONE;
		r->layer_valid = false;
		return true;
	case ID_UNDO: ink_undo(r->ink); r->layer_valid = false; return true;
	case ID_REDO: ink_redo(r->ink); r->layer_valid = false; return true;
	case ID_SEL_DELETE:
		ink_delete(r->ink, r->sel, r->nsel);
		sel_clear(r);
		r->layer_valid = false;
		return true;
	case ID_SEL_DONE: sel_clear(r); return true;
	case ID_SEL_CONVERT:
	case ID_SEL_TEXT:
		if (id == ID_SEL_TEXT) nb_convert_text(a, r->sel, r->nsel);
		else nb_convert(a, r->sel, r->nsel);
		sel_clear(r);
		r->layer_valid = false;
		return true;
	default: break;
	}
	if (id >= ID_PEN_TYPE_BASE && id < ID_PEN_TYPE_BASE + INK_PEN_COUNT) {
		a->nb.pen = id - ID_PEN_TYPE_BASE;
		nb_settings_save(a);
		return true;
	}
	if (id >= ID_PEN_SIZE_BASE && id < ID_PEN_SIZE_BASE + NB_SIZES) {
		a->nb.size[a->nb.pen] = id - ID_PEN_SIZE_BASE;
		nb_settings_save(a);
		return true;
	}
	if (id >= ID_PEN_COLOR_BASE && id < ID_PEN_COLOR_BASE + PEN_COLOR_COUNT) {
		if (a->nb.pen == INK_HIGHLIGHTER) a->nb.hl_color = MB_MIN(id - ID_PEN_COLOR_BASE, HL_COLOR_COUNT - 1);
		else a->nb.color = id - ID_PEN_COLOR_BASE;
		nb_settings_save(a);
		return true;
	}
	return false;
}

/* ---- shapes and scribbles ----------------------------------------------------------------------- */

static void hold_reset(Run *r, int x, int y)
{
	r->hold_x     = x;
	r->hold_y     = y;
	r->hold_since = time_ms();
}

/* Draw a shape, then keep the pen still: the stroke snaps to a clean shape. */
static void check_hold(App *a)
{
	Run *r = &a->run;
	if (!r->drawing || r->shaped || time_ms() - r->hold_since < HOLD_MS) return;
	InkPage *pg = ink_page(r->ink);
	if (pg->n == 0) return;
	Stroke   *s = &pg->strokes[pg->n - 1];
	InkPoint *pts;
	int       n;
	ShapeKind k = shape_recognize(s->pts, s->n, &pts, &n);
	r->shaped   = true; /* one try per stroke */
	if (k == SHAPE_NONE) return;
	LOG_INFO("shape: %s", shape_name(k));
	ink_flush(a);
	Rect d = ink_stroke_replace(r->ink, pts, n);
	free(pts);
	repaint_area(a, d);
}

/* A scribble: a zigzag that goes back and forth at least four times. */
static bool is_scribble(App *a, const Stroke *s)
{
	if (s->n < 16 || s->pen == INK_HIGHLIGHTER) return false;
	Rect b    = s->bbox;
	bool horiz = b.w >= b.h;
	int  step = dp(&a->ui, 14), turns = 0, dir = 0, acc = 0;
	float len = 0;
	for (int i = 1; i < s->n; i++) {
		int d = horiz ? s->pts[i].x - s->pts[i - 1].x : s->pts[i].y - s->pts[i - 1].y;
		len += hypotf((float) (s->pts[i].x - s->pts[i - 1].x), (float) (s->pts[i].y - s->pts[i - 1].y));
		acc += d;
		if (abs(acc) >= step) {
			int nd = acc > 0 ? 1 : -1;
			if (dir && nd != dir) turns++;
			dir = nd;
			acc = 0;
		}
	}
	return turns >= 4 && len > 2.5f * (float) MB_MAX(b.w, b.h);
}

/* Scribbling over ink erases what it covers (one undo step). */
static bool scribble_erase(App *a)
{
	Run     *r  = &a->run;
	InkPage *pg = ink_page(r->ink);
	Stroke  *s  = &pg->strokes[pg->n - 1];
	if (!is_scribble(a, s)) return false;
	Rect  area = s->bbox;
	int  *hit  = NULL, nhit = 0;
	for (int i = 0; i < pg->n - 1; i++) {
		const Stroke *t = &pg->strokes[i];
		if (t->hidden) continue;
		Rect in = rect_intersect(t->bbox, area);
		/* covered: most of its box is under the scribble */
		if (!rect_empty(in) && (long) in.w * in.h * 2 >= (long) t->bbox.w * t->bbox.h) {
			hit         = xrealloc(hit, (size_t) (nhit + 1) * sizeof(int));
			hit[nhit++] = i;
		}
	}
	if (!nhit) return false;
	s->hidden = true; /* the scribble itself was never committed */
	Rect d    = rect_union(ink_delete(r->ink, hit, nhit), area);
	free(hit);
	repaint_area(a, d);
	return true;
}

/* ---- pen, finger and lasso input ------------------------------------------------------------------- */

static void stroke_begin(App *a, int pen, int x, int y)
{
	Run *r = &a->run;
	ink_stroke_begin_pen(r->ink, pen_width(a, pen), (InkPen) pen, pen_color(a, pen));
	r->drawing = true;
	r->shaped  = false;
	hold_reset(r, x, y);
}

static void loop_add(Run *r, int x, int y)
{
	if (r->nloop == r->loop_cap) {
		r->loop_cap = r->loop_cap ? r->loop_cap * 2 : 256;
		r->loop     = xrealloc(r->loop, (size_t) r->loop_cap * sizeof(InkPoint));
	}
	r->loop[r->nloop++] = (InkPoint) { (int16_t) x, (int16_t) y, 0 };
}

static Rect loop_bbox(const Run *r, int pad)
{
	Rect b = { 0, 0, 0, 0 };
	for (int i = 0; i < r->nloop; i++) b = rect_union(b, rect_make(r->loop[i].x - pad, r->loop[i].y - pad, 2 * pad + 1, 2 * pad + 1));
	return b;
}

/* While dragging a selection, show where it will go as a dashed frame. */
static Rect drag_target(App *a, int x, int y)
{
	Run *r = &a->run;
	Rect f = sel_frame(a);
	int  dx = x - r->drag_x, dy = y - r->drag_y;
	if (r->drag == 1) return rect_make(f.x + dx, f.y + dy, f.w, f.h);
	float sc = MB_CLAMP((float) (f.w + dx) / (float) MB_MAX(f.w, 1), 0.2f, 5.0f);
	return rect_make(f.x, f.y, (int) (f.w * sc), (int) (f.h * sc));
}

static void drag_preview(App *a, int x, int y)
{
	Run *r   = &a->run;
	Rect old = rect_inset(r->drag_shown, -dp(&a->ui, 4));
	canvas_copy_rect(a->canvas, r->layer, rect_intersect(old, r->scratch));
	Rect t = drag_target(a, x, y);
	canvas_set_clip(a->canvas, r->scratch);
	dashed_rect(a->canvas, t, (float) dp(&a->ui, 3), (float) dp(&a->ui, 12), GRAY_BLACK);
	canvas_reset_clip(a->canvas);
	r->drag_shown = t;
	app_present_rect(a, rect_intersect(rect_union(old, rect_inset(t, -dp(&a->ui, 4))), r->scratch), REFRESH_FAST);
}

static void drag_end(App *a, int x, int y)
{
	Run *r  = &a->run;
	Rect f  = sel_frame(a);
	int  dx = x - r->drag_x, dy = y - r->drag_y;
	Rect old = r->sel_box;
	if (r->drag == 1) ink_transform(r->ink, r->sel, r->nsel, 1.0f, 0, 0, dx, dy);
	else {
		float sc = MB_CLAMP((float) (f.w + dx) / (float) MB_MAX(f.w, 1), 0.2f, 5.0f);
		ink_transform(r->ink, r->sel, r->nsel, sc, r->sel_box.x, r->sel_box.y, 0, 0);
	}
	r->sel_box = ink_selection_bbox(r->ink, r->sel, r->nsel);
	r->drag    = 0;
	nb_layer_paint(a, rect_union(rect_inset(old, -dp(&a->ui, 60)), rect_inset(r->drag_shown, -dp(&a->ui, 60))));
	r->drag_shown = rect_make(0, 0, 0, 0);
	r->layer_valid = false; /* the frame and buttons move too: full redraw of the screen content */
}

bool lesson_ink_event(App *a, const Event *ev)
{
	Run *r = &a->run;
	if (!r->seq) return false;
	if (!ev) {
		ink_flush(a);
		check_hold(a);
		return true;
	}
	bool pen    = ev->type == EV_PEN_DOWN || ev->type == EV_PEN_MOVE || ev->type == EV_PEN_UP;
	bool finger = ev->type == EV_TOUCH_DOWN || ev->type == EV_TOUCH_MOVE || ev->type == EV_TOUCH_UP;
	if (!pen && !finger) return false;
	/* fingers write only until a stylus has been used (devices without stylus) */
	bool      can_write = pen || !a->stylus_seen;
	EventType down = pen ? EV_PEN_DOWN : EV_TOUCH_DOWN;
	EventType move = pen ? EV_PEN_MOVE : EV_TOUCH_MOVE;
	EventType up   = pen ? EV_PEN_UP : EV_TOUCH_UP;
	int       pres = pen ? ev->pressure : 160;
	bool      busy = r->drawing || r->erasing || r->lassoing || r->drag || r->swiping || r->finger_pending;

	if (ev->type == down) {
		if (!rect_contains(r->scratch, ev->x, ev->y) || ui_hit_test(&a->ui, ev->x, ev->y)) return false;
		if (r->menu != MENU_NONE) { /* a tap on the paper closes the menu */
			r->menu = MENU_NONE;
			app_refresh(a, REFRESH_UI);
			return true;
		}
		r->last_x = ev->x;
		r->last_y = ev->y;
		/* selection: drag it, resize it, or tap elsewhere to drop it */
		if (r->nsel) {
			if (rect_contains(rect_inset(sel_handle(a), -dp(&a->ui, 16)), ev->x, ev->y)) r->drag = 2;
			else if (rect_contains(sel_frame(a), ev->x, ev->y)) r->drag = 1;
			if (r->drag) {
				r->drag_x     = ev->x;
				r->drag_y     = ev->y;
				r->drag_shown = sel_frame(a);
				app_refresh(a, REFRESH_FAST); /* hide the buttons and handle while dragging */
				return true;
			}
			sel_clear(r);
			app_refresh(a, REFRESH_UI);
			return true;
		}
		if (!can_write) { /* a finger once a stylus is in use: maybe a swipe to change page */
			r->swiping = true;
			r->swipe_x = ev->x;
			r->swipe_y = ev->y;
			return true;
		}
		int tool = a->nb.tool;
		int pent = a->nb.pen;
		if (pen && ev->tool == PEN_ERASER) tool = NB_ERASER; /* the eraser end */
		if (pen && ev->tool == PEN_HIGHLIGHTER) tool = NB_PEN, pent = INK_HIGHLIGHTER; /* the button */
		if (tool == NB_ERASER) {
			r->erasing    = true;
			r->erase_mode = a->nb.erase_mode;
			int  rad      = dp(&a->ui, ERASER_RADIUS);
			Rect d        = r->erase_mode == ERASE_PRECISE ? ink_erase_precise(r->ink, ev->x, ev->y, ev->x, ev->y, rad)
			                                               : ink_erase_segment(r->ink, ev->x, ev->y, ev->x, ev->y, rad);
			if (!rect_empty(d)) repaint_area(a, d);
		} else if (tool == NB_LASSO) {
			r->lassoing = true;
			r->nloop    = 0;
			loop_add(r, ev->x, ev->y);
		} else if (pen) {
			stroke_begin(a, pent, ev->x, ev->y);
			draw_point(a, ev->x, ev->y, pres);
			ink_flush(a);
		} else {
			r->finger_pending = true; /* a finger starts writing only once it moves: taps leave no dots */
		}
		return true;
	}
	if (ev->type == move && r->finger_pending) {
		int dx = ev->x - r->last_x, dy = ev->y - r->last_y;
		if (dx * dx + dy * dy < dp(&a->ui, 12) * dp(&a->ui, 12)) return true;
		r->finger_pending = false;
		stroke_begin(a, a->nb.pen, r->last_x, r->last_y);
		draw_point(a, r->last_x, r->last_y, pres);
	}
	if (ev->type == up && r->finger_pending) {
		r->finger_pending = false;
		return true;
	}
	if (ev->type == move && busy) {
		int x = MB_CLAMP(ev->x, r->scratch.x, r->scratch.x + r->scratch.w - 1);
		int y = MB_CLAMP(ev->y, r->scratch.y, r->scratch.y + r->scratch.h - 1);
		if (r->swiping) return true;
		if (r->drag) {
			if (time_ms() - r->last_flush > 80) {
				drag_preview(a, x, y);
				r->last_flush = time_ms();
			}
			return true;
		}
		if (r->lassoing) {
			loop_add(r, x, y);
			canvas_set_clip(a->canvas, r->scratch);
			canvas_line(a->canvas, r->last_x, r->last_y, x, y, (float) dp(&a->ui, 3), GRAY_DARK);
			canvas_reset_clip(a->canvas);
			int pad      = dp(&a->ui, 4);
			r->ink_dirty = rect_union(r->ink_dirty, rect_make(MB_MIN(x, r->last_x) - pad, MB_MIN(y, r->last_y) - pad,
			                                                  abs(x - r->last_x) + 2 * pad, abs(y - r->last_y) + 2 * pad));
			if (time_ms() - r->last_flush > 25) ink_flush(a);
		} else if (r->erasing) {
			int  rad = dp(&a->ui, ERASER_RADIUS);
			Rect d   = r->erase_mode == ERASE_PRECISE ? ink_erase_precise(r->ink, r->last_x, r->last_y, x, y, rad)
			                                          : ink_erase_segment(r->ink, r->last_x, r->last_y, x, y, rad);
			if (!rect_empty(d)) repaint_area(a, d);
		} else if (r->shaped) {
			return true; /* the stroke became a shape: the pen only has to lift now */
		} else {
			int hx = x - r->hold_x, hy = y - r->hold_y, tol = dp(&a->ui, 10);
			if (hx * hx + hy * hy > tol * tol) hold_reset(r, x, y);
			int dx = x - r->last_x, dy = y - r->last_y;
			if (dx * dx + dy * dy < 4) { /* skip sub-pixel jitter */
				check_hold(a);
				return true;
			}
			draw_point(a, x, y, pres);
			if (time_ms() - r->last_flush > 25) ink_flush(a);
			check_hold(a);
		}
		r->last_x = x;
		r->last_y = y;
		return true;
	}
	if (ev->type == up && busy) {
		if (r->swiping) {
			r->swiping = false;
			int dx = ev->x - r->swipe_x, dy = ev->y - r->swipe_y;
			int slop = dp(&a->ui, 24);
			if (ev->x >= 0 && abs(dx) < slop && abs(dy) < slop) { /* a tap: the second of a double-tap converts */
				int      tx = r->tap_x - r->swipe_x, ty = r->tap_y - r->swipe_y;
				uint32_t now = time_ms();
				if (r->tap_ms && now - r->tap_ms < 500 && tx * tx + ty * ty < dp(&a->ui, 60) * dp(&a->ui, 60)) {
					r->tap_ms = 0;
					convert_at(a, r->swipe_x, r->swipe_y);
				} else {
					r->tap_ms = now;
					r->tap_x  = r->swipe_x;
					r->tap_y  = r->swipe_y;
				}
				return true;
			}
			if (ev->x >= 0 && abs(dx) > dp(&a->ui, 200) && abs(dy) < abs(dx) / 2) {
				/* swipe left = next page, right = previous page, like the notebook */
				if (dx < 0 && r->ink->cur + 1 < r->ink->npages) r->ink->cur++;
				else if (dx > 0 && r->ink->cur > 0) r->ink->cur--;
				else return true;
				r->layer_valid = false;
				app_refresh(a, REFRESH_UI);
			}
			return true;
		}
		if (r->drag) {
			drag_end(a, MB_CLAMP(ev->x, 0, a->canvas->w - 1), MB_CLAMP(ev->y, 0, a->canvas->h - 1));
			app_refresh(a, REFRESH_UI);
			return true;
		}
		if (r->lassoing) {
			r->lassoing = false;
			ink_flush(a);
			free(r->sel);
			r->nsel = ink_select(r->ink, r->loop, r->nloop, &r->sel);
			if (r->nsel) r->sel_box = ink_selection_bbox(r->ink, r->sel, r->nsel);
			repaint_area(a, loop_bbox(r, dp(&a->ui, 6)));
			app_refresh(a, REFRESH_UI);
			return true;
		}
		if (r->drawing) {
			ink_flush(a);
			r->drawing = false;
			bool erased = !r->shaped && scribble_erase(a);
			if (!erased) {
				ink_stroke_end(r->ink);
				/* The fast black-and-white waveform cannot show gray or colour:
				 * redraw highlighter and coloured strokes with a proper one. */
				InkPage      *pg = ink_page(r->ink);
				const Stroke *s  = &pg->strokes[pg->n - 1];
				if (s->pen == INK_HIGHLIGHTER || pen_color_tint(s->color) || s->color == PEN_COLOR_COUNT - 1)
					app_present_rect(a, rect_intersect(s->bbox, r->scratch), REFRESH_UI);
			}
			r->shaped = false;
			app_refresh(a, REFRESH_UI); /* the undo button may have become active; colours get their waveform */
		} else {
			ink_erase_end(r->ink);
			r->erasing = false;
			app_refresh(a, REFRESH_UI);
		}
		return true;
	}
	return false;
}
