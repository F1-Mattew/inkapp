/* ml_compare.c - the ExecuTorch backend must compute what the C network does.
 * Built only with ML=executorch (make ml-compare); runs on the device or
 * under qemu-arm:  ml-compare MODELS_DIR
 * For each model with a .pte, runs both backends on inks of many lengths and
 * reports the largest difference, whether the decoded text is the same, and
 * the time each backend takes. Exit code 1 on any mismatch. */
#include "recog/seq.h"
#include "util/util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static unsigned g_seed = 1;
static float    rnd(void) { return (float) ((g_seed = g_seed * 1103515245u + 12345u) >> 8 & 0xffff) / 65536.0f; }

int main(int argc, char **argv)
{
	const char *dir      = argc > 1 ? argv[1] : "core/models";
	const char *names[]  = { "math", "text" };
	int         lens[]   = { 3, 17, 50, 64, 100, 129, 250, 400, 512, 600 };
	int         failures = 0;
	for (int k = 0; k < 2; k++) {
		char path[512];
		snprintf(path, sizeof path, "%s/%s.seq", dir, names[k]);
		setenv("INKAPP_ML", "c", 1);
		SeqModel *c = seq_load(path);
		unsetenv("INKAPP_ML");
		SeqModel *e = seq_load(path);
		if (!c || !e) {
			printf("%s: cannot load\n", path);
			return 1;
		}
		for (size_t i = 0; i < sizeof lens / sizeof lens[0]; i++) {
			int    n = lens[i];
			float *f = malloc(sizeof(float) * 4 * (size_t) n);
			float  y = 0;
			for (int j = 0; j < n; j++) {
				f[j * 4]     = (rnd() - 0.5f) * 0.4f;
				f[j * 4 + 1] = (rnd() - 0.5f) * 0.4f;
				f[j * 4 + 2] = j == 0 || rnd() < 0.05f;
				f[j * 4 + 3] = y += f[j * 4 + 1] * 0.3f;
			}
			/* each backend runs twice and the second run is timed: the first
			 * call of an ExecuTorch method loads it and packs its weights */
			int tc, te;
			free(seq_run(c, f, n, &tc));
			free(seq_run(e, f, n, &te));
			double t0 = now_ms();
			float *lc = seq_run(c, f, n, &tc);
			double t1 = now_ms();
			float *le = seq_run(e, f, n, &te);
			double t2 = now_ms();
			float  d  = tc == te ? 0 : INFINITY;
			for (int j = 0; j < tc * seq_vocab(c) && tc == te; j++) d = fmaxf(d, fabsf(lc[j] - le[j]));
			char *sc = seq_is_text(c) ? seq_decode_text(c, lc, tc, NULL) : seq_decode_latex(c, lc, tc);
			char *se = seq_is_text(e) ? seq_decode_text(e, le, te, NULL) : seq_decode_latex(e, le, te);
			bool  ok = d < 1e-3f && !strcmp(sc, se);
			failures += !ok;
			printf("%s n=%3d: max difference %.1e, same text %s, C %.0f ms, ExecuTorch %.0f ms%s\n", names[k], n,
			       d, strcmp(sc, se) ? "NO" : "yes", t1 - t0, t2 - t1, ok ? "" : "  MISMATCH");
			free(lc), free(le), free(sc), free(se), free(f);
		}
		seq_free(c), seq_free(e);
	}
	/* peak memory of the whole run (both backends, all models) */
	char *st = file_read_all("/proc/self/status", NULL);
	char *hwm = st ? strstr(st, "VmHWM:") : NULL;
	if (hwm) printf("peak memory: %.*s\n", (int) strcspn(hwm + 6, "\n"), hwm + 6);
	free(st);
	/* a failed ExecuTorch run falls back to the C network: equal results
	 * then prove nothing, so say it */
	if (seq_et_fallbacks()) {
		printf("ml-compare: ExecuTorch FAILED %d time(s), the C network answered instead: the times above are C vs C\n",
		       seq_et_fallbacks());
		return 2;
	}
	printf("%s\n", failures ? "ml-compare: MISMATCH" : "ml-compare: both backends agree");
	return failures ? 1 : 0;
}
