/* read_lines.c - what the app reads on a file of handwritten lines, and how fast.
 *
 *   read-lines MODELS_DIR LANG LINES.bin     prints "truth<TAB>read<TAB>milliseconds" for each line
 *
 * On the Kobo (or qemu-arm) with the .pte files in MODELS_DIR: the readers of ml/line_et.h.
 * LINES.bin: see tools/seqrec/eval_seq.c. */
#include "../core/src/recog/recog.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static bool rd(FILE *f, void *p, size_t n) { return fread(p, 1, n, f) == n; }

int main(int argc, char **argv)
{
	if (argc != 4) return 2;
	recog_set_language(argv[2]);
	FILE *f = fopen(argv[3], "rb");
	if (!f || !recog_load_models(argv[1])) return 1;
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
		struct timespec a, b;
		clock_gettime(CLOCK_MONOTONIC, &a);
		RTextLine l[8];
		int       n = recog_text(s, ns, l, 8);
		clock_gettime(CLOCK_MONOTONIC, &b);
		printf("%s\t", want);
		for (int i = 0; i < n; i++) printf("%s%s", i ? " / " : "", l[i].text);
		printf("\t%.0f\n", (double) (b.tv_sec - a.tv_sec) * 1e3 + (double) (b.tv_nsec - a.tv_nsec) / 1e6);
		fflush(stdout);
		recog_text_free(l, n);
		for (int i = 0; i < ns; i++) free((void *) s[i].pts);
		free(s);
		free(want);
	}
	fclose(f);
	recog_unload_models();
	return 0;
}
