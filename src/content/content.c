/* content.c - parser for course.txt and .lesson files. See docs/content-format.md. */
#include "content.h"
#include "../gfx/richtext.h"

#include <dirent.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
	static const char *names[] = { "read", "steps", "choice", "number", "write" };
	return names[k];
}

bool item_is_exercise(const Item *it) { return it->kind == ITEM_CHOICE || it->kind == ITEM_NUMBER || it->kind == ITEM_WRITE; }

/* ---- figures ------------------------------------------------------------------ */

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
	} else if (!strcmp(cmd, "line") || !strcmp(cmd, "residuals")) {
		if (!parse_doubles(args, v, 2, &n) || n != 2) {
			content_errors_add(errs, file, lineno, "figure: '%s INTERCEPT SLOPE' expected", cmd);
			return;
		}
		c.kind = cmd[0] == 'l' ? FIG_LINE : FIG_RESIDUALS;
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
}

void lesson_free(Lesson *l)
{
	for (int i = 0; i < l->nitems; i++) item_free(&l->items[i]);
	free(l->items);
	free(l->id);
	free(l->title);
	free(l->summary);
	free(l->path);
	memset(l, 0, sizeof *l);
}

static bool parse_kind(const char *s, ItemKind *k)
{
	for (int i = ITEM_READ; i <= ITEM_WRITE; i++)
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
	}
	check_text(it->title, "title", file, ln, errs);
	check_text(it->text, "text", file, ln, errs);
	check_text(it->why, "why", file, ln, errs);
	for (int i = 0; i < it->nsteps; i++) check_text(it->steps[i], "step", file, ln, errs);
	for (int i = 0; i < it->nchoices; i++) check_text(it->choices[i].text, "choice", file, ln, errs);
	for (int i = 0; i < it->nhints; i++) check_text(it->hints[i], "hint", file, ln, errs);
	if (it->figure && it->figure->xmin >= it->figure->xmax)
		content_errors_add(errs, file, ln, "figure needs 'axes xmin xmax ymin ymax'");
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
				content_errors_add(errs, file, lineno, "unknown item kind '%s' (read, steps, choice, number, write)", rest);
				it = NULL;
				continue;
			}
			L->items = xrealloc(L->items, (size_t) (L->nitems + 1) * sizeof(Item));
			it       = &L->items[L->nitems++];
			memset(it, 0, sizeof *it);
			it->kind    = k;
			it->line    = lineno;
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
				else known = false;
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
			} else if (!strcmp(key, "answer")) {
				free(it->answer);
				it->answer = xstrdup(value);
				cur        = NULL;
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
			if (it->kind == ITEM_CHOICE && (str_starts_with(v, "[x]") || str_starts_with(v, "[X]") || str_starts_with(v, "[ ]"))) {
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
	for (int i = 0; i < c->nunits; i++) free(c->units[i].title);
	free(c->units);
	free(c->id);
	free(c->title);
	free(c->subtitle);
	free(c->dir);
	memset(c, 0, sizeof *c);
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
		else if (!strcmp(key, "unit")) {
			C->units = xrealloc(C->units, (size_t) (C->nunits + 1) * sizeof(Unit));
			Unit u   = { xstrdup(value), C->nlessons, 0 };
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
	free(path);
	return !errs || errs->n == before;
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
	return ok;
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
