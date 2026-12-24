/*
 * line_et.h - ready-made readers of a handwritten line, through ExecuTorch.
 *
 * Built only with `make kobo ML=executorch ET_BUILD=...` (docs/executorch.md).
 * The programs (.pte) come from tools/executorch/convert_line.py: networks
 * other people trained on pictures of writing (PP-OCRv6, PyLaia).
 */
#ifndef MB_ML_LINE_ET_H
#define MB_ML_LINE_ET_H

#include "../recog/recog.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LineEt LineEt;

LineEt *line_et_load(const char *pte_path); /* NULL if missing or invalid */
void    line_et_free(LineEt *e);

const RFrame *line_et_frame(const LineEt *e); /* the picture it wants */
/* Its characters as UTF-8 strings; 0 is the blank. The same for every reader. */
int                line_et_vocab(const LineEt *e);
const char *const *line_et_tokens(const LineEt *e);

/* Log-probabilities (*steps x vocab, malloc'ed) for a picture of its height;
 * NULL if the run failed. */
float *line_et_run(LineEt *e, const float *picture, int width, int *steps);

/* Why the last call failed (static text, empty if none). */
const char *line_et_error(void);

#ifdef __cplusplus
}
#endif

#endif
