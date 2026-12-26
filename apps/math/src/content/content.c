/* content.c - parser for course.txt and .lesson files. See docs/content-format.md. */
#include "content.h"
#include "gfx/richtext.h"

#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const LANG_CODES[LANG_COUNT] = { "en", "fr" };

Lang lang_from_code(const char *code)
{
	for (int i = 0; i < LANG_COUNT; i++)
		if (code && !strcmp(code, LANG_CODES[i])) return (Lang) i;
	return LANG_COUNT;
}

/* ---- errors -------------------------------------------------------------- */

void content_errors_add(ContentErrors *e, const char *file, int line, const char *fmt, ...)
{
	if (!e) return;
	va_list ap;
	va_start(ap, fmt);
	char *msg = NULL;
	if (vasprintf(&msg, fmt, ap) < 0) msg = NULL;
	va_end(ap);
	e->msgs = xrealloc(e->msgs, (size_t) (e->n + 1) * sizeof(char *));
	e->msgs[e->n++] = line > 0 ? xasprintf("%s:%d: %s", file, line, msg ? msg : "?") : xasprintf("%s: %s", file, msg ? msg : "?");
	free(msg);
}

void content_errors_free(ContentErrors *e)
{
	for (int i = 0; i < e->n; i++) free(e->msgs[i]);
	free(e->msgs);
	e->msgs = NULL;
	e->n    = 0;
}

/* ---- small helpers ---------------------------------------------------------- */

static void str_list_add(char ***list, int *n, const char *s)
{
	*list = xrealloc(*list, (size_t) (*n + 1) * sizeof(char *));
	(*list)[(*n)++] = xstrdup(s);
}

/* Append text to *field: joined with a space, or with '\n' (new paragraph). */
static void field_append(char **field, const char *text, bool new_para)
{
	if (!*field || !**field) {
		free(*field);
		*field = xstrdup(text);
		return;
	}
	char *joined = xasprintf("%s%s%s", *field, new_para ? "\n" : " ", text);
	free(*field);
	*field = joined;
}

const char *item_kind_name(ItemKind k)
{
	static const char *names[] = { "read", "steps", "choice", "number", "write", "play", "lab", "ask" };
	return names[k];
}

bool item_is_exercise(const Item *it)
{
	return it->kind == ITEM_CHOICE || it->kind == ITEM_NUMBER || it->kind == ITEM_WRITE || it->kind == ITEM_LAB;
}

/* ---- figures ------------------------------------------------------------------ */

static void check_text(const char *text, const char *what, const char *file, int line, ContentErrors *errs);

static bool parse_doubles(const char *s, double *out, int max, int *n)
{
	*n = 0;
	while (*s) {
		while (*s == ' ' || *s == ',' || *s == '\t') s++;
		if (!*s) break;
		if (*n >= max) return false;
		char  *end;
		double v = strtod(s, &end);
		if (end == s) return false;
		out[(*n)++] = v;
		s           = end;
	}
	return true;
}

static void figure_add(Figure *f, FigCmd c)
{
	f->cmds = xrealloc(f->cmds, (size_t) (f->ncmds + 1) * sizeof(FigCmd));
	f->cmds[f->ncmds++] = c;
}

static void figure_line(Figure *f, char *line, const char *file, int lineno, ContentErrors *errs)
{
	char *sp   = strchr(line, ' ');
	char *args = sp ? str_trim(sp + 1) : line + strlen(line);
	if (sp) *sp = 0;
	const char *cmd = line;
	double      v[512];
	int         n;
	FigCmd      c = { 0 };

	if (!strcmp(cmd, "axes")) {
		if (!parse_doubles(args, v, 4, &n) || n != 4 || v[0] >= v[1] || v[2] >= v[3]) {
			content_errors_add(errs, file, lineno, "figure: 'axes xmin xmax ymin ymax' expected");
			return;
		}
		f->xmin = v[0];
		f->xmax = v[1];
		f->ymin = v[2];
		f->ymax = v[3];
	} else if (!strcmp(cmd, "boxes")) {
		char *bar = strchr(args, '|');
		if (bar) *bar = 0;
		if (!bar || !parse_doubles(args, v, FIG_BOXES, &f->nsize[0]) || !parse_doubles(bar + 1, v + FIG_BOXES, FIG_BOXES, &f->nsize[1]) || !f->nsize[0] || !f->nsize[1]) {
			content_errors_add(errs, file, lineno, "figure: 'boxes WIDTHS | HEIGHTS' expected, %d of each at most", FIG_BOXES);
			f->nsize[0] = f->nsize[1] = 0;
			return;
		}
		f->type = FIGURE_BOXES;
		for (int k = 0; k < 2; k++)
			for (int i = 0; i < f->nsize[k]; i++) {
				f->size[k][i] = v[k * FIG_BOXES + i];
				if (!(f->size[k][i] > 0)) content_errors_add(errs, file, lineno, "figure: the sizes of the boxes must be positive");
			}
	} else if (!strcmp(cmd, "top") || !strcmp(cmd, "left") || !strcmp(cmd, "cells")) {
		int     k     = cmd[0] == 'l';
		char ***list  = cmd[0] == 'c' ? &f->cells : &f->side[k];
		int    *count = cmd[0] == 'c' ? &f->ncells : &f->nside[k];
		for (char *part = args, *bar; part; part = bar) {
			bar = strchr(part, '|');
			if (bar) *bar++ = 0;
			part = str_trim(part);
			check_text(part[0] == '*' ? part + 1 : part, "figure label", file, lineno, errs);
			str_list_add(list, count, part);
		}
	} else if (!strcmp(cmd, "numberline")) {
		if (!parse_doubles(args, v, 2, &n) || n != 2 || v[1] - v[0] < 1 || v[1] - v[0] > 40) {
			content_errors_add(errs, file, lineno, "figure: 'numberline FROM TO' expected, 40 units at most");
			return;
		}
		f->type = FIGURE_NUMBERS;
		f->xmin = v[0];
		f->xmax = v[1];
	} else if (!strcmp(cmd, "hop")) {
		/* hop FROM TO [label...] */
		char *end1, *end2;
		c.a = strtod(args, &end1);
		c.b = strtod(end1, &end2);
		if (end1 == args || end2 == end1 || c.a == c.b) {
			content_errors_add(errs, file, lineno, "figure: 'hop FROM TO [label]' expected");
			return;
		}
		c.kind  = FIG_HOP;
		char *l = str_trim(end2);
		check_text(l, "figure label", file, lineno, errs);
		if (*l) c.label = xstrdup(l);
		figure_add(f, c);
	} else if (!strcmp(cmd, "xlabel")) {
		free(f->xlabel);
		f->xlabel = xstrdup(args);
	} else if (!strcmp(cmd, "ylabel")) {
		free(f->ylabel);
		f->ylabel = xstrdup(args);
	} else if (!strcmp(cmd, "height")) {
		f->height = atoi(args);
		if (f->height < 150 || f->height > 1000) content_errors_add(errs, file, lineno, "figure: height must be 150..1000");
	} else if (!strcmp(cmd, "curve") || !strcmp(cmd, "tangent")) {
		char *expr_src = args;
		bool  tangent  = cmd[0] == 't';
		if (tangent) {
			char *at = strstr(args, " at ");
			if (!at) {
				content_errors_add(errs, file, lineno, "figure: 'tangent EXPR at X' expected");
				return;
			}
			*at = 0;
			if (!parse_doubles(at + 4, v, 1, &n) || n != 1) {
				content_errors_add(errs, file, lineno, "figure: bad tangent point");
				return;
			}
			c.a = v[0];
		}
		char *err = NULL;
		c.expr    = expr_parse(expr_src, &err);
		if (!c.expr) {
			content_errors_add(errs, file, lineno, "figure: bad expression \"%s\": %s", expr_src, err);
			free(err);
			return;
		}
		c.kind = tangent ? FIG_TANGENT : FIG_CURVE;
		figure_add(f, c);
	} else if (!strcmp(cmd, "points")) {
		if (!parse_doubles(args, v, 512, &n) || n < 2 || n % 2) {
			content_errors_add(errs, file, lineno, "figure: 'points x1 y1, x2 y2, ...' expected");
			return;
		}
		c.kind = FIG_POINTS;
		c.npts = n / 2;
		c.xy   = xmalloc((size_t) n * sizeof(double));
		memcpy(c.xy, v, (size_t) n * sizeof(double));
		figure_add(f, c);
	} else if (!strcmp(cmd, "point")) {
		/* point X Y [label...] */
		char *end1, *end2;
		c.a = strtod(args, &end1);
		c.b = strtod(end1, &end2);
		if (end1 == args || end2 == end1) {
			content_errors_add(errs, file, lineno, "figure: 'point X Y [label]' expected");
			return;
		}
		c.kind  = FIG_POINT;
		char *l = str_trim(end2);
		if (*l) c.label = xstrdup(l);
		figure_add(f, c);
	} else if (!strcmp(cmd, "line") || !strcmp(cmd, "residuals") || !strcmp(cmd, "squares")) {
		if (!parse_doubles(args, v, 2, &n) || n != 2) {
			content_errors_add(errs, file, lineno, "figure: '%s INTERCEPT SLOPE' expected", cmd);
			return;
		}
		c.kind = cmd[0] == 'l' ? FIG_LINE : cmd[0] == 'r' ? FIG_RESIDUALS : FIG_SQUARES;
		c.a    = v[0];
		c.b    = v[1];
		figure_add(f, c);
	} else if (!strcmp(cmd, "vline") || !strcmp(cmd, "hline")) {
		char *end;
		c.a = strtod(args, &end);
		if (end == args) {
			content_errors_add(errs, file, lineno, "figure: '%s VALUE [label]' expected", cmd);
			return;
		}
		c.kind  = cmd[0] == 'v' ? FIG_VLINE : FIG_HLINE;
		char *l = str_trim(end);
		if (*l) c.label = xstrdup(l);
		figure_add(f, c);
	} else {
		content_errors_add(errs, file, lineno, "figure: unknown command '%s'", cmd);
	}
}

static void figure_free(Figure *f)
{
	if (!f) return;
	for (int i = 0; i < f->ncmds; i++) {
		expr_free(f->cmds[i].expr);
		free(f->cmds[i].xy);
		free(f->cmds[i].label);
	}
	for (int k = 0; k < 3; k++) {
		char **list = k < 2 ? f->side[k] : f->cells;
		for (int i = 0; i < (k < 2 ? f->nside[k] : f->ncells); i++) free(list[i]);
		free(list);
	}
	free(f->cmds);
	free(f->xlabel);
	free(f->ylabel);
	free(f);
}

/* ---- lessons ------------------------------------------------------------------- */

static void item_free(Item *it)
{
	free(it->id);
	free(it->title);
	free(it->text);
	figure_free(it->figure);
	for (int i = 0; i < it->nsteps; i++) free(it->steps[i]);
	free(it->steps);
	for (int i = 0; i < it->nchoices; i++) free(it->choices[i].text);
	free(it->choices);
	free(it->answer);
	for (int i = 0; i < it->nhints; i++) free(it->hints[i]);
	free(it->hints);
	free(it->why);
	free(it->see);
}

void lesson_free(Lesson *l)
{
	for (int i = 0; i < l->nitems; i++) item_free(&l->items[i]);
	free(l->items);
	free(l->id);
	free(l->title);
	free(l->summary);
	free(l->see);
	free(l->path);
	for (int i = 0; i < LANG_COUNT; i++)
		if (l->tr[i]) {
			lesson_free(l->tr[i]);
			free(l->tr[i]);
		}
	memset(l, 0, sizeof *l);
}

static bool parse_kind(const char *s, ItemKind *k)
{
	for (int i = ITEM_READ; i <= ITEM_ASK; i++)
		if (!strcmp(s, item_kind_name((ItemKind) i))) {
			*k = (ItemKind) i;
			return true;
		}
	return false;
}

/* Every piece of displayable text must have valid markup and formulas. */
static void check_text(const char *text, const char *what, const char *file, int line, ContentErrors *errs)
{
	if (!text) return;
	char *err = NULL;
	if (!rich_validate(text, &err)) {
		content_errors_add(errs, file, line, "%s: %s", what, err);
		free(err);
	}
}

static void validate_item(Item *it, int index, const char *file, ContentErrors *errs)
{
	int ln = it->line;
	(void) index;
	switch (it->kind) {
	case ITEM_READ:
		if (!it->text && !it->figure) content_errors_add(errs, file, ln, "read card is empty");
		break;
	case ITEM_STEPS:
		if (it->nsteps == 0) content_errors_add(errs, file, ln, "steps card needs at least one '- step'");
		break;
	case ITEM_CHOICE: {
		int correct = 0;
		for (int i = 0; i < it->nchoices; i++) correct += it->choices[i].correct;
		if (!it->text) content_errors_add(errs, file, ln, "choice needs a question (q:)");
		if (it->nchoices < 2) content_errors_add(errs, file, ln, "choice needs at least two '- [ ]' options");
		if (it->nchoices > 6) content_errors_add(errs, file, ln, "choice has more than 6 options");
		if (correct != 1) content_errors_add(errs, file, ln, "choice needs exactly one correct option '- [x]'");
		break;
	}
	case ITEM_NUMBER: {
		if (!it->text) content_errors_add(errs, file, ln, "number needs a question (q:)");
		if (!it->answer) {
			content_errors_add(errs, file, ln, "number needs 'answer:'");
			break;
		}
		char *err = NULL;
		if (!expr_eval_const(it->answer, &it->answer_value, &err)) {
			content_errors_add(errs, file, ln, "answer \"%s\": %s", it->answer, err);
			free(err);
		}
		if (it->tolerance <= 0) it->tolerance = 0.005 * fmax(1.0, fabs(it->answer_value));
		break;
	}
	case ITEM_WRITE:
		if (!it->text) content_errors_add(errs, file, ln, "write needs a question (q:)");
		if (it->nsteps == 0) content_errors_add(errs, file, ln, "write needs a 'solution:' with '- steps'");
		break;
	case ITEM_ASK: {
		int correct = 0;
		for (int i = 0; i < it->nchoices; i++) correct += it->choices[i].correct;
		if (!it->text) content_errors_add(errs, file, ln, "ask needs something to try (q:)");
		if (it->nchoices < 2 || it->nchoices > 3) content_errors_add(errs, file, ln, "ask needs 2 or 3 '- [ ]' answers");
		if (correct) content_errors_add(errs, file, ln, "ask has no correct answer '- [x]'");
		break;
	}
	case ITEM_PLAY:
	case ITEM_LAB:
		if (!it->text) content_errors_add(errs, file, ln, "%s needs a sentence saying what to do (q:)", item_kind_name(it->kind));
		if (!it->lab) content_errors_add(errs, file, ln, "%s needs 'lab:'", item_kind_name(it->kind));
		else if (it->level < 1 || it->level > it->lab->levels)
			content_errors_add(errs, file, ln, "level must be 1 to %d for lab '%s'", it->lab->levels, it->lab->id);
		break;
	}
	if (it->lab && it->kind != ITEM_PLAY && it->kind != ITEM_LAB && it->kind != ITEM_ASK) content_errors_add(errs, file, ln, "only play, lab and ask cards have a 'lab:'");
	check_text(it->title, "title", file, ln, errs);
	check_text(it->text, "text", file, ln, errs);
	check_text(it->why, "why", file, ln, errs);
	for (int i = 0; i < it->nsteps; i++) check_text(it->steps[i], "step", file, ln, errs);
	for (int i = 0; i < it->nchoices; i++) check_text(it->choices[i].text, "choice", file, ln, errs);
	for (int i = 0; i < it->nhints; i++) check_text(it->hints[i], "hint", file, ln, errs);
	const Figure *f = it->figure;
	if (f && f->type != FIGURE_BOXES && f->xmin >= f->xmax)
		content_errors_add(errs, file, ln, "figure needs 'axes xmin xmax ymin ymax', 'boxes' or 'numberline'");
	if (f && f->type == FIGURE_BOXES && (f->ncells != f->nsize[0] * f->nsize[1] || (f->nside[0] && f->nside[0] != f->nsize[0]) || (f->nside[1] && f->nside[1] != f->nsize[1])))
		content_errors_add(errs, file, ln, "figure: 'cells' needs one text per box, 'top' one per column and 'left' one per row");
	for (int i = 0; f && i < f->ncmds; i++)
		if ((f->cmds[i].kind == FIG_HOP) != (f->type == FIGURE_NUMBERS) || f->type == FIGURE_BOXES)
			content_errors_add(errs, file, ln, "figure: 'hop' goes with 'numberline', and curves, points and lines with 'axes'");
}

bool lesson_parse(Lesson *L, const char *text, const char *file, ContentErrors *errs)
{
	memset(L, 0, sizeof *L);
	int    errs_before = errs ? errs->n : 0;
	char  *buf         = xstrdup(text);
	char  *save        = NULL;
	int    lineno      = 0;
	Item  *it          = NULL;
	char **cur         = NULL; /* field continued by indented lines */
	bool   blank       = false;
	bool   in_solution = false;
	bool   in_figure   = false;

	/* strtok_r would skip empty lines, so split by hand */
	for (char *line = buf; line; line = save) {
		save = strchr(line, '\n');
		if (save) *save++ = 0;
		lineno++;
		size_t len = strlen(line);
		if (len && line[len - 1] == '\r') line[--len] = 0;

		bool  indented = line[0] == ' ' || line[0] == '\t';
		char *t        = str_trim(line);

		if (in_figure) {
			if (indented && *t) {
				figure_line(it->figure, t, file, lineno, errs);
				continue;
			}
			in_figure = false;
		}
		if (!*t) {
			blank = true;
			continue;
		}
		if (t[0] == '#') continue;

		/* new item */
		if (t[0] == '=' && t[1] == '=') {
			char *rest = str_trim(t + 2);
			char *sp   = strchr(rest, ' ');
			char *id   = NULL;
			if (sp) {
				*sp = 0;
				id  = str_trim(sp + 1);
			}
			ItemKind k;
			if (!parse_kind(rest, &k)) {
				content_errors_add(errs, file, lineno, "unknown item kind '%s' (read, steps, choice, number, write, play, lab)", rest);
				it = NULL;
				continue;
			}
			L->items = xrealloc(L->items, (size_t) (L->nitems + 1) * sizeof(Item));
			it       = &L->items[L->nitems++];
			memset(it, 0, sizeof *it);
			it->kind    = k;
			it->line    = lineno;
			it->level   = 1;
			it->id      = id && *id ? xstrdup(id) : xasprintf("%d", L->nitems);
			cur         = NULL;
			blank       = false;
			in_solution = false;
			continue;
		}

		/* key: value */
		char *colon = strchr(t, ':');
		if (colon && !indented) {
			*colon      = 0;
			char *key   = t;
			char *value = str_trim(colon + 1);
			bool  known = true;
			if (!it) {
				if (!strcmp(key, "id")) L->id = xstrdup(value);
				else if (!strcmp(key, "title")) L->title = xstrdup(value);
				else if (!strcmp(key, "summary")) L->summary = xstrdup(value);
				else if (!strcmp(key, "minutes")) L->minutes = atoi(value);
				else if (!strcmp(key, "see")) {
					free(L->see);
					L->see = xstrdup(value);
				} else known = false;
			} else if (!strcmp(key, "q") || !strcmp(key, "text")) {
				field_append(&it->text, value, it->text != NULL);
				cur = &it->text;
			} else if (!strcmp(key, "title")) {
				free(it->title);
				it->title = xstrdup(value);
				cur       = &it->title;
			} else if (!strcmp(key, "hint")) {
				str_list_add(&it->hints, &it->nhints, value);
				cur = &it->hints[it->nhints - 1];
			} else if (!strcmp(key, "why")) {
				field_append(&it->why, value, it->why != NULL);
				cur = &it->why;
			} else if (!strcmp(key, "see")) {
				free(it->see);
				it->see = xstrdup(value);
				cur     = NULL;
			} else if (!strcmp(key, "answer")) {
				free(it->answer);
				it->answer = xstrdup(value);
				cur        = NULL;
			} else if (!strcmp(key, "lab")) {
				it->lab = lab_find(value);
				if (!it->lab) content_errors_add(errs, file, lineno, "unknown lab '%s'", value);
				cur = NULL;
			} else if (!strcmp(key, "level")) {
				it->level = atoi(value);
				cur       = NULL;
			} else if (!strcmp(key, "tolerance")) {
				char *err = NULL;
				if (!expr_eval_const(value, &it->tolerance, &err) || it->tolerance <= 0) {
					content_errors_add(errs, file, lineno, "tolerance must be a positive number");
				}
				free(err);
				cur = NULL;
			} else if (!strcmp(key, "solution")) {
				in_solution = true;
				if (*value) str_list_add(&it->steps, &it->nsteps, value);
				cur = it->nsteps ? &it->steps[it->nsteps - 1] : NULL;
			} else if (!strcmp(key, "figure")) {
				if (it->figure) content_errors_add(errs, file, lineno, "only one figure per item");
				else {
					it->figure         = xcalloc(1, sizeof(Figure));
					it->figure->height = 420;
				}
				in_figure = true;
				cur       = NULL;
			} else {
				known = false;
			}
			if (known) {
				blank = false;
				continue;
			}
			*colon = ':'; /* not a key after all: treat as text */
		}

		if (!it) {
			content_errors_add(errs, file, lineno, "text outside of an item (start one with '== read', '== choice', ...)");
			continue;
		}

		/* list entries */
		if (t[0] == '-' && t[1] == ' ' && !indented) {
			char *v = str_trim(t + 2);
			if ((it->kind == ITEM_CHOICE || it->kind == ITEM_ASK) && (str_starts_with(v, "[x]") || str_starts_with(v, "[X]") || str_starts_with(v, "[ ]"))) {
				it->choices = xrealloc(it->choices, (size_t) (it->nchoices + 1) * sizeof(Choice));
				Choice *c   = &it->choices[it->nchoices++];
				c->correct  = v[1] != ' ';
				c->text     = xstrdup(str_trim(v + 3));
				cur         = &c->text;
			} else if (it->kind == ITEM_STEPS || in_solution) {
				str_list_add(&it->steps, &it->nsteps, v);
				cur = &it->steps[it->nsteps - 1];
			} else {
				/* a bullet inside the body text */
				char *b = xasprintf("- %s", v);
				field_append(&it->text, b, true);
				free(b);
				cur = &it->text;
			}
			blank = false;
			continue;
		}

		if (indented && cur) {
			field_append(cur, t, blank);
		} else {
			/* plain paragraph text belongs to the card body / question */
			bool para = blank || (it->text && cur != &it->text);
			field_append(&it->text, t, para);
			cur = &it->text;
		}
		blank = false;
	}
	free(buf);

	if (!L->id) content_errors_add(errs, file, 0, "missing 'id:'");
	if (!L->title) content_errors_add(errs, file, 0, "missing 'title:'");
	if (L->nitems == 0) content_errors_add(errs, file, 0, "lesson has no items");
	for (int i = 0; i < L->nitems; i++) {
		validate_item(&L->items[i], i, file, errs);
		for (int j = 0; j < i; j++)
			if (!strcmp(L->items[i].id, L->items[j].id))
				content_errors_add(errs, file, L->items[i].line, "duplicate item id '%s'", L->items[i].id);
	}
	if (!L->id) L->id = xstrdup("?");
	if (!L->title) L->title = xstrdup("?");
	return !errs || errs->n == errs_before;
}

/* ---- courses -------------------------------------------------------------------- */

void course_free(Course *c)
{
	for (int i = 0; i < c->nlessons; i++) lesson_free(&c->lessons[i]);
	free(c->lessons);
	for (int i = 0; i < c->nunits; i++) {
		free(c->units[i].title);
		for (int k = 0; k < LANG_COUNT; k++) free(c->units[i].tr_title[k]);
	}
	free(c->units);
	for (int k = 0; k < LANG_COUNT; k++) {
		free(c->tr_title[k]);
		free(c->tr_subtitle[k]);
	}
	free(c->id);
	free(c->title);
	free(c->subtitle);
	free(c->dir);
	memset(c, 0, sizeof *c);
}

/* ---- translations ------------------------------------------------------------------ */

/* A translation must be the same lesson in other words: same items, same
 * answers, same number of options, steps and hints, so that progress, grading
 * and the place kept for the solution do not depend on the language. */
static void translation_check(const Lesson *L, const Lesson *T, const char *file, ContentErrors *errs)
{
	if (!L->see != !T->see || (L->see && strcmp(L->see, T->see)))
		content_errors_add(errs, file, 0, "'see:' must be the same as in the English lesson");
	if (strcmp(L->id, T->id)) content_errors_add(errs, file, 0, "id '%s' differs from the English lesson ('%s')", T->id, L->id);
	if (L->nitems != T->nitems) {
		content_errors_add(errs, file, 0, "%d items, the English lesson has %d", T->nitems, L->nitems);
		return;
	}
	for (int i = 0; i < L->nitems; i++) {
		const Item *a = &L->items[i], *b = &T->items[i];
		int         ln = b->line;
		if (a->kind != b->kind) {
			content_errors_add(errs, file, ln, "item %d is '%s', the English one is '%s'", i + 1, item_kind_name(b->kind), item_kind_name(a->kind));
			continue;
		}
		if (strcmp(a->id, b->id)) content_errors_add(errs, file, ln, "item id '%s' differs from the English one ('%s')", b->id, a->id);
		if (a->nchoices != b->nchoices) content_errors_add(errs, file, ln, "%d options, the English item has %d", b->nchoices, a->nchoices);
		else
			for (int k = 0; k < a->nchoices; k++)
				if (a->choices[k].correct != b->choices[k].correct)
					content_errors_add(errs, file, ln, "option %d: '[x]' must match the English item", k + 1);
		if (a->nsteps != b->nsteps) content_errors_add(errs, file, ln, "%d steps, the English item has %d", b->nsteps, a->nsteps);
		if (a->nhints != b->nhints) content_errors_add(errs, file, ln, "%d hints, the English item has %d", b->nhints, a->nhints);
		if (!a->why != !b->why) content_errors_add(errs, file, ln, "'why:' must be there exactly when the English item has one");
		if (!a->figure != !b->figure) content_errors_add(errs, file, ln, "'figure:' must be there exactly when the English item has one");
		if (!a->see != !b->see || (a->see && strcmp(a->see, b->see)))
			content_errors_add(errs, file, ln, "'see:' must be the same as in the English item");
		if (a->kind == ITEM_NUMBER && (a->answer_value != b->answer_value || a->tolerance != b->tolerance))
			content_errors_add(errs, file, ln, "answer or tolerance differs from the English item");
		if (a->lab != b->lab || a->level != b->level) content_errors_add(errs, file, ln, "'lab:' and 'level:' must be the same as in the English item");
	}
}

/* `dir/name.lesson` -> `dir/name.<code>.lesson` */
static char *translated_path(const char *path, const char *code)
{
	size_t n = strlen(path);
	if (n > 7 && !strcmp(path + n - 7, ".lesson")) return xasprintf("%.*s.%s.lesson", (int) (n - 7), path, code);
	return xasprintf("%s.%s", path, code);
}

static void lesson_load_translations(Lesson *L, ContentErrors *errs)
{
	for (int lang = 1; lang < LANG_COUNT; lang++) {
		char *tpath = translated_path(L->path, LANG_CODES[lang]);
		char *text  = file_read_all(tpath, NULL);
		if (text) {
			Lesson *T = xcalloc(1, sizeof *T);
			int     before = errs ? errs->n : 0;
			lesson_parse(T, text, tpath, errs);
			translation_check(L, T, tpath, errs);
			T->path = xstrdup(tpath);
			if (errs && errs->n > before) { /* a broken translation is not used */
				lesson_free(T);
				free(T);
			} else {
				L->tr[lang] = T;
			}
			free(text);
		}
		free(tpath);
	}
}

/* course.<code>.txt: title, subtitle and the unit names, in the same order. */
static void course_load_translations(Course *C, ContentErrors *errs)
{
	for (int lang = 1; lang < LANG_COUNT; lang++) {
		char *name = xasprintf("course.%s.txt", LANG_CODES[lang]);
		char *path = path_join(C->dir, name);
		free(name);
		char *text = file_read_all(path, NULL);
		int   unit = 0, ln = 0;
		char *save = NULL;
		for (char *line = text; line; line = save) {
			save = strchr(line, '\n');
			if (save) *save++ = 0;
			ln++;
			char *t = str_trim(line);
			if (!*t || t[0] == '#') continue;
			char *colon = strchr(t, ':');
			if (!colon) {
				content_errors_add(errs, path, ln, "expected 'key: value'");
				continue;
			}
			*colon      = 0;
			char *key   = str_trim(t);
			char *value = str_trim(colon + 1);
			if (!strcmp(key, "title")) {
				free(C->tr_title[lang]);
				C->tr_title[lang] = xstrdup(value);
			} else if (!strcmp(key, "subtitle")) {
				free(C->tr_subtitle[lang]);
				C->tr_subtitle[lang] = xstrdup(value);
			} else if (!strcmp(key, "unit")) {
				if (unit < C->nunits) C->units[unit].tr_title[lang] = xstrdup(value);
				unit++;
			} else if (strcmp(key, "id") && strcmp(key, "lesson")) {
				content_errors_add(errs, path, ln, "unknown key '%s'", key);
			}
		}
		if (text && unit != C->nunits) content_errors_add(errs, path, 0, "%d units, course.txt has %d", unit, C->nunits);
		free(text);
		free(path);
	}
}

const Lesson *lesson_in(const Lesson *l, Lang lang)
{
	return lang > LANG_EN && lang < LANG_COUNT && l->tr[lang] ? l->tr[lang] : l;
}
bool lesson_has(const Lesson *l, Lang lang) { return lang == LANG_EN || (lang < LANG_COUNT && l->tr[lang]); }
const char *course_title_in(const Course *c, Lang lang)
{
	return lang > LANG_EN && lang < LANG_COUNT && c->tr_title[lang] ? c->tr_title[lang] : c->title;
}
const char *course_subtitle_in(const Course *c, Lang lang)
{
	return lang > LANG_EN && lang < LANG_COUNT && c->tr_subtitle[lang] ? c->tr_subtitle[lang] : c->subtitle;
}
const char *unit_title_in(const Unit *u, Lang lang)
{
	return lang > LANG_EN && lang < LANG_COUNT && u->tr_title[lang] ? u->tr_title[lang] : u->title;
}

bool course_load(Course *C, const char *dir, ContentErrors *errs)
{
	memset(C, 0, sizeof *C);
	int   before = errs ? errs->n : 0;
	char *path   = path_join(dir, "course.txt");
	char *text   = file_read_all(path, NULL);
	if (!text) {
		content_errors_add(errs, path, 0, "cannot read");
		free(path);
		return false;
	}
	C->dir     = xstrdup(dir);
	char *save = NULL;
	int   ln   = 0;
	for (char *line = text; line; line = save) {
		save = strchr(line, '\n');
		if (save) *save++ = 0;
		ln++;
		char *t = str_trim(line);
		if (!*t || t[0] == '#') continue;
		char *colon = strchr(t, ':');
		if (!colon) {
			content_errors_add(errs, path, ln, "expected 'key: value'");
			continue;
		}
		*colon      = 0;
		char *key   = str_trim(t);
		char *value = str_trim(colon + 1);
		if (!strcmp(key, "id")) C->id = xstrdup(value);
		else if (!strcmp(key, "title")) C->title = xstrdup(value);
		else if (!strcmp(key, "subtitle")) C->subtitle = xstrdup(value);
		else if (!strcmp(key, "order")) C->order = atoi(value);
		else if (!strcmp(key, "kind")) {
			if (!strcmp(value, "short")) C->kind = COURSE_SHORT;
			else if (!strcmp(value, "check")) C->kind = COURSE_CHECK;
			else if (strcmp(value, "full")) content_errors_add(errs, path, ln, "unknown kind '%s' (full, short, check)", value);
		} else if (!strcmp(key, "unit")) {
			C->units = xrealloc(C->units, (size_t) (C->nunits + 1) * sizeof(Unit));
			Unit u   = { .title = xstrdup(value), .first = C->nlessons };
			C->units[C->nunits++] = u;
		} else if (!strcmp(key, "lesson")) {
			if (C->nunits == 0) {
				content_errors_add(errs, path, ln, "'lesson:' before any 'unit:'");
				continue;
			}
			char *lpath = path_join(dir, value);
			char *ltext = file_read_all(lpath, NULL);
			if (!ltext) {
				content_errors_add(errs, path, ln, "cannot read lesson '%s'", value);
				free(lpath);
				continue;
			}
			C->lessons = xrealloc(C->lessons, (size_t) (C->nlessons + 1) * sizeof(Lesson));
			Lesson *L  = &C->lessons[C->nlessons];
			lesson_parse(L, ltext, lpath, errs);
			L->path = lpath;
			free(ltext);
			lesson_load_translations(L, errs);
			for (int j = 0; j < C->nlessons; j++)
				if (!strcmp(C->lessons[j].id, L->id)) content_errors_add(errs, lpath, 0, "duplicate lesson id '%s'", L->id);
			C->nlessons++;
			C->units[C->nunits - 1].count++;
		} else {
			content_errors_add(errs, path, ln, "unknown key '%s'", key);
		}
	}
	free(text);
	if (!C->id) content_errors_add(errs, path, 0, "missing 'id:'");
	if (!C->title) content_errors_add(errs, path, 0, "missing 'title:'");
	if (!C->id) C->id = xstrdup("?");
	if (!C->title) C->title = xstrdup("?");
	course_load_translations(C, errs);
	free(path);
	return !errs || errs->n == before;
}

static int cmp_course(const void *a, const void *b)
{
	const Course *x = a, *y = b;
	return x->order != y->order ? (x->order > y->order) - (x->order < y->order) : strcmp(x->dir, y->dir);
}

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *) a, *(char *const *) b); }

bool library_load(Library *lib, const char *root, ContentErrors *errs)
{
	memset(lib, 0, sizeof *lib);
	DIR *d = opendir(root);
	if (!d) {
		content_errors_add(errs, root, 0, "cannot open content folder");
		return false;
	}
	char         **names = NULL;
	int            n     = 0;
	struct dirent *de;
	while ((de = readdir(d))) {
		if (de->d_name[0] == '.') continue;
		char *dir = path_join(root, de->d_name);
		char *ct  = path_join(dir, "course.txt");
		if (file_exists(ct)) str_list_add(&names, &n, dir);
		free(ct);
		free(dir);
	}
	closedir(d);
	qsort(names, (size_t) n, sizeof(char *), cmp_str); /* stable order: folder names */
	bool ok = true;
	for (int i = 0; i < n; i++) {
		lib->courses = xrealloc(lib->courses, (size_t) (lib->ncourses + 1) * sizeof(Course));
		ok &= course_load(&lib->courses[lib->ncourses++], names[i], errs);
		free(names[i]);
	}
	free(names);
	if (lib->ncourses) qsort(lib->courses, (size_t) lib->ncourses, sizeof(Course), cmp_course);
	/* every "see:" must name a lesson that exists */
	for (int ci = 0; ci < lib->ncourses; ci++)
		for (int li = 0; li < lib->courses[ci].nlessons; li++) {
			const Lesson *L = &lib->courses[ci].lessons[li];
			int           c, l;
			if (L->see && !library_find(lib, L->see, &c, &l)) {
				content_errors_add(errs, L->path, 0, "see: no lesson '%s' (write course-id/lesson-id)", L->see);
				ok = false;
			}
			for (int k = 0; k < L->nitems; k++)
				if (L->items[k].see && !library_find(lib, L->items[k].see, &c, &l)) {
					content_errors_add(errs, L->path, L->items[k].line, "see: no lesson '%s' (write course-id/lesson-id)", L->items[k].see);
					ok = false;
				}
		}
	return ok;
}

bool library_find(const Library *lib, const char *ref, int *course, int *lesson)
{
	const char *slash = ref ? strchr(ref, '/') : NULL;
	if (!slash) return false;
	size_t n = (size_t) (slash - ref);
	for (int ci = 0; ci < lib->ncourses; ci++) {
		const Course *c = &lib->courses[ci];
		if (strlen(c->id) != n || strncmp(c->id, ref, n)) continue;
		for (int li = 0; li < c->nlessons; li++)
			if (!strcmp(c->lessons[li].id, slash + 1)) {
				*course = ci;
				*lesson = li;
				return true;
			}
	}
	return false;
}

const char *item_see(const Lesson *l, const Item *it)
{
	if (it && it->see) return it->see;
	return l ? l->see : NULL;
}

void library_remove_kind(Library *lib, CourseKind kind)
{
	int n = 0;
	for (int i = 0; i < lib->ncourses; i++) {
		if (lib->courses[i].kind == kind) course_free(&lib->courses[i]);
		else lib->courses[n++] = lib->courses[i];
	}
	lib->ncourses = n;
}

void library_free(Library *lib)
{
	for (int i = 0; i < lib->ncourses; i++) course_free(&lib->courses[i]);
	free(lib->courses);
	memset(lib, 0, sizeof *lib);
}

bool item_check_number(const Item *it, const char *input)
{
	double v;
	if (!expr_eval_const(input, &v, NULL)) return false;
	return fabs(v - it->answer_value) <= it->tolerance + 1e-12;
}
