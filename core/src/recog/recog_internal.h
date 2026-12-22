/* recog_internal.h - helpers shared by the recogniser and its training tool. */
#ifndef MB_RECOG_INTERNAL_H
#define MB_RECOG_INTERNAL_H

#include "recog.h"

void recog_bbox(const RStroke *s, int ns, float *x0, float *y0, float *x1, float *y1);
/* Could strokes s[0..ns-1] be one symbol? (close together, plausible size) */
bool recog_gate(const RStroke *s, int ns, float ref);

/* Restrict the classes recog_segment may pick (NULL: all of them). */
void recog_set_class_mask(const bool *mask);

/* Layout thresholds (sup, sub, small, line, tiny) for tools/recog/eval.c. */
void recog_layout_tune(const float *p);

#endif
