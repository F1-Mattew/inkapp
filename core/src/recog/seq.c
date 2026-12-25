/*
 * seq.c - line recogniser (see seq.h): preprocessing, int8 network, then
 * the search of ctc.c (LaTeX: best path when it finds nothing).
 */
#include "seq.h"

#include "../util/utf8.h"
#include "../util/util.h"
#ifdef INKAPP_EXECUTORCH
#include "../ml/seq_et.h"
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- preprocessing: must match tools/seqrec/ink.py ---- */

#define SEQ_STEP 0.15
#define SEQ_CLIP 8.0

static int cmp_double(const void *a, const void *b)
{
	double x = *(const double *) a, y = *(const double *) b;
	return (x > y) - (x < y);
}

/* numpy's median: mean of the two middle values for an even count. Sorts v. */
static double median(double *v, int n)
{
	qsort(v, (size_t) n, sizeof(double), cmp_double);
	return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

static double clipd(double v) { return v < -SEQ_CLIP ? -SEQ_CLIP : v > SEQ_CLIP ? SEQ_CLIP : v; }

float *seq_features(const RStroke *s, int ns, int *n)
{
	*n = 0;
	/* strokes without repeated points */
	int     total = 0;
	for (int i = 0; i < ns; i++) total += s[i].n;
	double *px  = xcalloc((size_t) total + 1, sizeof(double));
	double *py  = xcalloc((size_t) total + 1, sizeof(double));
	int    *beg = xcalloc((size_t) ns + 1, sizeof(int));
	int     nst = 0, np = 0;
	for (int i = 0; i < ns; i++) {
		int b = np;
		for (int k = 0; k < s[i].n; k++) {
			double x = s[i].pts[k].x, y = s[i].pts[k].y;
			if (np > b && px[np - 1] == x && py[np - 1] == y) continue;
			px[np] = x, py[np] = y, np++;
		}
		if (np > b) beg[nst++] = b;
	}
	beg[nst] = np;
	if (!nst) {
		free(px), free(py), free(beg);
		return xcalloc(1, sizeof(float));
	}
	/* scale: median size of the strokes that are not dots */
	double *ext = xcalloc((size_t) nst, sizeof(double));
	double  emax = 0;
	for (int i = 0; i < nst; i++) {
		double x0 = px[beg[i]], x1 = x0, y0 = py[beg[i]], y1 = y0;
		for (int k = beg[i]; k < beg[i + 1]; k++) {
			x0 = fmin(x0, px[k]), x1 = fmax(x1, px[k]);
			y0 = fmin(y0, py[k]), y1 = fmax(y1, py[k]);
		}
		ext[i] = fmax(x1 - x0, y1 - y0);
		emax   = fmax(emax, ext[i]);
	}
	int nb = 0;
	for (int i = 0; i < nst; i++)
		if (ext[i] >= emax / 20.0) ext[nb++] = ext[i];
	double scale = nb ? median(ext, nb) : 0;
	if (scale <= 0) scale = 1;
	free(ext);

	/* resample at a fixed step along each stroke */
	int     cap = 64, m = 0;
	double *rx = xmalloc(sizeof(double) * (size_t) cap), *ry = xmalloc(sizeof(double) * (size_t) cap);
	char   *pen = xmalloc((size_t) cap);
	double *cum = xcalloc((size_t) np + 1, sizeof(double));
	for (int i = 0; i < nst; i++) {
		int     b = beg[i], len = beg[i + 1] - beg[i];
		double *x = px + b, *y = py + b;
		for (int k = 0; k < len; k++) x[k] /= scale, y[k] /= scale;
		cum[0] = 0;
		for (int k = 1; k < len; k++) cum[k] = cum[k - 1] + sqrt((x[k] - x[k - 1]) * (x[k] - x[k - 1]) + (y[k] - y[k - 1]) * (y[k] - y[k - 1]));
		int cnt;
		if (len == 1) {
			cnt = 1;
		} else {
			int last = (int) (cum[len - 1] / SEQ_STEP);
			cnt      = last + 1 + (cum[len - 1] - last * SEQ_STEP > SEQ_STEP * 0.5);
		}
		if (m + cnt > cap) {
			while (m + cnt > cap) cap *= 2;
			rx  = xrealloc(rx, sizeof(double) * (size_t) cap);
			ry  = xrealloc(ry, sizeof(double) * (size_t) cap);
			pen = xrealloc(pen, (size_t) cap);
		}
		int j = 0;
		for (int k = 0; k < cnt; k++) {
			double t = (len == 1) ? 0 : (k * SEQ_STEP);
			if (len > 1 && k == cnt - 1 && cnt > (int) (cum[len - 1] / SEQ_STEP) + 1) t = cum[len - 1];
			if (len == 1) {
				rx[m] = x[0], ry[m] = y[0];
			} else {
				while (j < len - 2 && cum[j + 1] <= t) j++;
				double a = cum[j], bb = cum[j + 1];
				if (t >= cum[len - 1]) {
					rx[m] = x[len - 1], ry[m] = y[len - 1];
				} else {
					double f = (t - a) / (bb - a);
					rx[m]    = x[j] + f * (x[j + 1] - x[j]);
					ry[m]    = y[j] + f * (y[j + 1] - y[j]);
				}
			}
			pen[m++] = k == 0;
		}
	}
	free(cum);
	double *ys = xmalloc(sizeof(double) * (size_t) m);
	memcpy(ys, ry, sizeof(double) * (size_t) m);
	double ymed = median(ys, m);
	free(ys);
	float *f = xmalloc(sizeof(float) * (size_t) m * SEQ_NFEAT);
	for (int k = 0; k < m; k++) {
		f[k * 4 + 0] = (float) clipd(k ? rx[k] - rx[k - 1] : 0);
		f[k * 4 + 1] = (float) clipd(k ? ry[k] - ry[k - 1] : 0);
		f[k * 4 + 2] = pen[k] ? 1.0f : 0.0f;
		f[k * 4 + 3] = (float) clipd(ry[k] - ymed);
	}
	free(rx), free(ry), free(pen), free(px), free(py), free(beg);
	*n = m;
	return f;
}

/* ---- network ---- */

typedef struct {
	int           rows, cols;
	const float  *scale;
	const int8_t *q;
	const float  *bias; /* may be NULL */
} Mat;

struct SeqModel {
	int    nfeat, hidden, layers, c1, c2, nvocab, flags;
	char **tok;
	Mat    conv1, conv2, out;
	Mat   *wih, *whh; /* [layer * 2 + direction] */
	char  *blob;
#ifdef INKAPP_EXECUTORCH
	SeqEt *et; /* same network through ExecuTorch, if a .pte sits beside the .seq */
#endif
};

static bool take(const char **p, const char *end, size_t n)
{
	if ((size_t) (end - *p) < n) return false;
	*p += n;
	return true;
}

static bool read_mat(Mat *m, int rows, int cols, bool bias, const char **p, const char *end)
{
	m->rows = rows, m->cols = cols;
	m->scale = (const float *) *p;
	if (!take(p, end, sizeof(float) * (size_t) rows)) return false;
	m->q = (const int8_t *) *p;
	if (!take(p, end, (size_t) rows * (size_t) cols)) return false;
	m->bias = NULL;
	if (bias) {
		/* keep floats aligned: the blob is copied to aligned storage below */
		m->bias = (const float *) *p;
		if (!take(p, end, sizeof(float) * (size_t) rows)) return false;
	}
	return true;
}

SeqModel *seq_load(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (size < 40) {
		fclose(f);
		return NULL;
	}
	char *blob = xmalloc((size_t) size);
	bool  ok   = fread(blob, 1, (size_t) size, f) == (size_t) size;
	fclose(f);
	uint32_t h[8];
	if (!ok || memcmp(blob, "MBSQ", 4)) {
		free(blob);
		return NULL;
	}
	memcpy(h, blob + 4, sizeof h);
	if (h[0] != 1 || h[1] != SEQ_NFEAT || h[2] == 0 || h[2] > 1024 || h[3] == 0 || h[3] > 8 || h[6] < 2 || h[6] > 4096) {
		free(blob);
		return NULL;
	}
	SeqModel *m = xcalloc(1, sizeof(SeqModel));
	m->nfeat = (int) h[1], m->hidden = (int) h[2], m->layers = (int) h[3];
	m->c1 = (int) h[4], m->c2 = (int) h[5], m->nvocab = (int) h[6], m->flags = (int) h[7];
	m->tok    = xcalloc((size_t) m->nvocab, sizeof(char *));
	m->tok[0] = xstrdup("");
	const char *p = blob + 36, *end = blob + size;
	for (int k = 1; k < m->nvocab && ok; k++) {
		if (!take(&p, end, 1)) {
			ok = false;
			break;
		}
		int len = (unsigned char) p[-1];
		if (!take(&p, end, (size_t) len)) {
			ok = false;
			break;
		}
		m->tok[k] = xcalloc((size_t) len + 1, 1);
		memcpy(m->tok[k], p - len, (size_t) len);
	}
	/* the weights follow the vocabulary at any offset: copy them to an
	 * aligned buffer so floats can be read directly */
	if (ok) {
		size_t rest = (size_t) (end - p);
		char  *w    = xmalloc(rest + 16);
		memcpy(w, p, rest);
		free(blob);
		blob = w;
		p = w, end = w + rest;
		/* each block (scale floats, int8s, bias floats) may break float
		 * alignment; the int8 block size is rows*cols, a multiple of 4 for
		 * every matrix we write (rows are multiples of 4: 4H gates, or
		 * checked below) */
		int H = m->hidden;
		ok    = read_mat(&m->conv1, m->c1, m->nfeat * 3, true, &p, end) &&
		     read_mat(&m->conv2, m->c2, m->c1 * 3, true, &p, end);
		m->wih = xcalloc((size_t) m->layers * 2, sizeof(Mat));
		m->whh = xcalloc((size_t) m->layers * 2, sizeof(Mat));
		for (int l = 0; l < m->layers && ok; l++)
			for (int d = 0; d < 2 && ok; d++) {
				int in = l ? 2 * H : m->c2;
				ok     = read_mat(&m->wih[l * 2 + d], 4 * H, in, false, &p, end) &&
				     read_mat(&m->whh[l * 2 + d], 4 * H, H, true, &p, end);
			}
		ok = ok && read_mat(&m->out, m->nvocab, 2 * H, true, &p, end) && p == end;
		if (ok && ((m->nfeat * 3 * m->c1) % 4 || (m->c1 * 3 * m->c2) % 4 || (2 * H * m->nvocab) % 4)) ok = false;
	}
	m->blob = blob;
	if (!ok) {
		seq_free(m);
		return NULL;
	}
#ifdef INKAPP_EXECUTORCH
	/* INKAPP_ML=c turns the ExecuTorch backend off (comparisons, fallback) */
	const char *want = getenv("INKAPP_ML");
	size_t      len  = strlen(path);
	if (!(want && !strcmp(want, "c")) && len > 4 && !strcmp(path + len - 4, ".seq")) {
		char *pte = xstrdup(path);
		memcpy(pte + len - 4, ".pte", 4);
		m->et = seq_et_load(pte);
		if (m->et) LOG_INFO("%s: ExecuTorch backend, inks up to %d points", pte, seq_et_max_points(m->et));
		else LOG_INFO("%s: no ExecuTorch program, using the C network", pte);
		free(pte);
	}
#endif
	return m;
}

void seq_free(SeqModel *m)
{
	if (!m) return;
#ifdef INKAPP_EXECUTORCH
	if (m->et) seq_et_free(m->et);
#endif
	for (int k = 0; k < m->nvocab; k++) free(m->tok ? m->tok[k] : NULL);
	free(m->tok), free(m->wih), free(m->whh), free(m->blob), free(m);
}

int         seq_vocab(const SeqModel *m) { return m->nvocab; }
const char *seq_token(const SeqModel *m, int k) { return (k >= 0 && k < m->nvocab) ? m->tok[k] : ""; }
bool        seq_is_text(const SeqModel *m) { return m->flags & 1; }

/* y = W x (+ bias), x of m->cols floats */
static void matvec(const Mat *m, const float *x, float *y)
{
	for (int r = 0; r < m->rows; r++) {
		const int8_t *w = m->q + (size_t) r * (size_t) m->cols;
		float         a0 = 0, a1 = 0, a2 = 0, a3 = 0;
		int           j  = 0;
		for (; j + 3 < m->cols; j += 4) {
			a0 += w[j] * x[j];
			a1 += w[j + 1] * x[j + 1];
			a2 += w[j + 2] * x[j + 2];
			a3 += w[j + 3] * x[j + 3];
		}
		for (; j < m->cols; j++) a0 += w[j] * x[j];
		y[r] = (a0 + a1 + a2 + a3) * m->scale[r] + (m->bias ? m->bias[r] : 0);
	}
}

/* 1-D convolution, kernel 3, padding 1, then ReLU. x: n x in -> *tout x out */
static float *conv(const Mat *w, const float *x, int n, int in, int stride, int *tout)
{
	int    t2  = (n - 1) / stride + 1;
	float *y   = xmalloc(sizeof(float) * (size_t) t2 * (size_t) w->rows);
	float *win = xmalloc(sizeof(float) * (size_t) in * 3);
	for (int t = 0; t < t2; t++) {
		for (int k = 0; k < 3; k++) {
			int src = t * stride + k - 1;
			if (src < 0 || src >= n) memset(win + k * in, 0, sizeof(float) * (size_t) in);
			else memcpy(win + k * in, x + (size_t) src * (size_t) in, sizeof(float) * (size_t) in);
		}
		float *o = y + (size_t) t * (size_t) w->rows;
		matvec(w, win, o);
		for (int r = 0; r < w->rows; r++) o[r] = o[r] > 0 ? o[r] : 0;
	}
	free(win);
	*tout = t2;
	return y;
}

static float sigm(float v) { return 1.0f / (1.0f + expf(-v)); }

/* One direction of one LSTM layer; writes h into out[t * stride + off]. */
static void lstm_dir(const Mat *wih, const Mat *whh, const float *x, int n, int in, bool back, float *out,
                     int stride, int off)
{
	int    H = whh->cols;
	float *g = xmalloc(sizeof(float) * 4 * (size_t) H);
	float *r = xmalloc(sizeof(float) * 4 * (size_t) H);
	float *h = xcalloc((size_t) H, sizeof(float));
	float *c = xcalloc((size_t) H, sizeof(float));
	(void) in;
	for (int s = 0; s < n; s++) {
		int t = back ? n - 1 - s : s;
		matvec(wih, x + (size_t) t * (size_t) wih->cols, g);
		matvec(whh, h, r);
		for (int k = 0; k < H; k++) {
			float ig = sigm(g[k] + r[k]);
			float fg = sigm(g[H + k] + r[H + k]);
			float gg = tanhf(g[2 * H + k] + r[2 * H + k]);
			float og = sigm(g[3 * H + k] + r[3 * H + k]);
			c[k]     = fg * c[k] + ig * gg;
			h[k]     = og * tanhf(c[k]);
		}
		memcpy(out + (size_t) t * (size_t) stride + off, h, sizeof(float) * (size_t) H);
	}
	free(g), free(r), free(h), free(c);
}

static int g_et_fallbacks;
int        seq_et_fallbacks(void) { return g_et_fallbacks; }

float *seq_run(const SeqModel *m, const float *feat, int n, int *tout)
{
	*tout = 0;
	if (n <= 0) return NULL;
#ifdef INKAPP_EXECUTORCH
	if (m->et && n <= seq_et_max_points(m->et)) {
		float *lp = seq_et_run(m->et, feat, n, m->nvocab, tout);
		if (lp) return lp;
		g_et_fallbacks++;
		LOG_WARN("ExecuTorch run failed (%d points, %s): using the C network", n, seq_et_error());
	}
#endif
	int    t1, t2;
	float *a = conv(&m->conv1, feat, n, m->nfeat, 1, &t1);
	float *b = conv(&m->conv2, a, t1, m->c1, 2, &t2);
	free(a);
	int    H  = m->hidden, in = m->c2;
	float *x  = b;
	for (int l = 0; l < m->layers; l++) {
		float *y = xmalloc(sizeof(float) * (size_t) t2 * 2 * (size_t) H);
		lstm_dir(&m->wih[l * 2], &m->whh[l * 2], x, t2, in, false, y, 2 * H, 0);
		lstm_dir(&m->wih[l * 2 + 1], &m->whh[l * 2 + 1], x, t2, in, true, y, 2 * H, H);
		free(x);
		x  = y;
		in = 2 * H;
	}
	int    V  = m->nvocab;
	float *lp = xmalloc(sizeof(float) * (size_t) t2 * (size_t) V);
	for (int t = 0; t < t2; t++) {
		float *o = lp + (size_t) t * (size_t) V;
		matvec(&m->out, x + (size_t) t * 2 * (size_t) H, o);
		float mx = o[0];
		for (int k = 1; k < V; k++) mx = fmaxf(mx, o[k]);
		double sum = 0;
		for (int k = 0; k < V; k++) sum += exp(o[k] - mx);
		float lse = mx + (float) log(sum);
		for (int k = 0; k < V; k++) o[k] -= lse;
	}
	free(x);
	*tout = t2;
	return lp;
}

/* ---- formulas: best path (fallback) ---- */

static bool is_letter_cmd(const char *t) { return t[0] == '\\' && ((t[1] >= 'a' && t[1] <= 'z') || (t[1] >= 'A' && t[1] <= 'Z')); }

static bool alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/* MathWriting writes sin, cos... as plain letters: make them \sin, \cos...
 * (upright, with the right spacing). Takes and returns a malloc'ed string. */
static char *function_names(char *s)
{
	static const char *names[] = { "sin", "cos", "tan", "log", "lim", "exp", "ln" };
	size_t n = strlen(s), cap = n * 2 + 1, len = 0;
	char  *o = xmalloc(cap);
	for (size_t i = 0; i < n;) {
		bool done = false;
		if (i == 0 || (!alpha(s[i - 1]) && s[i - 1] != '\\')) {
			for (size_t k = 0; k < sizeof names / sizeof *names && !done; k++) {
				size_t l = strlen(names[k]);
				if (strncmp(s + i, names[k], l)) continue;
				o[len++] = '\\';
				memcpy(o + len, names[k], l);
				len += l;
				i += l;
				if (alpha(s[i])) o[len++] = ' ';
				done = true;
			}
		}
		if (!done) o[len++] = s[i++];
	}
	o[len] = 0;
	free(s);
	return o;
}

static char *latex_greedy(const SeqModel *m, const float *lp, int t)
{
	int    V   = m->nvocab;
	size_t cap = 64, len = 0;
	char  *s   = xmalloc(cap);
	s[0]       = 0;
	int prev = 0, depth = 0;
	const char *last = "";
	for (int i = 0; i < t; i++) {
		const float *o = lp + (size_t) i * (size_t) V;
		int          k = 0;
		for (int j = 1; j < V; j++)
			if (o[j] > o[k]) k = j;
		if (k != 0 && k != prev) {
			const char *tok = m->tok[k];
			if (!strcmp(tok, "}") && depth == 0) {
				prev = k;
				continue; /* unmatched brace */
			}
			depth += !strcmp(tok, "{") - !strcmp(tok, "}");
			bool sp = is_letter_cmd(last) && ((tok[0] >= 'a' && tok[0] <= 'z') || (tok[0] >= 'A' && tok[0] <= 'Z'));
			size_t need = len + strlen(tok) + 2 + (size_t) depth;
			if (need >= cap) {
				while (need >= cap) cap *= 2;
				s = xrealloc(s, cap);
			}
			if (sp) s[len++] = ' ';
			strcpy(s + len, tok);
			len += strlen(tok);
			last = tok;
		}
		prev = k;
	}
	if (len + (size_t) depth + 1 >= cap) s = xrealloc(s, len + (size_t) depth + 2);
	while (depth-- > 0) s[len++] = '}';
	s[len] = 0;
	return function_names(s);
}

char *seq_decode_latex(const SeqModel *m, const float *lp, int t)
{
	char *s;
	if (!ctc_search((const char *const *) m->tok, m->nvocab, lp, t, NULL, true, &s, 1)) return latex_greedy(m, lp, t);
	return function_names(s);
}

char *seq_decode_text(const SeqModel *m, const float *lp, int t, const Lexicon *lx)
{
	char *out;
	if (!ctc_search((const char *const *) m->tok, m->nvocab, lp, t, lx, false, &out, 1)) return xstrdup("");
	/* trim spaces */
	size_t n = strlen(out);
	while (n && out[n - 1] == ' ') out[--n] = 0;
	size_t s0 = 0;
	while (out[s0] == ' ') s0++;
	memmove(out, out + s0, n - s0 + 1);
	return out;
}
