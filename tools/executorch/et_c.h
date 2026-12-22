/* et_c.h - minimal C interface to an ExecuTorch model (float32 in, float32 out). */
#ifndef ET_C_H
#define ET_C_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct EtModel EtModel;
EtModel *et_load(const char *pte_path);            /* NULL on error */
/* Runs "forward" on one float tensor of shape dims[0..ndim). Copies the first
 * output into out (capacity out_cap floats) and its shape into out_dims.
 * Returns the number of floats written, or -1. */
long et_run(EtModel *m, const float *in, const int32_t *dims, int ndim,
            float *out, size_t out_cap, int32_t *out_dims, int *out_ndim);
/* Same, on a named method (e.g. "forward_128" in a bucketed model). */
long et_run_method(EtModel *m, const char *method, const float *in, const int32_t *dims, int ndim,
                   float *out, size_t out_cap, int32_t *out_dims, int *out_ndim);
/* Loads a method ahead of time (packs its weights); 0 on success. */
int et_load_method(EtModel *m, const char *method);
void et_free(EtModel *m);
#ifdef __cplusplus
}
#endif
#endif
