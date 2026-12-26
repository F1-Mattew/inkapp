/*
 * test_main.c - unit tests for the parts that do not need a screen.
 * Run with `make test`. Each CHECK prints the failing line and counts it.
 */
#include "../apps/math/src/content/content.h"
#include "../apps/math/src/expr/expr.h"
#include "../core/src/gfx/math.h"
#include "../core/src/gfx/richtext.h"
#include "../core/src/ink/ink.h"
#include "../core/src/ink/shape.h"
#include "../core/src/recog/recog.h"
#include "../core/src/recog/seq.h"
#include "../core/src/gfx/palette.h"
#include "../core/src/platform/platform.h"
#include "../apps/math/src/lab/lab.h"
#include "../apps/math/src/lab/net.h"
#include "../apps/math/src/learn/mastery.h"
#include "../apps/math/src/learn/path.h"
#include "../apps/math/src/learn/progress.h"

#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks, g_failures;
#define CHECK(cond)                                                                                                    \
	do {                                                                                                           \
		g_checks++;                                                                                            \
		if (!(cond)) {                                                                                         \
			g_failures++;                                                                                  \
			fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);                       \
		}                                                                                                      \
	} while (0)

static bool near(double a, double b) { return fabs(a - b) < 1e-9; }

static void test_expr(void)
{
	double v;
	CHECK(expr_eval_const("7/2", &v, NULL) && near(v, 3.5));
	CHECK(expr_eval_const("3,5", &v, NULL) && near(v, 3.5));
	CHECK(expr_eval_const("-0.4", &v, NULL) && near(v, -0.4));
	CHECK(expr_eval_const("2(3+1)", &v, NULL) && near(v, 8));
	CHECK(expr_eval_const("2^3^2", &v, NULL) && near(v, 512)); /* right associative */
	CHECK(expr_eval_const("-3^2", &v, NULL) && near(v, -9));
	CHECK(expr_eval_const("sqrt(16) + abs(-2)", &v, NULL) && near(v, 6));
	CHECK(expr_eval_const("1.3e1", &v, NULL) && near(v, 13));
	CHECK(expr_eval_const("\xE2\x88\x92" "5", &v, NULL) && near(v, -5)); /* unicode minus */
	CHECK(!expr_eval_const("1/0", &v, NULL));
	CHECK(!expr_eval_const("2+", &v, NULL));
	CHECK(!expr_eval_const("x+1", &v, NULL)); /* constants only */
	Expr *e = expr_parse("(x-3)^2 + 1", NULL);
	CHECK(e && near(expr_eval(e, 3), 1) && near(expr_eval(e, 5), 5));
	expr_free(e);
	e = expr_parse("2x", NULL);
	CHECK(e && near(expr_eval(e, 4), 8));
	expr_free(e);
}

static void test_math_parse(void)
{
	const char *ok[] = {
		"\\hat{b}_1 = \\frac{\\sum (x_i - \\bar{x})(y_i - \\bar{y})}{\\sum (x_i - \\bar{x})^2}",
		"f'(a) = -4(7-2a)", "\\Var(aX + bY) = a^2 \\Var(X)", "\\left( \\frac{1}{n} \\right)^2",
		"\\sqrt{x}", "x^{2}_{i}", "\\text{if } x \\ne 0", "\\boxed{a = 3.5}", "\\sum_{i=1}^{n} x_i",
		"x'^2", "", "\\mat{a & b \\\\ -2 & \\frac{1}{2}}\\mat{x \\\\ y}", "\\mat{1 & 2}",
	};
	for (size_t i = 0; i < sizeof ok / sizeof *ok; i++) {
		char     *err = NULL;
		MathNode *n   = math_parse(ok[i], &err);
		if (!n) fprintf(stderr, "  formula \"%s\": %s\n", ok[i], err);
		CHECK(n != NULL);
		math_free(n);
		free(err);
	}
	const char *bad[] = { "\\frac{1}{", "\\unknowncommand", "x}", "\\left( x", "\\mat{1 & 2 \\\\ 3}", "\\mat{1 & 2" };
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		char     *err = NULL;
		MathNode *n   = math_parse(bad[i], &err);
		CHECK(n == NULL && err != NULL);
		free(err);
	}
	char *err = NULL;
	CHECK(rich_validate("Text with $x^2$ and **bold**.", &err));
	CHECK(!rich_validate("Unclosed $x^2", &err));
	free(err);
	/* French punctuation never starts a line: "mot :" moves down as a whole */
	int       two = (int) text_width(FONT_SERIF, 40, "mot mot") + 2;
	RichStyle st  = { .px = 40, .font = FONT_SERIF, .width = two };
	RichText *rt  = rich_layout("mot mot :", st, NULL);
	CHECK(rt && rich_width(rt) < two - 2 && rich_height(rt) > 60);
	rich_free(rt);
}

static const char *LESSON = "id: demo\n"
                            "title: Demo\n"
                            "minutes: 3\n"
                            "\n"
                            "== read\n"
                            "title: Hello\n"
                            "First paragraph\n"
                            "continues here.\n"
                            "\n"
                            "Second paragraph with $x^2$.\n"
                            "- a bullet\n"
                            "figure:\n"
                            "  axes 0 5 0 10\n"
                            "  curve x^2\n"
                            "  points 1 1, 2 4\n"
                            "\n"
                            "== choice pick\n"
                            "q: Pick one\n"
                            "- [ ] no\n"
                            "- [x] yes\n"
                            "  (really)\n"
                            "hint: think\n"
                            "why: because\n"
                            "\n"
                            "== number\n"
                            "q: How much?\n"
                            "answer: 7/2\n"
                            "solution:\n"
                            "- step one\n"
                            "- step two\n"
                            "\n"
                            "== steps\n"
                            "- s1\n"
                            "- s2\n"
                            "\n"
                            "== write\n"
                            "q: Prove it.\n"
                            "solution:\n"
                            "- done\n";

static void test_see(void)
{
	const char *src = "id: s\ntitle: T\nsee: c/full\n\n== number\nq: a?\nanswer: 1\n\n== number\nsee: c/other\nq: b?\nanswer: 2\n";
	Lesson        L;
	ContentErrors errs = { 0 };
	CHECK(lesson_parse(&L, src, "see.lesson", &errs) && errs.n == 0);
	CHECK(L.see && !strcmp(L.see, "c/full"));
	CHECK(!strcmp(item_see(&L, &L.items[0]), "c/full"));  /* the lesson's */
	CHECK(!strcmp(item_see(&L, &L.items[1]), "c/other")); /* the item's own */
	CHECK(L.items[1].text && !strcmp(L.items[1].text, "b?"));
	lesson_free(&L);
	content_errors_free(&errs);
}

static void test_lab_cards(void)
{
	const char *src = "id: s\ntitle: T\n\n== play\nq: Move it.\nlab: match-curve\n\n== lab\nq: Match it.\nlab: match-curve\nlevel: 2\nhint: h\n";
	Lesson        L;
	ContentErrors errs = { 0 };
	CHECK(lesson_parse(&L, src, "lab.lesson", &errs) && errs.n == 0 && L.nitems == 2);
	CHECK(L.items[0].kind == ITEM_PLAY && !item_is_exercise(&L.items[0]) && L.items[0].level == 1);
	CHECK(L.items[1].kind == ITEM_LAB && item_is_exercise(&L.items[1]) && L.items[1].level == 2);
	CHECK(L.items[1].lab == lab_find("match-curve"));
	lesson_free(&L);
	/* unknown lab, no such level, no lab, a lab on another kind of card */
	const char *bad = "id: s\ntitle: T\n\n== lab\nq: a\nlab: nothing\n\n== lab\nq: a\nlab: steepest\nlevel: 3\n\n== play\nq: a\n\n== read\na\nlab: steepest\n";
	CHECK(!lesson_parse(&L, bad, "lab.lesson", &errs) && errs.n == 5);
	lesson_free(&L);
	content_errors_free(&errs);
}

/* A card without a right answer: "ask". */
static void test_ask(void)
{
	static const struct { const char *answers; int errors; } CASES[] = {
		{ "- [ ] Yes\n- [ ] No\n", 0 }, { "- [ ] A\n- [ ] B\n- [ ] C\n", 0 }, { "- [ ] Yes\n", 1 },
		{ "- [ ] A\n- [ ] B\n- [ ] C\n- [ ] D\n", 1 }, { "- [x] Yes\n- [ ] No\n", 1 },
	};
	for (size_t i = 0; i < sizeof CASES / sizeof *CASES; i++) {
		Lesson        L;
		ContentErrors errs = { 0 };
		char         *text = xasprintf("id: a\ntitle: T\n\n== ask see\nq: Do you see it?\nlab: dot\n%s", CASES[i].answers);
		lesson_parse(&L, text, "ask.lesson", &errs);
		CHECK(errs.n == CASES[i].errors);
		CHECK(L.nitems == 1 && L.items[0].kind == ITEM_ASK && L.items[0].lab && !item_is_exercise(&L.items[0]));
		lesson_free(&L);
		content_errors_free(&errs);
		free(text);
	}
}

static void test_box_figures(void)
{
	const char *src = "id: s\ntitle: T\n\n== read\na\nfigure:\n  boxes 3 2 | 3 2\n  top $a$ | $b$\n  left $a$ | $b$\n  cells $a^2$ | *$ab$ | *$ab$ | $b^2$\n\n"
	                  "== read\na\nfigure:\n  numberline -7 7\n  hop 0 6 $+6$\n  hop 6 -3\n";
	Lesson        L;
	ContentErrors errs = { 0 };
	CHECK(lesson_parse(&L, src, "boxes.lesson", &errs) && errs.n == 0 && L.nitems == 2);
	CHECK(L.items[0].figure && L.items[0].figure->type == FIGURE_BOXES);
	CHECK(L.items[1].figure && L.items[1].figure->type == FIGURE_NUMBERS);
	lesson_free(&L);
	/* three texts for four boxes, a box of no width, an arrow without its line */
	const char *bad = "id: s\ntitle: T\n\n== read\na\nfigure:\n  boxes 3 2 | 3 2\n  cells a | b | c\n\n"
	                  "== read\na\nfigure:\n  boxes 0 2 | 1\n  cells a | b\n\n== read\na\nfigure:\n  axes 0 1 0 1\n  hop 0 1\n";
	CHECK(!lesson_parse(&L, bad, "boxes.lesson", &errs) && errs.n == 3);
	lesson_free(&L);
	content_errors_free(&errs);
}

static void test_lesson_parse(void)
{
	Lesson        L;
	ContentErrors errs = { 0 };
	bool          ok   = lesson_parse(&L, LESSON, "demo.lesson", &errs);
	for (int i = 0; i < errs.n; i++) fprintf(stderr, "  %s\n", errs.msgs[i]);
	CHECK(ok && errs.n == 0);
	CHECK(L.nitems == 5);
	CHECK(!strcmp(L.id, "demo") && L.minutes == 3);
	Item *r = &L.items[0];
	CHECK(r->kind == ITEM_READ && !strcmp(r->title, "Hello"));
	CHECK(r->text && strstr(r->text, "First paragraph continues here.\nSecond paragraph"));
	CHECK(r->text && strstr(r->text, "\n- a bullet"));
	CHECK(r->figure && r->figure->ncmds == 2 && r->figure->xmax == 5);
	Item *c = &L.items[1];
	CHECK(c->kind == ITEM_CHOICE && !strcmp(c->id, "pick") && c->nchoices == 2 && c->choices[1].correct);
	CHECK(!strcmp(c->choices[1].text, "yes (really)"));
	CHECK(c->nhints == 1 && c->why);
	Item *n = &L.items[2];
	CHECK(n->kind == ITEM_NUMBER && near(n->answer_value, 3.5) && n->nsteps == 2);
	CHECK(item_check_number(n, "3.5") && item_check_number(n, "3,5") && item_check_number(n, "7/2"));
	CHECK(!item_check_number(n, "3.6") && !item_check_number(n, "abc"));
	CHECK(L.items[3].kind == ITEM_STEPS && L.items[3].nsteps == 2);
	CHECK(L.items[4].kind == ITEM_WRITE && L.items[4].nsteps == 1);
	lesson_free(&L);
	content_errors_free(&errs);

	/* errors carry the line number */
	ok = lesson_parse(&L, "id: x\ntitle: X\n== choice\nq: ?\n- [ ] a\n- [ ] b\n", "bad.lesson", &errs);
	CHECK(!ok && errs.n == 1 && strstr(errs.msgs[0], "bad.lesson:3:"));
	lesson_free(&L);
	content_errors_free(&errs);
	ok = lesson_parse(&L, "id: x\ntitle: X\n== quiz\n", "bad.lesson", &errs);
	CHECK(!ok && errs.n >= 1);
	lesson_free(&L);
	content_errors_free(&errs);
	ok = lesson_parse(&L, "id: x\ntitle: X\n== read\nBroken $\\frac{1}$\n", "bad.lesson", &errs);
	CHECK(!ok && errs.n == 1);
	lesson_free(&L);
	content_errors_free(&errs);
}

static void test_progress(void)
{
	char path[] = "/tmp/mathlab-test-progress-XXXXXX";
	int  fd     = mkstemp(path);
	close(fd);
	Progress *p = progress_load(path);
	progress_record(p, "c/l/1", true, false, 100); /* right first time: box 2, due in 3 days */
	progress_record(p, "c/l/2", false, false, 100); /* wrong: box 1, due tomorrow */
	ItemProgress *a = progress_item(p, "c/l/1", false), *b = progress_item(p, "c/l/2", false);
	CHECK(a && a->box == 2 && a->due == 103);
	CHECK(b && b->box == 1 && b->due == 101);
	int *idx;
	CHECK(progress_due(p, 100, 10, &idx) == 0);
	free(idx);
	CHECK(progress_due(p, 101, 10, &idx) == 1 && !strcmp(p->items[idx[0]].key, "c/l/2"));
	free(idx);
	progress_record(p, "c/l/2", true, true, 101); /* review success: box 2 */
	CHECK(b->box == 2 && b->due == 104);
	CHECK(progress_finish_lesson(p, "c/l", 9, 10, 101) == 3);
	CHECK(progress_finish_lesson(p, "c/l", 1, 10, 102) == 1);
	CHECK(progress_lesson(p, "c/l", false)->stars == 3); /* best result kept */
	CHECK(p->streak == 3 && p->last_day == 102);
	CHECK(progress_save(p));
	progress_free(p);

	p = progress_load(path);
	CHECK(p->nitems == 2 && p->nlessons == 1 && p->streak == 3);
	CHECK(progress_item(p, "c/l/2", false)->due == 104);
	progress_free(p);
	unlink(path);
	CHECK(progress_stars_for(0, 0) == 3 && progress_stars_for(6, 10) == 2 && progress_stars_for(5, 10) == 1);
}

/* What comes next: after a lesson, after a course, and under "Continue". */
static void test_path(void)
{
	Lesson    a[3]  = { { .id = "a1" }, { .id = "a2" }, { .id = "a3" } }, s[1] = { { .id = "s1" } }, z[1] = { { .id = "z1" } };
	Course    co[3] = { { .id = "a", .lessons = a, .nlessons = 3, .kind = COURSE_FULL },
		            { .id = "s", .lessons = s, .nlessons = 1, .kind = COURSE_SHORT },
		            { .id = "z", .lessons = z, .nlessons = 1, .kind = COURSE_FULL } };
	Library   lib   = { co, 3 };
	Progress *p     = progress_load("/tmp/mb-no-such-progress.txt");
	int       ci = -1, li = -1;
	CHECK(path_resume(p, &lib, &ci, &li) && ci == 1 && li == 0); /* nothing opened yet: a short course */
	CHECK(path_next_course(&lib, 0) == 2 && path_next_course(&lib, 1) == -1 && path_next_course(&lib, 2) == -1);

	p->resume = xstrdup("a/a2"); /* the first lesson was skipped: no way back to it */
	CHECK(path_resume(p, &lib, &ci, &li) && ci == 0 && li == 1);
	progress_finish_lesson(p, "a/a2", 1, 1, 100);
	CHECK(path_next_lesson(p, &co[0]) == 2);
	progress_finish_lesson(p, "a/a3", 1, 1, 100);
	CHECK(path_next_lesson(p, &co[0]) == 0); /* only now */
	progress_finish_lesson(p, "a/a1", 1, 1, 100);
	CHECK(path_next_lesson(p, &co[0]) == -1);
	CHECK(path_resume(p, &lib, &ci, &li) && ci == 2 && li == 0); /* the full course that carries on, not the short one */
	progress_finish_lesson(p, "z/z1", 1, 1, 100);
	CHECK(path_resume(p, &lib, &ci, &li) && ci == 1);
	progress_finish_lesson(p, "s/s1", 1, 1, 100);
	CHECK(!path_resume(p, &lib, &ci, &li));

	free(p->resume);
	p->resume = xstrdup("gone/lesson"); /* the content changed */
	CHECK(!path_resume(p, &lib, &ci, &li));
	progress_free(p);
}

static void test_ink(void)
{
	InkDoc *d = ink_new();
	ink_stroke_begin(d, 4);
	for (int i = 0; i < 10; i++) ink_stroke_add(d, 100 + i * 10, 100, 128);
	ink_stroke_end(d);
	ink_stroke_begin(d, 4);
	ink_stroke_add(d, 100, 300, 128);
	ink_stroke_add(d, 200, 300, 128);
	ink_stroke_end(d);
	CHECK(!ink_is_empty(d) && ink_can_undo(d));

	/* the eraser removes only the stroke it touches; one gesture = one undo step */
	Rect r = ink_erase_segment(d, 150, 90, 150, 110, 10);
	ink_erase_end(d);
	CHECK(!rect_empty(r) && ink_page(d)->strokes[0].hidden && !ink_page(d)->strokes[1].hidden);
	ink_undo(d);
	CHECK(!ink_page(d)->strokes[0].hidden);
	ink_redo(d);
	CHECK(ink_page(d)->strokes[0].hidden);

	ink_clear_page(d);
	CHECK(ink_is_empty(d));
	ink_undo(d);
	CHECK(!ink_is_empty(d));

	CHECK(ink_add_page(d) && d->npages == 2 && d->cur == 1);
	ink_stroke_begin(d, 6);
	ink_stroke_add(d, 10, 10, 255);
	ink_stroke_end(d);

	char path[] = "/tmp/mathlab-test-ink-XXXXXX";
	int  fd     = mkstemp(path);
	close(fd);
	CHECK(ink_save(d, path));
	InkDoc *e = ink_load(path);
	CHECK(e && e->npages == 2 && e->pages[0].n == 1 && e->pages[1].n == 1); /* hidden stroke dropped */
	CHECK(e && e->pages[1].strokes[0].pts[0].p == 255 && e->pages[1].strokes[0].width == 6);
	ink_free(e);
	/* corrupted files are rejected, not crashed on */
	FILE *f = fopen(path, "wb");
	fputs("MBINK1\n\x05", f);
	fclose(f);
	CHECK(ink_load(path) == NULL);
	unlink(path);
	ink_free(d);
}

/* Hand-drawn-looking strokes: a shape traced with a small wobble. */
static int wobble(int i) { return (i * 7919 % 11) - 5; }

static ShapeKind recognize(InkPoint *p, int n, int *nout)
{
	InkPoint *o = NULL;
	ShapeKind k = shape_recognize(p, n, &o, nout);
	free(o);
	return k;
}

static void test_shapes(void)
{
	InkPoint p[400];
	int      n, nout;

	/* a slightly wavy, slightly tilted line snaps to horizontal */
	n = 0;
	for (int i = 0; i <= 50; i++) p[n++] = (InkPoint) { (int16_t) (100 + i * 10), (int16_t) (300 + i / 10 + wobble(i) / 2), 150 };
	InkPoint *o = NULL;
	CHECK(shape_recognize(p, n, &o, &nout) == SHAPE_LINE && nout == 2 && o && o[0].y == o[1].y);
	free(o);

	/* an "L" (the axes of a graph) */
	n = 0;
	for (int i = 0; i <= 40; i++) p[n++] = (InkPoint) { (int16_t) (200 + wobble(i) / 2), (int16_t) (200 + i * 10), 150 };
	for (int i = 1; i <= 40; i++) p[n++] = (InkPoint) { (int16_t) (200 + i * 10), (int16_t) (600 + wobble(i) / 2), 150 };
	CHECK(recognize(p, n, &nout) == SHAPE_POLYLINE && nout == 3);

	/* a rectangle started in the middle of its top side */
	n = 0;
	for (int i = 0; i <= 20; i++) p[n++] = (InkPoint) { (int16_t) (400 + i * 10), (int16_t) (200 + wobble(i) / 2), 150 };
	for (int i = 1; i <= 30; i++) p[n++] = (InkPoint) { (int16_t) (600 + wobble(i) / 2), (int16_t) (200 + i * 10), 150 };
	for (int i = 1; i <= 40; i++) p[n++] = (InkPoint) { (int16_t) (600 - i * 10), (int16_t) (500 + wobble(i) / 2), 150 };
	for (int i = 1; i <= 30; i++) p[n++] = (InkPoint) { (int16_t) (200 + wobble(i) / 2), (int16_t) (500 - i * 10), 150 };
	for (int i = 1; i <= 19; i++) p[n++] = (InkPoint) { (int16_t) (200 + i * 10), (int16_t) (200 + wobble(i) / 2), 150 };
	CHECK(recognize(p, n, &nout) == SHAPE_RECT && nout == 5);

	/* a triangle */
	n = 0;
	int tri[4][2] = { { 300, 600 }, { 500, 250 }, { 700, 600 }, { 300, 600 } };
	for (int sde = 0; sde < 3; sde++)
		for (int i = 0; i < 30; i++) {
			float t = i / 30.0f;
			p[n++]  = (InkPoint) { (int16_t) (tri[sde][0] + t * (tri[sde + 1][0] - tri[sde][0]) + wobble(i) / 2),
			                       (int16_t) (tri[sde][1] + t * (tri[sde + 1][1] - tri[sde][1])), 150 };
		}
	p[n++] = (InkPoint) { 302, 598, 150 };
	CHECK(recognize(p, n, &nout) == SHAPE_TRIANGLE && nout == 4);

	/* a circle, and an ellipse */
	n = 0;
	for (int i = 0; i <= 80; i++) {
		float a = i * 2 * 3.14159f / 80;
		p[n++]  = (InkPoint) { (int16_t) (600 + (200 + wobble(i)) * cosf(a)), (int16_t) (800 + (200 + wobble(i)) * sinf(a)), 150 };
	}
	CHECK(recognize(p, n, &nout) == SHAPE_CIRCLE);
	n = 0;
	for (int i = 0; i <= 80; i++) {
		float a = i * 2 * 3.14159f / 80;
		p[n++]  = (InkPoint) { (int16_t) (600 + (300 + wobble(i)) * cosf(a)), (int16_t) (800 + (150 + wobble(i)) * sinf(a)), 150 };
	}
	CHECK(recognize(p, n, &nout) == SHAPE_ELLIPSE);

	/* handwriting (a scribble) is left alone */
	n = 0;
	for (int i = 0; i < 120; i++) p[n++] = (InkPoint) { (int16_t) (300 + i * 3), (int16_t) (300 + 40 * sinf(i * 0.9f) + (i % 7) * 6), 150 };
	CHECK(recognize(p, n, &nout) == SHAPE_NONE);
	/* tiny strokes too */
	p[0] = (InkPoint) { 10, 10, 1 }, p[1] = (InkPoint) { 12, 11, 1 }, p[2] = (InkPoint) { 14, 13, 1 }, p[3] = (InkPoint) { 15, 15, 1 };
	CHECK(recognize(p, 4, &nout) == SHAPE_NONE);

	/* a recognised stroke replaces the points of the stroke in progress */
	InkDoc *d = ink_new();
	ink_stroke_begin(d, 4);
	for (int i = 0; i < 10; i++) ink_stroke_add(d, 100 + i * 10, 100 + (i % 2), 128);
	InkPoint line[2] = { { 100, 100, 128 }, { 190, 100, 128 } };
	Rect     dirty   = ink_stroke_replace(d, line, 2);
	ink_stroke_end(d);
	CHECK(ink_page(d)->strokes[0].n == 2 && !rect_empty(dirty));
	ink_free(d);
}

/* A damaged progress file is noticed, and yesterday's is read instead. */
static void test_damaged_progress(void)
{
	char dir[] = "/tmp/mb-dmg-XXXXXX";
	CHECK(mkdtemp(dir));
	char     *path = path_join(dir, "progress.txt"), *bak = path_join(dir, "progress.txt.bak");
	Progress *p    = progress_load(path);
	progress_finish_lesson(p, "c/one", 10, 10, 100);
	CHECK(progress_save(p) && !file_exists(bak));
	progress_free(p);

	struct timespec old[2] = { { .tv_sec = 1000000 }, { .tv_sec = 1000000 } };
	CHECK(utimensat(AT_FDCWD, path, old, 0) == 0); /* the next day */
	p = progress_load(path);
	progress_finish_lesson(p, "c/two", 10, 10, 101);
	CHECK(progress_save(p) && file_exists(bak));
	progress_finish_lesson(p, "c/three", 10, 10, 101);
	CHECK(progress_save(p));
	progress_free(p);
	p = progress_load(path);
	CHECK(p->nlessons == 3);
	progress_free(p);

	size_t len;
	char  *good = file_read_all(path, &len), *hurt = xmalloc(len + 1);
	int    fooled = 0;
	for (size_t i = 0; i < len; i++) { /* one byte changed, anywhere */
		memcpy(hurt, good, len);
		hurt[i] ^= 1;
		file_write_atomic(path, hurt, len);
		p = progress_load(path);
		fooled += p->nlessons != 1 || strcmp(p->lessons[0].key, "c/one");
		progress_free(p);
	}
	CHECK(fooled <= 1); /* only the last line break, which says nothing */
	file_write_atomic(path, good, len / 2);
	p = progress_load(path);
	CHECK(p->nlessons == 1);
	CHECK(progress_save(p)); /* the damaged file does not replace the backup */
	progress_free(p);
	p = progress_load(bak);
	CHECK(p->nlessons == 1 && !strcmp(p->lessons[0].key, "c/one"));
	progress_free(p);
	unlink(path);
	unlink(bak);
	rmdir(dir);
	free(good);
	free(hurt);
	free(path);
	free(bak);
}

static void test_highlighter(void)
{
	InkDoc *d = ink_new();
	ink_stroke_begin_pen(d, 26, INK_HIGHLIGHTER, 0);
	ink_stroke_add(d, 10, 50, 10);
	ink_stroke_add(d, 90, 50, 250);
	ink_stroke_end(d);
	ink_stroke_begin(d, 6);
	ink_stroke_add(d, 50, 10, 200);
	ink_stroke_add(d, 50, 90, 200);
	ink_stroke_end(d);
	const Stroke *h = &ink_page(d)->strokes[0];
	CHECK(ink_point_width(h, &h->pts[0]) == ink_point_width(h, &h->pts[1])); /* no pressure effect */

	/* rendering: the pen stays black where the highlighter crosses it */
	Canvas *c = canvas_new(100, 100);
	canvas_clear(c, GRAY_WHITE);
	ink_render(ink_page(d), c, rect_make(0, 0, 100, 100));
	CHECK(c->px[50 * 100 + 50] == GRAY_BLACK);
	CHECK(c->px[50 * 100 + 20] == hl_color_gray(0));
	CHECK(c->px[10 * 100 + 20] == GRAY_WHITE);
	canvas_free(c);

	/* saved and loaded with pen and colour; old MBINK1 files still load */
	char path[] = "/tmp/mathlab-test-hl-XXXXXX";
	int  fd     = mkstemp(path);
	close(fd);
	CHECK(ink_save(d, path));
	InkDoc *e = ink_load(path);
	CHECK(e && e->pages[0].n == 2 && e->pages[0].strokes[0].pen == INK_HIGHLIGHTER && e->pages[0].strokes[1].pen == INK_FOUNTAIN);
	ink_free(e);
	FILE *f = fopen(path, "wb");
	fwrite("MBINK1\n\x01\x00\x01\x00\x00\x00\x05\x01\x00\x00\x00\x0a\x00\x0b\x00\x80", 1, 23, f);
	fclose(f);
	e = ink_load(path);
	CHECK(e && e->pages[0].n == 1 && e->pages[0].strokes[0].pen == INK_FOUNTAIN && e->pages[0].strokes[0].width == 5);
	ink_free(e);
	unlink(path);
	ink_free(d);
}

static void test_pens_and_colours(void)
{
	/* pen widths: ballpoint constant, fountain and brush follow pressure, calligraphy the direction */
	InkPoint light = { 0, 0, 20 }, hard = { 10, 0, 250 }, down = { 0, 10, 250 };
	Stroke   s     = { .width = 10, .pen = INK_BALLPOINT };
	CHECK(ink_seg_width(&s, &light, &light) == ink_seg_width(&s, &hard, &hard));
	s.pen = INK_FOUNTAIN;
	CHECK(ink_seg_width(&s, &light, &light) < ink_seg_width(&s, &hard, &hard));
	CHECK(ink_seg_width(&s, &light, &light) >= 3.0f); /* never below 30% */
	s.pen = INK_BRUSH;
	CHECK(ink_seg_width(&s, &light, &light) < ink_seg_width(&s, &hard, &hard));
	s.pen = INK_CALLIGRAPHY;
	InkPoint o = { 0, 0, 250 }, ne = { 10, -10, 250 }, se = { 10, 10, 250 };
	CHECK(ink_seg_width(&s, &o, &ne) < ink_seg_width(&s, &o, &se)); /* thin along the 45 degree nib */
	(void) down;

	/* colours: tinted pixels, and gray for grayscale screens */
	Canvas *c = canvas_new(60, 60);
	canvas_clear(c, GRAY_WHITE);
	InkDoc *d = ink_new();
	ink_stroke_begin_pen(d, 8, INK_BALLPOINT, 1); /* red */
	ink_stroke_add(d, 10, 30, 200);
	ink_stroke_add(d, 50, 30, 200);
	ink_stroke_end(d);
	ink_render(ink_page(d), c, rect_make(0, 0, 60, 60));
	CHECK(c->tint[30 * 60 + 30] == pen_color_tint(1) && c->px[30 * 60 + 30] == pen_color_gray(1));
	CHECK(tint_rgb(c->tint[30 * 60 + 30], 0).r == 0xC6 && c->tint[5 * 60 + 5] == 0);
	CHECK(canvas_has_tint(c, rect_make(0, 0, 60, 60)) && !canvas_has_tint(c, rect_make(0, 0, 60, 10)));
	/* a black pen over the red line removes the tint there */
	ink_stroke_begin_pen(d, 8, INK_BALLPOINT, 0);
	ink_stroke_add(d, 30, 10, 200);
	ink_stroke_add(d, 30, 50, 200);
	ink_stroke_end(d);
	ink_render(ink_page(d), c, rect_make(0, 0, 60, 60));
	CHECK(c->tint[30 * 60 + 30] == 0 && c->px[30 * 60 + 30] == GRAY_BLACK);
	canvas_fill_rect(c, rect_make(0, 0, 60, 60), GRAY_WHITE);
	CHECK(!canvas_has_tint(c, rect_make(0, 0, 60, 60)));
	canvas_free(c);
	ink_free(d);
}

static void test_precise_eraser_and_lasso(void)
{
	InkDoc *d = ink_new();
	ink_stroke_begin_pen(d, 4, INK_BALLPOINT, 7);
	for (int i = 0; i <= 40; i++) ink_stroke_add(d, 100 + i * 5, 100, 128);
	ink_stroke_end(d);

	/* the precise eraser cuts the line in two pieces that keep pen and colour */
	ink_erase_precise(d, 200, 80, 200, 120, 12);
	ink_erase_end(d);
	InkPage *pg = ink_page(d);
	int      visible = 0;
	for (int i = 0; i < pg->n; i++) visible += !pg->strokes[i].hidden;
	CHECK(pg->strokes[0].hidden && visible == 2);
	CHECK(pg->n == 3 && pg->strokes[1].color == 7 && pg->strokes[2].pts[0].x > 200);
	ink_undo(d); /* one step brings the whole line back */
	CHECK(!pg->strokes[0].hidden && pg->strokes[1].hidden && pg->strokes[2].hidden);
	ink_redo(d);
	CHECK(pg->strokes[0].hidden && !pg->strokes[1].hidden && !pg->strokes[2].hidden);

	/* lasso: select the left piece, move it, then delete it */
	InkPoint loop[4] = { { 90, 80, 0 }, { 180, 80, 0 }, { 180, 120, 0 }, { 90, 120, 0 } };
	int     *sel     = NULL;
	int      n       = ink_select(d, loop, 4, &sel);
	CHECK(n == 1 && sel && sel[0] == 1);
	Rect before = ink_selection_bbox(d, sel, n);
	ink_transform(d, sel, n, 1.0f, 0, 0, 0, 300);
	pg = ink_page(d);
	Rect after = ink_selection_bbox(d, sel, n);
	CHECK(after.y == before.y + 300 && after.x == before.x && pg->strokes[1].hidden);
	ink_transform(d, sel, n, 2.0f, after.x, after.y, 0, 0);
	CHECK(ink_selection_bbox(d, sel, n).w > after.w * 3 / 2);
	ink_undo(d);
	ink_undo(d);
	CHECK(!pg->strokes[1].hidden); /* back where it was */
	n = ink_select(d, loop, 4, &sel);
	ink_delete(d, sel, n);
	CHECK(pg->strokes[1].hidden);
	free(sel);

	/* MBINK3 keeps pens and colours */
	char path[] = "/tmp/mathlab-test-ink3-XXXXXX";
	int  fd     = mkstemp(path);
	close(fd);
	CHECK(ink_save(d, path));
	InkDoc *e = ink_load(path);
	CHECK(e && e->pages[0].n == 1 && e->pages[0].strokes[0].pen == INK_BALLPOINT && e->pages[0].strokes[0].color == 7);
	ink_free(e);
	unlink(path);
	ink_free(d);
}

/* A straight stroke from (x0,y0) to (x1,y1), as a pen would sample it. */
static RStroke line_stroke(RPoint *buf, float x0, float y0, float x1, float y1)
{
	for (int i = 0; i < 20; i++) buf[i] = (RPoint){ x0 + (x1 - x0) * i / 19, y0 + (y1 - y0) * i / 19 };
	return (RStroke){ buf, 20 };
}

static int class_of(const char *name)
{
	for (int k = 0; k < recog_class_count(); k++)
		if (!strcmp(recog_class_name(k), name)) return k;
	return -1;
}

static RSymbol sym_at(const char *name, float x0, float y0, float x1, float y1)
{
	RSymbol s = { 0 };
	s.cls     = class_of(name);
	s.prob    = 1;
	s.alt     = -1;
	s.x0 = x0, s.y0 = y0, s.x1 = x1, s.y1 = y1;
	return s;
}

static bool layout_is(const RSymbol *s, int n, const char *want)
{
	char *t  = recog_layout(s, n);
	bool  ok = !strcmp(t, want);
	if (!ok) fprintf(stderr, "layout: got %s, want %s\n", t, want);
	free(t);
	return ok;
}

static void test_recognition(void)
{
	RPoint  b[10][20];
	RStroke s[10];
	CHECK(recog_class_count() > 90 && recog_junk_class() == recog_class_count() - 1);
	/* two crossing strokes: plus; two parallel ones: equals */
	s[0]    = line_stroke(b[0], 100, 150, 180, 150);
	s[1]    = line_stroke(b[1], 140, 110, 140, 190);
	char *t = recog_expression(s, 2);
	CHECK(!strcmp(t, "+"));
	free(t);
	s[0] = line_stroke(b[0], 100, 140, 180, 140);
	s[1] = line_stroke(b[1], 100, 170, 180, 170);
	t    = recog_expression(s, 2);
	CHECK(!strcmp(t, "="));
	free(t);

	/* the layout step, on symbols placed by hand */
	RSymbol frac[] = { sym_at("1", 100, 100, 110, 160), sym_at("+", 130, 115, 170, 155), sym_at("1", 190, 100, 200, 160),
		           sym_at("-", 80, 180, 220, 184), sym_at("2", 130, 200, 170, 260) };
	CHECK(layout_is(frac, 5, "\\frac{1+1}{2}"));
	RSymbol pow[] = { sym_at("x", 100, 130, 140, 160), sym_at("2", 145, 95, 165, 125), sym_at("+", 180, 125, 210, 155),
		          sym_at("1", 225, 100, 235, 160) };
	CHECK(layout_is(pow, 4, "x^{2}+1"));
	RSymbol sub[] = { sym_at("a", 100, 130, 130, 160), sym_at("n", 135, 155, 150, 175) };
	CHECK(layout_is(sub, 2, "a_{n}"));
	RSymbol root[] = { sym_at("\\sqrt", 100, 90, 260, 170), sym_at("x", 150, 120, 180, 160), sym_at("+", 190, 125, 210, 155),
		           sym_at("1", 225, 100, 235, 160) };
	CHECK(layout_is(root, 4, "\\sqrt{x+1}"));
	RSymbol sum[] = { sym_at("\\sum", 100, 100, 160, 160), sym_at("i", 120, 170, 130, 195), sym_at("n", 120, 70, 140, 90),
		          sym_at("i", 170, 110, 180, 160) };
	CHECK(layout_is(sum, 4, "\\sum_{i}^{n}i"));
	RSymbol fn[] = { sym_at("s", 100, 130, 125, 160), sym_at("i", 130, 105, 138, 160), sym_at("n", 145, 130, 170, 160),
		         sym_at("x", 185, 130, 210, 160) };
	CHECK(layout_is(fn, 4, "\\sin x"));
	RSymbol eq[] = { sym_at("y", 100, 130, 125, 175), sym_at("-", 140, 135, 170, 138), sym_at("-", 140, 150, 170, 153),
		         sym_at("3", 185, 100, 205, 160) };
	CHECK(layout_is(eq, 4, "y=3"));
	/* context: an o between digits is a zero */
	RSymbol ctx[] = { sym_at("1", 100, 100, 110, 160), sym_at("o", 125, 130, 150, 160) };
	ctx[1].prob = 0.5f, ctx[1].alt = class_of("0"), ctx[1].alt_prob = 0.4f;
	CHECK(layout_is(ctx, 2, "10"));

	/* features: fixed size, scale invariant */
	float f1[RECOG_NFEAT], f2[RECOG_NFEAT];
	RPoint  c[20];
	RStroke big = line_stroke(c, 1000, 1000, 1020, 2000);
	s[0] = line_stroke(b[0], 100, 100, 102, 200);
	recog_features(&s[0], 1, 100, f1);
	recog_features(&big, 1, 1000, f2);
	float diff = 0;
	for (int i = 0; i < RECOG_NFEAT; i++) diff += fabsf(f1[i] - f2[i]);
	CHECK(diff < 1.0f);

	/* converting ink: strokes become one formula, undo brings them back, files keep it */
	InkDoc *d = ink_new();
	for (int i = 0; i < 2; i++) {
		ink_stroke_begin_pen(d, 7, INK_BALLPOINT, 0);
		ink_stroke_add(d, 100 + 50 * i, 100, 160);
		ink_stroke_add(d, 100 + 50 * i, 200, 160);
		ink_stroke_end(d);
	}
	int  idx[2] = { 0, 1 };
	Rect r      = ink_convert(d, idx, 2, "x^{2}", 60, 100, 150);
	CHECK(!rect_empty(r));
	InkPage *pg = ink_page(d);
	CHECK(pg->n == 3 && pg->strokes[0].hidden && pg->strokes[1].hidden && pg->strokes[2].pen == INK_TEXT);
	CHECK(pg->strokes[2].bbox.x == 100 && pg->strokes[2].bbox.w > 0);
	CHECK(rect_empty(ink_convert(d, idx, 2, "\\frac{", 60, 100, 150))); /* not typesettable: nothing happens */
	ink_save(d, "/tmp/mb_test_ink4.bin");
	InkDoc *e = ink_load("/tmp/mb_test_ink4.bin");
	CHECK(e && ink_page(e)->n == 1 && ink_page(e)->strokes[0].pen == INK_TEXT &&
	      !strcmp(ink_page(e)->strokes[0].tex, "x^{2}") && ink_page(e)->strokes[0].bbox.w == pg->strokes[2].bbox.w);
	/* the stroke eraser removes a formula as a whole; the lasso selects it */
	int *sel = NULL;
	InkPoint poly[4] = { { 50, 50, 0 }, { 400, 50, 0 }, { 400, 300, 0 }, { 50, 300, 0 } };
	CHECK(ink_select(e, poly, 4, &sel) == 1);
	free(sel);
	Rect bb = ink_page(e)->strokes[0].bbox;
	ink_erase_segment(e, bb.x + 2, bb.y + 2, bb.x + 2, bb.y + 2, 5);
	ink_erase_end(e);
	CHECK(ink_page(e)->strokes[0].hidden);
	ink_free(e);
	ink_undo(d);
	CHECK(!pg->strokes[0].hidden && !pg->strokes[1].hidden && pg->strokes[2].hidden);
	ink_free(d);
	remove("/tmp/mb_test_ink4.bin");
}

/* Every lesson of a short course falls back on a lesson of a full course. */
static void check_links(const Library *lib)
{
	int ci, li;
	for (int i = 0; i < lib->ncourses; i++)
		for (int j = 0; lib->courses[i].kind == COURSE_SHORT && j < lib->courses[i].nlessons; j++) {
			const Lesson *L = &lib->courses[i].lessons[j];
			CHECK(L->see && library_find(lib, L->see, &ci, &li) && lib->courses[ci].kind == COURSE_FULL);
		}
}

static void test_real_content(void)
{
	Library       lib;
	ContentErrors errs = { 0 };
	library_load(&lib, "apps/math/content/courses", &errs);
	for (int i = 0; i < errs.n; i++) fprintf(stderr, "  %s\n", errs.msgs[i]);
	CHECK(errs.n == 0);
	CHECK(lib.ncourses >= 1);
	check_links(&lib);
	for (int i = 0; i < lib.ncourses; i++)
		for (int j = 0; j < lib.courses[i].nlessons; j++) CHECK(lesson_has(&lib.courses[i].lessons[j], LANG_FR)); /* everything can be read in French */
	int ci, li;
	CHECK(library_find(&lib, "school-courses/mean", &ci, &li) && !strcmp(lib.courses[ci].lessons[li].id, "mean"));
	CHECK(lib.courses[ci].kind == COURSE_FULL);
	CHECK(!library_find(&lib, "school-courses/nope", &ci, &li));
	CHECK(!library_find(&lib, "mean", &ci, &li));
	int first, second; /* the two short courses are read one after the other */
	CHECK(library_find(&lib, "road-to-regression/line-to-neuron", &first, &li) && li == lib.courses[first].nlessons - 1);
	CHECK(library_find(&lib, "ideas/functions", &second, &li) && first < second);
	library_free(&lib);

	library_load(&lib, "tests/fixtures/courses", &errs);
	CHECK(errs.n == 0 && lib.ncourses == 4);
	check_links(&lib);
	CHECK(library_find(&lib, "short-demo/signs", &ci, &li) && lib.courses[ci].kind == COURSE_SHORT);
	library_free(&lib);
	content_errors_free(&errs);
}

static void put(const char *dir, const char *name, const char *text)
{
	char *p = path_join(dir, name);
	file_write_atomic(p, text, strlen(text));
	free(p);
}

/* What a reader of pictures gets: the ink at its place, whatever the page. */
static void test_line_picture(void)
{
	RFrame  f     = { .height = 48, .max_width = 400, .grey = 80, .margin = 0, .stretch = 1 };
	RPoint  bar[] = { { 100, 200 }, { 100, 300 } }, far[] = { { 300, 250 }, { 340, 250 } }, end[] = { { 9000, 250 } };
	RStroke st[]  = { { bar, 2 }, { far, 2 }, { end, 1 } };
	int     w;
	CHECK(recog_picture(st, 0, &f, &w) == NULL && w == 0);
	float *p = recog_picture(st, 2, &f, &w);
	/* 48 pixels for a bar 100 high: 0.46 pixel per unit, 128 columns of paper, then the grey */
	CHECK(w % 8 == 0 && w >= 128 + 80 && w <= 128 + 80 + 8);
	const float *mid = p + (size_t) (24 * w);
	CHECK(mid[8] > 0.8f && mid[40] == 0 && mid[110] > 0.8f && mid[w - 1] == 0.5f && p[110] == 0);
	free(p);
	p = recog_picture(st, 3, &f, &w); /* too long: squeezed */
	CHECK(w <= 400 && p[24 * w + 5] > 0);
	free(p);
	RPoint  dot = { 5, 5 };
	RStroke one = { &dot, 1 };
	f.height = 128, f.margin = 0.04f, f.grey = 0;
	p = recog_picture(&one, 1, &f, &w);
	CHECK(p && w >= 32 && w % 8 == 0);
	free(p);
}

/* Two readers over the letters a-e: scores of T steps from the characters
 * each one hesitates between ('-' is the blank). */
static void fake_reader(float *lp, const char *sure, const char *maybe, float p)
{
	for (int t = 0; sure[t]; t++)
		for (int k = 0; k < 6; k++) {
			char c              = k ? (char) ('a' + k - 1) : '-';
			lp[t * 6 + k] = logf(sure[t] == maybe[t] ? (c == sure[t] ? 0.95f : 0.01f) : c == sure[t] ? p : c == maybe[t] ? 0.96f - p : 0.01f);
		}
}

static void test_ctc_agree(void)
{
	const char *tok[] = { "", "a", "b", "c", "d", "e" };
	float       one[7 * 6], two[7 * 6];
	fake_reader(one, "aa-b", "aa-b", 0);
	CHECK(fabsf(ctc_score(tok, 6, one, 4, "ab") - 4 * logf(0.95f)) < 1e-4f);
	CHECK(fabsf(ctc_score(tok, 6, one, 4, "aab") - 2 * logf(0.95f) - 2 * logf(0.01f)) < 1e-4f); /* a, blank, a, b */
	CHECK(ctc_score(tok, 6, one, 4, "abababab") == -INFINITY && ctc_score(tok, 6, one, 4, "xyz") == -INFINITY);
	/* the first is a little wrong on the last letter, the second sure of it */
	fake_reader(one, "b-a-d-", "b-a-c-", 0.5f);
	fake_reader(two, "bb-a--c", "bb-a--c", 0);
	CtcScores r[] = { { one, 6 }, { two, 7 } };
	char     *s   = ctc_agree(tok, 6, r, 1, NULL, ",.");
	CHECK(!strcmp(s, "bad"));
	free(s);
	s = ctc_agree(tok, 6, r, 2, NULL, ",.");
	CHECK(!strcmp(s, "bac"));
	free(s);
	s = ctc_agree(tok, 6, r, 0, NULL, ",.");
	CHECK(!s[0]);
	free(s);
}

static void test_text_lines(void)
{
	/* two rows of short vertical bars: two lines of text, one stroke each */
	RPoint  pts[6][8];
	RStroke st[6];
	for (int i = 0; i < 6; i++) {
		float x = 20.0f + (float) (i % 3) * 30, y = i < 3 ? 0 : 120;
		for (int k = 0; k < 8; k++) pts[i][k] = (RPoint) { x, y + (float) k * 6 };
		st[i] = (RStroke) { pts[i], 8 };
	}
	RTextLine lines[4];
	int       n = recog_text(st, 6, lines, 4);
	CHECK(n == 2);
	if (n == 2) CHECK(lines[0].nstrokes == 3 && lines[1].nstrokes == 3 && lines[0].text[0] && lines[1].text[0]);
	recog_text_free(lines, n);
	CHECK(recog_text(st, 0, lines, 4) == 0);
}

static void test_translations(void)
{
	char tmpl[] = "/tmp/mb-tr-XXXXXX";
	char *dir   = mkdtemp(tmpl);
	CHECK(dir != NULL);
	if (!dir) return;
	put(dir, "course.txt", "id: c\ntitle: Course\nunit: One\nlesson: a.lesson\nlesson: b.lesson\n");
	put(dir, "course.fr.txt", "title: Cours\nunit: Un\n");
	const char *en = "id: a\ntitle: Signs\n\n== choice\nq: Pick\n- [ ] one\n- [x] two\nhint: h\nwhy: w\n\n== number\nq: n?\nanswer: 3.5\n";
	put(dir, "a.lesson", en);
	put(dir, "a.fr.lesson", "id: a\ntitle: Signes\n\n== choice\nq: Choisis\n- [ ] un\n- [x] deux\nhint: i\nwhy: p\n\n== number\nq: n ?\nanswer: 7/2\n");
	put(dir, "b.lesson", en);
	/* wrong translation: the correct option moved and the answer changed */
	put(dir, "b.fr.lesson", "id: a\ntitle: Signes\n\n== choice\nq: Choisis\n- [x] un\n- [ ] deux\nhint: i\nwhy: p\n\n== number\nq: n ?\nanswer: 4\n");
	Course        c;
	ContentErrors errs = { 0 };
	course_load(&c, dir, &errs);
	CHECK(errs.n == 4); /* two options with [x] moved, answer differs, duplicate id of b */
	CHECK(c.lessons[0].tr[LANG_FR] != NULL);
	CHECK(c.lessons[1].tr[LANG_FR] == NULL); /* a broken translation is not used */
	CHECK(!strcmp(lesson_in(&c.lessons[0], LANG_FR)->items[0].text, "Choisis"));
	CHECK(!strcmp(lesson_in(&c.lessons[1], LANG_FR)->items[0].text, "Pick")); /* falls back to English */
	CHECK(lesson_has(&c.lessons[0], LANG_FR) && !lesson_has(&c.lessons[1], LANG_FR));
	CHECK(!strcmp(course_title_in(&c, LANG_FR), "Cours") && !strcmp(course_title_in(&c, LANG_EN), "Course"));
	CHECK(!strcmp(unit_title_in(&c.units[0], LANG_FR), "Un"));
	for (int i = 0; i < errs.n; i++) printf("  (expected) %s\n", errs.msgs[i]);
	course_free(&c);
	content_errors_free(&errs);
	const char *names[] = { "course.txt", "course.fr.txt", "a.lesson", "a.fr.lesson", "b.lesson", "b.fr.lesson" };
	for (int i = 0; i < 6; i++) {
		char *p = path_join(dir, names[i]);
		unlink(p);
		free(p);
	}
	rmdir(dir);
}

/* The C network must give what PyTorch gave (tools/seqrec/model.py
 * writes the expected features and log-probabilities beside each model). */
static void check_golden(const char *model)
{
	char      golden[256];
	snprintf(golden, sizeof golden, "%s.golden", model);
	SeqModel *m = seq_load(model);
	FILE     *f = fopen(golden, "rb");
	CHECK(m != NULL && f != NULL);
	if (!m || !f) {
		seq_free(m);
		if (f) fclose(f);
		return;
	}
	int ns = 0;
	CHECK(fread(&ns, 4, 1, f) == 1 && ns > 0 && ns < 100);
	RStroke *s = calloc((size_t) ns, sizeof(RStroke));
	for (int i = 0; i < ns; i++) {
		int     n = 0;
		CHECK(fread(&n, 4, 1, f) == 1);
		RPoint *p = calloc((size_t) n + 1, sizeof(RPoint));
		CHECK(fread(p, sizeof(RPoint), (size_t) n, f) == (size_t) n);
		s[i].pts = p, s[i].n = n;
	}
	int sh[2], lh[2];
	CHECK(fread(sh, 4, 2, f) == 2);
	float *ef = calloc((size_t) sh[0] * 4 + 1, sizeof(float));
	CHECK(fread(ef, 4, (size_t) sh[0] * 4, f) == (size_t) sh[0] * 4);
	CHECK(fread(lh, 4, 2, f) == 2);
	float *el = calloc((size_t) lh[0] * (size_t) lh[1] + 1, sizeof(float));
	CHECK(fread(el, 4, (size_t) lh[0] * (size_t) lh[1], f) == (size_t) lh[0] * (size_t) lh[1]);
	fclose(f);
	int    n;
	float *ft = seq_features(s, ns, &n);
	CHECK(n == sh[0]);
	float d = 0;
	for (int i = 0; i < n * 4 && n == sh[0]; i++) d = fmaxf(d, fabsf(ft[i] - ef[i]));
	CHECK(d < 1e-4f);
	int    t;
	float *lp = seq_run(m, ef, sh[0], &t);
	CHECK(t == lh[0] && seq_vocab(m) == lh[1]);
	d = 0;
	for (int i = 0; i < t * lh[1] && t == lh[0]; i++) d = fmaxf(d, fabsf(lp[i] - el[i]));
	CHECK(d < 2e-3f);
	free(lp), free(ft), free(ef), free(el);
	for (int i = 0; i < ns; i++) free((void *) s[i].pts);
	free(s);
	seq_free(m);
}

static void test_line_models(void)
{
	check_golden("core/models/math.seq");
	check_golden("core/models/text.seq");
	SeqModel *m = seq_load("core/models/text.seq");
	CHECK(m && seq_is_text(m));
	CHECK(!seq_load("core/models/LICENSES.md"));
	if (!m) return;
	/* the lexicon turns an unknown "chqt" into "chat" when 'a' is a close
	 * second choice for the third letter */
	int V = seq_vocab(m), id[128] = { 0 };
	for (int k = 1; k < V; k++)
		if (strlen(seq_token(m, k)) == 1) id[(unsigned char) seq_token(m, k)[0]] = k;
	const char *best = "chqt", *second = "chat";
	float      *lp   = calloc((size_t) 8 * (size_t) V, sizeof(float));
	for (int t = 0; t < 8; t++) {
		for (int k = 0; k < V; k++) lp[t * V + k] = -20;
		if (t % 2) {
			lp[t * V] = -0.01f; /* blank */
		} else {
			lp[t * V + id[(unsigned char) best[t / 2]]]   = -0.5f;
			lp[t * V + id[(unsigned char) second[t / 2]]] = best[t / 2] == second[t / 2] ? -0.5f : -1.2f;
		}
	}
	char *plain = seq_decode_text(m, lp, 8, NULL);
	CHECK(!strcmp(plain, "chqt"));
	char *tmp = strdup("/tmp/mb-lexXXXXXX");
	int   fd  = mkstemp(tmp);
	CHECK(fd >= 0 && write(fd, "chat 100\nchien 50\n", 18) == 18);
	close(fd);
	Lexicon *lx = lex_new();
	CHECK(lex_add_file(lx, tmp, 0) && lex_words(lx) == 2);
	char *word = seq_decode_text(m, lp, 8, lx);
	CHECK(!strcmp(word, "chat"));
	unlink(tmp);
	free(tmp), free(plain), free(word), free(lp);
	lex_free(lx);
	seq_free(m);
	/* the app's switch: models found -> line models, else the symbol engine */
	CHECK(recog_load_models("core/models"));
	recog_set_language("fr");
	/* 2=11, each 1 written from its foot, the flag last */
	static const RPoint two[]  = { { 0, 30 }, { 8, 12 }, { 30, 2 }, { 50, 10 }, { 52, 35 }, { 30, 70 }, { 0, 100 }, { 30, 98 }, { 60, 97 } };
	static const RPoint eq1[]  = { { 100, 42 }, { 125, 42 }, { 150, 41 } }, eq2[] = { { 100, 64 }, { 125, 64 }, { 150, 63 } };
	static const RPoint one1[] = { { 218, 100 }, { 222, 66 }, { 228, 30 }, { 232, 0 }, { 214, 14 }, { 196, 26 } };
	static const RPoint one2[] = { { 268, 101 }, { 272, 66 }, { 278, 30 }, { 282, 1 }, { 264, 14 }, { 246, 27 } };
	RStroke eleven[] = { { two, 9 }, { eq1, 3 }, { eq2, 3 }, { one1, 6 }, { one2, 6 } };
	char   *tex = recog_expression(eleven, 5);
	if (strcmp(tex, "2=11")) fprintf(stderr, "  2=11 read %s\n", tex);
	CHECK(!strcmp(tex, "2=11"));
	free(tex);
	/* the owner's own model in mine/ is preferred, a damaged one is ignored */
	char dir[] = "/tmp/mb-models-XXXXXX";
	CHECK(mkdtemp(dir) != NULL);
	char *own = path_join(dir, "mine"), *good = path_join(dir, "math.seq"), *mine = path_join(own, "math.seq");
	CHECK(dir_ensure(own));
	size_t size;
	char  *model = file_read_all("core/models/math.seq", &size);
	for (int damaged = 0; damaged < 2; damaged++) {
		CHECK(file_write_atomic(damaged ? good : mine, model, size));
		CHECK(file_write_atomic(damaged ? mine : good, "nothing", 7));
		CHECK(recog_load_models(dir));
		tex = recog_expression(eleven, 5);
		CHECK(!strcmp(tex, "2=11"));
		free(tex);
	}
	unlink(good), unlink(mine), rmdir(own), rmdir(dir);
	free(model), free(good), free(mine), free(own);
	recog_unload_models();
	CHECK(!recog_load_models("/nonexistent"));
	recog_unload_models();
}

static int job_answer(void *arg) { return *(int *) arg * 2; }
static int job_slow(void *arg)
{
	(void) arg;
	sleep(30);
	return 1;
}

static void test_jobs(void)
{
	int in = 21;
	CHECK(!platform_job_running() && job_fd() < 0);
	CHECK(platform_job_start(job_answer, &in));
	CHECK(platform_job_running() && job_fd() >= 0);
	struct pollfd pfd = { .fd = job_fd(), .events = POLLIN };
	CHECK(poll(&pfd, 1, 5000) == 1);
	Event ev = { 0 };
	CHECK(job_collect(&ev) && ev.type == EV_JOB && ev.x == 42);
	CHECK(!platform_job_running() && job_fd() < 0);
	/* cancelling a long job is immediate and leaves nothing behind */
	uint32_t t0 = time_ms();
	CHECK(platform_job_start(job_slow, NULL));
	platform_job_cancel();
	CHECK(!platform_job_running() && time_ms() - t0 < 2000);
	/* starting a job replaces the running one */
	CHECK(platform_job_start(job_slow, NULL) && platform_job_start(job_answer, &in));
	pfd.fd = job_fd();
	CHECK(poll(&pfd, 1, 5000) == 1 && job_collect(&ev) && ev.x == 42);
	/* in a replay, jobs are not run */
	job_set_replay(true);
	CHECK(platform_job_start(job_slow, NULL) && platform_job_running() && job_fd() < 0);
	platform_job_cancel();
	CHECK(!platform_job_running());
	job_set_replay(false);
}

/* The small network of the "train" lab: its slopes are those of the loss, and the
 * fewest neurons announced for each set of points is true with a wide margin. */
static void test_net(void)
{
	NetPoint p[NET_POINTS];
	int      n = net_points(2, 0, p);
	TinyNet  net, grad;
	net_start(&net, 3, 2, 0);
	net_train(&net, p, n, 1, 20);
	net_grad(&net, p, n, &grad);
	double *w = &net.w[0][0], *g = &grad.w[0][0], worst = 0;
	for (size_t i = 0; i < (sizeof net - offsetof(TinyNet, w)) / sizeof *w; i++) {
		double old = w[i], up;
		w[i]  = old + 1e-5;
		up    = net_loss(&net, p, n);
		w[i]  = old - 1e-5;
		worst = MB_MAX(worst, fabs((up - net_loss(&net, p, n)) / 2e-5 - g[i]));
		w[i]  = old;
	}
	CHECK(worst < 1e-8);
	int bad = 0;
	for (int kind = 0; kind < NET_KINDS && net_need(kind); kind++)
		for (int variant = 0; variant < NET_VARIANTS; variant++)
			for (int neurons = 1; neurons <= NET_MAX; neurons++) {
				n = net_points(kind, variant, p);
				net_start(&net, neurons, kind, variant);
				net_train(&net, p, n, 1, 1000);
				int wrong = net_errors(&net, p, n);
				bad += neurons < net_need(kind) ? wrong < 2 : wrong > 0 || net_loss(&net, p, n) > 0.08;
			}
	CHECK(bad == 0);
}

/* Every lab, at every level, over many seeds: the problem has an answer, does
 * not start on it, is not solved by luck, and can be reached with the pen. */
static void test_labs(void)
{
	CHECK(lab_find("match-curve") && !lab_find("nothing"));
	Canvas *c  = canvas_new(1164, 600);
	UI      ui = { .c = c, .dpi = 300 };
	for (int i = 0; i < LAB_COUNT; i++) {
		const LabDef *d = LABS[i];
		for (int level = 1; level <= d->levels; level++) {
			int bad = 0, lucky = 0, drawn = 0, unreachable = 0;
			for (uint32_t seed = 0; seed < 1000; seed++) {
				Lab l, m;
				lab_new(&l, d, level, seed, false);
				bad += lab_right(&l);
				/* the same seed is the same problem, and it survives being saved */
				char text[256];
				lab_save(&l, text, sizeof text);
				bad += !lab_load(&m, text) || memcmp(l.t, m.t, sizeof l.t) || m.level != level || m.seed != seed;
				/* its answer is right, also once snapped to what the steppers give */
				m = l;
				bad += (lab_cells(&l) > 0) != (lab_blank(&l) >= 0); /* cells start empty */
				d->solve(&l, m.p);
				bad += !lab_right(&m) || lab_blank(&m) >= 0;
				for (int k = 0; d->nparams && k < d->nparams(&m); k++) m.p[k] = lab_snap(m.p[k], &d->params[k]);
				bad += !lab_right(&m);
				/* some other problem's answer is rarely right */
				Lab other;
				lab_new(&other, d, level, seed + 5000, false);
				d->solve(&other, m.p);
				lucky += lab_right(&m);
				if (seed % 50) continue;
				LabView v;
				lab_draw(&l, &v, &ui, rect_make(0, 0, 1164, d->height), false, false);
				drawn++;
				for (int k = 0; k < v.nspots; k++) {
					int cx = v.spots[k].r.x + v.spots[k].r.w / 2, cy = v.spots[k].r.y + v.spots[k].r.h / 2;
					unreachable += !rect_contains(rect_make(0, 0, 1164, d->height), cx, cy) || lab_spot_at(&v, cx, cy) < 0;
				}
				bool steps = d->nparams && d->nparams(&l) > 0;
				unreachable += !steps && v.nspots < MB_MAX(1, lab_cells(&l));
			}
			/* few answers to choose from (4 points, 8 kernels, 9 rates), or 1 in 6 */
			int most = d->tap || d->params[0].max == 8 ? 330 : 167;
			if (bad || unreachable || lucky > most)
				fprintf(stderr, "  lab %s level %d: %d bad, %d right by luck, %d out of reach\n", d->id, level, bad, lucky, unreachable);
			CHECK(bad == 0);
			CHECK(unreachable == 0);
			CHECK(lucky <= most);
			CHECK(drawn == 20);
		}
	}
	Lab l;
	CHECK(!lab_load(&l, "nothing 1 2 0 0 0 0 0 0 0") && !lab_load(&l, "steepest 1"));
	/* a damaged file: numbers out of all bounds are brought back or refused, and can be drawn */
	int unsafe = 0;
	for (int i = 0; i < LAB_COUNT; i++) {
		static const char *const WILD[] = { "-1", "7", "99", "-2147483648", "4294967296", "1e300", "nan", "-inf" };
		for (int k = 0; k < 64; k++) {
			StrBuf b = { 0 };
			sb_appendf(&b, "%s %d %d %d", LABS[i]->id, k - 9, k * 7919, k & 1);
			for (int q = 0; q < LAB_P; q++) sb_appendf(&b, " %s", WILD[(k * (q + 3) + k / 8) % 8]);
			LabView v;
			if (lab_load(&l, b.data)) lab_draw(&l, &v, &ui, rect_make(0, 0, 1164, l.def->height), false, false);
			unsafe += l.def != LABS[i] || l.level < 1 || l.level > l.def->levels;
			sb_free(&b);
		}
	}
	CHECK(unsafe == 0);
	/* dragging: the handle goes where the pen is, on the steppers' grid */
	lab_new(&l, lab_find("match-curve"), 1, 3, false);
	l.def->drag(&l, 0, 1.62, -0.9);
	CHECK(near(l.p[0], 1.5) && near(l.p[1], -1));
	CHECK(lab_step(&l, 0, 1) && near(l.p[0], 2));
	l.p[0] = 6;
	CHECK(!lab_step(&l, 0, 1) && near(l.p[0], 6));
	/* cells: the next empty one is after the current one; only the wrong ones are marked */
	lab_new(&l, lab_find("graph-backward"), 1, 3, false);
	CHECK(lab_cells(&l) == 4 && lab_blank(&l) == 0);
	double right[LAB_P];
	l.def->solve(&l, right);
	l.cell = 2;
	l.p[1] = right[1];
	CHECK(lab_blank(&l) == 2);
	l.p[2] = right[2];
	l.p[3] = right[3] + 1;
	CHECK(lab_blank(&l) == 0);
	char half[256]; /* left half filled: the empty cells are still empty when it is opened again */
	Lab  back;
	lab_save(&l, half, sizeof half);
	CHECK(lab_load(&back, half) && isnan(back.p[0]) && near(back.p[1], right[1]) && lab_wrong_cells(&back) == lab_wrong_cells(&l));
	l.p[0] = right[0];
	CHECK(lab_blank(&l) == -1 && lab_wrong_cells(&l) == 1u << 3 && !lab_right(&l));
	l.p[3] = right[3];
	CHECK(lab_right(&l));
	/* the slopes of the graph are the derivatives of the loss */
	for (uint32_t seed = 0; seed < 50; seed++) {
		lab_new(&l, lab_find("graph-backward"), 2, seed, false);
		l.def->solve(&l, right);
		double x = l.t[1], w = l.t[2], b = l.t[3], t = l.t[4], h = 1e-5;
#define LOSS(w, b) (((w) * x + (b) - t) * ((w) * x + (b) - t))
		CHECK(fabs((LOSS(w, b + h) - LOSS(w, b - h)) / (2 * h) - right[2]) < 1e-3);
		CHECK(fabs((LOSS(w + h, b) - LOSS(w - h, b)) / (2 * h) - right[4]) < 1e-3);
#undef LOSS
	}
	canvas_free(c);
}

/* What the panel does with a fast refresh: black and white are drawn, a pixel asked for gray is left alone. */
static void panel_fast(uint8_t *panel, const Canvas *c, Rect r)
{
	for (int y = r.y; y < r.y + r.h; y++)
		for (int x = r.x; x < r.x + r.w; x++) {
			uint8_t v = c->px[y * c->w + x];
			if (v >> 4 == 0 || v >> 4 == 15) panel[y * c->w + x] = v;
		}
}

/* While something is dragged, the panel shows the new picture and nothing of the old ones. */
static void test_moving_pictures(void)
{
	enum { W = 1164, H = 700, MOVES = 6 };
	Canvas  *c = canvas_new(W, H), *shown = canvas_new(W, H);
	uint8_t *panel = malloc(W * H);
	UI       ui = { .c = c, .dpi = 300 };
	Rect     all = rect_make(0, 0, W, H);
	int      dragged = 0, stale = 0, lost = 0;
	for (int i = 0; i < LAB_COUNT; i++) {
		for (int level = 0; level <= LABS[i]->levels; level++) { /* 0: exploring */
			Lab     l;
			LabView v;
			lab_new(&l, LABS[i], MB_MAX(level, 1), 7, level == 0);
			canvas_clear(c, GRAY_WHITE);
			lab_draw(&l, &v, &ui, rect_make(0, 0, W, LABS[i]->height), false, false);
			canvas_copy_rect(shown, c, all);
			memcpy(panel, c->px, W * H);
			int k = 0;
			while (k < v.nspots && !v.spots[k].drag) k++;
			if (k == v.nspots) continue;
			dragged++;
			LabSpot s = v.spots[k];
			for (int m = 1; m <= MOVES; m++) {
				double a = m * 0.9;
				l.def->drag(&l, s.id, plot_wx(&v.plot, (float) (s.r.x + s.r.w / 2 + 50 * m * cos(a))), plot_wy(&v.plot, (float) (s.r.y + s.r.h / 2 + 30 * m * sin(a))));
				canvas_clear(c, GRAY_WHITE);
				lab_draw(&l, &v, &ui, rect_make(0, 0, W, LABS[i]->height), false, false);
				panel_fast(panel, shown, canvas_show_fast(shown, c, all));
				stale += memcmp(panel, shown->px, W * H) != 0;
				for (int q = 0; q < W * H; q++) lost += (c->px[q] < 8 && panel[q] >= 8) || (c->px[q] == GRAY_WHITE && panel[q] != GRAY_WHITE);
			}
			/* the pen lifts: the grays are changes still to send, then nothing is */
			canvas_copy_rect(shown, c, all);
			stale += !rect_empty(canvas_show_fast(shown, c, all));
		}
	}
	CHECK(dragged > 50);
	CHECK(stale == 0);
	CHECK(lost == 0);
	/* a gray area is as dark in dots as in gray; a thin gray line does not vanish */
	canvas_clear(shown, GRAY_WHITE);
	canvas_clear(c, GRAY_WHITE);
	canvas_fill_rect(c, rect_make(100, 100, 400, 400), GRAY_MID);
	canvas_line(c, 600, 100, 1000, 500, 2, GRAY_MID);
	Rect r = canvas_show_fast(shown, c, all);
	long dots = 0, line = 0;
	for (int y = 100; y < 500; y++) {
		for (int x = 100; x < 500; x++) dots += shown->px[y * W + x];
		for (int x = 590; x < 1010; x++) line += shown->px[y * W + x] == GRAY_BLACK;
	}
	CHECK(labs(dots / (400 * 400) - GRAY_MID) <= 8);
	CHECK(line > 200);
	CHECK(r.x == 100 && r.y <= 100 && r.y + r.h >= 500 && r.x + r.w > 990);
	free(panel);
	canvas_free(shown);
	canvas_free(c);
}

/* The pen came down between two handles: the way it goes tells which one is
 * meant. On one of them, that one comes whichever way it goes. */
static void test_close_handles(void)
{
	Canvas  *c  = canvas_new(1164, 700);
	UI       ui = { .c = c, .dpi = 300 };
	Lab      l;
	LabView  v;
	lab_new(&l, lab_find("bell-area"), 1, 7, true);
	for (int gap = 0; gap <= 4; gap++) {
		l.p[0] = 1, l.p[1] = 1 + 0.25 * gap; /* 0, 24, 47, 71 and 95 pixels apart */
		lab_draw(&l, &v, &ui, rect_make(0, 0, 1164, 600), false, false);
		int a = (int) plot_x(&v.plot, l.p[0]), b = (int) plot_x(&v.plot, l.p[1]), y = (int) plot_y(&v.plot, 0);
		CHECK(v.nspots == 2);
		for (int x = a - 12; x <= b + 12; x += 2) { /* 1 mm around them */
			int  near = lab_spot_at(&v, x, y), right = lab_spot_pulled(&v, x, y, 20, 3), left = lab_spot_pulled(&v, x, y, -20, 3);
			bool unsure = lab_spot_unsure(&v, near, x, y);
			CHECK(unsure || (right == near && left == near));
			CHECK(!unsure || gap == 0 || (v.spots[right].id == 1 && v.spots[left].id == 0));
			CHECK(gap < 2 || abs(x - (a + b) / 2) > 10 || unsure); /* between them */
			CHECK(gap < 2 || (abs(x - a) > 6 && abs(x - b) > 6) || !unsure); /* on one of them */
			CHECK(gap > 1 || unsure); /* one hides the other */
		}
	}
	int a = (int) plot_x(&v.plot, 1), y = (int) plot_y(&v.plot, 0);
	CHECK(lab_spot_pulled(&v, a - 200, y, 30, 0) == -1);
	canvas_free(c);
}

static void test_mastery(void)
{
	char dir[] = "/tmp/mb-ma-XXXXXX";
	CHECK(mkdtemp(dir) != NULL);
	char    *path = path_join(dir, "mastery.txt");
	Mastery *m    = mastery_load(path);
	LabMastery *l = mastery_lab(m, "match-curve");
	CHECK(l->level == 1);
	mastery_record(l, 1, 3, true);
	CHECK(l->level == 1);
	mastery_record(l, 1, 3, true);
	CHECK(l->level == 2 && l->streak == 0);
	mastery_record(l, 1, 3, true); /* too easy to count */
	CHECK(l->level == 2 && l->streak == 0);
	mastery_record(l, 3, 3, false); /* too hard to count against */
	CHECK(l->level == 2 && l->misses == 0);
	mastery_record(l, 2, 3, false);
	mastery_record(l, 2, 3, false);
	CHECK(l->level == 1);
	mastery_record(l, 3, 3, true);
	mastery_record(l, 3, 3, true);
	mastery_record(l, 3, 3, true);
	CHECK(l->level == 3); /* never past the last one */
	l->tries = 9;
	CHECK(mastery_save(m));
	mastery_free(m);
	m = mastery_load(path);
	l = mastery_lab(m, "match-curve");
	CHECK(m->n == 1 && l->level == 3 && l->tries == 9);
	mastery_free(m);
	unlink(path);
	rmdir(dir);
	free(path);
}

int main(void)
{
	CHECK(fonts_init("core/assets/fonts"));
	test_expr();
	test_jobs();
	test_math_parse();
	test_lesson_parse();
	test_ask();
	test_see();
	test_lab_cards();
	test_box_figures();
	test_net();
	test_labs();
	test_close_handles();
	test_moving_pictures();
	test_mastery();
	test_progress();
	test_path();
	test_ink();
	test_shapes();
	test_damaged_progress();
	test_highlighter();
	test_pens_and_colours();
	test_precise_eraser_and_lasso();
	test_recognition();
	test_translations();
	test_line_picture();
	test_ctc_agree();
	test_text_lines();
	test_line_models();
	test_real_content();
	printf("%d checks, %d failure(s)\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
