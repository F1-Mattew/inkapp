/*
 * eval - run the whole recogniser on expressions written by eval data
 * (prepare_eval.py) and print "truth<TAB>result" lines; score.py compares.
 * usage: eval FILE [oracle]   (oracle: use the true symbols, to test layout.c alone)
 */
#include "../../core/src/recog/recog.h"
#include "../../core/src/recog/recog_internal.h"

#include <string.h>

#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	FILE *in = fopen(argv[1], "rb");
	if (!in) return 1;
	bool oracle = argc > 2 && !strcmp(argv[2], "oracle");
	if (getenv("TUNE")) {
		float p[5];
		if (sscanf(getenv("TUNE"), "%f %f %f %f %f", &p[0], &p[1], &p[2], &p[3], &p[4]) == 5) recog_layout_tune(p);
	}
	int  len;
	while (fread(&len, 4, 1, in) == 1) {
		char *tex = calloc((size_t) len + 1, 1);
		int   ns;
		if (fread(tex, 1, (size_t) len, in) != (size_t) len || fread(&ns, 4, 1, in) != 1) return 1;
		RStroke *s   = calloc((size_t) ns, sizeof(RStroke));
		int     *cls = calloc((size_t) ns + 1, sizeof(int));
		int     *sym = calloc((size_t) ns + 1, sizeof(int));
		for (int i = 0; i < ns; i++) {
			int h[3];
			if (fread(h, 4, 3, in) != 3) return 1;
			cls[i] = h[0];
			sym[i] = h[1];
			int n  = h[2];
			RPoint *p = malloc(sizeof(RPoint) * (size_t) (n ? n : 1));
			if (fread(p, sizeof(RPoint), (size_t) n, in) != (size_t) n) return 1;
			s[i].pts = p;
			s[i].n   = n;
		}
		const char *only = getenv("ONLY");
		if (only && strcmp(only, tex)) {
			for (int i = 0; i < ns; i++) free((void *) s[i].pts);
			free(s), free(cls), free(sym), free(tex);
			continue;
		}
		char *r;
		if (oracle) {
			RSymbol *rs = calloc((size_t) ns + 1, sizeof(RSymbol));
			int      m  = 0;
			bool     ok = true;
			for (int i = 0; i < ns; i++) {
				if (cls[i] < 0) ok = false;
				bool first = true;
				for (int j = 0; j < i; j++)
					if (sym[j] == sym[i]) first = false;
				if (!first) continue;
				RStroke g[RECOG_MAX_GROUP * 4];
				int     k = 0;
				for (int j = i; j < ns && k < RECOG_MAX_GROUP * 4; j++)
					if (sym[j] == sym[i]) g[k++] = s[j];
				rs[m].cls = cls[i];
				recog_bbox(g, k, &rs[m].x0, &rs[m].y0, &rs[m].x1, &rs[m].y1);
				m++;
			}
			r = ok ? recog_layout(rs, m) : strdup("SKIP");
			free(rs);
		} else {
			r = recog_expression(s, ns);
		}
		printf("%s\t%s\n", tex, r);
		free(r);
		for (int i = 0; i < ns; i++) free((void *) s[i].pts);
		free(s);
		free(cls);
		free(sym);
		free(tex);
	}
	return 0;
}
