/* eval_text.c - accuracy of recog_text on words from prepare_text_eval.py.
 * usage: eval_text WORDS.bin   (prints the misses, then the scores) */
#include "../../core/src/recog/recog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
	FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
	if (!f) return 1;
	int n = 0, exact = 0, chars = 0, errs = 0, len;
	while (rd(f, &len, 4)) {
		char *want = calloc((size_t) len + 1, 1);
		int   ns;
		rd(f, want, (size_t) len);
		rd(f, &ns, 4);
		RStroke *s = calloc((size_t) ns, sizeof(RStroke));
		for (int i = 0; i < ns; i++) {
			int np;
			rd(f, &np, 4);
			RPoint *p = calloc((size_t) np, sizeof(RPoint));
			rd(f, p, sizeof(RPoint) * (size_t) np);
			s[i].pts = p;
			s[i].n   = np;
		}
		RTextLine lines[8];
		int       nl  = recog_text(s, ns, lines, 8);
		const char *got = nl ? lines[0].text : "";
		int d = edit_distance(want, got);
		n++;
		exact += d == 0;
		chars += len;
		errs += d;
		if (d) printf("%-30s -> %s%s\n", want, got, nl > 1 ? "  (+lines)" : "");
		recog_text_free(lines, nl);
		for (int i = 0; i < ns; i++) free((void *) s[i].pts);
		free(s);
		free(want);
	}
	printf("%d texts: %.0f%% exact, %.1f%% characters right\n", n, 100.0 * exact / n, 100.0 - 100.0 * errs / chars);
	return 0;
}
