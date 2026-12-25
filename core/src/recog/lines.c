/*
 * lines.c - picks the recogniser. Text: the ready-made readers of pictures
 * (ml/line_et.h) when they are installed (models/), else the line model of
 * seq.c. Formulas: the line model. Without any model: the older symbol engine
 * (segment.c, layout.c, text.c).
 */
#include "recog.h"
#include "seq.h"

#include "../util/util.h"
#ifdef INKAPP_EXECUTORCH
#include "../ml/line_et.h"
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static SeqModel *g_math, *g_text;
static Lexicon  *g_lex;
static char     *g_dir;
static char      g_lang[8] = "en";

/* Models trained on the owner's own writing (tools/personal/) go in mine/,
 * beside the ones of the app: an update never touches them, and deleting the
 * folder goes back to the general models. own: the one in mine/, else the
 * app's. malloc'ed. */
static char *model_path(const char *name, bool own)
{
	char *file = own ? xasprintf("mine/%s", name) : xstrdup(name);
	char *p    = path_join(g_dir, file);
	free(file);
	return p;
}

static SeqModel *load_line_model(const char *name)
{
	SeqModel *m = NULL;
	for (int own = 1; own >= 0 && !m; own--) {
		char *p = model_path(name, own);
		m       = seq_load(p);
		if (m && own) LOG_INFO("recognition: %s is your own", name);
		if (!m && own && file_exists(p)) LOG_WARN("recognition: %s cannot be read, using the general one", p);
		free(p);
	}
	return m;
}

#ifdef INKAPP_EXECUTORCH
/* line.pte reads any language, line-<lang>.pte this one: two networks that
 * learnt from different people often make different mistakes. Loaded when the
 * first text is read. */
static LineEt *g_reader[2];
static bool    g_readers_tried;

static void free_readers(void)
{
	for (int i = 0; i < 2; i++) line_et_free(g_reader[i]), g_reader[i] = NULL;
	g_readers_tried = false;
}

static void load_readers(void)
{
	if (g_readers_tried || !g_dir) return;
	g_readers_tried = true;
	char *names[2]  = { xstrdup("line.pte"), xasprintf("line-%s.pte", g_lang) };
	int   n         = 0;
	for (int i = 0; i < 2; i++) {
		char   *p = model_path(names[i], true);
		LineEt *e = file_exists(p) ? line_et_load(p) : NULL;
		if (e) LOG_INFO("recognition: %s is your own", names[i]);
		if (!e) {
			if (file_exists(p)) LOG_WARN("recognition: %s: %s, using the general one", p, line_et_error());
			free(p);
			p = model_path(names[i], false);
			e = file_exists(p) ? line_et_load(p) : NULL;
		}
		if (e && n && line_et_vocab(e) != line_et_vocab(g_reader[0])) {
			LOG_WARN("recognition: %s knows other characters than %s", names[i], names[0]);
			line_et_free(e);
		} else if (e) {
			g_reader[n++] = e;
			LOG_INFO("recognition: reader %s loaded", names[i]);
		} else if (file_exists(p)) {
			LOG_WARN("recognition: %s: %s", names[i], line_et_error());
		}
		free(p);
		free(names[i]);
	}
}

/* One line of text, or NULL when no reader could read it. */
static char *read_picture(const RStroke *s, int ns)
{
	load_readers();
	CtcScores r[2];
	int       n = 0;
	for (int i = 0; i < 2 && g_reader[i]; i++) {
		struct timespec a, b;
		clock_gettime(CLOCK_MONOTONIC, &a);
		int    w, t;
		float *pic = recog_picture(s, ns, line_et_frame(g_reader[i]), &w);
		float *lp  = pic ? line_et_run(g_reader[i], pic, w, &t) : NULL;
		clock_gettime(CLOCK_MONOTONIC, &b);
		free(pic);
		if (pic && !lp) LOG_WARN("recognition: reader %d: %s", i, line_et_error());
		if (!lp) continue;
		LOG_INFO("recognition: reader %d, %d strokes, %d pixels wide, %.0f ms", i, ns, w,
		         (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6);
		r[n++] = (CtcScores) { lp, t };
	}
	/* French puts a space before ? ! ; : and English does not */
	const char *tight = !strcmp(g_lang, "fr") ? ",." : ",.?!;:";
	char       *text  = n ? ctc_agree(line_et_tokens(g_reader[0]), line_et_vocab(g_reader[0]), r, n, g_lex, tight) : NULL;
	for (int i = 0; i < n; i++) free((void *) r[i].lp);
	return text;
}
#else
static void  free_readers(void) {}
static char *read_picture(const RStroke *s, int ns)
{
	(void) s, (void) ns;
	return NULL;
}
#endif

static void load_lexicon(void)
{
	lex_free(g_lex);
	g_lex = NULL;
	if (!g_dir) return;
	Lexicon    *lx      = lex_new();
	const char *langs[] = { "fr", "en" };
	for (int i = 0; i < 2; i++) {
		char *name = xasprintf("lexicon-%s.txt", langs[i]);
		char *p    = path_join(g_dir, name);
		/* the reading language wins ties: "a" (en) vs "à" (fr), "fit"... */
		lex_add_file(lx, p, strcmp(langs[i], g_lang) ? 0.0f : 1.0f);
		free(p);
		free(name);
	}
	if (lex_words(lx)) g_lex = lx;
	else lex_free(lx);
}

bool recog_load_models(const char *dir)
{
	recog_unload_models();
	g_dir  = xstrdup(dir);
	g_math = load_line_model("math.seq");
	g_text = load_line_model("text.seq");
	if (g_text && !seq_is_text(g_text)) {
		seq_free(g_text);
		g_text = NULL;
	}
	load_lexicon();
	LOG_INFO("recognition: formula model %s, text model %s, %d words", g_math ? "loaded" : "missing",
	         g_text ? "loaded" : "missing", lex_words(g_lex));
	return g_math || g_text;
}

void recog_set_language(const char *code)
{
	if (!code || !strcmp(code, g_lang)) return;
	snprintf(g_lang, sizeof g_lang, "%s", code);
	free_readers();
	if (g_lex) load_lexicon();
}

void recog_unload_models(void)
{
	free_readers();
	seq_free(g_math);
	seq_free(g_text);
	lex_free(g_lex);
	free(g_dir);
	g_math = g_text = NULL;
	g_lex           = NULL;
	g_dir           = NULL;
}

static float *run(const SeqModel *m, const RStroke *s, int ns, int *t)
{
	struct timespec a, b;
	clock_gettime(CLOCK_MONOTONIC, &a);
	int    nf;
	float *ft = seq_features(s, ns, &nf);
	float *lp = seq_run(m, ft, nf, t);
	free(ft);
	clock_gettime(CLOCK_MONOTONIC, &b);
	LOG_INFO("recognition: %d strokes, %d points, %.0f ms", ns, nf,
	         (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6);
	return lp;
}

typedef struct {
	float x0, y0, x1, y1;
} Box;

static Box stroke_box(const RStroke *s)
{
	Box b = { INFINITY, INFINITY, -INFINITY, -INFINITY };
	for (int k = 0; k < s->n; k++) {
		b.x0 = fminf(b.x0, s->pts[k].x), b.x1 = fmaxf(b.x1, s->pts[k].x);
		b.y0 = fminf(b.y0, s->pts[k].y), b.y1 = fmaxf(b.y1, s->pts[k].y);
	}
	return b;
}

static float path_length(const RPoint *p, int n)
{
	float l = 0;
	for (int k = 1; k < n; k++) l += hypotf(p[k].x - p[k - 1].x, p[k].y - p[k - 1].y);
	return l;
}

/* Two straight lines, up from the foot then down to the left: a 1 or a 7
 * written from the bottom. least: the smallest height, to leave marks alone. */
static bool from_the_foot(const RStroke *s, float least)
{
	int n = s->n, top = 0;
	if (n < 3) return false;
	for (int k = 1; k < n; k++)
		if (s->pts[k].y < s->pts[top].y) top = k;
	const RPoint *p = s->pts, *a = &p[0], *t = &p[top], *b = &p[n - 1];
	float h = a->y - t->y, flag = t->x - b->x, drop = b->y - t->y;
	return h > least && top < n - 1 && flag > 0.2f * h && drop < 0.7f * h &&
	       path_length(p, top + 1) < 1.1f * hypotf(t->x - a->x, h) &&
	       path_length(t, n - top) < 1.1f * hypotf(flag, drop);
}

/* A stroke by itself, not a part of a 4 or an A: the next digit may start
 * under its flag, but no more. */
static bool alone(const RStroke *s, int ns, int i)
{
	Box a = stroke_box(&s[i]);
	for (int k = 0; k < ns; k++) {
		Box   b = stroke_box(&s[k]);
		float over = fminf(a.x1, b.x1) - fmaxf(a.x0, b.x0), narrow = fminf(a.x1 - a.x0, b.x1 - b.x0);
		if (k != i && over >= 0 && over >= 0.3f * narrow && b.y0 <= a.y1 && a.y0 <= b.y1) return false;
	}
	return true;
}

/* The model learnt from people who write a 1 from its flag: turn round the
 * strokes written the other way. The points are malloc'ed. */
static RStroke *usual_direction(const RStroke *s, int ns)
{
	RStroke *o     = xcalloc((size_t) ns, sizeof(RStroke));
	float    least = 0.6f * recog_ref_height(s, ns);
	for (int i = 0; i < ns; i++) {
		RPoint *p = xcalloc((size_t) s[i].n + 1, sizeof(RPoint));
		bool    turn = from_the_foot(&s[i], least) && alone(s, ns, i);
		for (int k = 0; k < s[i].n; k++) p[k] = s[i].pts[turn ? s[i].n - 1 - k : k];
		o[i] = (RStroke) { .pts = p, .n = s[i].n };
	}
	return o;
}

/* The model reads strokes in writing order, which for formulas is mostly
 * left to right. Strokes added afterwards entirely to the left of what was
 * already written ("x =" put in front of an expression) are moved first. */
static RStroke *reading_order(const RStroke *s, int ns)
{
	RStroke *o = xcalloc((size_t) ns, sizeof(RStroke));
	int      n = 0;
	float    left = INFINITY;
	for (int i = 0; i < ns;) {
		Box b = stroke_box(&s[i]);
		if (n == 0 || s[i].n == 0 || !(b.x1 < left)) {
			o[n++] = s[i];
			if (s[i].n) left = fminf(left, b.x0);
			i++;
			continue;
		}
		int j = i;
		while (j < ns && (s[j].n == 0 || stroke_box(&s[j]).x1 < left)) j++;
		memmove(o + (j - i), o, sizeof(RStroke) * (size_t) n);
		memcpy(o, s + i, sizeof(RStroke) * (size_t) (j - i));
		n += j - i;
		for (int k = i; k < j; k++)
			if (s[k].n) left = fminf(left, stroke_box(&s[k]).x0);
		i = j;
	}
	return o;
}

char *recog_expression(const RStroke *s, int ns)
{
	if (!g_math || ns <= 0) return recog_expression_symbols(s, ns);
	int      t;
	RStroke *way = usual_direction(s, ns), *ord = reading_order(way, ns);
	float   *lp  = run(g_math, ord, ns, &t);
	for (int i = 0; i < ns; i++) free((void *) way[i].pts);
	free(way);
	free(ord);
	char  *tex = lp ? seq_decode_latex(g_math, lp, t) : xstrdup("");
	free(lp);
	if (!tex[0]) {
		free(tex);
		return recog_expression_symbols(s, ns);
	}
	return tex;
}

int recog_text(const RStroke *s, int ns, RTextLine *out, int max)
{
	if (!g_text) return recog_text_symbols(s, ns, out, max);
	if (ns <= 0 || max <= 0) return 0;
	/* lines in writing order: a stroke starts a new line when it is below
	 * the current line and well back to the left (a carriage return); dots
	 * and accents added afterwards stay on their line */
	int *line = xcalloc((size_t) ns, sizeof(int));
	int  nl   = 0;
	Box  lb   = { 0, 0, 0, 0 };
	for (int i = 0; i < ns; i++) {
		if (s[i].n <= 0) {
			line[i] = nl ? nl - 1 : 0;
			continue;
		}
		Box   b  = stroke_box(&s[i]);
		float cy = (b.y0 + b.y1) / 2, lh = lb.y1 - lb.y0;
		if (nl == 0 || (cy > lb.y1 && b.x0 < lb.x1 - lh)) {
			line[i] = nl++;
			lb      = b;
		} else {
			line[i] = nl - 1;
			lb.x0 = fminf(lb.x0, b.x0), lb.x1 = fmaxf(lb.x1, b.x1);
			lb.y0 = fminf(lb.y0, b.y0), lb.y1 = fmaxf(lb.y1, b.y1);
		}
	}
	int      written = 0;
	RStroke *ls      = xcalloc((size_t) ns, sizeof(RStroke));
	for (int l = 0; l < nl && written < max; l++) {
		int   m = 0;
		float y0 = INFINITY, y1 = -INFINITY;
		int  *idx = xcalloc((size_t) ns, sizeof(int));
		for (int i = 0; i < ns; i++) {
			if (line[i] != l) continue;
			idx[m]  = i;
			ls[m++] = s[i];
			if (s[i].n > 0) {
				Box b = stroke_box(&s[i]);
				y0 = fminf(y0, b.y0), y1 = fmaxf(y1, b.y1);
			}
		}
		char *text = m ? read_picture(ls, m) : xstrdup("");
		if (!text) {
			int    t;
			float *lp = run(g_text, ls, m, &t);
			text      = lp ? seq_decode_text(g_text, lp, t, g_lex) : xstrdup("");
			free(lp);
		}
		if (!text[0]) {
			free(text);
			free(idx);
			continue;
		}
		RTextLine *o = &out[written++];
		o->text      = text;
		o->strokes   = idx;
		o->nstrokes  = m;
		/* the line spans ascenders and descenders: about 2.4 x-heights, a
		 * tall letter is about 1.7 */
		o->height = (y1 > y0) ? (y1 - y0) * 0.7f : 0;
	}
	free(ls);
	free(line);
	return written;
}
