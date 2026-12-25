/*
 * lesson.c - the lesson screen: one item at a time, with scratch paper.
 *
 * Layout, top to bottom:
 *   - top bar: back, lesson title, progress segments;
 *   - the panel: the explanation or question, always visible (it can be
 *     folded to one line to get more paper);
 *   - the scratch paper: dot grid, stylus ink, several pages per item;
 *   - the toolbar: notebook tools (see notebook.c), pages, hint, previous
 *     card and the main action.
 *
 * Pedagogy (see docs/pedagogy.md): immediate feedback, a ladder of hints,
 * worked examples revealed step by step, a second chance before showing the
 * answer, and every exercise scheduled for spaced review.
 */
#include "app.h"
#include "figure.h"
#include "strings.h"
#include "gfx/richtext.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_NUMBER_ATTEMPTS 3

static Item *cur_item(App *a) { return &a->run.seq[a->run.pos].lesson->items[a->run.seq[a->run.pos].item]; }

/* The language the current card is shown in, and the card in that language
 * (same structure as cur_item: only the words differ). */
static Lang shown_lang(App *a)
{
	Lang l = a->run.translated ? lang_other(a->lang) : a->lang;
	return lesson_has(a->run.seq[a->run.pos].lesson, l) ? l : LANG_EN;
}
static Item *shown_item(App *a)
{
	SeqEntry *e = &a->run.seq[a->run.pos];
	return &lesson_in(e->lesson, shown_lang(a))->items[e->item];
}
static bool can_translate(App *a)
{
	const Lesson *L = a->run.seq[a->run.pos].lesson;
	return lesson_has(L, a->lang) && lesson_has(L, lang_other(a->lang));
}

static char *item_key(App *a)
{
	SeqEntry *e = &a->run.seq[a->run.pos];
	return progress_key(e->course->id, e->lesson->id, e->lesson->items[e->item].id);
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
	r->translated    = false;
	free(r->feedback);
	r->feedback = NULL;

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
	labcard_enter(a, st);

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
	nb_item_reset(a);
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
		                    .feedback = r->feedback ? xstrdup(r->feedback) : NULL, .lab = r->lab, .lab_again = r->lab_again };
		memcpy(st->input, r->input, sizeof st->input);
	}
	if (r->ink && r->ink->dirty && r->ink_path) {
		if (ink_is_empty(r->ink)) unlink(r->ink_path);
		else ink_save(r->ink, r->ink_path);
		r->ink->dirty = false;
	}
}

/* ---- where the learner is in a lesson, kept across quits and sleeps ----------------------
 * data/runs/<course>/<lesson>.txt:
 *   pos P / first F / exercises E / items N
 *   item I revealed hints attempts done correct solution_open wrong_mask chosen |input
 *   lab I extra-practice <lab_save()>, for an interactive exercise
 * Removed when the lesson is finished. Reviews are short and not kept. */

static char *run_path(App *a)
{
	Run *r = &a->run;
	if (r->review || !r->seq) return NULL;
	return xasprintf("%s/runs/%s/%s.txt", a->data_dir, r->seq[0].course->id, r->seq[0].lesson->id);
}

static void run_file_save(App *a)
{
	Run  *r    = &a->run;
	char *path = run_path(a);
	if (!path) return;
	char *dir = xasprintf("%s/runs/%s", a->data_dir, r->seq[0].course->id);
	dir_ensure(dir);
	free(dir);
	StrBuf b = { 0 };
	sb_appendf(&b, "pos %d\nfirst %d\nexercises %d\nitems %d\n", r->pos, r->first_try_correct, r->exercises, r->nseq);
	for (int i = 0; i < r->nseq; i++) {
		const ItemState *st = &r->states[i];
		if (!st->visited) continue;
		sb_appendf(&b, "item %d %d %d %d %d %d %d %u %d |%s\n", i, st->revealed, st->hints, st->attempts, st->done,
		           st->correct, st->solution_open, st->wrong_mask, st->chosen, st->input);
		if (st->lab.def) {
			char lab[256];
			lab_save(&st->lab, lab, sizeof lab);
			sb_appendf(&b, "lab %d %d %s\n", i, st->lab_again, lab);
		}
	}
	if (!file_write_atomic(path, b.data, b.len)) LOG_WARN("could not save %s", path);
	sb_free(&b);
	free(path);
}

/* Restore the position saved by run_file_save; false if there is none (or the lesson changed). */
static bool run_file_load(App *a)
{
	Run   *r    = &a->run;
	char  *path = run_path(a);
	size_t len;
	char  *data = path ? file_read_all(path, &len) : NULL;
	free(path);
	if (!data) return false;
	int   pos = -1, first = 0, ex = 0, n = -1;
	char *save = NULL;
	for (char *line = strtok_r(data, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		int      i, rev, hints, att, done, corr, sol, chosen, used = 0, again;
		unsigned wm;
		if (sscanf(line, "pos %d", &pos) == 1 || sscanf(line, "first %d", &first) == 1 ||
		    sscanf(line, "exercises %d", &ex) == 1 || sscanf(line, "items %d", &n) == 1)
			continue;
		if (n != r->nseq) break; /* the lesson was edited: start again */
		if (sscanf(line, "item %d %d %d %d %d %d %d %u %d", &i, &rev, &hints, &att, &done, &corr, &sol, &wm, &chosen) == 9 &&
		    i >= 0 && i < r->nseq) {
			ItemState *st = &r->states[i];
			*st           = (ItemState) { .visited = true, .revealed = rev, .hints = hints, .attempts = att,
                                          .done = done, .correct = corr, .solution_open = sol, .wrong_mask = wm,
                                          .chosen = chosen };
			const char *in = strchr(line, '|');
			if (in) snprintf(st->input, sizeof st->input, "%s", in + 1);
		} else if (sscanf(line, "lab %d %d %n", &i, &again, &used) == 2 && used && i >= 0 && i < r->nseq) {
			ItemState *st = &r->states[i];
			st->lab_again = again;
			/* a blind problem that was answered comes back with its picture */
			if (lab_load(&st->lab, line + used)) st->lab.shown = st->attempts > 0 || st->done;
		}
	}
	free(data);
	if (n != r->nseq || pos < 0 || pos >= r->nseq) {
		for (int i = 0; i < r->nseq; i++) r->states[i] = (ItemState) { 0 };
		return false;
	}
	r->pos               = pos;
	r->first_try_correct = first;
	r->exercises         = ex;
	LOG_INFO("lesson resumed at card %d of %d", pos + 1, r->nseq);
	return true;
}

void lesson_save(App *a)
{
	Run *r = &a->run;
	if (!r->seq) return;
	item_leave(a); /* keeps the current card's state and scratch work */
	run_file_save(a);
	progress_save(a->prog);
}

void lesson_leave(App *a)
{
	Run *r = &a->run;
	if (!r->seq) return;
	item_leave(a);
	run_file_save(a);
	ink_free(r->ink);
	r->ink = NULL;
	nb_free(a);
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
	free(r->states);
	r->states            = xcalloc((size_t) r->nseq, sizeof(ItemState));
	run_file_load(a); /* back where the learner left this lesson */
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
	if (c->kind != COURSE_CHECK) { /* "Continue" stays on the course being learned */
		free(a->prog->resume);
		a->prog->resume = progress_key(c->id, L->id, NULL);
	}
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
	r->answers[0] = 0;
	for (int i = 0, n = 0; i < r->nseq && n + 16 < (int) sizeof r->answers; i++) {
		if (r->seq[i].lesson->items[r->seq[i].item].kind != ITEM_ASK) continue;
		bool given = r->states[i].visited && r->states[i].done && r->states[i].chosen >= 0;
		n += snprintf(r->answers + n, sizeof r->answers - (size_t) n, "%s%d %c", n ? ", " : "", i + 1, given ? 'A' + r->states[i].chosen : '?');
	}
	if (!r->review) {
		SeqEntry *e = &r->seq[0];
		char     *k = progress_key(e->course->id, e->lesson->id, NULL);
		r->stars    = progress_finish_lesson(a->prog, k, r->first_try_correct, r->exercises, a->today);
		free(k);
	} else {
		progress_mark_practice(a->prog, a->today);
	}
	progress_save(a->prog);
	char *done_path = run_path(a);
	lesson_leave(a);
	if (done_path) unlink(done_path); /* finished: next time starts from the top */
	free(done_path);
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
	run_file_save(a);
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
	run_file_save(a);
	app_navigated(a);
}

/* An exercise has its final outcome. */
void lesson_outcome(App *a, bool success)
{
	Run *r     = &a->run;
	r->done    = true;
	r->correct = success;
	r->keypad  = false;
	if (r->lab_again || r->seq[r->pos].course->kind == COURSE_CHECK) { /* extra practice: the card keeps its first result; a check has none */
		lesson_save(a);
		return;
	}
	exercise_answered(a, success);
	r->exercises++;
	if (success) r->first_try_correct++;
	char *k = item_key(a);
	progress_record(a->prog, k, success, r->review, a->today);
	free(k);
	lesson_save(a); /* every answer is on disk right away */
}

/* The full course on the current card's topic ("see:" in the lesson file), if it exists. */
static const char *cur_see(App *a)
{
	Run        *r = &a->run;
	SeqEntry   *e = &r->seq[r->pos];
	const char *ref = item_see(e->lesson, &e->lesson->items[e->item]);
	int         ci, li;
	if (!ref || !library_find(&a->lib, ref, &ci, &li)) return NULL;
	if (&a->lib.courses[ci] == e->course && &a->lib.courses[ci].lessons[li] == e->lesson) return NULL;
	return ref;
}

/* What the button after a miss says: an exercise set points at the lesson of its own course. */
static const char *too_hard_label(App *a)
{
	int ci, li;
	const char *ref = cur_see(a);
	if (ref && library_find(&a->lib, ref, &ci, &li) && &a->lib.courses[ci] == a->run.seq[a->run.pos].course) return S.too_hard_lesson;
	return S.too_hard;
}

/* Leave this lesson (its place is kept) for the full course, which offers a way back. */
static void open_full_course(App *a)
{
	Run        *r   = &a->run;
	const char *ref = cur_see(a);
	int         ci, li;
	if (!ref || !library_find(&a->lib, ref, &ci, &li)) return;
	a->has_back = false;
	if (!r->review && r->course)
		for (int i = 0; i < a->lib.ncourses; i++)
			if (&a->lib.courses[i] == r->course) {
				a->has_back    = true;
				a->back_course = i;
				a->back_lesson = r->lesson_index;
			}
	LOG_INFO("full course %s opened from card %d", ref, r->pos + 1);
	lesson_leave(a);
	a->course     = ci;
	a->see_lesson = li;
	app_go(a, SCR_COURSE);
	a->list_page = -1 - li;
}

void lesson_feedback(App *a, const char *msg)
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
	case ITEM_READ:
	case ITEM_ASK: /* nobody has to answer */
	case ITEM_PLAY: return (Action) { ID_CONTINUE, S.continue_ };
	case ITEM_STEPS:
		return r->revealed < it->nsteps ? (Action) { ID_NEXT_STEP, S.next_step } : (Action) { ID_CONTINUE, S.continue_ };
	case ITEM_CHOICE: return r->done ? (Action) { ID_CONTINUE, S.continue_ } : (Action) { 0, S.continue_ };
	case ITEM_NUMBER: return r->done ? (Action) { ID_CONTINUE, S.continue_ } : (Action) { ID_ANSWER, S.answer };
	case ITEM_LAB:
		if (r->done) return (Action) { ID_CONTINUE, S.continue_ };
		return (Action) { labcard_ready(a) ? ID_LAB_CHECK : 0, S.check };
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
	if (it->kind == ITEM_ASK && k >= 0 && k < it->nchoices) { /* it can be changed */
		r->chosen = k;
		r->done   = true;
		labcard_answered(a);
		lesson_save(a);
		return;
	}
	if (r->done || k < 0 || k >= it->nchoices || (r->wrong_mask & (1u << k))) return;
	r->chosen = k;
	if (it->choices[k].correct) {
		lesson_feedback(a, S.correct);
		lesson_outcome(a, r->attempts == 0 && r->hints == 0);
		return;
	}
	r->wrong_mask |= 1u << k;
	r->attempts++;
	/* second chance with a hint, then show the answer */
	int remaining = 0;
	for (int i = 0; i < it->nchoices; i++) remaining += !(r->wrong_mask & (1u << i)) && !it->choices[i].correct;
	if (r->attempts >= 2 || remaining == 0) {
		lesson_feedback(a, S.not_quite);
		lesson_outcome(a, false);
	} else {
		char *m = xasprintf("%s %s", S.not_quite, S.try_again);
		lesson_feedback(a, m);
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
		lesson_feedback(a, S.correct);
		lesson_outcome(a, r->attempts == 0 && r->hints == 0);
		return;
	}
	r->attempts++;
	if (r->attempts >= MAX_NUMBER_ATTEMPTS) {
		lesson_feedback(a, S.not_quite);
		lesson_outcome(a, false);
	} else {
		char *m = xasprintf("%s %s", S.not_quite, S.try_again);
		lesson_feedback(a, m);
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
	if (nb_tap(a, id) || labcard_tap(a, id)) return;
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
		lesson_feedback(a, NULL);
		lesson_outcome(a, id == ID_GOT_IT && r->hints == 0);
		return;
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
	case ID_SEE_COURSE: open_full_course(a); return;
	case ID_TRANSLATE:
		r->translated = !r->translated;
		LOG_INFO("card shown in %s", LANG_CODES[shown_lang(a)]);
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

/* The answers of an "ask" card, side by side: a view may take most of the card. */
static void flow_answers(Flow *f, App *a, Item *it)
{
	UI       *ui = &a->ui;
	Run      *r  = &a->run;
	int       gap = dp(ui, 18), w = (f->w - (it->nchoices - 1) * gap) / it->nchoices, h = dp(ui, 110);
	RichText *rt[3];
	for (int i = 0; i < it->nchoices; i++) {
		RichStyle st = { .px = dp(ui, FS_LABEL), .font = FONT_SANS, .width = w - dp(ui, 40), .center = true };
		char     *t  = xasprintf("**%c.** %s", 'A' + i, it->choices[i].text);
		rt[i]        = rich_layout(t, st, NULL);
		h            = MB_MAX(h, rich_height(rt[i]) + dp(ui, 48));
		free(t);
	}
	for (int i = 0; i < it->nchoices; i++) {
		Rect box    = rect_make(f->x + i * (w + gap), f->y, w, h);
		bool chosen = r->done && r->chosen == i, pressed = ui->pressed == ID_CHOICE_BASE + i;
		canvas_round_rect(a->canvas, box, dp(ui, 18), chosen || pressed ? GRAY_LIGHT : GRAY_WHITE, dp(ui, chosen ? 6 : 3), chosen ? GRAY_BLACK : GRAY_MID);
		rich_draw(a->canvas, rt[i], box.x + dp(ui, 20), box.y + (h - rich_height(rt[i])) / 2, GRAY_BLACK);
		rich_free(rt[i]);
		ui_hit(ui, ID_CHOICE_BASE + i, box);
	}
	f->y += h + gap;
}

/* The feedback line in the language of the card ("Correct!" -> "Correct !"). */
static const char *feedback_in(const char *fb, Lang lang)
{
	static char buf[128];
	for (int l = 0; l < LANG_COUNT; l++) {
		const Strings *f = &STRINGS[l], *t = &STRINGS[lang];
		if (!strcmp(fb, f->correct)) return t->correct;
		if (!strcmp(fb, f->not_quite)) return t->not_quite;
		char both[128];
		snprintf(both, sizeof both, "%s %s", f->not_quite, f->try_again);
		if (!strcmp(fb, both)) {
			snprintf(buf, sizeof buf, "%s %s", t->not_quite, t->try_again);
			return buf;
		}
	}
	return fb;
}

static int panel_content_in(App *a, Rect area);

/* Draw (or, with an empty clip, just measure) the panel content. Returns the bottom y.
 * A translated card also gets its labels (Hint, Why, Solution...) in that language. */
static int panel_content(App *a, Rect area)
{
	const Strings *keep = g_strings;
	strings_set_lang(shown_lang(a));
	int bottom = panel_content_in(a, area);
	g_strings  = keep;
	return bottom;
}

/* Under a lab: right or wrong, then another problem or the full course. */
static int lab_feedback(App *a, int x, int y, int w)
{
	UI  *ui = &a->ui;
	Run *r  = &a->run;
	if (!r->feedback && !r->lab_again) return 0;
	if (r->feedback) draw_text(a->canvas, FONT_SANS_BOLD, dp(ui, FS_BODY), (float) x, y + dp(ui, 50), feedback_in(r->feedback, shown_lang(a)), GRAY_BLACK);
	int  right = x + w, bh = dp(ui, 76);
	bool missed = r->done && !lab_right(&r->lab) && cur_see(a);
	struct {
		bool        on;
		int         id;
		const char *label;
		ButtonStyle style;
	} b[] = {
		{ missed, ID_SEE_COURSE, too_hard_label(a), BTN_PRIMARY },
		{ r->done, ID_LAB_AGAIN, S.another, BTN_SECONDARY },
		{ !r->done && r->lab_again, ID_CONTINUE, S.skip, BTN_QUIET },
	};
	for (int i = 0; i < 3; i++) {
		if (!b[i].on) continue;
		int bw = (int) text_width(FONT_SANS_BOLD, dp(ui, FS_LABEL), b[i].label) + dp(ui, 50);
		right -= bw;
		ui_button(ui, b[i].id, rect_make(right, y, bw, bh), b[i].label, b[i].style);
		right -= dp(ui, 14);
	}
	return dp(ui, 92);
}

static int panel_content_in(App *a, Rect area)
{
	UI   *ui = &a->ui;
	Run  *r  = &a->run;
	Item *it = shown_item(a);
	int   pad = dp(ui, 50);
	Flow  f   = { a, area.x + pad, area.w - 2 * pad, area.y + dp(ui, 36) };
	int   gap = dp(ui, 28);

	if (r->review) {
		char *t = xasprintf("%s · %s", S.review, lesson_in(r->seq[r->pos].lesson, shown_lang(a))->title);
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
	if (it->lab) f.y += labcard_draw(a, f.x, f.y, f.w) + gap;
	if (it->kind == ITEM_STEPS) flow_steps(&f, it->steps, r->revealed);
	if (it->kind == ITEM_CHOICE) flow_choices(&f, a, it);
	if (it->kind == ITEM_ASK) flow_answers(&f, a, it);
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
	/* the view of a lab needs the room: one hint at a time, then the explanation in its place */
	if (it->kind == ITEM_LAB) f.y += lab_feedback(a, f.x, f.y, f.w);
	int nhints = it->kind == ITEM_LAB && r->done ? 0 : MB_MIN(r->hints, it->nhints);
	for (int i = it->kind == ITEM_LAB ? MB_MAX(nhints - 1, 0) : 0; i < nhints; i++) {
		char lab[32];
		snprintf(lab, sizeof lab, it->nhints > 1 ? "%s %d" : "%s", S.hint, i + 1);
		flow_box(&f, lab, it->hints[i], false);
		f.y += gap / 2;
	}
	if (r->feedback && it->kind != ITEM_LAB) {
		draw_text(a->canvas, FONT_SANS_BOLD, dp(ui, FS_BODY), (float) f.x, f.y + dp(ui, 44), feedback_in(r->feedback, shown_lang(a)), GRAY_BLACK);
		if (r->done && !r->correct && it->kind != ITEM_WRITE && cur_see(a)) {
			/* missed: offer the full course, on the same line so that nothing moves down */
			int bh = dp(ui, 68);
			int bw = (int) text_width(FONT_SANS_BOLD, dp(ui, FS_LABEL), too_hard_label(a)) + dp(ui, 60);
			ui_button(ui, ID_SEE_COURSE, rect_make(f.x + f.w - bw, f.y, bw, bh), too_hard_label(a), BTN_SECONDARY);
		}
		f.y += dp(ui, it->kind == ITEM_CHOICE ? 76 : 70);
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
		} else if (r->done && !r->correct && cur_see(a)) {
			/* in place of the "did you get it" buttons, so the paper below is never covered */
			int bh = dp(ui, 110);
			ui_button(ui, ID_SEE_COURSE, rect_make(f.x, f.y, f.w, bh), too_hard_label(a), BTN_SECONDARY);
			f.y += bh + gap;
		}
	}
	return f.y + dp(ui, 10);
}

/* Where the panel ends once everything is shown: hints, feedback, the
 * answer, why, the full solution. The paper starts below that from the
 * first moment, so what appears later never covers what was written.
 * (Measured with drawing clipped away.) */
static int panel_full_bottom(App *a, Rect area)
{
	Run  *r    = &a->run;
	Item *it   = cur_item(a);
	Run   keep = *r;
	r->hints   = it->nhints;
	r->revealed = it->nsteps > 0 ? it->nsteps : r->revealed;
	if (item_is_exercise(it)) {
		r->done          = it->kind != ITEM_WRITE; /* a write item shows its "did you get it" buttons until done */
		r->correct       = false;
		r->solution_open = true;
		r->feedback      = (char *) S.not_quite;
	}
	int  bottom = 0;
	bool done   = r->done;
	/* in both languages, so that translating never covers the paper */
	for (int tr = 0; tr < (can_translate(a) ? 2 : 1); tr++, r->translated = !r->translated) {
		bottom = MB_MAX(bottom, panel_content(a, area));
		for (r->hints = 1, r->done = false; it->kind == ITEM_LAB && r->hints <= it->nhints; r->hints++) /* they take turns */
			bottom = MB_MAX(bottom, panel_content(a, area));
		r->hints = it->nhints;
		r->done  = done;
	}
	*r = keep;
	return bottom;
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
	x = nb_draw_tools(a, x, y, s) + dp(ui, 8);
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
				ui_button(ui, ID_KEY_CLOSE, r, S.quit, BTN_QUIET);
			} else if (k[0] == '=') {
				const Lab *l = &a->run.lab;
				if (l->cell) ui_button(ui, ID_KEY_CHECK, r, lab_blank(l) < 0 ? S.check : S.next, isnan(l->p[l->cell - 1]) ? BTN_DISABLED : BTN_PRIMARY);
				else ui_button(ui, ID_KEY_CHECK, r, S.check, a->run.input[0] ? BTN_PRIMARY : BTN_DISABLED);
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
	if (!r->layer_valid) nb_layer_rebuild(a);

	/* top bar with progress */
	const char *title = r->review ? S.review : lesson_in(r->seq[0].lesson, a->lang)->title;
	bool foldable = item_is_exercise(it), translate = can_translate(a), see = cur_see(a) != NULL;
	int  gap = dp(ui, 10), tw = dp(ui, 130), cw = dp(ui, 190), bh = dp(ui, 80);
	/* the buttons, from the right: fold, translate, course. The title gets what is left. */
	int  tx  = W - (foldable ? top_h : dp(ui, 20)) - gap - tw;
	int  cx  = (translate ? tx : tx + tw) - gap - cw;
	int  end = see ? cx : translate ? tx : foldable ? W - top_h : W - dp(ui, 50);
	draw_top_bar(a, title, end - 2 * gap);
	ui_progress(c, rect_make(0, top_h - dp(ui, 10), W, dp(ui, 8)), r->pos, r->nseq);
	int by = (top_h - dp(ui, 12) - bh) / 2;
	if (foldable) /* fold the question away to get more paper */
		ui_icon_button(ui, r->collapsed ? ID_EXPAND : ID_COLLAPSE, rect_make(W - top_h, 0, top_h, top_h - dp(ui, 12)),
		               r->collapsed ? ICON_CHEVRON_DOWN : ICON_CHEVRON_UP, false, true);
	if (translate) /* show this card in the other language */
		ui_button(ui, ID_TRANSLATE, rect_make(tx, by, tw, bh), STRINGS[r->translated ? a->lang : lang_other(a->lang)].translate_to,
		          r->translated ? BTN_PRIMARY : BTN_SECONDARY);
	if (see) /* the full course on this topic, or the lesson of this exercise set */
		ui_button(ui, ID_SEE_COURSE, rect_make(cx, by, cw, bh), too_hard_label(a) == S.too_hard ? S.full_course : S.lesson, BTN_QUIET);

	/* panel: measure, then draw on white */
	int  panel_bottom;
	Rect panel_area = rect_make(0, top_h, W, r->writable.h);
	if (r->collapsed && foldable) {
		panel_bottom = top_h + dp(ui, 100);
	} else {
		canvas_set_clip(c, rect_make(0, 0, 0, 0));
		int nh0      = ui->nhits;
		panel_bottom = MB_MAX(panel_content(a, panel_area), panel_full_bottom(a, panel_area));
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
		Item *sh = shown_item(a);
		char *q  = text_ellipsize(FONT_SANS, px, sh->title ? sh->title : S.question_hidden, W - dp(ui, 100));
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
	nb_draw_overlay(a); /* tool menus and the lasso selection */
}

/* ---- preview (development tool) -------------------------------------------------------------------
 * Renders every item twice (as first shown, and with everything revealed) and
 * reports panels that do not fit on the screen. Used by `make preview`.
 * `only` limits it to one course ("ideas") or one lesson ("ideas/slope").
 */
int lesson_preview_all(App *a, void (*save)(const Canvas *, const char *), const char *dir, const char *only)
{
	int overflow = 0;
	dir_ensure(dir);
	Lang keep_lang = a->lang;
	for (int lang = 0; lang < LANG_COUNT; lang++)
	for (int ci = 0; ci < a->lib.ncourses; ci++) {
		Course *c = &a->lib.courses[ci];
		size_t  id = strlen(c->id);
		if (only && (strncmp(c->id, only, id) || (only[id] && only[id] != '/'))) continue;
		for (int li = 0; li < c->nlessons; li++) {
			if (only && only[id] && strcmp(c->lessons[li].id, only + id + 1)) continue;
			if (!lesson_has(&c->lessons[li], (Lang) lang)) continue;
			a->lang = (Lang) lang;
			strings_set_lang(a->lang);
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
						lesson_feedback(a, item_is_exercise(it) ? S.not_quite : NULL);
					}
					app_refresh(a, REFRESH_UI);
					/* measure the natural panel height */
					canvas_set_clip(a->canvas, rect_make(0, 0, 0, 0));
					int bottom = panel_content(a, rect_make(0, dp(&a->ui, 120), a->canvas->w, a->canvas->h));
					canvas_reset_clip(a->canvas);
					int limit = a->canvas->h - dp(&a->ui, 140) - dp(&a->ui, 200);
					if (bottom > limit) {
						overflow++;
						LOG_WARN("%s item %s (%s): panel too tall by %d px%s", lesson_in(&c->lessons[li], a->lang)->path, it->id, item_kind_name(it->kind),
						         bottom - limit, full ? " when fully revealed" : "");
					}
					char *path = xasprintf("%s/%s%s%s-%02d-%s-%s.png", dir, lang ? LANG_CODES[lang] : "", lang ? "-" : "", c->id, li + 1,
					                       it->id, full ? "full" : "start");
					save(a->canvas, path);
					free(path);
				}
			}
			lesson_leave(a);
		}
	}
	a->lang = keep_lang;
	strings_set_lang(a->lang);
	return overflow;
}
