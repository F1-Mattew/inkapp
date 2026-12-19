/*
 * test_main.c - unit tests for the parts that do not need a screen.
 * Run with `make test`. Each CHECK prints the failing line and counts it.
 */
#include "../src/content/content.h"
#include "../src/core/expr.h"
#include "../src/gfx/math.h"
#include "../src/gfx/richtext.h"
#include "../src/ink/ink.h"
#include "../src/learn/progress.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
		"x'^2", "",
	};
	for (size_t i = 0; i < sizeof ok / sizeof *ok; i++) {
		char     *err = NULL;
		MathNode *n   = math_parse(ok[i], &err);
		if (!n) fprintf(stderr, "  formula \"%s\": %s\n", ok[i], err);
		CHECK(n != NULL);
		math_free(n);
		free(err);
	}
	const char *bad[] = { "\\frac{1}{", "\\unknowncommand", "x}", "\\left( x" };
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
	char path[] = "/tmp/mathbook-test-progress-XXXXXX";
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

	char path[] = "/tmp/mathbook-test-ink-XXXXXX";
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

static void test_real_content(void)
{
	Library       lib;
	ContentErrors errs = { 0 };
	library_load(&lib, "content/courses", &errs);
	for (int i = 0; i < errs.n; i++) fprintf(stderr, "  %s\n", errs.msgs[i]);
	CHECK(errs.n == 0);
	CHECK(lib.ncourses >= 1);
	library_free(&lib);
	content_errors_free(&errs);
}

int main(void)
{
	test_expr();
	test_math_parse();
	test_lesson_parse();
	test_progress();
	test_ink();
	test_real_content();
	printf("%d checks, %d failure(s)\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
