/* screens.c - home, course and summary screens. */
#include "app.h"
#include "strings.h"
#include "gfx/richtext.h"
#include "../learn/path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int lessons_with_stars(App *a, Course *c, int *stars_total)
{
	int done = 0, stars = 0;
	for (int i = 0; i < c->nlessons; i++) {
		char           *k = progress_key(c->id, c->lessons[i].id, NULL);
		LessonProgress *l = progress_lesson(a->prog, k, false);
		free(k);
		if (l && l->stars > 0) {
			done++;
			stars += l->stars;
		}
	}
	if (stars_total) *stars_total = stars;
	return done;
}

/* ---- home -------------------------------------------------------------------------- */

/* The courses of one kind under a heading; returns the next y. */
static int home_courses(App *a, CourseKind kind, const char *heading, int y)
{
	UI     *ui = &a->ui;
	Canvas *c  = a->canvas;
	int     m  = dp(ui, 60);
	bool    any = false;
	for (int i = 0; i < a->lib.ncourses; i++) {
		Course *co = &a->lib.courses[i];
		if (co->kind != kind) continue;
		if (!any) {
			draw_text(c, FONT_SANS_BOLD, dp(ui, FS_SMALL), (float) m, y, heading, GRAY_DARK);
			y += dp(ui, 30);
			any = true;
		}
		Rect r       = rect_make(m, y, c->w - 2 * m, dp(ui, 190));
		bool pressed = ui->pressed == ID_COURSE_BASE + i;
		canvas_round_rect(c, r, dp(ui, 20), pressed ? GRAY_LIGHT : GRAY_WHITE, dp(ui, 2), GRAY_MID);
		char *t = text_ellipsize(FONT_SERIF_BOLD, dp(ui, FS_BODY), course_title_in(co, a->lang), r.w - dp(ui, 80));
		draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_BODY), (float) (r.x + dp(ui, 40)), r.y + dp(ui, 70), t, GRAY_BLACK);
		free(t);
		int  stars;
		int  done = lessons_with_stars(a, co, &stars);
		char buf[96];
		snprintf(buf, sizeof buf, S.lessons_done, done, co->nlessons);
		draw_text(c, FONT_SANS, dp(ui, FS_SMALL), (float) (r.x + dp(ui, 40)), r.y + dp(ui, 140), buf, GRAY_DARK);
		ui_progress(c, rect_make(r.x + r.w / 2, r.y + dp(ui, 122), r.w / 2 - dp(ui, 40), dp(ui, 10)), done, co->nlessons);
		ui_hit(ui, ID_COURSE_BASE + i, r);
		y += r.h + dp(ui, 24);
	}
	return any ? y + dp(ui, 50) : y;
}

void home_render(App *a)
{
	UI     *ui = &a->ui;
	Canvas *c  = a->canvas;
	int     W  = c->w;
	int     m  = dp(ui, 60);

	ui_icon_button(ui, ID_CLOSE, rect_make(W - dp(ui, 120), 0, dp(ui, 120), dp(ui, 120)), ICON_CLOSE, false, true);
	/* language of the app and the courses: one button per language, the current one filled */
	for (int l = 0; l < LANG_COUNT; l++) {
		int bw = dp(ui, 110), bh = dp(ui, 76);
		ui_button(ui, ID_LANG_BASE + l, rect_make(m + l * (bw + dp(ui, 12)), dp(ui, 22), bw, bh), STRINGS[l].translate_to,
		          l == (int) a->lang ? BTN_PRIMARY : BTN_QUIET);
	}
	for (int i = 0; i < a->lib.ncourses; i++) { /* debug version: the check of the tablet, out of the way of the maths */
		Course *co = &a->lib.courses[i];
		if (co->kind != COURSE_CHECK) continue;
		int bw = (int) text_width(FONT_SANS_BOLD, dp(ui, FS_LABEL), course_title_in(co, a->lang)) + dp(ui, 60);
		ui_button(ui, ID_COURSE_BASE + i, rect_make(W - dp(ui, 140) - bw, dp(ui, 22), bw, dp(ui, 76)), course_title_in(co, a->lang), BTN_QUIET);
		break;
	}
	int y = dp(ui, 170);
	draw_text(c, FONT_SERIF_BOLD, dp(ui, 76), (float) m, y, S.app_name, GRAY_BLACK);
	y += dp(ui, 70);
	if (a->prog->streak > 0 && a->prog->last_day >= a->today - 1) {
		char buf[64];
		snprintf(buf, sizeof buf, S.streak, a->prog->streak);
		ui_icon(c, ICON_FLAME, rect_make(m, y - dp(ui, 34), dp(ui, 40), dp(ui, 40)), GRAY_BLACK);
		draw_text(c, FONT_SANS, dp(ui, FS_LABEL), (float) (m + dp(ui, 54)), y, buf, GRAY_DARK);
	}
	y += dp(ui, 60);

	if (a->lib.ncourses == 0) {
		RichStyle st = { .px = dp(ui, FS_BODY), .font = FONT_SERIF, .width = W - 2 * m };
		RichText *rt = rich_layout(S.no_content, st, NULL);
		rich_draw(c, rt, m, y, GRAY_BLACK);
		rich_free(rt);
		return;
	}

	/* the main action: continue where you left off */
	int ci, li;
	if (path_resume(a->prog, &a->lib, &ci, &li)) {
		Course *co = &a->lib.courses[ci];
		Rect    card = rect_make(m, y, W - 2 * m, dp(ui, 300));
		canvas_round_rect(c, card, dp(ui, 24), GRAY_WHITE, dp(ui, 4), GRAY_BLACK);
		int   px  = dp(ui, FS_SMALL);
		char *ct  = text_ellipsize(FONT_SANS, px, course_title_in(co, a->lang), card.w - dp(ui, 80));
		draw_text(c, FONT_SANS, px, (float) (card.x + dp(ui, 40)), card.y + dp(ui, 66), ct, GRAY_DARK);
		free(ct);
		char *lt = text_ellipsize(FONT_SERIF_BOLD, dp(ui, FS_HEADING), lesson_in(&co->lessons[li], a->lang)->title, card.w - dp(ui, 80));
		draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_HEADING), (float) (card.x + dp(ui, 40)), card.y + dp(ui, 136), lt, GRAY_BLACK);
		free(lt);
		ui_button(ui, ID_RESUME, rect_make(card.x + dp(ui, 40), card.y + card.h - dp(ui, 130), dp(ui, 360), dp(ui, 100)),
		          lessons_with_stars(a, co, NULL) == 0 ? S.start : S.resume, BTN_PRIMARY);
		y += card.h + dp(ui, 40);
	}

	/* spaced review */
	int due = review_due_count(a);
	{
		Rect r = rect_make(m, y, W - 2 * m, dp(ui, 110));
		char buf[64];
		if (due > 0) {
			snprintf(buf, sizeof buf, S.review_due, due);
			ui_button(ui, ID_REVIEW, r, buf, BTN_SECONDARY);
		} else {
			ui_button(ui, 0, r, S.nothing_due, BTN_DISABLED);
		}
		y += r.h + dp(ui, 70);
	}

	/* the two sides: one idea at a time, then the full courses they fall back on */
	y = home_courses(a, COURSE_SHORT, S.short_courses, y);
	home_courses(a, COURSE_FULL, S.full_courses, y);
}

void home_tap(App *a, int id)
{
	if (id == ID_CLOSE) {
		a->quit = true;
	} else if (id >= ID_LANG_BASE && id < ID_LANG_BASE + LANG_COUNT) {
		app_set_lang(a, (Lang) (id - ID_LANG_BASE));
	} else if (id == ID_RESUME) {
		int ci, li;
		if (path_resume(a->prog, &a->lib, &ci, &li)) lesson_start(a, &a->lib.courses[ci], li);
	} else if (id == ID_REVIEW) {
		review_start(a);
	} else if (id >= ID_COURSE_BASE && id < ID_COURSE_BASE + a->lib.ncourses) {
		a->has_back = false;
		a->course   = id - ID_COURSE_BASE;
		app_go(a, SCR_COURSE);
		/* open on the page of the next lesson */
		int next     = path_next_lesson(a->prog, &a->lib.courses[a->course]);
		a->list_page = -1 - (next < 0 ? 0 : next); /* resolved in course_render */
	}
}

/* ---- course ------------------------------------------------------------------------- */

/* A list row is either a unit heading or a lesson. */
typedef struct {
	int unit;   /* >= 0: unit heading */
	int lesson; /* >= 0: lesson row */
} Row;

void course_render(App *a)
{
	UI     *ui = &a->ui;
	Canvas *c  = a->canvas;
	Course *co = &a->lib.courses[a->course];
	int     W = c->w, H = c->h, m = dp(ui, 50);
	draw_top_bar(a, course_title_in(co, a->lang), a->canvas->w - dp(&a->ui, 50));

	/* flatten units and lessons into rows */
	int  nrows = co->nunits + co->nlessons;
	Row *rows  = xmalloc((size_t) (nrows + 1) * sizeof(Row));
	int  n     = 0;
	for (int u = 0; u < co->nunits; u++) {
		rows[n++] = (Row) { u, -1 };
		for (int k = 0; k < co->units[u].count; k++) rows[n++] = (Row) { -1, co->units[u].first + k };
	}
	int unit_h = dp(ui, 100), lesson_h = dp(ui, 150);
	int top = dp(ui, 150), bottom = H - dp(ui, 150);
	bool back = a->has_back && a->back_course < a->lib.ncourses && a->back_lesson < a->lib.courses[a->back_course].nlessons;
	if (back) {
		/* came here from a lesson with the "Course" button: one tap goes back to it */
		const Lesson *from = lesson_in(&a->lib.courses[a->back_course].lessons[a->back_lesson], a->lang);
		char         *t    = xasprintf(S.back_to, from->title);
		char         *e    = text_ellipsize(FONT_SANS_BOLD, dp(ui, FS_LABEL), t, W - 2 * m - dp(ui, 60));
		ui_button(ui, ID_BACK_TO_LESSON, rect_make(m, top, W - 2 * m, dp(ui, 110)), e, BTN_PRIMARY);
		free(t);
		free(e);
		top += dp(ui, 140);
	}

	/* paginate: compute page starts */
	int starts[256], npages = 0, y = top;
	starts[npages++] = 0;
	for (int i = 0; i < n; i++) {
		int h = rows[i].unit >= 0 ? unit_h : lesson_h;
		/* don't leave a unit heading alone at the bottom of a page */
		int need = h + (rows[i].unit >= 0 ? lesson_h : 0);
		if (y + need > bottom && i > starts[npages - 1] && npages < 256) {
			starts[npages++] = i;
			y                = top;
		}
		y += h;
	}
	if (a->list_page < 0) { /* page containing a lesson */
		int want     = -1 - a->list_page;
		a->list_page = 0;
		for (int p = 0; p < npages; p++)
			for (int i = starts[p]; i < (p + 1 < npages ? starts[p + 1] : n); i++)
				if (rows[i].lesson == want) a->list_page = p;
	}
	a->list_page = MB_CLAMP(a->list_page, 0, npages - 1);
	int next     = back ? a->see_lesson : path_next_lesson(a->prog, co);

	y       = top;
	int end = a->list_page + 1 < npages ? starts[a->list_page + 1] : n;
	for (int i = starts[a->list_page]; i < end; i++) {
		if (rows[i].unit >= 0) {
			char *t = text_ellipsize(FONT_SANS_BOLD, dp(ui, FS_SMALL), unit_title_in(&co->units[rows[i].unit], a->lang), W - 2 * m);
			draw_text(c, FONT_SANS_BOLD, dp(ui, FS_SMALL), (float) m, y + dp(ui, 70), t, GRAY_DARK);
			free(t);
			y += unit_h;
			continue;
		}
		int     li = rows[i].lesson;
		const Lesson *L = lesson_in(&co->lessons[li], a->lang);
		Rect    r  = rect_make(m, y, W - 2 * m, lesson_h - dp(ui, 16));
		bool    pressed = ui->pressed == ID_LESSON_BASE + li;
		bool    is_next = li == next;
		canvas_round_rect(c, r, dp(ui, 18), pressed ? GRAY_LIGHT : GRAY_WHITE, dp(ui, is_next ? 5 : 2), is_next ? GRAY_BLACK : GRAY_LIGHT);
		/* number badge */
		char num[16];
		snprintf(num, sizeof num, "%d", li + 1);
		Rect badge = rect_make(r.x + dp(ui, 24), r.y + (r.h - dp(ui, 80)) / 2, dp(ui, 80), dp(ui, 80));
		canvas_round_rect(c, badge, dp(ui, 40), is_next ? GRAY_BLACK : GRAY_FAINT, 0, 0);
		draw_text_centered(c, FONT_SANS_BOLD, dp(ui, FS_LABEL), badge, num, is_next ? GRAY_WHITE : GRAY_BLACK);
		int   tx = badge.x + badge.w + dp(ui, 30);
		int   stars_w = dp(ui, 170);
		char *t  = text_ellipsize(FONT_SERIF_BOLD, dp(ui, FS_LABEL + 4), L->title, r.x + r.w - tx - stars_w - dp(ui, 20));
		draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_LABEL + 4), (float) tx, r.y + dp(ui, 62), t, GRAY_BLACK);
		free(t);
		char info[128];
		snprintf(info, sizeof info, S.minutes, L->minutes > 0 ? L->minutes : 5);
		if (L->summary) {
			char *s = xasprintf("%s · %s", info, L->summary);
			char *e = text_ellipsize(FONT_SANS, dp(ui, FS_SMALL - 2), s, r.x + r.w - tx - stars_w - dp(ui, 20));
			draw_text(c, FONT_SANS, dp(ui, FS_SMALL - 2), (float) tx, r.y + dp(ui, 112), e, GRAY_DARK);
			free(s);
			free(e);
		} else {
			draw_text(c, FONT_SANS, dp(ui, FS_SMALL - 2), (float) tx, r.y + dp(ui, 112), info, GRAY_DARK);
		}
		char           *k  = progress_key(co->id, L->id, NULL);
		LessonProgress *lp = progress_lesson(a->prog, k, false);
		free(k);
		ui_stars(c, r.x + r.w - stars_w, r.y + (r.h - dp(ui, 40)) / 2, dp(ui, 40), lp ? lp->stars : 0, 3);
		ui_hit(ui, ID_LESSON_BASE + li, r);
		y += lesson_h;
	}
	free(rows);

	/* pager */
	if (npages > 1) {
		int  by = H - dp(ui, 130);
		char buf[32];
		snprintf(buf, sizeof buf, S.page, a->list_page + 1, npages);
		ui_icon_button(ui, ID_LIST_PREV, rect_make(m, by, dp(ui, 120), dp(ui, 120)), ICON_PREV, false, a->list_page > 0);
		ui_icon_button(ui, ID_LIST_NEXT, rect_make(W - m - dp(ui, 120), by, dp(ui, 120), dp(ui, 120)), ICON_NEXT, false, a->list_page + 1 < npages);
		draw_text_centered(c, FONT_SANS, dp(ui, FS_LABEL), rect_make(0, by, W, dp(ui, 120)), buf, GRAY_DARK);
	}
}

void course_tap(App *a, int id)
{
	Course *co = &a->lib.courses[a->course];
	if (id == ID_BACK_TO_LESSON && a->has_back) {
		a->has_back = false;
		lesson_start(a, &a->lib.courses[a->back_course], a->back_lesson); /* resumes at the card left */
	} else if (id == ID_BACK) {
		a->has_back = false;
		app_go(a, SCR_HOME);
	} else if (id == ID_LIST_PREV) {
		if (a->list_page > 0) {
			a->list_page--;
			app_navigated(a);
		}
	} else if (id == ID_LIST_NEXT) {
		a->list_page++; /* clamped at render */
		app_navigated(a);
	} else if (id >= ID_LESSON_BASE && id < ID_LESSON_BASE + co->nlessons) {
		lesson_start(a, co, id - ID_LESSON_BASE);
	}
}

/* ---- summary ------------------------------------------------------------------------- */

static int course_index(App *a, const Course *c)
{
	for (int i = 0; i < a->lib.ncourses; i++)
		if (&a->lib.courses[i] == c) return i;
	return -1;
}

/* After the last lesson of a course: the course that carries on, or -1. */
static int summary_next_course(App *a)
{
	Run *r = &a->run;
	if (r->review || !r->course || r->lesson_index + 1 < r->course->nlessons) return -1;
	return path_next_course(&a->lib, course_index(a, r->course));
}

void summary_render(App *a)
{
	UI     *ui = &a->ui;
	Canvas *c  = a->canvas;
	Run    *r  = &a->run;
	int     W = c->w, H = c->h, m = dp(ui, 60);
	int     y = H / 4;
	draw_text_centered(c, FONT_SERIF_BOLD, dp(ui, 64), rect_make(0, y, W, dp(ui, 80)), r->review ? S.review_done : S.lesson_done, GRAY_BLACK);
	y += dp(ui, 150);
	if (!r->review && r->course->kind == COURSE_CHECK) { /* on screen too: they can be read out or photographed */
		draw_text_centered(c, FONT_SANS_BOLD, dp(ui, FS_LABEL), rect_make(0, y, W, dp(ui, 60)), S.your_answers, GRAY_DARK);
		draw_text_centered(c, FONT_SANS_BOLD, dp(ui, FS_BODY), rect_make(0, y + dp(ui, 80), W, dp(ui, 60)), r->answers, GRAY_BLACK);
		y += dp(ui, 220);
	} else if (!r->review) {
		int sz = dp(ui, 110);
		int sw = 3 * sz + 2 * (sz / 5);
		ui_stars(c, (W - sw) / 2, y, sz, r->stars, 3);
		y += sz + dp(ui, 80);
	}
	char buf[128];
	if (r->exercises > 0) {
		snprintf(buf, sizeof buf, S.score, r->first_try_correct, r->exercises);
		draw_text_centered(c, FONT_SANS, dp(ui, FS_BODY), rect_make(0, y, W, dp(ui, 60)), buf, GRAY_BLACK);
		y += dp(ui, 80);
		RichStyle st = { .px = dp(ui, FS_LABEL), .font = FONT_SANS, .width = W - 4 * m, .center = true };
		RichText *rt = rich_layout(S.scheduled, st, NULL);
		rich_draw(c, rt, 2 * m, y, GRAY_DARK);
		y += rich_height(rt) + dp(ui, 40);
		rich_free(rt);
	}
	if (a->prog->streak > 0 && !(r->course && r->course->kind == COURSE_CHECK)) {
		snprintf(buf, sizeof buf, S.streak, a->prog->streak);
		draw_text_centered(c, FONT_SANS_BOLD, dp(ui, FS_LABEL), rect_make(0, y, W, dp(ui, 60)), buf, GRAY_BLACK);
	}
	int bw = W - 2 * m, bh = dp(ui, 120);
	int by = H - dp(ui, 340);
	bool has_next = !r->review && r->course && r->lesson_index + 1 < r->course->nlessons;
	int  after    = summary_next_course(a);
	if (after >= 0) {
		char *t = text_ellipsize(FONT_SANS, dp(ui, FS_LABEL), course_title_in(&a->lib.courses[after], a->lang), bw);
		draw_text_centered(c, FONT_SANS, dp(ui, FS_LABEL), rect_make(m, by - dp(ui, 80), bw, dp(ui, 60)), t, GRAY_DARK);
		free(t);
		ui_button(ui, ID_NEXT_COURSE, rect_make(m, by, bw, bh), S.next_course, BTN_PRIMARY);
		ui_button(ui, ID_CONTINUE, rect_make(m, by + bh + dp(ui, 30), bw, bh), S.back_to_course, BTN_SECONDARY);
	} else if (has_next) {
		ui_button(ui, ID_NEXT_LESSON, rect_make(m, by, bw, bh), S.next_lesson, BTN_PRIMARY);
		ui_button(ui, ID_CONTINUE, rect_make(m, by + bh + dp(ui, 30), bw, bh), S.back_to_course, BTN_SECONDARY);
	} else {
		ui_button(ui, ID_CONTINUE, rect_make(m, by + bh + dp(ui, 30), bw, bh), r->review ? S.back_home : S.back_to_course, BTN_PRIMARY);
	}
}

void summary_tap(App *a, int id)
{
	Run *r = &a->run;
	if (id == ID_NEXT_LESSON && r->course) {
		lesson_start(a, r->course, r->lesson_index + 1);
	} else if (id == ID_NEXT_COURSE && summary_next_course(a) >= 0) {
		Course *next = &a->lib.courses[summary_next_course(a)];
		int     li   = path_next_lesson(a->prog, next);
		lesson_start(a, next, li < 0 ? 0 : li);
	} else if (id == ID_CONTINUE) {
		if (r->review || !r->course) app_go(a, SCR_HOME);
		else {
			a->course = course_index(a, r->course);
			int next = path_next_lesson(a->prog, r->course);
			app_go(a, SCR_COURSE);
			a->list_page = -1 - (next < 0 ? r->lesson_index : next);
		}
	}
}
