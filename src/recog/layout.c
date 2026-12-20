/*
 * layout.c - from recognised symbols on the page to LaTeX.
 *
 * The 2-D structure is read in three passes over a set of items:
 *   1. fraction bars (widest first) take what is written just above and
 *      below them; big operators (sum) take their limits;
 *   2. square roots take what is written under them;
 *   3. what is left is read left to right as a line: an item clearly higher
 *      (lower) than the symbol before it, and smaller, starts a superscript
 *      (subscript).
 * Each pass parses the items it takes recursively, so nesting works.
 *
 * "Higher" needs to know where each symbol sits on its line: an x sits
 * between the baseline and the x-height, a 2 goes up to the cap height, a y
 * goes below the baseline, a + is centred. A small table (shape_of) gives
 * these proportions so that every item gets a baseline and a size.
 */
#include "recog.h"
#include "recog_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/util.h"

typedef enum {
	T_BASE,     /* letters, digits, closing brackets, compounds: can carry scripts */
	T_CENTERED, /* operators and relations: on the math axis, size says nothing */
	T_OPEN,     /* opening brackets */
	T_LOW,      /* . , */
	T_PRIME,
} Kind;

typedef struct {
	char *tex;
	Kind  kind;
	int   cls;  /* classifier class, -1 for compounds */
	float x0, y0, x1, y1;
	float base; /* baseline y */
	float unit; /* height of a digit at this size, 0 if unknown */
	bool  used;
} Item;

typedef struct {
	float top, bot; /* extent above / below the baseline, in digit heights */
	Kind  kind;
} Shape;

static bool is_one_of(const char *s, const char *const *list)
{
	for (; *list; list++)
		if (!strcmp(s, *list)) return true;
	return false;
}

static Shape shape_of(const char *n)
{
	static const char *const small[] = { "a", "c", "e", "m", "n", "o", "r", "s", "u", "v", "w", "x", "z",
		                             "\\alpha", "\\pi", "\\sigma", "\\infty", NULL };
	static const char *const desc[] = { "g", "p", "q", "y", "\\gamma", "\\mu", NULL };
	static const char *const centered[] = { "+", "-", "=", "\\times", "\\div", "\\pm", "<", ">", "\\leq",
		                                "\\geq", "\\neq", "\\rightarrow", "\\in", "\\ldots", NULL };
	static const char *const open[] = { "(", "[", "\\{", NULL };
	static const char *const close[] = { ")", "]", "\\}", "|", NULL };
	if (is_one_of(n, small)) return (Shape){ 0.6f, 0, T_BASE };
	if (is_one_of(n, desc)) return (Shape){ 0.6f, 0.35f, T_BASE };
	if (is_one_of(n, centered)) return (Shape){ 0, 0, T_CENTERED };
	if (is_one_of(n, open)) return (Shape){ 1.1f, 0.25f, T_OPEN };
	if (is_one_of(n, close)) return (Shape){ 1.1f, 0.25f, T_BASE };
	if (!strcmp(n, "f") || !strcmp(n, "\\beta")) return (Shape){ 1, 0.35f, T_BASE };
	if (!strcmp(n, "j")) return (Shape){ 0.85f, 0.35f, T_BASE };
	if (!strcmp(n, "i") || !strcmp(n, "t")) return (Shape){ 0.85f, 0, T_BASE };
	if (!strcmp(n, ".") || !strcmp(n, ",")) return (Shape){ 0, 0, T_LOW };
	if (!strcmp(n, "\\prime")) return (Shape){ 0, 0, T_PRIME };
	if (!strcmp(n, "\\int")) return (Shape){ 1.4f, 0.4f, T_BASE };
	if (!strcmp(n, "\\sum")) return (Shape){ 1.2f, 0.2f, T_BASE };
	if (!strcmp(n, "\\sqrt")) return (Shape){ 1.1f, 0.05f, T_BASE };
	return (Shape){ 1, 0, T_BASE }; /* digits, capitals, ascenders */
}

static float cx(const Item *it) { return (it->x0 + it->x1) / 2; }
static float cy(const Item *it) { return (it->y0 + it->y1) / 2; }
/* centre of the x-height band: where a + would sit next to this item */
static float axis(const Item *it) { return it->unit > 0 ? it->base - it->unit * 0.35f : cy(it); }

static void item_set_shape(Item *it)
{
	Shape sh = shape_of(recog_class_name(it->cls));
	it->kind = sh.kind;
	float h  = it->y1 - it->y0;
	if (sh.top + sh.bot > 0) {
		it->unit = h / (sh.top + sh.bot);
		it->base = it->y1 - sh.bot * it->unit;
	} else {
		it->unit = 0;
		it->base = it->y1;
	}
}

static char *parse(Item *items, int n, float ref);

/* Copy the items selected by mask into a new array and parse them. */
static char *parse_subset(Item *items, int n, const bool *mask, float ref)
{
	Item *sub = xcalloc((size_t) (n ? n : 1), sizeof(Item));
	int   m   = 0;
	for (int i = 0; i < n; i++)
		if (mask[i]) {
			sub[m]     = items[i];
			sub[m].tex = xstrdup(items[i].tex);
			sub[m].used = false;
			m++;
		}
	char *s = parse(sub, m, ref);
	for (int i = 0; i < m; i++) free(sub[i].tex);
	free(sub);
	return s;
}

static bool is_sym(const Item *it, const char *name) { return it->cls >= 0 && !strcmp(recog_class_name(it->cls), name); }

static float x_overlap(const Item *a, const Item *b)
{
	float lo = a->x0 > b->x0 ? a->x0 : b->x0, hi = a->x1 < b->x1 ? a->x1 : b->x1;
	return hi - lo;
}

/* Two stacked minus signs are an equals sign. */
static void merge_equals(Item *items, int n, float ref)
{
	for (int i = 0; i < n; i++) {
		if (items[i].used || !is_sym(&items[i], "-")) continue;
		for (int j = 0; j < n; j++) {
			if (j == i || items[j].used || !is_sym(&items[j], "-")) continue;
			float w = fminf(items[i].x1 - items[i].x0, items[j].x1 - items[j].x0);
			float gap = items[j].y0 - items[i].y1;
			if (gap < -ref * 0.1f || gap > ref * 0.6f) continue;
			if (x_overlap(&items[i], &items[j]) < w * 0.6f) continue;
			float lw = fmaxf(items[i].x1 - items[i].x0, items[j].x1 - items[j].x0);
			if (w < lw * 0.6f) continue;
			free(items[i].tex);
			items[i].tex = xstrdup("=");
			items[i].cls = -1;
			items[i].kind = T_CENTERED;
			items[i].x0  = fminf(items[i].x0, items[j].x0);
			items[i].x1  = fmaxf(items[i].x1, items[j].x1);
			items[i].y1  = items[j].y1;
			items[j].used = true;
			break;
		}
	}
}

/* Pass 1: fractions (and limits of a sum). */
static void take_fractions(Item *items, int n, float ref)
{
	for (;;) {
		int   bar = -1;
		float bw  = 0;
		for (int i = 0; i < n; i++) {
			if (items[i].used || !is_sym(&items[i], "-")) continue;
			float w = items[i].x1 - items[i].x0;
			if (w > bw) {
				bw  = w;
				bar = i;
			}
		}
		if (bar < 0) return;
		Item *b     = &items[bar];
		bool *above = xcalloc((size_t) n, sizeof(bool));
		bool *below = xcalloc((size_t) n, sizeof(bool));
		int   na = 0, nb = 0;
		float by = cy(b);
		float reach = fmaxf(ref * 1.6f, bw * 0.6f);
		for (int i = 0; i < n; i++) {
			Item *it = &items[i];
			if (i == bar || it->used) continue;
			float w = it->x1 - it->x0;
			if (x_overlap(it, b) < fmaxf(w * 0.5f, 1e-6f) && !(cx(it) > b->x0 && cx(it) < b->x1)) continue;
			if (it->y1 <= by + ref * 0.15f && by - it->y1 < reach) {
				above[i] = true;
				na++;
			} else if (it->y0 >= by - ref * 0.15f && it->y0 - by < reach) {
				below[i] = true;
				nb++;
			}
		}
		/* a minus sign under or over something small is still a minus */
		bool frac = na > 0 && nb > 0 && bw > ref * 0.5f;
		if (frac) {
			char *num = parse_subset(items, n, above, ref);
			char *den = parse_subset(items, n, below, ref);
			for (int i = 0; i < n; i++)
				if (above[i] || below[i]) {
					items[i].used = true;
					if (items[i].y0 < b->y0) b->y0 = items[i].y0;
					if (items[i].y1 > b->y1) b->y1 = items[i].y1;
					if (items[i].x0 < b->x0) b->x0 = items[i].x0;
					if (items[i].x1 > b->x1) b->x1 = items[i].x1;
				}
			free(b->tex);
			b->tex  = xasprintf("\\frac{%s}{%s}", num, den);
			b->cls  = -1;
			b->kind = T_BASE;
			b->base = by + ref * 0.35f; /* the bar is on the math axis */
			b->unit = ref;
			free(num);
			free(den);
		} else {
			b->cls = -2; /* a plain minus: do not look at it again */
		}
		free(above);
		free(below);
	}
}

/* Add to a limit row the items beside it (same height, small gap). */
static void grow_row(Item *items, int n, bool *row, int op, float ref)
{
	for (bool grew = true; grew;) {
		grew = false;
		float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
		bool  any = false;
		for (int j = 0; j < n; j++)
			if (row[j]) {
				any = true;
				x0  = fminf(x0, items[j].x0);
				x1  = fmaxf(x1, items[j].x1);
				y0  = fminf(y0, items[j].y0);
				y1  = fmaxf(y1, items[j].y1);
			}
		if (!any) return;
		for (int j = 0; j < n; j++) {
			Item *it = &items[j];
			if (row[j] || it->used || j == op) continue;
			float c = cy(it);
			if (c < y0 || c > y1) continue;
			if (it->x1 < x0 - ref * 0.6f || it->x0 > x1 + ref * 0.6f) continue;
			row[j] = grew = true;
		}
	}
}

/* Pass 2: square roots and the limits of sums and integrals. */
static void take_roots(Item *items, int n, float ref)
{
	for (int i = 0; i < n; i++) {
		Item *r = &items[i];
		if (r->used) continue;
		bool root = is_sym(r, "\\sqrt"), sum = is_sym(r, "\\sum") || is_sym(r, "\\int");
		if (!root && !sum) continue;
		bool *in  = xcalloc((size_t) n, sizeof(bool));
		bool *up  = xcalloc((size_t) n, sizeof(bool));
		int   cnt = 0, cup = 0;
		float w   = r->x1 - r->x0;
		for (int j = 0; j < n; j++) {
			Item *it = &items[j];
			if (j == i || it->used) continue;
			if (root) {
				if (cx(it) > r->x0 + fminf(w * 0.25f, ref * 0.5f) && cx(it) < r->x1 + ref * 0.2f && cy(it) > r->y0 && cy(it) < r->y1) {
					in[j] = true;
					cnt++;
				}
			} else if (x_overlap(it, r) > (it->x1 - it->x0) * 0.5f) {
				if (it->y0 >= r->y1 - ref * 0.1f && it->y0 - r->y1 < ref) {
					in[j] = true; /* lower limit */
					cnt++;
				} else if (it->y1 <= r->y0 + ref * 0.1f && r->y0 - it->y1 < ref) {
					up[j] = true;
					cup++;
				}
			}
		}
		if (sum) { /* a limit is a row: take its neighbours too (i = 1 is wider than the sum) */
			grow_row(items, n, in, i, ref);
			grow_row(items, n, up, i, ref);
		}
		char *a = parse_subset(items, n, in, ref);
		char *b = parse_subset(items, n, up, ref);
		char *t;
		if (root)
			t = xasprintf("\\sqrt{%s}", a);
		else
			t = xasprintf("%s%s%s%s%s%s%s", recog_class_name(r->cls), cnt ? "_{" : "", a, cnt ? "}" : "", cup ? "^{" : "", b, cup ? "}" : "");
		for (int j = 0; j < n; j++)
			if (in[j] || up[j]) {
				items[j].used = true;
				if (items[j].x1 > r->x1) r->x1 = items[j].x1;
				if (!root && items[j].y0 < r->y0) r->y0 = items[j].y0;
				if (!root && items[j].y1 > r->y1) r->y1 = items[j].y1;
			}
		free(r->tex);
		r->tex  = t;
		r->cls  = -1;
		r->kind = T_BASE;
		free(a);
		free(b);
		free(in);
		free(up);
	}
}

static int cmp_x(const void *a, const void *b)
{
	const Item *p = *(Item *const *) a, *q = *(Item *const *) b;
	return (p->x0 > q->x0) - (p->x0 < q->x0);
}

static void append(char **s, const char *t)
{
	char *u = xasprintf("%s%s", *s, t);
	free(*s);
	*s = u;
}

/* Turn runs of letters into function names (\sin x). */
static char *functions(char *s)
{
	static const char *const names[] = { "sin", "cos", "tan", "log", "lim", "ln", "exp", NULL };
	for (const char *const *f = names; *f; f++) {
		char *p;
		size_t len = strlen(*f);
		while ((p = strstr(s, *f)) != NULL) {
			if (p > s && p[-1] == '\\') break; /* already a command */
			*p = '\0';
			char *u = xasprintf("%s\\%s %s", s, *f, p + len);
			free(s);
			s = u;
		}
	}
	return s;
}

static bool is_command(const char *t) { return t[0] == '\\' && t[1] >= 'A' && strchr(t, '{') == NULL; }

/* Tuning of the line reader, in units of the base symbol's digit height
 * (found by tools/recog/eval.c on CROHME expressions). */
static float P_SUP = 0.20f;   /* a superscript's centre is this much above the base's */
static float P_SUB = 0.30f;   /* a subscript's centre is this much below */
static float P_SMALL = 1.10f; /* scripts are smaller than their base */
static float P_LINE = 0.25f;  /* and off the line by this much (line digit height) */

static float P_TINY = 0.50f;  /* a letter or digit this small next to its base is a script */

void recog_layout_tune(const float *p)
{
	P_TINY  = p[4];
	P_SUP   = p[0];
	P_SUB   = p[1];
	P_SMALL = p[2];
	P_LINE  = p[3];
}

/* Where scripts of b are measured from: its axis and size. An integral
 * sign is tall: its scripts sit at its top and bottom ends. */
static void script_frame(const Item *b, float lunit, float *ab, float *ub)
{
	if (is_sym(b, "\\int")) {
		*ab = cy(b);
		*ub = (b->y1 - b->y0) * 0.5f;
		return;
	}
	*ub = b->unit > 0 ? b->unit : lunit;
	*ab = axis(b);
}

static float item_axis(const Item *it) { return it->kind == T_CENTERED || it->kind == T_LOW ? cy(it) : axis(it); }

/* Pass 3: the line. */
static char *read_line(Item **v, int m, float ref)
{
	char *out  = xstrdup("");
	int   base = -1; /* index in v of the item that takes scripts */
	/* where the line runs: its axis and digit height, followed as we read */
	float laxis = 0, lunit = ref;
	bool  lknown = false;
	for (int i = 0; i < m; i++) {
		Item *it = v[i];
		if (it->used) continue;
		if (!lknown && it->kind != T_LOW && it->kind != T_PRIME) {
			laxis  = item_axis(it);
			lunit  = it->unit > 0 ? it->unit : ref;
			lknown = true;
		}
		int dir = 0;
		if (it->kind == T_PRIME && base >= 0) dir = 1;
		/* a dot level with the operators is a multiplication dot */
		if (it->kind == T_LOW && lknown && !strcmp(it->tex, ".") && cy(it) < laxis + lunit * 0.2f &&
		    cy(it) > laxis - lunit * 0.5f) {
			free(it->tex);
			it->tex  = xstrdup("\\cdot");
			it->kind = T_CENTERED;
		}
		if (base >= 0 && !dir && it->kind != T_LOW) {
			Item *b = v[base];
			float ub, ab, line;
			script_frame(b, lunit, &ab, &ub);
			float ai      = item_axis(it);
			bool  smaller = it->unit <= 0 || it->unit < ub * P_SMALL;
			bool  is_int  = is_sym(b, "\\int");
			/* an operator is a script only when far off the line (x^{-1}) */
			line = it->kind == T_CENTERED ? 0.6f : is_int ? 0 : P_LINE;
			if (smaller && ai < ab - ub * P_SUP && ai < laxis - lunit * line && (is_int || it->y1 < b->base))
				dir = 1;
			else if (smaller && ai > ab + ub * P_SUB && ai > laxis + lunit * line && it->y0 > ab)
				dir = -1;
			/* much smaller than its neighbour: a script even if barely raised
			 * or lowered (hands often write x2 for x squared) */
			else if (!is_int && it->kind == T_BASE && it->unit > 0 && it->unit < ub * P_TINY &&
			         it->x0 > b->x0 + (b->x1 - b->x0) * 0.5f)
				dir = cy(it) < b->base - ub * 0.3f ? 1 : -1;
		}
		if (dir) {
			Item *b = v[base];
			float ub, ab;
			script_frame(b, lunit, &ab, &ub);
			bool is_int = is_sym(b, "\\int");
			/* the script: this item and the next ones in the same zone, up to
			 * the first one back on the line */
			Item **sv = xcalloc((size_t) m, sizeof(Item *));
			int    k  = 0;
			for (int j = i; j < m; j++) {
				Item *s = v[j];
				if (s->used) continue;
				float as = item_axis(s);
				bool  on_line = fabsf(as - laxis) < lunit * P_LINE;
				bool  in = dir > 0 ? (as < ab - ub * 0.15f && (is_int || s->y1 < b->base) && !on_line)
				                   : (as > ab + ub * 0.15f && s->y0 > ab && !on_line);
				if (j > i && !in) break;
				sv[k++] = s;
			}
			if (k == 1 && sv[0]->kind == T_PRIME) {
				append(&out, "'");
				sv[0]->used = true;
			} else {
				Item *tmp = xcalloc((size_t) k, sizeof(Item));
				for (int j = 0; j < k; j++) {
					tmp[j]      = *sv[j];
					tmp[j].tex  = xstrdup(sv[j]->tex);
					tmp[j].used = false;
					sv[j]->used = true;
				}
				char *sub = parse(tmp, k, ref * 0.7f);
				for (int j = 0; j < k; j++) free(tmp[j].tex);
				free(tmp);
				char *t = xasprintf("%s{%s}", dir > 0 ? "^" : "_", sub);
				append(&out, t);
				free(t);
				free(sub);
			}
			free(sv);
			continue;
		}
		it->used = true;
		append(&out, it->tex);
		if (is_command(it->tex)) append(&out, " ");
		if (it->kind == T_BASE) {
			base = i;
			/* follow the line (slowly: handwriting drifts) */
			if (it->unit > 0) {
				laxis = laxis * 0.6f + axis(it) * 0.4f;
				lunit = lunit * 0.6f + it->unit * 0.4f;
			}
		} else {
			if (it->kind == T_CENTERED) laxis = laxis * 0.6f + cy(it) * 0.4f;
			base = -1;
		}
	}
	return functions(out);
}

static char *parse(Item *items, int n, float ref)
{
	if (n <= 0) return xstrdup("");
	merge_equals(items, n, ref);
	take_fractions(items, n, ref);
	take_roots(items, n, ref);
	Item **v = xcalloc((size_t) n, sizeof(Item *));
	int    m = 0;
	for (int i = 0; i < n; i++)
		if (!items[i].used) v[m++] = &items[i];
	qsort(v, (size_t) m, sizeof(Item *), cmp_x);
#ifdef RECOG_DEBUG
	for (int i = 0; i < m; i++)
		fprintf(stderr, "  %-10s y %.2f..%.2f x %.2f..%.2f base %.2f unit %.2f axis %.2f\n", v[i]->tex, v[i]->y0, v[i]->y1,
		        v[i]->x0, v[i]->x1, v[i]->base, v[i]->unit, item_axis(v[i]));
#endif
	char *s = read_line(v, m, ref);
	free(v);
	/* trim the trailing space of a final command */
	size_t len = strlen(s);
	while (len && s[len - 1] == ' ') s[--len] = '\0';
	return s;
}

static int cmp_float(const void *a, const void *b)
{
	float x = *(const float *) a, y = *(const float *) b;
	return (x > y) - (x < y);
}

static bool is_digit_cls(int c)
{
	const char *n = recog_class_name(c);
	return n[0] >= '0' && n[0] <= '9' && !n[1];
}

/* The nearest symbol on the same line to the left (dir -1) or right (+1). */
static int neighbour(const RSymbol *sym, int n, int i, int dir, float ref)
{
	int   best = -1;
	float bd   = ref * 1.5f;
	float c    = (sym[i].y0 + sym[i].y1) / 2;
	for (int j = 0; j < n; j++) {
		if (j == i) continue;
		float cj = (sym[j].y0 + sym[j].y1) / 2;
		if (fabsf(cj - c) > ref * 0.6f) continue;
		float gap = dir > 0 ? sym[j].x0 - sym[i].x1 : sym[i].x0 - sym[j].x1;
		if (gap < -ref * 0.2f || gap > bd) continue;
		bd   = gap;
		best = j;
	}
	return best;
}

/* Use the context where the shapes are ambiguous: an o between digits is a
 * zero, an x between two numbers is a times sign. */
static void use_context(RSymbol *sym, int n, float ref)
{
	int x = -1, times = -1;
	for (int k = 0; k < recog_class_count(); k++) {
		if (!strcmp(recog_class_name(k), "x")) x = k;
		if (!strcmp(recog_class_name(k), "\\times")) times = k;
	}
	int bar = -1, one = -1;
	for (int k = 0; k < recog_class_count(); k++) {
		if (!strcmp(recog_class_name(k), "|")) bar = k;
		if (!strcmp(recog_class_name(k), "1")) one = k;
	}
	/* a bar is an absolute value only with a partner bar around something */
	for (int i = 0; i < n; i++) {
		if (sym[i].cls != bar) continue;
		bool paired = false;
		for (int j = 0; j < n && !paired; j++) {
			if (j == i || sym[j].cls != bar) continue;
			float lo = fminf(sym[i].x1, sym[j].x1), hi = fmaxf(sym[i].x0, sym[j].x0);
			for (int k = 0; k < n; k++) {
				float c = (sym[k].x0 + sym[k].x1) / 2;
				const char *nm = recog_class_name(sym[k].cls);
				if (k != i && k != j && c > lo && c < hi && strchr("+-=", nm[0]) == NULL) paired = true;
			}
		}
		if (!paired) sym[i].cls = one;
	}
	for (int i = 0; i < n; i++) {
		RSymbol *s = &sym[i];
		int      l = neighbour(sym, n, i, -1, ref), r = neighbour(sym, n, i, 1, ref);
		bool     dl = l >= 0 && is_digit_cls(sym[l].cls), dr = r >= 0 && is_digit_cls(sym[r].cls);
		if (!is_digit_cls(s->cls) && s->alt >= 0 && is_digit_cls(s->alt) && s->alt_prob > 0.25f && s->alt_prob > s->prob * 0.4f && (dl || dr) &&
		    s->cls != x && s->cls != times) {
			s->cls = s->alt;
		} else if ((s->cls == x && s->alt == times) || (s->cls == times && s->alt == x)) {
			if (s->alt_prob > 0.1f) s->cls = dl && dr ? times : x;
		}
	}
}

char *recog_layout(const RSymbol *in, int n)
{
	if (n <= 0) return xstrdup("");
	RSymbol *sym = xcalloc((size_t) (n ? n : 1), sizeof(RSymbol));
	memcpy(sym, in, sizeof(RSymbol) * (size_t) n);
	{
		float *hh = xcalloc((size_t) (n ? n : 1), sizeof(float));
		for (int i = 0; i < n; i++) hh[i] = sym[i].y1 - sym[i].y0;
		qsort(hh, (size_t) n, sizeof(float), cmp_float);
		use_context(sym, n, n ? hh[n / 2] : 1);
		free(hh);
	}
	Item  *items = xcalloc((size_t) n, sizeof(Item));
	float *hs    = xcalloc((size_t) n, sizeof(float));
	int    nh    = 0;
	for (int i = 0; i < n; i++) {
		Item *it = &items[i];
		it->cls  = sym[i].cls;
		it->x0   = sym[i].x0;
		it->y0   = sym[i].y0;
		it->x1   = sym[i].x1;
		it->y1   = sym[i].y1;
		const char *name = recog_class_name(it->cls);
		if (!strcmp(name, "\\prime"))
			it->tex = xstrdup("'");
		else if (!strcmp(name, "\\sqrt"))
			it->tex = xstrdup("\\sqrt{}");
		else
			it->tex = xstrdup(name);
		item_set_shape(it);
		if (it->unit > 0) hs[nh++] = it->unit;
	}
	float ref = 1;
	if (nh) {
		qsort(hs, (size_t) nh, sizeof(float), cmp_float);
		ref = hs[nh / 2];
	} else {
		ref = fmaxf(items[0].x1 - items[0].x0, items[0].y1 - items[0].y0);
	}
	char *s = parse(items, n, ref);
	for (int i = 0; i < n; i++) free(items[i].tex);
	free(items);
	free(hs);
	free(sym);
	return s;
}

char *recog_expression_symbols(const RStroke *s, int ns)
{
	if (ns <= 0) return xstrdup("");
	RSymbol *sym = xcalloc((size_t) ns, sizeof(RSymbol));
	int      n   = recog_segment(s, ns, sym, ns);
	char    *t   = recog_layout(sym, n);
	free(sym);
	return t;
}
