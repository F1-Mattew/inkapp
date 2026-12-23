/* richtext.c - see richtext.h */
#include "richtext.h"
#include "math.h"
#include "../util/utf8.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef enum { TK_WORD, TK_MATH, TK_DISPLAY, TK_PARA } TokKind;

typedef struct {
	TokKind   kind;
	char     *text;   /* TK_WORD */
	FontStyle font;
	MathNode *math;   /* TK_MATH / TK_DISPLAY */
	bool      space_before;
	bool      bullet; /* TK_PARA: next paragraph is a bullet */
	/* placement */
	int w, asc, desc;
	int x, line;
} Token;

typedef struct {
	int y_baseline, asc, desc, x0, w;
} Line;

struct RichText {
	Token    *toks;
	int       ntoks;
	Line     *lines;
	int       nlines;
	int       height, width;
	RichStyle st;
};

static void push(RichText *rt, Token t)
{
	rt->toks = xrealloc(rt->toks, (size_t) (rt->ntoks + 1) * sizeof(Token));
	rt->toks[rt->ntoks++] = t;
}

static FontStyle style_font(FontStyle base, bool bold, bool italic)
{
	if (base == FONT_SANS || base == FONT_SANS_BOLD) return bold ? FONT_SANS_BOLD : FONT_SANS;
	if (bold) return FONT_SERIF_BOLD;
	if (italic) return FONT_SERIF_ITALIC;
	return FONT_SERIF;
}

/* Tokenise. Returns false on a formula error. */
static bool tokenize(RichText *rt, const char *s, char **err)
{
	bool   bold = false, italic = false, space = false;
	StrBuf word = { 0 };
	bool   at_para_start = true;

#define FLUSH_WORD()                                                                                                   \
	do {                                                                                                           \
		if (word.len) {                                                                                        \
			Token t = { .kind = TK_WORD, .text = xstrdup(word.data), .font = style_font(rt->st.font, bold, italic), \
			            .space_before = space };                                                           \
			push(rt, t);                                                                                   \
			space    = false;                                                                              \
			word.len = 0;                                                                                  \
		}                                                                                                      \
	} while (0)

	while (*s) {
		if (at_para_start) {
			at_para_start = false;
			if (s[0] == '-' && s[1] == ' ') {
				if (rt->ntoks > 0 && rt->toks[rt->ntoks - 1].kind == TK_PARA) {
					rt->toks[rt->ntoks - 1].bullet = true;
				} else {
					Token t = { .kind = TK_PARA, .bullet = true };
					push(rt, t);
				}
				s += 2;
				continue;
			}
		}
		if (*s == '\n') {
			FLUSH_WORD();
			Token t = { .kind = TK_PARA };
			push(rt, t);
			space         = false;
			at_para_start = true;
			s++;
			continue;
		}
		if (*s == ' ' || *s == '\t') {
			FLUSH_WORD();
			space = true;
			s++;
			continue;
		}
		if (s[0] == '\\' && (s[1] == '$' || s[1] == '*')) {
			sb_appendn(&word, s + 1, 1);
			s += 2;
			continue;
		}
		if (s[0] == '*' && s[1] == '*') {
			FLUSH_WORD();
			bold = !bold;
			s += 2;
			continue;
		}
		if (*s == '*') {
			FLUSH_WORD();
			italic = !italic;
			s++;
			continue;
		}
		if (*s == '$') {
			bool        display = s[1] == '$';
			const char *start   = s + (display ? 2 : 1);
			const char *end     = start;
			while (*end && !(end[0] == '$' && (!display || end[1] == '$'))) {
				if (end[0] == '\\' && end[1]) end++;
				end++;
			}
			if (!*end) {
				if (err) *err = xstrdup("unclosed '$'");
				sb_free(&word);
				return false;
			}
			FLUSH_WORD();
			char     *tex = xstrndup(start, (size_t) (end - start));
			char     *merr = NULL;
			MathNode *m    = math_parse(tex, &merr);
			if (!m) {
				if (err) *err = xasprintf("formula \"%s\": %s", tex, merr);
				free(merr);
				free(tex);
				sb_free(&word);
				return false;
			}
			free(tex);
			Token t = { .kind = display ? TK_DISPLAY : TK_MATH, .math = m, .space_before = space };
			push(rt, t);
			space = false;
			s     = end + (display ? 2 : 1);
			continue;
		}
		sb_appendn(&word, s, 1);
		s++;
	}
	FLUSH_WORD();
	sb_free(&word);
#undef FLUSH_WORD
	return true;
}

static void free_tokens(RichText *rt)
{
	for (int i = 0; i < rt->ntoks; i++) {
		free(rt->toks[i].text);
		math_free(rt->toks[i].math);
	}
	free(rt->toks);
	rt->toks  = NULL;
	rt->ntoks = 0;
}

bool rich_validate(const char *src, char **err)
{
	RichText rt = { 0 };
	rt.st.font  = FONT_SERIF;
	bool ok     = tokenize(&rt, src, err);
	free_tokens(&rt);
	return ok;
}

static void new_line(RichText *rt, int x0)
{
	rt->lines = xrealloc(rt->lines, (size_t) (rt->nlines + 1) * sizeof(Line));
	Line l    = { 0, 0, 0, x0, 0 };
	rt->lines[rt->nlines++] = l;
}

/* A line may start with token i: after a space, except before the French
 * two-part punctuation (" :", " ?") and inside quotes. */
static bool can_break(const RichText *rt, int i)
{
	const Token *t = &rt->toks[i], *p = i ? t - 1 : NULL;
	if (!t->space_before) return false;
	if (t->kind == TK_WORD && (strchr(":;?!", t->text[0]) || str_starts_with(t->text, "\xC2\xBB"))) return false;
	return !(p && p->kind == TK_WORD && !strcmp(p->text, "\xC2\xAB"));
}

RichText *rich_layout(const char *src, RichStyle st, char **err)
{
	RichText *rt = xcalloc(1, sizeof *rt);
	rt->st       = st;
	if (!tokenize(rt, src ? src : "", err)) {
		rich_free(rt);
		return NULL;
	}
	FontMetrics fm      = font_metrics(st.font, st.px);
	int         space_w = (int) lroundf(font_advance(st.font, st.px, ' '));
	int         indent  = 0;
	int         bullet_w = (int) (st.px * 1.1f);

	/* measure */
	for (int i = 0; i < rt->ntoks; i++) {
		Token *t = &rt->toks[i];
		if (t->kind == TK_WORD) {
			t->w    = (int) lroundf(text_width(t->font, st.px, t->text));
			t->asc  = fm.ascent;
			t->desc = fm.descent;
		} else if (t->kind == TK_MATH || t->kind == TK_DISPLAY) {
			MathBox b = math_layout(t->math, st.px, t->kind == TK_DISPLAY);
			t->w      = b.w;
			t->asc    = b.asc;
			t->desc   = b.desc;
		}
	}

	/* break into lines */
	new_line(rt, 0);
	int x = 0;
	for (int i = 0; i < rt->ntoks; i++) {
		Token *t = &rt->toks[i];
		if (t->kind == TK_PARA) {
			indent = t->bullet ? bullet_w : 0;
			new_line(rt, indent);
			rt->lines[rt->nlines - 1].desc = -1; /* marker: paragraph start */
			t->line = rt->nlines - 1;
			x       = indent;
			continue;
		}
		if (t->kind == TK_DISPLAY) {
			if (x > rt->lines[rt->nlines - 1].x0) new_line(rt, indent);
			t->line = rt->nlines - 1;
			t->x    = MB_MAX(indent, (st.width - t->w) / 2);
			new_line(rt, indent);
			x = indent;
			continue;
		}
		/* width of the unbreakable chunk starting here */
		int chunk = t->w;
		for (int j = i + 1; j < rt->ntoks && !can_break(rt, j) && (rt->toks[j].kind == TK_WORD || rt->toks[j].kind == TK_MATH); j++)
			chunk += rt->toks[j].w + (rt->toks[j].space_before ? space_w : 0);
		int lead = (t->space_before && x > rt->lines[rt->nlines - 1].x0) ? space_w : 0;
		if (x + lead + chunk > st.width && x > rt->lines[rt->nlines - 1].x0 && can_break(rt, i)) {
			new_line(rt, indent);
			x    = indent;
			lead = 0;
		}
		x += lead;
		t->x    = x;
		t->line = rt->nlines - 1;
		x += t->w;
	}

	/* vertical metrics per line */
	int y = 0;
	for (int li = 0; li < rt->nlines; li++) {
		Line *l          = &rt->lines[li];
		bool  para_start = l->desc == -1;
		l->asc           = 0;
		l->desc          = 0;
		int  right       = l->x0;
		bool any = false, display = false;
		for (int i = 0; i < rt->ntoks; i++) {
			Token *t = &rt->toks[i];
			if (t->line != li || t->kind == TK_PARA) continue;
			any = true;
			display |= t->kind == TK_DISPLAY;
			l->asc  = MB_MAX(l->asc, t->asc);
			l->desc = MB_MAX(l->desc, t->desc);
			right   = MB_MAX(right, t->x + t->w);
		}
		if (!any) {
			/* empty line (paragraph start followed directly by display, or trailing) */
			l->asc = l->desc = 0;
		} else {
			l->asc  = MB_MAX(l->asc, fm.ascent);
			l->desc = MB_MAX(l->desc, fm.descent);
		}
		l->w = right - l->x0;
		if (para_start && li > 0) y += st.para_gap;
		if (any) {
			int lead = MB_MAX(0, fm.line_height - (fm.ascent + fm.descent));
			int extra = display ? st.px / 3 : (l->asc + l->desc > fm.ascent + fm.descent) ? st.px / 6 : 0; /* formulas need air */
			y += lead / 2 + extra + l->asc;
			l->y_baseline = y;
			y += l->desc + lead - lead / 2 + extra;
		} else {
			l->y_baseline = y;
		}
		rt->width = MB_MAX(rt->width, right);
	}
	rt->height = y;
	if (st.center) {
		for (int li = 0; li < rt->nlines; li++) {
			Line *l  = &rt->lines[li];
			int   dx = (st.width - (l->w + l->x0)) / 2;
			for (int i = 0; i < rt->ntoks; i++)
				if (rt->toks[i].line == li && rt->toks[i].kind != TK_DISPLAY) rt->toks[i].x += dx;
		}
	}
	return rt;
}

int rich_height(const RichText *rt) { return rt ? rt->height : 0; }
int rich_width(const RichText *rt) { return rt ? rt->width : 0; }

void rich_draw(Canvas *c, const RichText *rt, int x, int y, uint8_t v)
{
	if (!rt) return;
	for (int i = 0; i < rt->ntoks; i++) {
		const Token *t  = &rt->toks[i];
		const Line  *l  = &rt->lines[t->line];
		int          bl = y + l->y_baseline;
		switch (t->kind) {
		case TK_WORD: draw_text(c, t->font, rt->st.px, (float) (x + t->x), bl, t->text, v); break;
		case TK_MATH:
		case TK_DISPLAY: math_draw(c, t->math, x + t->x, bl, v); break;
		case TK_PARA:
			if (t->bullet) {
				/* bullet dot on the first line of the paragraph */
				const Line *bl_line = &rt->lines[t->line];
				int         r       = MB_MAX(3, rt->st.px / 9);
				canvas_disc(c, (float) (x + bl_line->x0 - rt->st.px * 0.6f), (float) (y + bl_line->y_baseline - rt->st.px * 0.28f), (float) r, v);
			}
			break;
		}
	}
}

void rich_free(RichText *rt)
{
	if (!rt) return;
	free_tokens(rt);
	free(rt->lines);
	free(rt);
}
