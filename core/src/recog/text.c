/*
 * text.c - handwritten words to text.
 *
 * The maths classifier already knows the digits, the lowercase letters,
 * most uppercase letters and the usual punctuation. For text we keep only
 * those classes, then read the symbols as lines of characters:
 *
 *   - lines: a symbol starts a new line when it sits below the current one
 *     and starts back on the left;
 *   - spaces: a gap wider than about half a letter between two symbols;
 *   - case: c/C, o/O, s/S, v/V, w/W, x/X, z/Z, k/K, u/U, p/P look the same
 *     in both cases, so their height against the line decides;
 *   - context: inside a word, 0, 1 and 5 are read as o, l and s.
 *
 * Joined-up (cursive) writing is not supported: its letters share strokes,
 * and the segmentation needs one or more whole strokes per character.
 */
#include "recog.h"
#include "recog_internal.h"
#include "../util/util.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *text_char(const char *cls)
{
	static const struct { const char *tex, *txt; } map[] = {
		{ "\\prime", "'" }, { "\\ldots", "..." }, { "|", "l" }, { "\\{", "(" }, { "\\}", ")" }, { "[", "(" }, { "]", ")" },
	};
	for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
		if (!strcmp(cls, map[i].tex)) return map[i].txt;
	return cls[0] == '\\' ? NULL : cls;
}

static bool is_alpha(const char *t) { return t && t[0] && !t[1] && isalpha((unsigned char) t[0]); }
static bool is_digit(const char *t) { return t && t[0] && !t[1] && isdigit((unsigned char) t[0]); }

typedef struct {
	const RSymbol *s;
	const char    *t; /* text of the symbol */
	char           buf[4];
} TSym;

static int cmp_x(const void *a, const void *b)
{
	const TSym *p = a, *q = b;
	return p->s->x0 < q->s->x0 ? -1 : p->s->x0 > q->s->x0;
}
static int cmp_f(const void *a, const void *b)
{
	float x = *(const float *) a, y = *(const float *) b;
	return x < y ? -1 : x > y;
}

/* Text of one line of symbols (sorted in place by x). */
static char *line_text(TSym *ts, int n, float *tall_out)
{
	qsort(ts, (size_t) n, sizeof(TSym), cmp_x);
	float *hs = xcalloc((size_t) n, sizeof(float));
	int    nh = 0;
	for (int i = 0; i < n; i++)
		if (is_alpha(ts[i].t) || is_digit(ts[i].t)) hs[nh++] = ts[i].s->y1 - ts[i].s->y0;
	float med = 1, tall = 1; /* median and tall heights of the letters and digits */
	if (nh) {
		qsort(hs, (size_t) nh, sizeof(float), cmp_f);
		med  = hs[nh / 2];
		tall = hs[(nh * 4) / 5];
	}
	free(hs);
	*tall_out = tall;
	/* case of the letters that look the same in both cases: compare with
	 * the height of the small letters (a, c, e, m, n, o...) of the line, and
	 * the baseline (the bottom of the letters without a tail) */
	static const char same[] = "cosvwxzku";
	float *xs = xcalloc((size_t) n + 1, sizeof(float)), *bs = xcalloc((size_t) n + 1, sizeof(float));
	int    nx = 0, nb = 0;
	for (int i = 0; i < n; i++) {
		if (!is_alpha(ts[i].t)) continue;
		char c = ts[i].t[0];
		if (strchr("acemnorsuvwxz", c)) xs[nx++] = ts[i].s->y1 - ts[i].s->y0;
		if (!strchr("gjpqyQ", c)) bs[nb++] = ts[i].s->y1;
	}
	float xh = 0, base = 0;
	if (nx) {
		qsort(xs, (size_t) nx, sizeof(float), cmp_f);
		xh = xs[nx / 2];
	}
	if (nb) {
		qsort(bs, (size_t) nb, sizeof(float), cmp_f);
		base = bs[nb / 2];
	}
	free(xs);
	free(bs);
	for (int i = 0; i < n; i++) {
		if (!is_alpha(ts[i].t)) continue;
		char  c = ts[i].t[0];
		float h = ts[i].s->y1 - ts[i].s->y0;
		char  l = (char) tolower((unsigned char) c), want = c;
		if (l == 'p' && nb) want = ts[i].s->y1 > base + 0.25f * (xh > 0 ? xh : med) ? 'p' : 'P'; /* a tail: lowercase */
		else if (strchr(same, l) && nx >= 2) want = h > 1.45f * xh ? (char) toupper((unsigned char) l) : l;
		else continue;
		ts[i].buf[0] = want;
		ts[i].buf[1] = 0;
		ts[i].t      = ts[i].buf;
	}
	/* digits inside words are letters that look alike */
	for (int i = 0; i < n; i++) {
		if (!is_digit(ts[i].t)) continue;
		bool left  = i > 0 && is_alpha(ts[i - 1].t) && ts[i].s->x0 - ts[i - 1].s->x1 < 0.5f * med;
		bool right = i + 1 < n && is_alpha(ts[i + 1].t) && ts[i + 1].s->x0 - ts[i].s->x1 < 0.5f * med;
		if (!left && !right) continue;
		const char *alt = ts[i].s->alt >= 0 ? text_char(recog_class_name(ts[i].s->alt)) : NULL;
		char c = ts[i].t[0];
		char m = c == '0' ? 'o' : c == '1' ? 'l' : c == '5' ? 's' : 0;
		if (is_alpha(alt) && ts[i].s->alt_prob > 0.05f) m = alt[0];
		if (!m) continue;
		ts[i].buf[0] = m;
		ts[i].buf[1] = 0;
		ts[i].t      = ts[i].buf;
	}
	size_t cap = 4 * (size_t) n + 8, len = 0;
	char  *out = xcalloc(cap, 1);
	for (int i = 0; i < n; i++) {
		if (i > 0 && ts[i].s->x0 - ts[i - 1].s->x1 > 0.5f * med) out[len++] = ' ';
		size_t k = strlen(ts[i].t);
		if (len + k + 2 > cap) out = xrealloc(out, cap = 2 * (cap + k));
		memcpy(out + len, ts[i].t, k);
		len += k;
	}
	out[len] = 0;
	return out;
}

int recog_text_symbols(const RStroke *s, int ns, RTextLine *out, int max)
{
	if (ns <= 0 || max <= 0) return 0;
	int   nc   = recog_class_count();
	bool *mask = xcalloc((size_t) nc, sizeof(bool));
	for (int k = 0; k < nc; k++) {
		const char *t = text_char(recog_class_name(k));
		mask[k] = k != recog_junk_class() && t &&
		          (is_alpha(t) || is_digit(t) || strchr(".,!'", t[0]));
	}
	recog_set_class_mask(mask);
	RSymbol *sym = xcalloc((size_t) ns, sizeof(RSymbol));
	int      n   = recog_segment(s, ns, sym, ns);
	recog_set_class_mask(NULL);
	free(mask);

	/* lines, in writing order */
	int  *line = xcalloc((size_t) (n ? n : 1), sizeof(int));
	int   nl   = 0;
	float ly0 = 0, ly1 = 0, lx1 = 0;
	for (int i = 0; i < n; i++) {
		const RSymbol *q  = &sym[i];
		float          cy = (q->y0 + q->y1) / 2;
		if (i == 0 || (cy > ly1 && q->x0 < lx1)) {
			line[i] = nl++;
			ly0     = q->y0;
			ly1     = q->y1;
		} else {
			line[i] = nl - 1;
			ly0     = fminf(ly0, q->y0);
			ly1     = fmaxf(ly1, q->y1);
		}
		lx1 = q->x1;
	}
	int written = 0;
	for (int l = 0; l < nl && written < max; l++) {
		TSym *ts = xcalloc((size_t) n, sizeof(TSym));
		int   m  = 0, nst = 0;
		for (int i = 0; i < n; i++) {
			if (line[i] != l) continue;
			const char *t = text_char(recog_class_name(sym[i].cls));
			if (!t) continue;
			ts[m].s = &sym[i];
			ts[m].t = t;
			m++;
			nst += sym[i].ns;
		}
		if (!m) {
			free(ts);
			continue;
		}
		RTextLine *o = &out[written++];
		o->text      = line_text(ts, m, &o->height);
		o->strokes   = xcalloc((size_t) nst, sizeof(int));
		o->nstrokes  = 0;
		for (int i = 0; i < m; i++)
			for (int k = 0; k < ts[i].s->ns; k++) o->strokes[o->nstrokes++] = ts[i].s->strokes[k];
		free(ts);
	}
	free(line);
	free(sym);
	return written;
}

void recog_text_free(RTextLine *lines, int n)
{
	for (int i = 0; i < n; i++) {
		free(lines[i].text);
		free(lines[i].strokes);
	}
}
