/*
 * ctc.c - from the scores of a line network to text or LaTeX (see ctc.h).
 */
#include "ctc.h"

#include "../util/utf8.h"
#include "../util/util.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool is_letter_cmd(const char *t) { return t[0] == '\\' && ((t[1] >= 'a' && t[1] <= 'z') || (t[1] >= 'A' && t[1] <= 'Z')); }

static bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/* ---- lexicon ---- */

typedef struct {
	int32_t  child, next;
	uint32_t cp;
	float    score; /* log frequency, or -INFINITY when not a word end */
} LexNode;

struct Lexicon {
	LexNode *n;
	int      count, cap, words;
};

Lexicon *lex_new(void)
{
	Lexicon *lx = xcalloc(1, sizeof(Lexicon));
	lx->cap     = 1024;
	lx->n       = xmalloc(sizeof(LexNode) * (size_t) lx->cap);
	lx->n[0]    = (LexNode) { -1, -1, 0, -INFINITY };
	lx->count   = 1;
	return lx;
}

static int lex_child(const Lexicon *lx, int node, uint32_t cp)
{
	for (int c = lx->n[node].child; c >= 0; c = lx->n[c].next)
		if (lx->n[c].cp == cp) return c;
	return -1;
}

static int lex_child_add(Lexicon *lx, int node, uint32_t cp)
{
	int c = lex_child(lx, node, cp);
	if (c >= 0) return c;
	if (lx->count == lx->cap) {
		lx->cap *= 2;
		lx->n = xrealloc(lx->n, sizeof(LexNode) * (size_t) lx->cap);
	}
	c         = lx->count++;
	lx->n[c]  = (LexNode) { -1, lx->n[node].child, cp, -INFINITY };
	lx->n[node].child = c;
	return c;
}

bool lex_add_file(Lexicon *lx, const char *path, float boost)
{
	FILE *f = fopen(path, "r");
	if (!f) return false;
	char   line[256];
	double top = 0;
	while (fgets(line, sizeof line, f)) {
		char  *sp  = strchr(line, ' ');
		double cnt = sp ? atof(sp + 1) : 1;
		if (sp) *sp = 0;
		line[strcspn(line, "\r\n")] = 0;
		if (!line[0] || cnt <= 0) continue;
		if (top == 0) top = cnt;
		int         node = 0;
		const char *p    = line;
		uint32_t    cp;
		while ((cp = utf8_next(&p))) node = lex_child_add(lx, node, cp);
		float sc = (float) log(cnt / top) + boost;
		if (lx->n[node].score == -INFINITY) lx->words++;
		if (sc > lx->n[node].score) lx->n[node].score = sc;
	}
	fclose(f);
	return true;
}

int  lex_words(const Lexicon *lx) { return lx ? lx->words : 0; }
void lex_free(Lexicon *lx)
{
	if (!lx) return;
	free(lx->n);
	free(lx);
}

/* ---- beam search ---- */

#define BEAM      16
#define MAXPREFIX 240
/* Tuned on held-out synthetic FR/EN lines (tools/seqrec/eval_seq.c): a
 * stronger lexicon helps those, but real notes hold names and symbols, so
 * the weights stay moderate. */
#ifndef LM_WEIGHT
#define LM_WEIGHT 0.3f
#endif
#ifndef OOV_COST
#define OOV_COST -6.0f
#endif
#ifndef WORD_GAIN
#define WORD_GAIN 1.5f
#endif

typedef struct {
	char  s[MAXPREFIX];
	int   len, last; /* last token (0 = none) */
	float pb, pnb, lm;
	int   node, wlen; /* text: lexicon node of the current word, -1 = unknown word */
	int   depth, need; /* LaTeX: open groups; need 1 = a '{' must come next, 2 = '{' or '[' */
	char  stk[32];     /* LaTeX: kind of each open group, 'F' = first argument of \frac */
} Beam;

static float lse(float a, float b)
{
	if (a == -INFINITY) return b;
	if (b == -INFINITY) return a;
	return a > b ? a + log1pf(expf(b - a)) : b + log1pf(expf(a - b));
}

static uint32_t fold(uint32_t cp)
{
	if (cp >= 'A' && cp <= 'Z') return cp + 32;
	if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 32;
	return cp;
}

static bool is_word_char(uint32_t cp)
{
	cp = fold(cp);
	return (cp >= 'a' && cp <= 'z') || (cp >= 0xDF && cp <= 0xFF && cp != 0xF7) || cp == '\'';
}

/* Score of ending the current word of b. */
static float word_end(const Lexicon *lx, const Beam *b)
{
	if (!lx || b->wlen == 0 || b->node < 0) return 0;
	float sc = lx->n[b->node].score;
	return sc == -INFINITY ? OOV_COST : LM_WEIGHT * sc + WORD_GAIN;
}

/* Language state after appending token cp to b (in place on nb). */
static void lm_step(const Lexicon *lx, Beam *nb, uint32_t cp)
{
	if (!lx) return;
	if (is_word_char(cp)) {
		if (nb->node >= 0) {
			int c = lex_child(lx, nb->node, fold(cp));
			if (c < 0) {
				nb->lm += OOV_COST;
				nb->node = -1;
			} else {
				nb->node = c;
			}
		}
		nb->wlen++;
		/* elision: l' d' qu' ... ends a word */
		if (cp == '\'' && nb->node > 0 && lx->n[nb->node].score != -INFINITY) {
			nb->lm += word_end(lx, nb);
			nb->node = 0, nb->wlen = 0;
		}
	} else {
		nb->lm += word_end(lx, nb);
		nb->node = 0, nb->wlen = 0;
	}
}

static int find_beam(Beam *bs, int n, const Beam *b)
{
	for (int i = 0; i < n; i++)
		if (bs[i].len == b->len && bs[i].last == b->last && !memcmp(bs[i].s, b->s, (size_t) b->len)) return i;
	return -1;
}

static float total(const Beam *b) { return lse(b->pb, b->pnb) + b->lm; }

static int cmp_beam(const void *a, const void *b)
{
	float x = total(a), y = total(b);
	return (x < y) - (x > y);
}

/* LaTeX grammar: commands that take a braced argument, as MathWriting
 * writes them. Returns false when token k cannot follow beam b; else updates
 * the grammar state of b. */
static bool latex_step(const char *tok, Beam *b)
{
	bool open = !strcmp(tok, "{"), close = !strcmp(tok, "}");
	if (b->need) {
		if (open) {
			if (b->depth >= (int) sizeof b->stk) return false;
			b->stk[b->depth++] = b->need == 3 ? 'F' : 'G';
			b->need            = 0;
			return true;
		}
		if (b->need == 2 && !strcmp(tok, "[")) {
			b->need = 0; /* \sqrt[n]{...}: the '{' after ']' is not enforced */
			return true;
		}
		return false;
	}
	if (open) {
		if (b->depth >= (int) sizeof b->stk) return false;
		b->stk[b->depth++] = 'G';
		return true;
	}
	if (close) {
		if (b->depth == 0) return false;
		if (b->stk[--b->depth] == 'F') b->need = 1; /* the denominator */
		return true;
	}
	if (!strcmp(tok, "\\frac")) b->need = 3;
	else if (!strcmp(tok, "\\sqrt")) b->need = 2;
	else if (!strcmp(tok, "^") || !strcmp(tok, "_") || !strcmp(tok, "\\hat") || !strcmp(tok, "\\overline") ||
	         !strcmp(tok, "\\underline") || !strcmp(tok, "\\tilde") || !strcmp(tok, "\\vec") || !strcmp(tok, "\\dot") ||
	         !strcmp(tok, "\\mathbb") || !strcmp(tok, "\\begin") || !strcmp(tok, "\\end"))
		b->need = 1;
	return true;
}

int ctc_search(const char *const *tok, int V, const float *lp, int t, const Lexicon *lx, bool latex, char **out, int max)
{
	int   cap  = BEAM * (V + 1);
	Beam *cur  = xcalloc((size_t) BEAM, sizeof(Beam));
	Beam *nxt  = xcalloc((size_t) cap, sizeof(Beam));
	int  *cand = xmalloc(sizeof(int) * (size_t) V);
	int   nc   = 1;
	cur[0].pb = 0, cur[0].pnb = -INFINITY;
	uint32_t *cps = xcalloc((size_t) V, sizeof(uint32_t));
	for (int k = 1; k < V; k++) {
		const char *p = tok[k];
		cps[k]        = utf8_next(&p);
	}
	for (int i = 0; i < t; i++) {
		const float *o = lp + (size_t) i * (size_t) V;
		/* tokens worth extending with */
		int nk = 0;
		if (o[0] < -0.001f)
			for (int k = 1; k < V; k++)
				if (o[k] > -9.0f) cand[nk++] = k;
		int nn = 0;
		for (int b = 0; b < nc; b++) {
			const Beam *B = &cur[b];
			/* same prefix: blank, or the last token again */
			Beam s = *B;
			s.pb   = lse(B->pb, B->pnb) + o[0];
			s.pnb  = B->last ? B->pnb + o[B->last] : -INFINITY;
			int j  = find_beam(nxt, nn, &s);
			if (j < 0) nxt[nn++] = s;
			else nxt[j].pb = lse(nxt[j].pb, s.pb), nxt[j].pnb = lse(nxt[j].pnb, s.pnb);
			for (int q = 0; q < nk; q++) {
				int         k   = cand[q];
				const char *add = tok[k];
				int         tl  = (int) strlen(add);
				if (B->len + tl + 1 >= MAXPREFIX) continue;
				Beam e = *B;
				if (latex) {
					if (!latex_step(add, &e)) continue;
					/* "\alpha x", not "\alphax" */
					if (B->last && is_letter_cmd(tok[B->last]) && alpha(add[0])) e.s[e.len++] = ' ';
				}
				memcpy(e.s + e.len, add, (size_t) tl);
				e.len += tl;
				e.last = k;
				e.pb   = -INFINITY;
				e.pnb  = (k == B->last ? B->pb : lse(B->pb, B->pnb)) + o[k];
				if (!latex) lm_step(lx, &e, cps[k]);
				j = find_beam(nxt, nn, &e);
				if (j < 0) {
					if (nn < cap) nxt[nn++] = e;
				} else {
					nxt[j].pnb = lse(nxt[j].pnb, e.pnb);
				}
			}
		}
		qsort(nxt, (size_t) nn, sizeof(Beam), cmp_beam);
		nc = nn < BEAM ? nn : BEAM;
		memcpy(cur, nxt, sizeof(Beam) * (size_t) nc);
	}
	/* finish the last word, best first */
	int n = 0;
	for (int b = 0; b < nc; b++) {
		if (latex && (cur[b].depth || cur[b].need)) continue;
		if (!latex) cur[b].lm += word_end(lx, &cur[b]);
		cur[n++] = cur[b];
	}
	qsort(cur, (size_t) n, sizeof(Beam), cmp_beam);
	if (n > max) n = max;
	for (int b = 0; b < n; b++) {
		out[b] = xcalloc((size_t) cur[b].len + 1, 1);
		memcpy(out[b], cur[b].s, (size_t) cur[b].len);
	}
	free(cur), free(nxt), free(cand), free(cps);
	return n;
}

float lex_score(const Lexicon *lx, const char *text)
{
	Beam     b = { 0 };
	uint32_t cp;
	while ((cp = utf8_next(&text))) lm_step(lx, &b, cp);
	return b.lm + word_end(lx, &b);
}

float ctc_score(const char *const *tok, int V, const float *lp, int t, const char *text)
{
	int  n = 0, *id = xmalloc(sizeof(int) * (strlen(text) + 1));
	while (*text) {
		int k = 1;
		while (k < V && strncmp(tok[k], text, strlen(tok[k]))) k++;
		if (k == V) break;
		id[n++] = k;
		text += strlen(tok[k]);
	}
	/* states: blank, 1st token, blank, 2nd token... */
	int    ns = 2 * n + 1;
	float *a  = xmalloc(sizeof(float) * (size_t) ns);
	for (int s = 0; s < ns; s++) a[s] = s ? -INFINITY : 0;
	for (int i = 0; i < t && !*text; i++) {
		const float *o = lp + (size_t) i * (size_t) V;
		for (int s = ns - 1; s >= 0; s--) {
			float x = i || s > 1 ? a[s] : 0; /* the first step starts in state 0 or 1 */
			if (s > 0) x = fmaxf(x, a[s - 1]);
			if (s > 1 && (s & 1) && id[s / 2] != id[s / 2 - 1]) x = fmaxf(x, a[s - 2]);
			a[s] = x + o[s & 1 ? id[s / 2] : 0];
		}
	}
	float best = *text ? -INFINITY : fmaxf(a[ns - 1], n ? a[ns - 2] : -INFINITY);
	free(a), free(id);
	return best;
}

/* One space between words, none at the ends or before the signs of `tight`
 * (networks learnt with "word , word"). In place. */
static void tidy(char *s, const char *tight)
{
	char *o = s;
	for (const char *p = s; *p; p++) {
		bool drop = *p == ' ' && (o == s || p[1] == ' ' || strchr(tight, p[1]));
		if (!drop) *o++ = *p;
	}
	*o = 0;
}

#define WITH_WORDS 8 /* readings each network proposes with the lexicon, */
#define WITHOUT    2 /* and as it sees them: names, codes */

char *ctc_agree(const char *const *tok, int V, const CtcScores *r, int n, const Lexicon *lx, const char *tight)
{
	char *best = NULL;
	float top  = -INFINITY;
	for (int i = 0; i < n; i++) {
		char *c[WITH_WORDS + WITHOUT];
		int   nc = ctc_search(tok, V, r[i].lp, r[i].steps, lx, false, c, WITH_WORDS);
		nc += ctc_search(tok, V, r[i].lp, r[i].steps, NULL, false, c + nc, WITHOUT);
		for (int k = 0; k < nc; k++) {
			float sc = 0;
			tidy(c[k], tight);
			for (int j = 0; j < n; j++) sc += ctc_score(tok, V, r[j].lp, r[j].steps, c[k]);
			sc = sc / (float) n + lex_score(lx, c[k]);
			if (!best || sc > top) {
				free(best);
				best = c[k], top = sc;
			} else {
				free(c[k]);
			}
		}
	}
	return best ? best : xstrdup("");
}
