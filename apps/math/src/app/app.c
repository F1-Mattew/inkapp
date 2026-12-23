/* app.c - app core: event loop, screen dispatch and e-ink refresh policy. */
#include "app.h"
#include "recog/recog.h"
#include "strings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Every N screen changes, do one flashing refresh to clear ghosting. */
#define FULL_REFRESH_EVERY 8

void app_present_rect(App *a, Rect r, RefreshMode mode)
{
	r = rect_intersect(r, rect_make(0, 0, a->canvas->w, a->canvas->h));
	if (rect_empty(r)) return;
	session_present(a->canvas, r, mode);
	canvas_copy_rect(a->shown, a->canvas, r);
	/* The fast waveform (DU) only knows black and white: gray dots, soft
	 * edges, highlighter and colours under it come out wrong, while
	 * `shown` says they are right. Remember the area and send it again with
	 * a proper waveform at the next normal refresh. */
	if (mode == REFRESH_FAST) a->fast_debt = rect_union(a->fast_debt, r);
	else if (rect_contains(r, a->fast_debt.x, a->fast_debt.y) &&
	         rect_contains(r, a->fast_debt.x + a->fast_debt.w - 1, a->fast_debt.y + a->fast_debt.h - 1))
		a->fast_debt = rect_make(0, 0, 0, 0);
}

void app_present_ink(App *a, Rect r)
{
	r = rect_intersect(r, rect_make(0, 0, a->canvas->w, a->canvas->h));
	if (rect_empty(r)) return;
	session_present(a->canvas, r, REFRESH_FAST);
	canvas_copy_rect(a->shown, a->canvas, r);
	a->ink_debt = rect_union(a->ink_debt, r);
}

static void render(App *a)
{
	ui_begin(&a->ui);
	canvas_reset_clip(a->canvas);
	canvas_clear(a->canvas, GRAY_WHITE);
	switch (a->screen) {
	case SCR_HOME: home_render(a); break;
	case SCR_COURSE: course_render(a); break;
	case SCR_LESSON: lesson_render(a); break;
	case SCR_SUMMARY: summary_render(a); break;
	}
	canvas_reset_clip(a->canvas);
}

/* Find the bounding columns of changes in rows [y0, y1). */
static Rect changed_cols(App *a, int y0, int y1)
{
	int w = a->canvas->w, x0 = w, x1 = -1;
	for (int y = y0; y < y1; y++) {
		const uint8_t *p = a->canvas->px + (size_t) y * w, *q = a->shown->px + (size_t) y * w;
		const uint8_t *pt = a->canvas->tint + (size_t) y * w, *qt = a->shown->tint + (size_t) y * w;
		if (!memcmp(p, q, (size_t) w) && !memcmp(pt, qt, (size_t) w)) continue;
		int l = 0, r = w - 1;
		while (l < x0 && p[l] == q[l] && pt[l] == qt[l]) l++;
		while (r > x1 && p[r] == q[r] && pt[r] == qt[r]) r--;
		x0 = MB_MIN(x0, l);
		x1 = MB_MAX(x1, r);
	}
	return x1 < 0 ? rect_make(0, 0, 0, 0) : rect_make(x0, y0, x1 - x0 + 1, y1 - y0);
}

void app_present_changes(App *a, Rect area, RefreshMode mode)
{
	area   = rect_intersect(area, rect_make(0, 0, a->canvas->w, a->canvas->h));
	Rect d = { 0 };
	for (int y = area.y; y < area.y + area.h; y++) {
		Rect row = changed_cols(a, y, y + 1);
		if (!rect_empty(row)) d = rect_union(d, row);
	}
	app_present_rect(a, d, mode);
}

/*
 * Redraw the current screen and send only what changed. Changed rows are
 * grouped in bands so that, e.g., a new button at the bottom and a new
 * line at the top do not cause a refresh of everything in between.
 */
void app_refresh(App *a, RefreshMode mode)
{
	render(a);
	if (a->want_full) {
		mode         = REFRESH_FULL;
		a->want_full = false;
	}
	if (mode == REFRESH_FULL) {
		app_present_rect(a, rect_make(0, 0, a->canvas->w, a->canvas->h), REFRESH_FULL);
		a->fast_debt = a->ink_debt = rect_make(0, 0, 0, 0);
		return;
	}
	int w = a->canvas->w, h = a->canvas->h;
	int gap_limit = dp(&a->ui, 60);
	int band_start = -1, last_changed = -1;
	for (int y = 0; y <= h; y++) {
		bool changed = y < h && (memcmp(a->canvas->px + (size_t) y * w, a->shown->px + (size_t) y * w, (size_t) w) != 0 ||
		                         memcmp(a->canvas->tint + (size_t) y * w, a->shown->tint + (size_t) y * w, (size_t) w) != 0);
		if (changed) {
			if (band_start < 0) band_start = y;
			last_changed = y;
		} else if (band_start >= 0 && (y == h || y - last_changed > gap_limit)) {
			Rect r = changed_cols(a, band_start, last_changed + 1);
			app_present_rect(a, r, mode);
			band_start = -1;
		}
	}
	if (mode != REFRESH_FAST && !rect_empty(a->fast_debt)) {
		Rect debt    = a->fast_debt;
		a->fast_debt = rect_make(0, 0, 0, 0);
		app_present_rect(a, debt, mode);
	}
}

void app_navigated(App *a)
{
	a->ui.pressed = 0;
	if (++a->nav_count >= FULL_REFRESH_EVERY) {
		a->nav_count = 0;
		a->want_full = true;
	}
}

void app_go(App *a, ScreenId s)
{
	a->screen    = s;
	a->list_page = 0;
	app_navigated(a);
}

void app_save(App *a)
{
	if (a->screen == SCR_LESSON && a->run.ink && a->run.ink->dirty && a->run.ink_path) {
		if (ink_save(a->run.ink, a->run.ink_path)) a->run.ink->dirty = false;
	}
	progress_save(a->prog);
}

/* ---- settings ------------------------------------------------------------------ */

void app_settings_load(App *a)
{
	a->lang    = LANG_EN;
	char *path = path_join(a->data_dir, "settings.txt");
	char *data = file_read_all(path, NULL);
	free(path);
	for (char *line = data ? strtok(data, "\n") : NULL; line; line = strtok(NULL, "\n")) {
		char code[16];
		if (sscanf(line, "lang %15s", code) == 1 && lang_from_code(code) < LANG_COUNT) a->lang = lang_from_code(code);
	}
	free(data);
	strings_set_lang(a->lang);
}

void app_settings_save(App *a)
{
	char *txt  = xasprintf("lang %s\n", LANG_CODES[a->lang]);
	char *path = path_join(a->data_dir, "settings.txt");
	file_write_atomic(path, txt, strlen(txt));
	free(path);
	free(txt);
}

void app_set_lang(App *a, Lang lang)
{
	if (lang >= LANG_COUNT || lang == a->lang) return;
	a->lang = lang;
	strings_set_lang(lang);
	recog_set_language(LANG_CODES[lang]);
	app_settings_save(a);
	LOG_INFO("language: %s", LANG_CODES[lang]);
}

Lang lang_other(Lang lang) { return lang == LANG_EN ? LANG_FR : LANG_EN; }

void draw_top_bar(App *a, const char *title, bool back, bool close)
{
	UI  *ui = &a->ui;
	int  W  = a->canvas->w;
	int  h  = dp(ui, 120);
	if (back) ui_icon_button(ui, ID_BACK, rect_make(0, 0, h, h), ICON_BACK, false, true);
	if (close) ui_icon_button(ui, ID_CLOSE, rect_make(W - h, 0, h, h), ICON_CLOSE, false, true);
	int   px  = dp(ui, FS_LABEL);
	int   x0  = back ? h : dp(ui, 50);
	int   x1  = close ? W - h : W - dp(ui, 50);
	char *t   = text_ellipsize(FONT_SANS_BOLD, px, title, x1 - x0);
	draw_text(a->canvas, FONT_SANS_BOLD, px, (float) x0, (h + px * 7 / 10) / 2, t, GRAY_BLACK);
	free(t);
	canvas_hline(a->canvas, 0, W, h - 1, dp(ui, 2), GRAY_LIGHT);
}

/* ---- event loop ---------------------------------------------------------------- */

static void tap(App *a, int id)
{
	switch (a->screen) {
	case SCR_HOME: home_tap(a, id); break;
	case SCR_COURSE: course_tap(a, id); break;
	case SCR_LESSON: lesson_tap(a, id); break;
	case SCR_SUMMARY: summary_tap(a, id); break;
	}
}

static void key(App *a, EventType k)
{
	if (a->screen == SCR_LESSON) {
		lesson_key(a, k);
		return;
	}
	/* elsewhere, the page buttons flip list pages or trigger the main action */
	if (a->screen == SCR_COURSE) course_tap(a, k == EV_KEY_NEXT ? ID_LIST_NEXT : ID_LIST_PREV);
	else if (a->screen == SCR_SUMMARY && k == EV_KEY_NEXT) summary_tap(a, ID_CONTINUE);
	else if (a->screen == SCR_HOME && k == EV_KEY_NEXT) home_tap(a, ID_RESUME);
}

void app_run(App *a)
{
	int pressed_id = 0;
	a->want_full   = true;
	app_refresh(a, REFRESH_FULL);
	while (!a->quit) {
		Event ev;
		int   timeout = -1;
		if (a->screen == SCR_LESSON && !rect_empty(a->run.ink_dirty)) timeout = 30;
		else if (a->screen == SCR_LESSON && a->run.drawing && !a->run.shaped) timeout = 100; /* shape hold */
		Run *rn       = &a->run;
		bool pen_busy = a->screen == SCR_LESSON && (rn->drawing || rn->erasing || rn->lassoing || rn->drag || rn->lab_held);
		if (timeout < 0 && a->screen == SCR_LESSON && rn->lab_pending) timeout = 60;
		if (timeout < 0 && !rect_empty(a->ink_debt) && !pen_busy) timeout = 600;
		if (!session_wait_event(&ev, timeout)) {
			/* idle: flush pending ink */
			if (a->screen == SCR_LESSON) labcard_event(a, NULL);
			if (a->screen == SCR_LESSON) lesson_ink_event(a, NULL);
			/* the pen rests: give the fresh ink its soft edges and the dots
			 * around it back (the fast waveform drew them black or white) */
			if (!pen_busy && !rect_empty(a->ink_debt) && rect_empty(rn->ink_dirty)) {
				Rect d      = a->ink_debt;
				a->ink_debt = rect_make(0, 0, 0, 0);
				app_present_rect(a, d, REFRESH_UI);
			}
			continue;
		}
		if (ev.type == EV_PEN_DOWN || ev.type == EV_PEN_MOVE) a->stylus_seen = true;
		if (a->screen == SCR_LESSON && (labcard_event(a, &ev) || lesson_ink_event(a, &ev))) continue;

		switch (ev.type) {
		case EV_PEN_DOWN:
		case EV_TOUCH_DOWN:
			pressed_id = ui_hit_test(&a->ui, ev.x, ev.y);
			if (pressed_id) {
				a->ui.pressed = pressed_id;
				app_refresh(a, REFRESH_FAST); /* instant feedback: the button inverts */
			}
			break;
		case EV_PEN_UP:
		case EV_TOUCH_UP: {
			int id        = pressed_id;
			pressed_id    = 0;
			a->ui.pressed = 0;
			if (id && ev.x >= 0 && ui_hit_test(&a->ui, ev.x, ev.y) == id) tap(a, id);
			if (!a->quit) app_refresh(a, REFRESH_UI);
			break;
		}
		case EV_KEY_NEXT:
		case EV_KEY_PREV:
			key(a, ev.type);
			app_refresh(a, REFRESH_UI);
			break;
		case EV_KEY_POWER:
		case EV_SUSPEND:
			/* the Kobo is going to sleep (or Nickel took the screen): keep
			 * everything safe, and stay ready to come back where we were */
			if (a->screen == SCR_LESSON) lesson_save(a);
			app_save(a);
			break;
		case EV_RESUME:
			a->want_full = true;
			app_refresh(a, REFRESH_FULL);
			break;
		case EV_QUIT: a->quit = true; break;
		default: break;
		}
	}
	if (a->screen == SCR_LESSON) lesson_leave(a);
	app_save(a);
}
