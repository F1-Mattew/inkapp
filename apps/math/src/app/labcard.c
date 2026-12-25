/*
 * labcard.c - the card of an interactive exercise (lab/lab.h): the view, the
 * steppers under it, dragging, checking, and "another one".
 *
 * E-ink rules: while something is dragged, only the view is refreshed, at
 * most every DRAG_MS and with the fast waveform, so in black and white
 * (canvas_show_fast); the picture with its grays comes when the pen lifts. Whatever can be dragged to an exact
 * value can also be stepped with the buttons.
 *
 * Cells are filled with the same keypad as the number questions: tap one,
 * type, "Next" goes to the following empty one. Check marks each wrong cell.
 */
#include "app.h"
#include "strings.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_TRIES 3
#define PULL_DP   14  /* 1.2 mm: far enough to tell which way the pen goes */
#define DRAG_MS   260 /* what a fast refresh takes: a pixel asked to change again sooner is late, and the old picture trails */

static const Item *lab_item(App *a)
{
	const SeqEntry *e  = &a->run.seq[a->run.pos];
	const Item     *it = &e->lesson->items[e->item];
	return it->lab ? it : NULL;
}

/* A new problem. The seed comes from the card, the day and the answers given
 * so far: no hidden randomness, so a recorded session replays the same. */
static void new_problem(App *a, int level)
{
	Run            *r  = &a->run;
	const SeqEntry *e  = &r->seq[r->pos];
	const Item     *it = lab_item(a);
	char           *k  = progress_key(e->course->id, e->lesson->id, it->id);
	uint32_t        h  = 2166136261u; /* FNV-1a */
	for (const char *p = k; *p; p++) h = (h ^ (uint8_t) *p) * 16777619u;
	free(k);
	h ^= (uint32_t) a->today * 2654435761u ^ (uint32_t) mastery_lab(a->mastery, it->lab->id)->tries * 40503u;
	lab_new(&r->lab, it->lab, level, h, it->kind != ITEM_LAB);
	r->lab_start = time_ms();
	r->lab_moves = 0;
}

void labcard_enter(App *a, const ItemState *st)
{
	Run        *r  = &a->run;
	const Item *it = lab_item(a);
	r->view        = (LabView) { 0 };
	r->lab         = (Lab) { 0 };
	r->lab_held    = 0;
	r->lab_pending = r->lab_again = false;
	if (!it) return;
	if (st && st->visited && st->lab.def == it->lab) {
		r->lab       = st->lab;
		r->lab.cell  = 0;
		r->lab_again = st->lab_again;
		r->lab_start = time_ms();
		r->lab_moves = 1; /* it may have been moved before leaving */
		return;
	}
	/* a review is as hard as the learner can take; a lesson goes at its own pace */
	int level = it->level;
	if (r->review) level = MB_MAX(level, mastery_lab(a->mastery, it->lab->id)->level);
	new_problem(a, level);
	if (it->kind == ITEM_PLAY) r->done = true;
}

/* ---- drawing ------------------------------------------------------------------ */

static int steppers(const Lab *l) { return l->def->nparams ? l->def->nparams(l) : 0; }

static void draw_steppers(App *a, int x, int y, int w, int h)
{
	UI  *ui  = &a->ui;
	Run *r   = &a->run;
	int  n   = steppers(&r->lab), gap = dp(ui, 16);
	bool off = r->done && !r->lab.play;
	int  cw  = MB_MIN((w - (n - 1) * gap) / n, dp(ui, 420)), bw = MB_MIN(dp(ui, 120), cw * 30 / 100);
	x += (w - n * cw - (n - 1) * gap) / 2;
	Lab shown = r->lab;
	if (off && !lab_right(&shown)) shown.def->solve(&r->lab, shown.p); /* missed: the view and the numbers show the answer */
	for (int i = 0; i < n; i++, x += cw + gap) {
		char val[32], text[64];
		ui_button(ui, off ? 0 : ID_LAB_STEP_BASE + 2 * i, rect_make(x, y, bw, h), "\xE2\x88\x92", off ? BTN_DISABLED : BTN_SECONDARY);
		ui_button(ui, off ? 0 : ID_LAB_STEP_BASE + 2 * i + 1, rect_make(x + cw - bw, y, bw, h), "+", off ? BTN_DISABLED : BTN_SECONDARY);
		lab_param_text(&shown, i, val, sizeof val);
		snprintf(text, sizeof text, "%s = %s", r->lab.def->params[i].name, val);
		draw_text_centered(a->canvas, FONT_SERIF_ITALIC, dp(ui, n > 3 ? FS_SMALL : FS_BODY), rect_make(x + bw, y, cw - 2 * bw, h), text, GRAY_BLACK);
	}
}

int labcard_draw(App *a, int x, int y, int w)
{
	UI  *ui  = &a->ui;
	Run *r   = &a->run;
	int  vh  = dp(ui, r->lab.def->height), sh = dp(ui, 104), gap = dp(ui, 16);
	int  h   = vh + (steppers(&r->lab) ? gap + sh : 0);
	if (rect_empty(a->canvas->clip)) return h; /* only measuring */
	bool answered = r->done && !r->lab.play;
	r->lab_area   = rect_make(x, y, w, h);
	lab_draw(&r->lab, &r->view, ui, rect_make(x, y, w, vh), answered && !lab_right(&r->lab), answered);
	if (steppers(&r->lab)) draw_steppers(a, x, y + vh + gap, w, sh);
	return h;
}

/* Something moved: draw the lab again, and nothing else. */
static void repaint(App *a)
{
	Rect area = a->run.lab_area;
	int  hits = a->ui.nhits;
	canvas_set_clip(a->canvas, area);
	canvas_fill_rect(a->canvas, area, GRAY_WHITE);
	labcard_draw(a, area.x, area.y, area.w);
	canvas_reset_clip(a->canvas);
	a->ui.nhits = hits; /* the buttons were already there */
	app_present_rect(a, area, REFRESH_FAST);
}

/* ---- answers ------------------------------------------------------------------- */

/* data/attempts.log, one line per answer: what is too easy, too hard or too
 * slow. It leaves the Kobo only if its owner sets up Sync (docs/sync.md). */
static FILE *attempts_line(App *a)
{
	char *path = path_join(a->data_dir, "attempts.log");
	FILE *f    = fopen(path, "a");
	free(path);
	if (!f) return NULL;
	char      when[32];
	time_t    now = time(NULL);
	struct tm tm;
	strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S", localtime_r(&now, &tm));
	fputs(when, f);
	return f;
}

/* In English whatever the language on screen, so that logs compare. */
void labcard_answered(App *a)
{
	Run            *r  = &a->run;
	const SeqEntry *e  = &r->seq[r->pos];
	const Item     *it = &e->lesson->items[e->item];
	FILE           *f  = attempts_line(a);
	LOG_INFO("%s/%s: %s", e->lesson->id, it->id, it->choices[r->chosen].text);
	if (!f) return;
	fprintf(f, " ask=%s/%s/%s answer=%c \"%s\"\n", e->course->id, e->lesson->id, it->id, 'A' + r->chosen, it->choices[r->chosen].text);
	fclose(f);
}

/* An exercise other than a lab has its final result. */
void exercise_answered(App *a, bool success)
{
	const Run      *r  = &a->run;
	const SeqEntry *e  = &r->seq[r->pos];
	const Item     *it = &e->lesson->items[e->item];
	if (it->kind == ITEM_LAB) return; /* log_attempt has a line per try */
	FILE *f = attempts_line(a);
	if (!f) return;
	fprintf(f, " item=%s/%s/%s kind=%s right=%d misses=%d hints=%d\n", e->course->id, e->lesson->id, it->id, item_kind_name(it->kind), success,
	        r->attempts, r->hints);
	fclose(f);
}

static void log_attempt(App *a, double error)
{
	Run            *r = &a->run;
	const SeqEntry *e = &r->seq[r->pos];
	FILE           *f = attempts_line(a);
	if (!f) return;
	fprintf(f, " lab=%s level=%d seed=%u try=%d right=%d err=%.2f ms=%u moves=%d hints=%d card=%s/%s/%s\n", r->lab.def->id, r->lab.level,
	        r->lab.seed, r->attempts + 1, error <= 1, error, time_ms() - r->lab_start, r->lab_moves, r->hints, e->course->id, e->lesson->id,
	        e->lesson->items[e->item].id);
	fclose(f);
}

/* In a check of the tablet the answers may be wrong on purpose. */
static void learned(App *a, LabMastery *ma, bool first)
{
	Run *r = &a->run;
	if (r->seq[r->pos].course->kind != COURSE_CHECK) mastery_record(ma, r->lab.level, r->lab.def->levels, first);
}

static void check(App *a)
{
	Run        *r   = &a->run;
	const Item *it  = lab_item(a);
	double      err = r->lab.def->error(&r->lab);
	LabMastery *ma  = mastery_lab(a->mastery, it->lab->id);
	log_attempt(a, err);
	r->lab_moves = 0;
	ma->tries++;
	r->lab.shown = true;
	r->lab.wrong = lab_cells(&r->lab) ? lab_wrong_cells(&r->lab) : 0;
	r->lab.cell  = 0;
	r->keypad    = false;
	if (err <= 1) {
		bool first = r->attempts == 0 && r->hints == 0;
		learned(a, ma, first);
		lesson_feedback(a, S.correct);
		lesson_outcome(a, first);
	} else if (++r->attempts >= MAX_TRIES) {
		learned(a, ma, false);
		lesson_feedback(a, S.not_quite);
		lesson_outcome(a, false);
	} else {
		char *m = xasprintf("%s %s", S.not_quite, S.try_again);
		lesson_feedback(a, m);
		free(m);
		if (r->hints < it->nhints) r->hints++;
	}
	mastery_save(a->mastery);
}

/* The same exercise with other numbers, at the learner's level. The card
 * already has its result: this is extra practice. */
static void another(App *a)
{
	Run *r       = &a->run;
	r->lab_again = true;
	r->done = r->correct = false;
	r->attempts = r->hints = 0;
	lesson_feedback(a, NULL);
	new_problem(a, mastery_lab(a->mastery, r->lab.def->id)->level);
}

bool labcard_ready(App *a)
{
	Run *r = &a->run;
	return r->lab_moves > 0 && lab_blank(&r->lab) < 0;
}

/* ---- cells ------------------------------------------------------------------------ */

static void open_cell(App *a, int k)
{
	Run *r             = &a->run;
	r->lab.cell        = k + 1;
	r->lab.typing[0]   = 0;
	r->keypad          = true;
}

/* A key of the keypad: what is typed replaces the cell. */
static void cell_key(App *a, int id)
{
	Lab   *l = &a->run.lab;
	size_t n = strlen(l->typing);
	if (id == ID_KEY_BACKSPACE) l->typing[n ? n - 1 : 0] = 0;
	else if (n + 1 < sizeof l->typing) l->typing[n] = (char) (id - ID_KEY_BASE), l->typing[n + 1] = 0;
	double v = 0;
	bool   ok             = expr_eval_const(l->typing, &v, NULL);
	l->p[l->cell - 1]     = ok ? v : NAN;
	l->wrong &= ~(1u << (l->cell - 1));
	l->shown = false;
	a->run.lab_moves++;
}

bool labcard_tap(App *a, int id)
{
	Run *r = &a->run;
	if (!lab_item(a)) return false;
	if (r->lab.cell && (id == ID_KEY_BACKSPACE || (id >= ID_KEY_BASE && id < ID_CHOICE_BASE))) cell_key(a, id);
	else if (r->lab.cell && id == ID_KEY_CLOSE) r->lab.cell = 0, r->keypad = false;
	else if (r->lab.cell && id == ID_KEY_CHECK) {
		int next = lab_blank(&r->lab);
		if (next >= 0) open_cell(a, next);
		else if (labcard_ready(a)) check(a);
		else r->lab.cell = 0, r->keypad = false;
	} else if (id == ID_LAB_CHECK) check(a);
	else if (id == ID_LAB_AGAIN) another(a);
	else if (id >= ID_LAB_STEP_BASE && id < ID_LAB_STEP_BASE + 2 * LAB_P) {
		id -= ID_LAB_STEP_BASE;
		if (lab_step(&r->lab, id / 2, id % 2 ? 1 : -1)) r->lab_moves++, r->lab.shown = false;
	} else return false;
	return true;
}

/* ---- pen and finger --------------------------------------------------------------- */

static void hold(Run *r, int i, int x, int y)
{
	const LabSpot *s = &r->view.spots[i];
	r->lab_held      = s->id + 1;
	r->lab_drags     = s->drag;
	r->lab_dx        = s->r.x + s->r.w / 2 - x; /* it does not jump under the pen */
	r->lab_dy        = s->r.y + s->r.h / 2 - y;
}

static void drag_to(App *a, int x, int y)
{
	Run        *r = &a->run;
	const Plot *p = &r->view.plot;
	r->lab.shown  = false;
	r->lab.def->drag(&r->lab, r->lab_held - 1, plot_wx(p, (float) (x + r->lab_dx)), plot_wy(p, (float) (y + r->lab_dy)));
	r->lab_pending = false;
	r->last_flush  = time_ms();
}

bool labcard_event(App *a, const Event *ev)
{
	Run *r = &a->run;
	if (!r->seq || !lab_item(a)) return false;
	if (!ev) { /* the pen rests: show where it is */
		if (r->lab_pending && time_ms() - r->last_flush >= DRAG_MS) {
			drag_to(a, r->lab_x, r->lab_y);
			repaint(a);
		}
		return false;
	}
	switch (ev->type) {
	case EV_PEN_DOWN:
	case EV_TOUCH_DOWN: {
		if (r->collapsed || r->menu != MENU_NONE || r->lab_held) return false;
		int i = lab_spot_at(&r->view, ev->x, ev->y);
		if (i < 0) return false;
		hold(r, i, ev->x, ev->y);
		r->lab_choosing = lab_spot_unsure(&r->view, i, ev->x, ev->y);
		r->lab_x        = ev->x;
		r->lab_y        = ev->y;
		return true;
	}
	case EV_PEN_MOVE:
	case EV_TOUCH_MOVE:
		if (!r->lab_held) return false;
		if (!r->lab_drags) return true;
		if (r->lab_choosing) { /* lab_x, lab_y: where the pen came down */
			int dx = ev->x - r->lab_x, dy = ev->y - r->lab_y;
			if (hypot(dx, dy) < dp(&a->ui, PULL_DP)) return true;
			hold(r, lab_spot_pulled(&r->view, r->lab_x, r->lab_y, dx, dy), r->lab_x, r->lab_y);
			r->lab_choosing = false;
		}
		r->lab_x       = ev->x;
		r->lab_y       = ev->y;
		r->lab_pending = true;
		if (time_ms() - r->last_flush >= DRAG_MS) {
			drag_to(a, ev->x, ev->y);
			repaint(a);
		}
		return true;
	case EV_PEN_UP:
	case EV_TOUCH_UP:
		if (!r->lab_held) return false;
		if (r->lab_pending) drag_to(a, r->lab_x, r->lab_y);
		if (!r->lab_drags && lab_cells(&r->lab)) open_cell(a, r->lab_held - 1);
		else {
			if (!r->lab_drags && r->lab.def->tap) r->lab.def->tap(&r->lab, r->lab_held - 1), r->lab.shown = false;
			r->lab_moves++;
		}
		r->lab_held = 0;
		app_refresh(a, REFRESH_UI);
		return true;
	default: return false;
	}
}
