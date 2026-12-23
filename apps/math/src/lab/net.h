/*
 * net.h - a very small neural network, trained on the spot.
 *
 * Two inputs, one layer of tanh neurons, one output z; the probability of the
 * class "in" is sigmoid(z). Trained by plain gradient descent on the mean
 * cross-entropy of all the points: nothing hidden, the same as in the lessons.
 */
#ifndef MB_NET_H
#define MB_NET_H

#include <stdbool.h>
#include <stdint.h>

#define NET_MAX 8

enum { NET_POINTS = 40, NET_KINDS = 5, NET_VARIANTS = 4 };

typedef struct {
	int    n;                                    /* neurons in the hidden layer */
	double w[NET_MAX][2], b[NET_MAX], v[NET_MAX], c; /* h = tanh(w x + b), z = v h + c */
} TinyNet;

typedef struct {
	double x, y;
	bool   in;
} NetPoint;

void   net_init(TinyNet *net, int n, uint32_t seed); /* small random weights */
double net_out(const TinyNet *net, double x, double y); /* z */
double net_loss(const TinyNet *net, const NetPoint *p, int count);
int    net_errors(const TinyNet *net, const NetPoint *p, int count); /* points on the wrong side */
void   net_grad(const TinyNet *net, const NetPoint *p, int count, TinyNet *grad); /* of the loss, laid out like the weights */
void   net_train(TinyNet *net, const NetPoint *p, int count, double rate, int steps);

/* Sets of NET_POINTS points to part. Kinds: a half plane, a band, a disc, two
 * opposite corners, three stripes. Returns their number. */
int  net_points(int kind, int variant, NetPoint *p);
void net_start(TinyNet *net, int n, int kind, int variant); /* net_init for these points */
int  net_need(int kind); /* the fewest neurons that part them after 1000 steps at rate 1; 0 = not sure */

#endif
