/* eval_seq.c - what the line recogniser (core/src/recog/seq.c) reads, for tools/seqrec/model.py.
 *
 *   eval_seq MODEL.seq LINES.bin [LEXICON..]     prints "truth<TAB>read" for each line
 *
 * LINES.bin, for each line: i32 length and bytes of the truth, i32 strokes; for each stroke i32 points
 * and f32 x, y pairs. */
#include "../../core/src/recog/seq.h"

#include <stdio.h>
#include <stdlib.h>

static int rd(FILE *f, void *p, size_t n) { return fread(p, 1, n, f) == n; }

int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	SeqModel *m  = seq_load(argv[1]);
	FILE     *f  = fopen(argv[2], "rb");
	Lexicon  *lx = lex_new();
	if (!m || !f) return 1;
	for (int i = 3; i < argc; i++) lex_add_file(lx, argv[i], 0);
	int len, ns;
	while (rd(f, &len, 4)) {
		char *want = calloc((size_t) len + 1, 1);
		if (!rd(f, want, (size_t) len) || !rd(f, &ns, 4)) return 1;
		RStroke *s = calloc((size_t) ns + 1, sizeof(RStroke));
		for (int i = 0; i < ns; i++) {
			if (!rd(f, &s[i].n, 4)) return 1;
			RPoint *p = calloc((size_t) s[i].n + 1, sizeof(RPoint));
			if (!rd(f, p, sizeof(RPoint) * (size_t) s[i].n)) return 1;
			s[i].pts = p;
		}
		int    nf, t;
		float *ft  = seq_features(s, ns, &nf);
		float *lp  = seq_run(m, ft, nf, &t);
		char  *got = !lp ? calloc(1, 1) : seq_is_text(m) ? seq_decode_text(m, lp, t, lx) : seq_decode_latex(m, lp, t);
		printf("%s\t%s\n", want, got);
		free(got), free(lp), free(ft);
		for (int i = 0; i < ns; i++) free((void *) s[i].pts);
		free(s);
		free(want);
	}
	seq_free(m);
	lex_free(lx);
	return 0;
}
