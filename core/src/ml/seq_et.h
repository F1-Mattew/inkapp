/*
 * seq_et.h - optional ExecuTorch backend for the line recogniser (recog/seq.c).
 *
 * Built only with `make kobo ML=executorch ET_BUILD=...` (docs/executorch.md). The
 * program (.pte) comes from tools/executorch/convert_seq.py: the same network
 * and weights as the .seq file, one method "forward_<T>" per length bucket.
 * seq.c uses it when a .pte sits beside the .seq and the ink fits a bucket;
 * otherwise, or on any error, it computes with its own C code. Both give the
 * same log-probabilities up to float rounding (checked by convert_seq.py).
 */
#ifndef MB_ML_SEQ_ET_H
#define MB_ML_SEQ_ET_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SeqEt SeqEt;

SeqEt *seq_et_load(const char *pte_path); /* NULL if missing or invalid */
void   seq_et_free(SeqEt *e);
int    seq_et_max_points(const SeqEt *e); /* longest ink it takes */
/* Log-probabilities (*tout x vocab, malloc'ed) for n points of features
 * (n x 4); NULL if the ink does not fit or the run failed. */
float *seq_et_run(SeqEt *e, const float *feat, int n, int vocab, int *tout);

/* Why the last call failed (static text, empty if none). */
const char *seq_et_error(void);

#ifdef __cplusplus
}
#endif

#endif
