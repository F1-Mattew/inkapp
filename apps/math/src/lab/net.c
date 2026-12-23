/* net.c - see net.h */
#include "net.h"

#include <math.h>
#include <string.h>

static uint32_t draw(uint32_t *s) /* xorshift, 24 bits */
{
	*s ^= *s << 13;
	*s ^= *s >> 17;
	*s ^= *s << 5;
	return *s >> 8;
}
static double small(uint32_t *s) { return draw(s) / 8388607.5 - 1; } /* -1..1 */
static int    pick(uint32_t *s, int lo, int hi) { return lo + (int) (draw(s) % (unsigned) (hi - lo + 1)); }

void net_init(TinyNet *net, int n, uint32_t seed)
{
	uint32_t s = seed * 2654435761u + 12345u;
	if (!s) s = 1;
	memset(net, 0, sizeof *net);
	net->n = n;
	for (int i = 0; i < 4; i++) draw(&s);
	for (int i = 0; i < n; i++) {
		net->w[i][0] = small(&s);
		net->w[i][1] = small(&s);
		net->b[i]    = small(&s);
		net->v[i]    = small(&s);
	}
}

double net_out(const TinyNet *net, double x, double y)
{
	double z = net->c;
	for (int i = 0; i < net->n; i++) z += net->v[i] * tanh(net->w[i][0] * x + net->w[i][1] * y + net->b[i]);
	return z;
}

/* -ln p of the right class, written so that a large z does not overflow */
static double point_loss(double z, bool in)
{
	double m = in ? z : -z;
	return m > 0 ? log1p(exp(-m)) : -m + log1p(exp(m));
}

double net_loss(const TinyNet *net, const NetPoint *p, int count)
{
	double sum = 0;
	for (int k = 0; k < count; k++) sum += point_loss(net_out(net, p[k].x, p[k].y), p[k].in);
	return sum / count;
}

int net_errors(const TinyNet *net, const NetPoint *p, int count)
{
	int n = 0;
	for (int k = 0; k < count; k++) n += (net_out(net, p[k].x, p[k].y) > 0) != p[k].in;
	return n;
}

void net_grad(const TinyNet *net, const NetPoint *p, int count, TinyNet *g)
{
	memset(g, 0, sizeof *g);
	g->n = net->n;
	for (int k = 0; k < count; k++) {
		double h[NET_MAX], z = net->c;
		for (int i = 0; i < net->n; i++) {
			h[i] = tanh(net->w[i][0] * p[k].x + net->w[i][1] * p[k].y + net->b[i]);
			z += net->v[i] * h[i];
		}
		double d = (1 / (1 + exp(-z)) - p[k].in) / count; /* p - y: softmax and cross-entropy together */
		g->c += d;
		for (int i = 0; i < net->n; i++) {
			double e = d * net->v[i] * (1 - h[i] * h[i]); /* back through the neuron */
			g->v[i] += d * h[i];
			g->b[i] += e;
			g->w[i][0] += e * p[k].x;
			g->w[i][1] += e * p[k].y;
		}
	}
}

void net_train(TinyNet *net, const NetPoint *p, int count, double rate, int steps)
{
	TinyNet g;
	while (steps-- > 0) {
		net_grad(net, p, count, &g);
		for (int i = 0; i < net->n; i++) {
			net->w[i][0] -= rate * g.w[i][0];
			net->w[i][1] -= rate * g.w[i][1];
			net->b[i] -= rate * g.b[i];
			net->v[i] -= rate * g.v[i];
		}
		net->c -= rate * g.c;
	}
}

/* ---- points to part ------------------------------------------------------------------- */

/* Draws for which the fewest neurons is beyond doubt, whatever the machine rounds: see test_net() */
static const int CLEAR[NET_KINDS][NET_VARIANTS] = { { 0, 3, 6, 11 }, { 3, 4, 6, 10 }, { 3, 7, 9, 18 }, { 0, 4, 5, 17 }, { 0, 1, 2, 3 } };

void net_start(TinyNet *net, int n, int kind, int variant) { net_init(net, n, (uint32_t) (n + 10 * CLEAR[kind][variant])); }

int net_need(int kind) { return kind < 4 ? kind + 1 : 0; }

/* Positive inside: a half plane, a band, a disc, two opposite corners, three stripes */
static double region(int kind, double x, double y)
{
	double a = fabs(x), b = fabs(y), m = fmin(a, b);
	switch (kind) {
	case 0: return x;
	case 1: return 1 - a;
	case 2: return 1.55 - hypot(x, y);
	case 3: return (x > 0) == (y > 0) ? m : -m;
	default: return a < 0.7 ? 0.7 - a : a < 2 ? -fmin(a - 0.7, 2 - a) : a - 2;
	}
}

int net_points(int kind, int variant, NetPoint *p)
{
	uint32_t rng = (uint32_t) (kind * 1000 + CLEAR[kind][variant]) * 2654435761u + 99u;
	double   turn = pick(&rng, 0, 15) * M_PI / 16, dx = pick(&rng, -10, 10) * 0.025, dy = pick(&rng, -10, 10) * 0.025;
	for (int n = 0; n < NET_POINTS;) {
		double x = pick(&rng, -300, 300) * 0.01, y = pick(&rng, -250, 250) * 0.01;
		double u = x * cos(turn) + y * sin(turn) - dx, w = -x * sin(turn) + y * cos(turn) - dy, d = region(kind, u, w);
		bool   good = fabs(d) > 0.22;
		for (int i = 0; i < n; i++) good = good && hypot(p[i].x - x, p[i].y - y) > (pick(&rng, 0, 150) ? 0.5 : 0.3);
		if (good) p[n++] = (NetPoint) { x, y, d > 0 };
	}
	return NET_POINTS;
}
