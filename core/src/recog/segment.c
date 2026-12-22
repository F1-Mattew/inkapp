/*
 * segment.c - which strokes make one symbol.
 *
 * People write a symbol's strokes one after the other, so a symbol is a run
 * of consecutive strokes (1 to RECOG_MAX_GROUP). Every run whose strokes are
 * close enough (recog_gate) is a candidate; the classifier scores it, and
 * dynamic programming keeps the split with the best total log-probability.
 * Runs that are not one symbol score badly because the network has a "junk"
 * class trained on exactly such runs.
 */
#include "recog.h"
#include "recog_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Classes the segmentation may use (NULL: all). Set by recog_text. */
static const bool *g_mask;
void recog_set_class_mask(const bool *mask) { g_mask = mask; }

/* Best non-junk class of a group and its log-probability. */
static float score_group(const RStroke *s, int ns, float ref, int *cls, float *prob, int *alt, float *alt_prob)
{
	float feat[RECOG_NFEAT];
	float *pr = malloc(sizeof(float) * (size_t) recog_class_count());
	recog_features(s, ns, ref, feat);
	recog_classify(feat, pr);
	int   junk = recog_junk_class();
	int   best = -1, second = -1;
	float bp = -1, sp = -1;
	for (int k = 0; k < recog_class_count(); k++) {
		if (k == junk || (g_mask && !g_mask[k])) continue;
		if (pr[k] > bp) {
			second = best, sp = bp;
			bp = pr[k], best = k;
		} else if (pr[k] > sp) {
			sp = pr[k], second = k;
		}
	}
	free(pr);
	*cls      = best;
	*prob     = bp;
	*alt      = second;
	*alt_prob = sp;
	return logf(bp > 1e-9f ? bp : 1e-9f);
}

int recog_segment(const RStroke *s, int ns, RSymbol *out, int max)
{
	if (ns <= 0) return 0;
	float  ref  = recog_ref_height(s, ns);
	float *best = malloc(sizeof(float) * (size_t) (ns + 1));
	int   *from = malloc(sizeof(int) * (size_t) (ns + 1));
	int   *cls  = malloc(sizeof(int) * (size_t) (ns + 1));
	float *prb  = malloc(sizeof(float) * (size_t) (ns + 1));
	int   *alt  = malloc(sizeof(int) * (size_t) (ns + 1));
	float *aprb = malloc(sizeof(float) * (size_t) (ns + 1));
	best[0] = 0;
	for (int i = 1; i <= ns; i++) {
		best[i] = -1e30f;
		from[i] = i - 1;
		cls[i]  = 0;
		prb[i]  = 0;
		alt[i]  = -1;
		aprb[i] = 0;
		for (int k = 1; k <= RECOG_MAX_GROUP && k <= i; k++) {
			const RStroke *g = &s[i - k];
			if (!recog_gate(g, k, ref)) continue;
			int   c, c2;
			float p, p2;
			/* a small cost per symbol so that, at equal odds, fewer symbols win */
			float v = best[i - k] + score_group(g, k, ref, &c, &p, &c2, &p2) - 0.3f;
			if (v > best[i]) {
				best[i] = v;
				from[i] = i - k;
				cls[i]  = c;
				prb[i]  = p;
				alt[i]  = c2;
				aprb[i] = p2;
			}
		}
	}
	/* walk back */
	int n = 0;
	for (int i = ns; i > 0; i = from[i]) n++;
	if (n > max) n = max;
	int k = n;
	for (int i = ns; i > 0 && k > 0; i = from[i]) {
		RSymbol *o = &out[--k];
		memset(o, 0, sizeof(*o));
		o->cls  = cls[i];
		o->prob = prb[i];
		o->alt      = alt[i];
		o->alt_prob = aprb[i];
		o->ns   = i - from[i];
		for (int j = 0; j < o->ns; j++) o->strokes[j] = from[i] + j;
		recog_bbox(&s[from[i]], o->ns, &o->x0, &o->y0, &o->x1, &o->y1);
	}
	free(best);
	free(from);
	free(cls);
	free(prb);
	free(alt);
	free(aprb);
	return n;
}
