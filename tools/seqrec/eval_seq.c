/* eval_seq.c - run the line recogniser (core/src/recog/seq.c) on evaluation files.
 *
 *   eval_seq math MODEL.seq EVAL.bin          prints "truth<TAB>result" lines for
 *                                             tools/recog/score.py (eval.c format)
 *   eval_seq text MODEL.seq TEXT.bin [LEX..]  prints misses and scores
 *                                             (eval_text.c format)
 * LEX files: lexicon word lists (core/models/lexicon-*.txt). */
#include "../../core/src/recog/seq.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int rd(FILE *f, void *p, size_t n) { return fread(p, 1, n, f) == n; }

static int edit_distance(const char *a, const char *b)
{
	int la = (int) strlen(a), lb = (int) strlen(b);
	int *d = calloc((size_t) (lb + 1), sizeof(int)), *e = calloc((size_t) (lb + 1), sizeof(int));
	for (int j = 0; j <= lb; j++) d[j] = j;
	for (int i = 1; i <= la; i++) {
		e[0] = i;
		for (int j = 1; j <= lb; j++) {
			int c = d[j - 1] + (a[i - 1] != b[j - 1]);
			if (d[j] + 1 < c) c = d[j] + 1;
			if (e[j - 1] + 1 < c) c = e[j - 1] + 1;
			e[j] = c;
		}
		int *t = d;
		d = e, e = t;
	}
	int r = d[lb];
	free(d);
	free(e);
	return r;
}

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	bool      math = !strcmp(argv[1], "math");
	SeqModel *m    = seq_load(argv[2]);
	FILE     *f    = fopen(argv[3], "rb");
	if (!m || !f) {
		fprintf(stderr, "cannot open model or data\n");
		return 1;
	}
	Lexicon *lx = NULL;
	if (argc > 4 && strcmp(argv[4], "-")) {
		lx = lex_new();
		for (int i = 4; i < argc; i++) lex_add_file(lx, argv[i], 0);
	}
	int    n = 0, exact = 0, chars = 0, errs = 0, len;
	double secs = 0;
	while (rd(f, &len, 4)) {
		char *want = calloc((size_t) len + 1, 1);
		int   ns;
		rd(f, want, (size_t) len);
		rd(f, &ns, 4);
		RStroke *s = calloc((size_t) ns + 1, sizeof(RStroke));
		for (int i = 0; i < ns; i++) {
			int h[3] = { 0, 0, 0 };
			if (math) rd(f, h, 12);
			else rd(f, &h[2], 4);
			RPoint *p = calloc((size_t) h[2] + 1, sizeof(RPoint));
			rd(f, p, sizeof(RPoint) * (size_t) h[2]);
			s[i].pts = p;
			s[i].n   = h[2];
		}
		clock_t c0 = clock();
		int     nf, t;
		float  *ft  = seq_features(s, ns, &nf);
		float  *lp  = seq_run(m, ft, nf, &t);
		char   *got = !lp ? strdup("") : math ? seq_decode_latex(m, lp, t) : seq_decode_text(m, lp, t, lx);
		secs += (double) (clock() - c0) / CLOCKS_PER_SEC;
		if (math) {
			printf("%s\t%s\n", want, got);
		} else {
			int d = edit_distance(want, got);
			exact += d == 0;
			chars += len;
			errs += d;
			if (d && getenv("SHOW")) printf("%-30s -> %s\n", want, got);
		}
		n++;
		free(got), free(lp), free(ft);
		for (int i = 0; i < ns; i++) free((void *) s[i].pts);
		free(s);
		free(want);
	}
	if (!math) printf("%d texts: %.1f%% exact, %.1f%% characters right\n", n, 100.0 * exact / n, 100.0 - 100.0 * errs / chars);
	fprintf(stderr, "%d inks, %.1f ms each\n", n, 1000 * secs / (n ? n : 1));
	seq_free(m);
	lex_free(lx);
	return 0;
}
