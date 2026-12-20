/*
 * gate.c - could a run of strokes be one symbol? Used both to pick the
 * candidates in segment.c and to make the "junk" training samples.
 */
#include "recog_internal.h"

void recog_bbox(const RStroke *s, int ns, float *x0, float *y0, float *x1, float *y1)
{
	*x0 = *y0 = 1e30f;
	*x1 = *y1 = -1e30f;
	for (int i = 0; i < ns; i++)
		for (int j = 0; j < s[i].n; j++) {
			const RPoint *p = &s[i].pts[j];
			if (p->x < *x0) *x0 = p->x;
			if (p->x > *x1) *x1 = p->x;
			if (p->y < *y0) *y0 = p->y;
			if (p->y > *y1) *y1 = p->y;
		}
}

bool recog_gate(const RStroke *s, int ns, float ref)
{
	if (ns <= 1) return true;
	if (ns > RECOG_MAX_GROUP) return false;
	float bx0[RECOG_MAX_GROUP], by0[RECOG_MAX_GROUP], bx1[RECOG_MAX_GROUP], by1[RECOG_MAX_GROUP];
	for (int i = 0; i < ns; i++) recog_bbox(&s[i], 1, &bx0[i], &by0[i], &bx1[i], &by1[i]);
	float gx = ref * 0.3f, gy = ref * 0.6f;
	/* connected components over "boxes nearly touch" */
	int comp[RECOG_MAX_GROUP];
	for (int i = 0; i < ns; i++) comp[i] = i;
	bool changed = true;
	while (changed) {
		changed = false;
		for (int i = 0; i < ns; i++)
			for (int j = 0; j < ns; j++) {
				if (comp[i] == comp[j]) continue;
				bool near = bx0[i] - gx <= bx1[j] && bx0[j] - gx <= bx1[i] && by0[i] - gy <= by1[j] &&
				            by0[j] - gy <= by1[i];
				if (near) {
					int a = comp[i] < comp[j] ? comp[i] : comp[j];
					comp[i] = comp[j] = a;
					changed = true;
				}
			}
	}
	for (int i = 1; i < ns; i++)
		if (comp[i] != comp[0]) return false;
	float x0, y0, x1, y1;
	recog_bbox(s, ns, &x0, &y0, &x1, &y1);
	/* no symbol is much wider than tall, except long flat ones (=, arrows) */
	if (x1 - x0 > ref * 3 && y1 - y0 > ref * 0.8f) return false;
	return true;
}
