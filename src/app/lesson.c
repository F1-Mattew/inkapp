/*
 * lesson.c - the lesson screen: one item at a time, with scratch paper.
 *
 * Layout, top to bottom:
 *   - top bar: back, lesson title, progress segments;
 *   - the panel: the explanation or question, always visible (it can be
 *     folded to one line to get more paper);
 *   - the scratch paper: dot grid, stylus ink, several pages per item;
 *   - the toolbar: pen, eraser, undo, redo, clear, pages, hint, main action.
 *
 * Pedagogy (see docs/pedagogy.md): immediate feedback, a ladder of hints,
 * worked examples revealed step by step, a second chance before showing the
 * answer, and every exercise scheduled for spaced review.
 */
#include "app.h"
#include "figure.h"
#include "strings.h"
#include "../gfx/richtext.h"

#include "../ink/shape.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const int PEN_WIDTHS[] = { 3, 5, 8 };

#define MAX_NUMBER_ATTEMPTS 3

static Item *cur_item(App *a) { return &a->run.seq[a->run.pos].lesson->items[a->run.seq[a->run.pos].item]; }

static char *item_key(App *a)
{
	SeqEntry *e = &a->run.seq[a->run.pos];
	return progress_key(e->course->id, e->lesson->id, e->lesson->items[e->item].id);
}

/* ---- scratch paper layer ------------------------------------------------------------ */

static void layer_paint(App *a, Rect area)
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

static void layer_rebuild(App *a)
{
	layer_paint(a, a->run.writable);
	a->run.layer_valid = true;
}

/* ---- item lifecycle ------------------------------------------------------------------- */

static void item_enter(App *a)
{
	Run      *r = &a->run;
	SeqEntry *e = &r->seq[r->pos];
	r->revealed      = 0;
	r->hints         = 0;
	r->attempts      = 0;
	r->done          = false;
	r->correct       = false;
	r->wrong_mask    = 0;
	r->chosen        = -1;
	r->input[0]      = 0;
	r->keypad        = false;
	r->solution_open = false;
	r->collapsed     = false;
	free(r->feedback);
	r->feedback = NULL;
	r->tool     = TOOL_DRAW;

	Item *it = cur_item(a);
	if (it->kind == ITEM_STEPS) r->revealed = 1; /* the first step is visible right away */
	if (it->kind == ITEM_READ) r->done = true;

	/* coming back to an item: show it as it was left */
	ItemState *st = r->states ? &r->states[r->pos] : NULL;
	if (st && st->visited) {
		r->revealed      = st->revealed;
		r->hints         = st->hints;
		r->attempts      = st->attempts;
		r->done          = st->done;
		r->correct       = st->correct;
		r->solution_open = st->solution_open;
		r->wrong_mask    = st->wrong_mask;
		r->chosen        = st->chosen;
		memcpy(r->input, st->input, sizeof r->input);
		r->feedback = st->feedback ? xstrdup(st->feedback) : NULL;
	}

	/* scratch work is kept per item; reviews start on a blank page */
	char *dir = r->review ? xasprintf("%s/ink/review/%s/%s", a->data_dir, e->course->id, e->lesson->id)
	                      : xasprintf("%s/ink/%s/%s", a->data_dir, e->course->id, e->lesson->id);
	dir_ensure(dir);
	free(r->ink_path);
	r->ink_path = xasprintf("%s/%s.ink", dir, it->id);
	free(dir);
	ink_free(r->ink);
	r->ink = NULL;
	if (r->review) unlink(r->ink_path);
	else r->ink = ink_load(r->ink_path);
	if (!r->ink) r->ink = ink_new();
	r->layer_valid = false;
	r->ink_dirty   = rect_make(0, 0, 0, 0);
}

static void item_leave(App *a)
{
	Run *r = &a->run;
	if (r->states && r->pos >= 0 && r->pos < r->nseq) {
		ItemState *st = &r->states[r->pos];
		free(st->feedback);
		*st = (ItemState) { .visited = true, .revealed = r->revealed, .hints = r->hints, .attempts = r->attempts,
		                    .done = r->done, .correct = r->correct, .solution_open = r->solution_open,
		                    .wrong_mask = r->wrong_mask, .chosen = r->chosen,
		                    .feedback = r->feedback ? xstrdup(r->feedback) : NULL };
		memcpy(st->input, r->input, sizeof st->input);
	}
	if (r->ink && r->ink->dirty && r->ink_path) {
		if (ink_is_empty(r->ink)) unlink(r->ink_path);
		else ink_save(r->ink, r->ink_path);
		r->ink->dirty = false;
	}
}

void lesson_leave(App *a)
{
	Run *r = &a->run;
	if (!r->seq) return;
	item_leave(a);
	ink_free(r->ink);
	r->ink = NULL;
	free(r->ink_path);
	r->ink_path = NULL;
	if (r->states)
		for (int i = 0; i < r->nseq; i++) free(r->states[i].feedback);
	free(r->states);
	r->states = NULL;
	free(r->seq);
	r->seq = NULL;
	free(r->feedback);
	r->feedback = NULL;
	progress_save(a->prog);
}

static void run_begin(App *a)
{
	Run *r = &a->run;
	if (!r->layer) r->layer = canvas_new(a->canvas->w, a->canvas->h);
	r->pos               = 0;
	r->first_try_correct = 0;
	r->exercises         = 0;
	r->width_idx         = 1;
	free(r->states);
	r->states            = xcalloc((size_t) r->nseq, sizeof(ItemState));
	item_enter(a);
	app_go(a, SCR_LESSON);
	a->want_full = true; /* a clean screen at the start of every lesson */
	a->nav_count = 0;
}

void lesson_start(App *a, Course *c, int li)
{
	if (li < 0 || li >= c->nlessons || c->lessons[li].nitems == 0) return;
	lesson_leave(a);
	Run *r          = &a->run;
	r->review       = false;
	r->course       = c;
	r->lesson_index = li;
	Lesson *L       = &c->lessons[li];
	r->nseq         = L->nitems;
	r->seq          = xmalloc((size_t) r->nseq * sizeof(SeqEntry));
	for (int i = 0; i < L->nitems; i++) r->seq[i] = (SeqEntry) { c, L, i };
	free(a->prog->resume);
	a->prog->resume = progress_key(c->id, L->id, NULL);
	run_begin(a);
}

/* Find the item a progress key refers to; false if the content changed. */
static bool resolve_key(App *a, const char *key, SeqEntry *out)
{
	for (int ci = 0; ci < a->lib.ncourses; ci++) {
		Course *c = &a->lib.courses[ci];
		for (int li = 0; li < c->nlessons; li++) {
			Lesson *L = &c->lessons[li];
			for (int ii = 0; ii < L->nitems; ii++) {
				if (!item_is_exercise(&L->items[ii])) continue;
				char *k = progress_key(c->id, L->id, L->items[ii].id);
				bool  m = !strcmp(k, key);
				free(k);
				if (m) {
					*out = (SeqEntry) { c, L, ii };
					return true;
				}
			}
		}
	}
	return false;
}

#define REVIEW_SIZE 10

int review_due_count(App *a)
{
	int *idx;
	int  n = progress_due(a->prog, a->today, 1000, &idx), count = 0;
	for (int i = 0; i < n; i++) {
		SeqEntry e;
		count += resolve_key(a, a->prog->items[idx[i]].key, &e);
	}
	free(idx);
	return count;
}

void review_start(App *a)
{
	int *idx;
	int  n = progress_due(a->prog, a->today, 1000, &idx);
	lesson_leave(a);
	Run *r    = &a->run;
	r->seq    = xmalloc((size_t) (n + 1) * sizeof(SeqEntry));
	r->nseq   = 0;
	r->review = true;
	r->course = NULL;
	for (int i = 0; i < n && r->nseq < REVIEW_SIZE; i++) {
		SeqEntry e;
		if (resolve_key(a, a->prog->items[idx[i]].key, &e)) r->seq[r->nseq++] = e;
	}
	free(idx);
	if (r->nseq == 0) {
		free(r->seq);
		r->seq = NULL;
		return;
	}
	run_begin(a);
}

static void finish_run(App *a)
{
	Run *r = &a->run;
	item_leave(a);
	if (!r->review) {
		SeqEntry *e = &r->seq[0];
		char     *k = progress_key(e->course->id, e->lesson->id, NULL);
		r->stars    = progress_finish_lesson(a->prog, k, r->first_try_correct, r->exercises, a->today);
		free(k);
	} else {
		progress_mark_practice(a->prog, a->today);
	}
	progress_save(a->prog);
	lesson_leave(a);
	app_go(a, SCR_SUMMARY);
	a->want_full = true;
}

static void prev_item(App *a)
{
	Run *r = &a->run;
	if (r->pos == 0) return;
	item_leave(a);
	r->pos--;
	item_enter(a);
	app_navigated(a);
}

static void next_item(App *a)
{
	Run *r = &a->run;
	item_leave(a);
	if (r->pos + 1 >= r->nseq) {
		finish_run(a);
		return;
	}
	r->pos++;
	item_enter(a);
	app_navigated(a);
}

/* An exercise has its final outcome. */
static void record_outcome(App *a, bool success)
{
	Run *r     = &a->run;
	r->done    = true;
	r->correct = success;
	r->keypad  = false;
	r->exercises++;
	if (success) r->first_try_correct++;
	char *k = item_key(a);
	progress_record(a->prog, k, success, r->review, a->today);
	free(k);
	progress_save(a->prog);
}

static void set_feedback(App *a, const char *msg)
{
	free(a->run.feedback);
	a->run.feedback = msg ? xstrdup(msg) : NULL;
}

/* ---- actions ------------------------------------------------------------------------------ */

typedef struct {
	int         id;
	const char *label;
} Action;

static Action primary_action(App *a)
{
	Run  *r  = &a->run;
	Item *it = cur_item(a);
	switch (it->kind) {
	case ITEM_READ: return (Action) { ID_CONTINUE, S.continue_ };
	case ITEM_STEPS:
		return r->revealed < it->nsteps ? (Action) { ID_NEXT_STEP, S.next_step } : (Action) { ID_CONTINUE, S.continue_ };
	case ITEM_CHOICE: return r->done ? (Action) { ID_CONTINUE, S.continue_ } : (Action) { 0, S.continue_ };
	case ITEM_NUMBER: return r->done ? (Action) { ID_CONTINUE, S.continue_ } : (Action) { ID_ANSWER, S.answer };
	case ITEM_WRITE:
		if (r->done) return (Action) { ID_CONTINUE, S.continue_ };
		if (!r->solution_open) return (Action) { ID_SOLUTION, S.solution };
		if (r->revealed < it->nsteps) return (Action) { ID_NEXT_STEP, S.next_step };
		return (Action) { 0, S.continue_ }; /* waiting for "I got it" / "Not yet" */
	}
	return (Action) { 0, "" };
}

static void reveal_hint(App *a)
{
	Item *it = cur_item(a);
	if (a->run.hints < it->nhints) a->run.hints++;
	a->run.collapsed = false;
}

static void choose(App *a, int k)
{
	Run  *r  = &a->run;
	Item *it = cur_item(a);
	if (r->done || k < 0 || k >= it->nchoices || (r->wrong_mask & (1u << k))) return;
	r->chosen = k;
	if (it->choices[k].correct) {
		set_feedback(a, S.correct);
		record_outcome(a, r->attempts == 0 && r->hints == 0);
		return;
	}
	r->wrong_mask |= 1u << k;
	r->attempts++;
	/* second chance with a hint, then show the answer */
	int remaining = 0;
	for (int i = 0; i < it->nchoices; i++) remaining += !(r->wrong_mask & (1u << i)) && !it->choices[i].correct;
	if (r->attempts >= 2 || remaining == 0) {
		set_feedback(a, S.not_quite);
		record_outcome(a, false);
	} else {
		char *m = xasprintf("%s %s", S.not_quite, S.try_again);
		set_feedback(a, m);
		free(m);
		if (r->hints < it->nhints) r->hints++;
	}
}

static void check_number(App *a)
{
	Run  *r  = &a->run;
	Item *it = cur_item(a);
	if (!r->input[0]) return;
	if (item_check_number(it, r->input)) {
		set_feedback(a, S.correct);
		record_outcome(a, r->attempts == 0 && r->hints == 0);
		return;
	}
	r->attempts++;
	if (r->attempts >= MAX_NUMBER_ATTEMPTS) {
		set_feedback(a, S.not_quite);
		record_outcome(a, false);
	} else {
		char *m = xasprintf("%s %s", S.not_quite, S.try_again);
		set_feedback(a, m);
		free(m);
		if (r->hints < it->nhints) r->hints++;
	}
}

static void key_input(App *a, char ch)
{
	Run   *r = &a->run;
	size_t n = strlen(r->input);
	if (n + 1 >= sizeof r->input) return;
	r->input[n]     = ch;
	r->input[n + 1] = 0;
}

void lesson_tap(App *a, int id)
{
	Run  *r  = &a->run;
	Item *it = cur_item(a);
	switch (id) {
	case ID_BACK: {
		Course *c  = r->course;
		bool    rv = r->review;
		int     li = r->lesson_index;
		lesson_leave(a);
		if (rv || !c) app_go(a, SCR_HOME);
		else {
			for (int i = 0; i < a->lib.ncourses; i++)
				if (&a->lib.courses[i] == c) a->course = i;
			app_go(a, SCR_COURSE);
			a->list_page = -1 - li;
		}
		return;
	}
	case ID_CONTINUE: next_item(a); return;
	case ID_PREV_ITEM: prev_item(a); return;
	case ID_NEXT_STEP:
		if (r->revealed < it->nsteps) r->revealed++;
		return;
	case ID_HINT: reveal_hint(a); return;
	case ID_ANSWER:
		r->keypad    = true;
		r->collapsed = false;
		return;
	case ID_SOLUTION:
		r->solution_open = true;
		r->revealed      = 1;
		return;
	case ID_GOT_IT:
	case ID_NOT_YET:
		set_feedback(a, NULL);
		record_outcome(a, id == ID_GOT_IT && r->hints == 0);
		return;
	case ID_TOOL_PEN:
		if (r->tool == TOOL_DRAW) r->width_idx = (r->width_idx + 1) % (int) MB_ARRAY_LEN(PEN_WIDTHS);
		r->tool = TOOL_DRAW;
		return;
	case ID_TOOL_ERASER: r->tool = TOOL_ERASE; return;
	case ID_UNDO: ink_undo(r->ink); r->layer_valid = false; return;
	case ID_REDO: ink_redo(r->ink); r->layer_valid = false; return;
	case ID_CLEAR: ink_clear_page(r->ink); r->layer_valid = false; return;
	case ID_PAGE_PREV:
		if (r->ink->cur > 0) r->ink->cur--;
		r->layer_valid = false;
		return;
	case ID_PAGE_NEXT:
		if (r->ink->cur + 1 < r->ink->npages) r->ink->cur++;
		r->layer_valid = false;
		return;
	case ID_PAGE_ADD:
		ink_add_page(r->ink);
		r->ink->dirty  = true;
		r->layer_valid = false;
		return;
	case ID_COLLAPSE: r->collapsed = true; return;
	case ID_EXPAND: r->collapsed = false; return;
	case ID_KEY_CLOSE: r->keypad = false; return;
	case ID_KEY_CHECK: check_number(a); return;
	case ID_KEY_BACKSPACE: {
		size_t n = strlen(r->input);
		if (n) r->input[n - 1] = 0;
		return;
	}
	default: break;
	}
	if (id >= ID_KEY_BASE && id < ID_KEY_BASE + 128) key_input(a, (char) (id - ID_KEY_BASE));
	else if (id >= ID_CHOICE_BASE && id < ID_CHOICE_BASE + 16) choose(a, id - ID_CHOICE_BASE);
}

void lesson_key(App *a, EventType k)
{
	Run *r = &a->run;
	if (k == EV_KEY_NEXT) {
		Action act = primary_action(a);
		if (act.id == ID_CONTINUE || act.id == ID_NEXT_STEP || act.id == ID_SOLUTION) lesson_tap(a, act.id);
	} else if (k == EV_KEY_PREV) {
		/* back = previous card, like the back arrow next to the main button */
		if (r->pos > 0) lesson_tap(a, ID_PREV_ITEM);
	}
}

/* ---- rendering ------------------------------------------------------------------------------ */

typedef struct {
	App *a;
	int  x, w, y;
} Flow;

static void flow_rich(Flow *f, const char *src, FontStyle font, int px, uint8_t color, int indent)
{
	if (!src) return;
	RichStyle st = { .px = px, .font = font, .width = f->w - indent, .para_gap = px / 2 };
	RichText *rt = rich_layout(src, st, NULL);
	if (!rt) return;
	rich_draw(f->a->canvas, rt, f->x + indent, f->y, color);
	f->y += rich_height(rt);
	rich_free(rt);
}

/* A framed note (hints, explanations). */
static void flow_box(Flow *f, const char *label, const char *text, bool strong)
{
	UI  *ui  = &f->a->ui;
	int  pad = dp(ui, 26);
	RichStyle st = { .px = dp(ui, FS_BODY - 2), .font = FONT_SERIF, .width = f->w - 2 * pad, .para_gap = dp(ui, 14) };
	RichText *rt = rich_layout(text, st, NULL);
	if (!rt) return;
	int lab_h = label ? dp(ui, 44) : 0;
	int h     = pad + lab_h + rich_height(rt) + pad;
	canvas_round_rect(f->a->canvas, rect_make(f->x, f->y, f->w, h), dp(ui, 14), strong ? GRAY_WHITE : GRAY_FAINT, dp(ui, strong ? 4 : 2), strong ? GRAY_BLACK : GRAY_LIGHT);
	if (label) draw_text(f->a->canvas, FONT_SANS_BOLD, dp(ui, FS_SMALL), (float) (f->x + pad), f->y + pad + dp(ui, 26), label, GRAY_DARK);
	rich_draw(f->a->canvas, rt, f->x + pad, f->y + pad + lab_h, GRAY_BLACK);
	rich_free(rt);
	f->y += h;
}

static void flow_steps(Flow *f, char **steps, int n)
{
	UI *ui = &f->a->ui;
	for (int i = 0; i < n; i++) {
		int  bs = dp(ui, 52);
		Rect b  = rect_make(f->x, f->y + dp(ui, 4), bs, bs);
		char num[16];
		snprintf(num, sizeof num, "%d", i + 1);
		canvas_round_rect(f->a->canvas, b, bs / 2, GRAY_WHITE, dp(ui, 3), GRAY_BLACK);
		draw_text_centered(f->a->canvas, FONT_SANS_BOLD, dp(ui, FS_SMALL), b, num, GRAY_BLACK);
		int y0 = f->y;
		flow_rich(f, steps[i], FONT_SERIF, dp(ui, FS_BODY), GRAY_BLACK, bs + dp(ui, 24));
		f->y = MB_MAX(f->y, y0 + bs + dp(ui, 8)) + dp(ui, 18);
	}
}

static void flow_choices(Flow *f, App *a, Item *it)
{
	UI  *ui  = &a->ui;
	Run *r   = &a->run;
	int  pad = dp(ui, 26);
	for (int i = 0; i < it->nchoices; i++) {
		bool wrong    = r->wrong_mask & (1u << i);
		bool show_ok  = r->done && it->choices[i].correct;
		bool pressed  = ui->pressed == ID_CHOICE_BASE + i;
		int  mark     = dp(ui, 56);
		RichStyle st  = { .px = dp(ui, FS_BODY), .font = FONT_SERIF, .width = f->w - 3 * pad - mark };
		RichText *rt  = rich_layout(it->choices[i].text, st, NULL);
		int  h        = MB_MAX(dp(ui, 110), rich_height(rt) + 2 * pad);
		Rect box      = rect_make(f->x, f->y, f->w, h);
		uint8_t fill  = pressed ? GRAY_LIGHT : wrong ? GRAY_FAINT : GRAY_WHITE;
		canvas_round_rect(a->canvas, box, dp(ui, 18), fill, dp(ui, show_ok ? 6 : 3), show_ok ? GRAY_BLACK : wrong ? GRAY_LIGHT : GRAY_MID);
		Rect mr = rect_make(box.x + pad, box.y + (h - mark) / 2, mark, mark);
		if (show_ok) ui_icon(a->canvas, ICON_CHECK, mr, GRAY_BLACK);
		else if (wrong) ui_icon(a->canvas, ICON_CROSS, rect_inset(mr, dp(ui, 6)), GRAY_MID);
		else {
			char letter[2] = { (char) ('A' + i), 0 };
			canvas_round_rect(a->canvas, mr, mark / 2, GRAY_WHITE, dp(ui, 3), GRAY_DARK);
			draw_text_centered(a->canvas, FONT_SANS_BOLD, dp(ui, FS_SMALL), mr, letter, GRAY_DARK);
		}
		if (rt) {
			rich_draw(a->canvas, rt, box.x + 2 * pad + mark, box.y + (h - rich_height(rt)) / 2, wrong ? GRAY_MID : GRAY_BLACK);
			rich_free(rt);
		}
		if (!r->done && !wrong) ui_hit(ui, ID_CHOICE_BASE + i, box);
		f->y += h + dp(ui, 18);
	}
}

/* Draw (or, with an empty clip, just measure) the panel content. Returns the bottom y. */
static int panel_content(App *a, Rect area)
{
	UI   *ui = &a->ui;
	Run  *r  = &a->run;
	Item *it = cur_item(a);
	int   pad = dp(ui, 50);
	Flow  f   = { a, area.x + pad, area.w - 2 * pad, area.y + dp(ui, 36) };
	int   gap = dp(ui, 28);

	if (r->review) {
		char *t = xasprintf("%s · %s", S.review, r->seq[r->pos].lesson->title);
		char *e = text_ellipsize(FONT_SANS, dp(ui, FS_SMALL), t, f.w);
		draw_text(a->canvas, FONT_SANS, dp(ui, FS_SMALL), (float) f.x, f.y + dp(ui, 28), e, GRAY_DARK);
		free(t);
		free(e);
		f.y += dp(ui, 56);
	}
	if (it->title) {
		char *t = xasprintf("**%s**", it->title);
		flow_rich(&f, t, FONT_SERIF, dp(ui, FS_HEADING), GRAY_BLACK, 0);
		free(t);
		f.y += gap / 2;
	}
	if (it->text) {
		flow_rich(&f, it->text, FONT_SERIF, dp(ui, FS_BODY), GRAY_BLACK, 0);
		f.y += gap;
	}
	if (it->figure) {
		f.y += figure_draw(ui, it->figure, f.x, f.y, f.w) + gap;
	}
	if (it->kind == ITEM_STEPS) flow_steps(&f, it->steps, r->revealed);
	if (it->kind == ITEM_CHOICE) flow_choices(&f, a, it);
	if (it->kind == ITEM_NUMBER) {
		/* answer field */
		int  h   = dp(ui, 110);
		Rect box = rect_make(f.x, f.y, MB_MIN(f.w, dp(ui, 640)), h);
		canvas_round_rect(a->canvas, box, dp(ui, 14), GRAY_WHITE, dp(ui, r->keypad ? 5 : 3), r->keypad ? GRAY_BLACK : GRAY_MID);
		const char *shown = r->input[0] ? r->input : (r->keypad ? "" : S.your_answer);
		draw_text(a->canvas, r->input[0] ? FONT_SERIF : FONT_SANS, dp(ui, r->input[0] ? FS_HEADING : FS_LABEL), (float) (box.x + dp(ui, 28)),
		          box.y + h / 2 + dp(ui, 15), shown, r->input[0] ? GRAY_BLACK : GRAY_MID);
		if (r->done) {
			Rect mr = rect_make(box.x + box.w + dp(ui, 24), box.y + (h - dp(ui, 60)) / 2, dp(ui, 60), dp(ui, 60));
			ui_icon(a->canvas, r->correct || item_check_number(it, r->input) ? ICON_CHECK : ICON_CROSS, mr, GRAY_BLACK);
		} else {
			ui_hit(ui, ID_ANSWER, box);
		}
		f.y += h + gap;
	}
	for (int i = 0; i < r->hints && i < it->nhints; i++) {
		char lab[32];
		snprintf(lab, sizeof lab, it->nhints > 1 ? "%s %d" : "%s", S.hint, i + 1);
		flow_box(&f, lab, it->hints[i], false);
		f.y += gap / 2;
	}
	if (r->feedback) {
		draw_text(a->canvas, FONT_SANS_BOLD, dp(ui, FS_BODY), (float) f.x, f.y + dp(ui, 44), r->feedback, GRAY_BLACK);
		f.y += dp(ui, 70);
	}
	if (r->done && item_is_exercise(it)) {
		if (it->kind == ITEM_NUMBER && !r->correct) {
			char *t = xasprintf("%s **%s**.", S.the_answer_is, it->answer);
			flow_rich(&f, t, FONT_SERIF, dp(ui, FS_BODY), GRAY_BLACK, 0);
			free(t);
			f.y += gap / 2;
		}
		if (it->why) {
			flow_box(&f, S.why, it->why, true);
			f.y += gap / 2;
		}
		if (it->kind != ITEM_WRITE && !r->correct && it->nsteps) {
			draw_text(a->canvas, FONT_SANS_BOLD, dp(ui, FS_SMALL), (float) f.x, f.y + dp(ui, 30), S.solution_title, GRAY_DARK);
			f.y += dp(ui, 50);
			flow_steps(&f, it->steps, it->nsteps);
		}
	}
	if (it->kind == ITEM_WRITE && r->solution_open) {
		draw_text(a->canvas, FONT_SANS_BOLD, dp(ui, FS_SMALL), (float) f.x, f.y + dp(ui, 30), S.solution_title, GRAY_DARK);
		f.y += dp(ui, 50);
		flow_steps(&f, it->steps, r->revealed);
		if (r->revealed >= it->nsteps && !r->done) {
			flow_rich(&f, S.did_you_get_it, FONT_SANS, dp(ui, FS_LABEL), GRAY_DARK, 0);
			f.y += gap / 2;
			int bw = (f.w - dp(ui, 30)) / 2, bh = dp(ui, 110);
			ui_button(ui, ID_NOT_YET, rect_make(f.x, f.y, bw, bh), S.not_yet, BTN_SECONDARY);
			ui_button(ui, ID_GOT_IT, rect_make(f.x + bw + dp(ui, 30), f.y, bw, bh), S.got_it, BTN_PRIMARY);
			f.y += bh + gap;
		}
	}
	return f.y + dp(ui, 10);
}

static void draw_toolbar(App *a, Rect bar)
{
	UI     *ui = &a->ui;
	Run    *r  = &a->run;
	Canvas *c  = a->canvas;
	canvas_fill_rect(c, bar, GRAY_WHITE);
	canvas_hline(c, bar.x, bar.x + bar.w, bar.y, dp(ui, 2), GRAY_LIGHT);
	int s = dp(ui, 96);
	int x = dp(ui, 8), y = bar.y + (bar.h - s) / 2;
	ui_icon_button(ui, ID_TOOL_PEN, rect_make(x, y, s, s), ICON_PEN, r->tool == TOOL_DRAW, true);
	/* pen width indicator under the pen */
	if (r->tool == TOOL_DRAW) {
		int dw = PEN_WIDTHS[r->width_idx] * dp(ui, 2);
		canvas_disc(c, (float) (x + s - dp(ui, 26)), (float) (y + s - dp(ui, 26)), dw / 2.0f + 1, GRAY_WHITE);
	}
	x += s;
	ui_icon_button(ui, ID_TOOL_ERASER, rect_make(x, y, s, s), ICON_ERASER, r->tool == TOOL_ERASE, true);
	x += s;
	ui_icon_button(ui, ID_UNDO, rect_make(x, y, s, s), ICON_UNDO, false, ink_can_undo(r->ink));
	x += s;
	ui_icon_button(ui, ID_REDO, rect_make(x, y, s, s), ICON_REDO, false, ink_can_redo(r->ink));
	x += s;
	ui_icon_button(ui, ID_CLEAR, rect_make(x, y, s, s), ICON_TRASH, false, true);
	x += s + dp(ui, 8);
	/* pages */
	ui_icon_button(ui, ID_PAGE_PREV, rect_make(x, y, s * 8 / 10, s), ICON_PREV, false, r->ink->cur > 0);
	x += s * 8 / 10;
	char buf[16];
	snprintf(buf, sizeof buf, S.page, r->ink->cur + 1, r->ink->npages);
	draw_text_centered(c, FONT_SANS, dp(ui, FS_SMALL), rect_make(x, y, s * 9 / 10, s), buf, GRAY_DARK);
	x += s * 9 / 10;
	bool last = r->ink->cur + 1 >= r->ink->npages;
	ui_icon_button(ui, last ? ID_PAGE_ADD : ID_PAGE_NEXT, rect_make(x, y, s * 8 / 10, s), last ? ICON_PLUS : ICON_NEXT, false,
	               !last || r->ink->npages < INK_MAX_PAGES);
	x += s * 8 / 10;
	/* hint */
	Item *it = cur_item(a);
	bool  can_hint = item_is_exercise(it) && !r->done && r->hints < it->nhints;
	ui_icon_button(ui, ID_HINT, rect_make(x, y, s, s), ICON_BULB, false, can_hint);
	x += s + dp(ui, 6);
	/* previous card: an outlined arrow button paired with the main button */
	{
		Rect pb    = rect_make(x, y + dp(ui, 6), s, s - dp(ui, 12));
		bool en    = r->pos > 0;
		int  is    = dp(ui, 52);
		ui_button(ui, ID_PREV_ITEM, pb, "", en ? BTN_SECONDARY : BTN_DISABLED);
		uint8_t ic = !en ? GRAY_LIGHT : ui->pressed == ID_PREV_ITEM ? GRAY_WHITE : GRAY_BLACK;
		ui_icon(c, ICON_BACK, rect_make(pb.x + (pb.w - is) / 2, pb.y + (pb.h - is) / 2, is, is), ic);
	}
	x += s + dp(ui, 10);
	/* main action */
	Action act = primary_action(a);
	Rect   br  = rect_make(x, y + dp(ui, 6), bar.x + bar.w - x - dp(ui, 16), s - dp(ui, 12));
	ui_button(ui, act.id, br, act.label, act.id ? BTN_PRIMARY : BTN_DISABLED);
}

static void draw_keypad(App *a, Rect kp)
{
	UI     *ui = &a->ui;
	Canvas *c  = a->canvas;
	canvas_fill_rect(c, kp, GRAY_WHITE);
	canvas_hline(c, kp.x, kp.x + kp.w, kp.y, dp(ui, 3), GRAY_BLACK);
	static const char *keys[4][4] = {
		{ "7", "8", "9", "<" },
		{ "4", "5", "6", "/" },
		{ "1", "2", "3", "-" },
		{ "0", ".", "x", "=" },
	};
	int pad = dp(ui, 16);
	int kw  = (kp.w - 5 * pad) / 4;
	int kh  = (kp.h - 5 * pad) / 4;
	for (int row = 0; row < 4; row++)
		for (int col = 0; col < 4; col++) {
			Rect        r = rect_make(kp.x + pad + col * (kw + pad), kp.y + pad + row * (kh + pad), kw, kh);
			const char *k = keys[row][col];
			if (k[0] == '<') {
				bool pr = ui->pressed == ID_KEY_BACKSPACE;
				canvas_round_rect(c, r, dp(ui, 16), pr ? GRAY_BLACK : GRAY_WHITE, dp(ui, 3), GRAY_MID);
				ui_icon(c, ICON_BACKSPACE, rect_make(r.x + (r.w - dp(ui, 60)) / 2, r.y + (r.h - dp(ui, 60)) / 2, dp(ui, 60), dp(ui, 60)), pr ? GRAY_WHITE : GRAY_BLACK);
				ui_hit(ui, ID_KEY_BACKSPACE, r);
			} else if (k[0] == 'x') {
				ui_button(ui, ID_KEY_CLOSE, r, "Close", BTN_QUIET);
			} else if (k[0] == '=') {
				ui_button(ui, ID_KEY_CHECK, r, S.check, a->run.input[0] ? BTN_PRIMARY : BTN_DISABLED);
			} else {
				int  id = ID_KEY_BASE + k[0];
				bool pr = ui->pressed == id;
				canvas_round_rect(c, r, dp(ui, 16), pr ? GRAY_BLACK : GRAY_WHITE, dp(ui, 3), GRAY_MID);
				const char *label = k[0] == '-' ? "\xE2\x88\x92" : k; /* show a real minus sign */
				draw_text_centered(c, FONT_SANS, dp(ui, FS_HEADING), r, label, pr ? GRAY_WHITE : GRAY_BLACK);
				ui_hit(ui, id, r);
			}
		}
}

void lesson_render(App *a)
{
	UI     *ui = &a->ui;
	Run    *r  = &a->run;
	Canvas *c  = a->canvas;
	int     W = c->w, H = c->h;
	Item   *it = cur_item(a);
	int     top_h = dp(ui, 120), bar_h = dp(ui, 140);

	r->writable = rect_make(0, top_h, W, H - top_h - bar_h);
	if (!r->layer_valid) layer_rebuild(a);

	/* top bar with progress */
	const char *title = r->review ? S.review : r->seq[0].lesson->title;
	draw_top_bar(a, title, true, false);
	ui_progress(c, rect_make(0, top_h - dp(ui, 10), W, dp(ui, 8)), r->pos, r->nseq);
	bool foldable = item_is_exercise(it);
	if (foldable) {
		/* fold the question away to get more paper (top-right corner) */
		canvas_fill_rect(c, rect_make(W - top_h, 0, top_h, top_h - dp(ui, 12)), GRAY_WHITE);
		ui_icon_button(ui, r->collapsed ? ID_EXPAND : ID_COLLAPSE, rect_make(W - top_h, 0, top_h, top_h - dp(ui, 12)),
		               r->collapsed ? ICON_CHEVRON_DOWN : ICON_CHEVRON_UP, false, true);
	}

	/* panel: measure, then draw on white */
	int  panel_bottom;
	Rect panel_area = rect_make(0, top_h, W, r->writable.h);
	if (r->collapsed && foldable) {
		panel_bottom = top_h + dp(ui, 100);
	} else {
		canvas_set_clip(c, rect_make(0, 0, 0, 0));
		int nh0      = ui->nhits;
		panel_bottom = panel_content(a, panel_area);
		ui->nhits    = nh0; /* drop the hits registered while measuring */
		canvas_reset_clip(c);
		int max_bottom = H - bar_h - (r->keypad ? dp(ui, 620) : dp(ui, 200));
		panel_bottom   = MB_MIN(panel_bottom, max_bottom);
	}
	/* scratch paper below the panel */
	int scratch_bottom = H - bar_h - (r->keypad ? dp(ui, 620) : 0);
	r->scratch         = rect_make(0, panel_bottom, W, MB_MAX(0, scratch_bottom - panel_bottom));
	canvas_copy_rect(c, r->layer, r->scratch);

	/* panel itself */
	canvas_set_clip(c, rect_make(0, top_h, W, panel_bottom - top_h));
	if (r->collapsed && foldable) {
		int   px = dp(ui, FS_LABEL);
		char *q  = text_ellipsize(FONT_SANS, px, it->title ? it->title : S.question_hidden, W - dp(ui, 100));
		draw_text(c, FONT_SANS, px, (float) dp(ui, 50), top_h + dp(ui, 62), q, GRAY_DARK);
		free(q);
	} else {
		panel_content(a, panel_area);
	}
	canvas_reset_clip(c);
	/* a clear edge between the question and the paper */
	canvas_hline(c, 0, W, panel_bottom, dp(ui, 3), GRAY_DARK);

	if (r->keypad) draw_keypad(a, rect_make(0, scratch_bottom, W, dp(ui, 620)));
	draw_toolbar(a, rect_make(0, H - bar_h, W, bar_h));
	r->scratch.y += dp(ui, 3); /* do not write over the edge line */
	r->scratch.h -= dp(ui, 3);
}

/* ---- ink input ---------------------------------------------------------------------------------- */

static void ink_flush(App *a)
{
	Run *r = &a->run;
	if (rect_empty(r->ink_dirty)) return;
	app_present_rect(a, rect_intersect(r->ink_dirty, r->scratch), REFRESH_FAST);
	r->ink_dirty  = rect_make(0, 0, 0, 0);
	r->last_flush = time_ms();
}

/* Repaint part of the paper after erasing or undoing. */
static void repaint_area(App *a, Rect area)
{
	Run *r = &a->run;
	layer_paint(a, area);
	Rect vis = rect_intersect(area, r->scratch);
	canvas_copy_rect(a->canvas, r->layer, vis);
	app_present_rect(a, vis, REFRESH_UI);
}

static void draw_point(App *a, int x, int y, int pressure)
{
	Run *r = &a->run;
	Rect d = ink_stroke_add(r->ink, x, y, pressure);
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

/* Draw a shape, then keep the pen still on the paper: the stroke snaps to a
 * clean line, angle, triangle, rectangle, circle or ellipse. */
#define HOLD_MS 600

static void hold_reset(Run *r, int x, int y)
{
	r->hold_x     = x;
	r->hold_y     = y;
	r->hold_since = time_ms();
}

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

/* Start a stroke with the right tool for this event. */
static void stroke_begin(App *a, const Event *ev, bool pen)
{
	Run *r = &a->run;
	if (pen && ev->tool == PEN_HIGHLIGHTER) ink_stroke_begin_kind(r->ink, dp(&a->ui, 26), INK_HIGHLIGHTER);
	else ink_stroke_begin(r->ink, dp(&a->ui, PEN_WIDTHS[r->width_idx]));
	r->drawing = true;
	r->shaped  = false;
	hold_reset(r, ev->x, ev->y);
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
	bool can_write = pen || !a->stylus_seen;
	EventType down = pen ? EV_PEN_DOWN : EV_TOUCH_DOWN;
	EventType move = pen ? EV_PEN_MOVE : EV_TOUCH_MOVE;
	EventType up   = pen ? EV_PEN_UP : EV_TOUCH_UP;
	int       pres = pen ? ev->pressure : 160;

	if (ev->type == down) {
		if (!rect_contains(r->scratch, ev->x, ev->y) || ui_hit_test(&a->ui, ev->x, ev->y)) return false;
		if (!can_write) return true; /* a palm on the paper: ignore */
		r->last_x = ev->x;
		r->last_y = ev->y;
		if (r->tool == TOOL_ERASE || (pen && ev->tool == PEN_ERASER)) {
			r->erasing = true;
			Rect d     = ink_erase_segment(r->ink, ev->x, ev->y, ev->x, ev->y, dp(&a->ui, 22));
			if (!rect_empty(d)) repaint_area(a, d);
		} else if (pen) {
			stroke_begin(a, ev, true);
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
		Event start       = *ev;
		start.x           = r->last_x;
		start.y           = r->last_y;
		stroke_begin(a, &start, false);
		draw_point(a, r->last_x, r->last_y, pres);
	}
	if (ev->type == up && r->finger_pending) {
		r->finger_pending = false;
		return true;
	}
	if (ev->type == move && (r->drawing || r->erasing)) {
		int x = MB_CLAMP(ev->x, r->scratch.x, r->scratch.x + r->scratch.w - 1);
		int y = MB_CLAMP(ev->y, r->scratch.y, r->scratch.y + r->scratch.h - 1);
		if (r->erasing) {
			Rect d = ink_erase_segment(r->ink, r->last_x, r->last_y, x, y, dp(&a->ui, 22));
			if (!rect_empty(d)) repaint_area(a, d);
		} else if (r->shaped) {
			return true; /* the stroke became a shape: the pen only has to lift now */
		} else {
			int hx = x - r->hold_x, hy = y - r->hold_y, tol = dp(&a->ui, 10);
			if (hx * hx + hy * hy > tol * tol) hold_reset(r, x, y);
			/* skip sub-pixel jitter */
			int dx = x - r->last_x, dy = y - r->last_y;
			if (dx * dx + dy * dy < 4) {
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
	if (ev->type == up && (r->drawing || r->erasing)) {
		if (r->drawing) {
			ink_stroke_end(r->ink);
			ink_flush(a);
			r->drawing = false;
			r->shaped  = false;
			/* the undo button may have become active */
			app_refresh(a, REFRESH_UI);
		} else {
			ink_erase_end(r->ink);
			r->erasing = false;
			app_refresh(a, REFRESH_UI);
		}
		return true;
	}
	if (ev->type == up && finger && !can_write && rect_contains(r->scratch, ev->x, ev->y) && !ui_hit_test(&a->ui, ev->x, ev->y))
		return true;
	return false;
}

/* ---- preview (development tool) -------------------------------------------------------------------
 * Renders every item twice (as first shown, and with everything revealed) and
 * reports panels that do not fit on the screen. Used by `make preview`.
 */
int lesson_preview_all(App *a, void (*save)(const Canvas *, const char *), const char *dir)
{
	int overflow = 0;
	dir_ensure(dir);
	for (int ci = 0; ci < a->lib.ncourses; ci++) {
		Course *c = &a->lib.courses[ci];
		for (int li = 0; li < c->nlessons; li++) {
			lesson_start(a, c, li);
			Run *r = &a->run;
			for (int ii = 0; ii < r->nseq; ii++) {
				r->pos = ii;
				item_enter(a);
				Item *it = cur_item(a);
				for (int full = 0; full < 2; full++) {
					if (full) {
						r->revealed      = it->nsteps;
						r->hints         = it->nhints;
						r->solution_open = it->kind == ITEM_WRITE;
						r->done          = true;
						r->correct       = false;
						if (it->kind == ITEM_NUMBER) snprintf(r->input, sizeof r->input, "%s", it->answer);
						set_feedback(a, item_is_exercise(it) ? S.not_quite : NULL);
					}
					app_refresh(a, REFRESH_UI);
					/* measure the natural panel height */
					canvas_set_clip(a->canvas, rect_make(0, 0, 0, 0));
					int bottom = panel_content(a, rect_make(0, dp(&a->ui, 120), a->canvas->w, a->canvas->h));
					canvas_reset_clip(a->canvas);
					int limit = a->canvas->h - dp(&a->ui, 140) - dp(&a->ui, 200);
					if (bottom > limit) {
						overflow++;
						LOG_WARN("%s item %s (%s): panel too tall by %d px%s", c->lessons[li].path, it->id, item_kind_name(it->kind),
						         bottom - limit, full ? " when fully revealed" : "");
					}
					char *path = xasprintf("%s/%s-%02d-%s-%s.png", dir, c->id, li + 1, it->id, full ? "full" : "start");
					save(a->canvas, path);
					free(path);
				}
			}
			lesson_leave(a);
		}
	}
	return overflow;
}
