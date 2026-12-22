/*
 * dump_features - feature vectors for training, computed by the same C code
 * as on the device (core/src/recog/features.c and the stroke gate of segment.c).
 *
 * usage: dump_features IN.bin OUT_PREFIX JUNK_CLASS
 * writes OUT_PREFIX.x (float32 rows of RECOG_NFEAT) and OUT_PREFIX.y (int32).
 * Besides every true symbol, each run of 2-4 consecutive strokes that passes
 * the gate but spans several symbols is written as "junk".
 */
#include "../../core/src/recog/recog.h"
#include "../../core/src/recog/recog_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	int     cls, sym, n;
	RPoint *pts;
} S;

static FILE *fx, *fy;
static long  counts[2];

static void emit(const RStroke *s, int ns, float ref, int cls)
{
	float f[RECOG_NFEAT];
	recog_features(s, ns, ref, f);
	fwrite(f, sizeof f, 1, fx);
	fwrite(&cls, sizeof cls, 1, fy);
}

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	FILE *in = fopen(argv[1], "rb");
	if (!in) return 1;
	char p[512];
	snprintf(p, sizeof p, "%s.x", argv[2]);
	fx = fopen(p, "wb");
	snprintf(p, sizeof p, "%s.y", argv[2]);
	fy = fopen(p, "wb");
	int junk = atoi(argv[3]);
	int ns;
	while (fread(&ns, 4, 1, in) == 1) {
		S       *st = calloc((size_t) ns, sizeof(S));
		RStroke *rs = calloc((size_t) ns, sizeof(RStroke));
		for (int i = 0; i < ns; i++) {
			int h[3];
			if (fread(h, 4, 3, in) != 3) return 1;
			st[i].cls = h[0];
			st[i].sym = h[1];
			st[i].n   = h[2];
			st[i].pts = malloc(sizeof(RPoint) * (size_t) (h[2] ? h[2] : 1));
			if (fread(st[i].pts, sizeof(RPoint), (size_t) h[2], in) != (size_t) h[2]) return 1;
			rs[i].pts = st[i].pts;
			rs[i].n   = st[i].n;
		}
		float ref = recog_ref_height(rs, ns);
		/* true symbols */
		for (int i = 0; i < ns; i++) {
			if (st[i].cls < 0) continue;
			bool first = true;
			for (int j = 0; j < i; j++)
				if (st[j].sym == st[i].sym) first = false;
			if (!first) continue;
			RStroke g[RECOG_MAX_GROUP];
			int     k = 0;
			for (int j = i; j < ns && k < RECOG_MAX_GROUP; j++)
				if (st[j].sym == st[i].sym) g[k++] = rs[j];
			emit(g, k, ref, st[i].cls);
			counts[0]++;
		}
		/* junk runs */
		for (int i = 0; i < ns; i++)
			for (int k = 2; k <= RECOG_MAX_GROUP && i + k <= ns; k++) {
				bool ok = true, mixed = false;
				for (int j = i; j < i + k; j++) {
					if (st[j].cls < 0) ok = false;
					if (st[j].sym != st[i].sym) mixed = true;
				}
				if (!ok || !mixed || !recog_gate(&rs[i], k, ref)) continue;
				emit(&rs[i], k, ref, junk);
				counts[1]++;
			}
		for (int i = 0; i < ns; i++) free(st[i].pts);
		free(st);
		free(rs);
	}
	fprintf(stderr, "%ld symbols, %ld junk\n", counts[0], counts[1]);
	fclose(fx);
	fclose(fy);
	return 0;
}
