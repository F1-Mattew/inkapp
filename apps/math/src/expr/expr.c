/* expr.c - see expr.h. A recursive-descent parser building a tiny AST. */
#include "expr.h"
#include "util/util.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef enum { E_NUM, E_X, E_NEG, E_ADD, E_SUB, E_MUL, E_DIV, E_POW, E_FUNC } EKind;
typedef enum { F_SQRT, F_ABS, F_LN, F_LOG, F_EXP, F_SIN, F_COS, F_TAN } EFunc;

struct Expr {
	EKind  kind;
	double num;
	EFunc  fn;
	Expr  *l, *r;
};

typedef struct {
	const char *s;
	char       *err;
} P;

static Expr *mk(EKind k, Expr *l, Expr *r)
{
	Expr *e = xcalloc(1, sizeof *e);
	e->kind = k;
	e->l    = l;
	e->r    = r;
	return e;
}

void expr_free(Expr *e)
{
	if (!e) return;
	expr_free(e->l);
	expr_free(e->r);
	free(e);
}

static void fail(P *p, const char *msg)
{
	if (!p->err) p->err = xstrdup(msg);
}

/* Skip spaces and normalise a few Unicode operators to ASCII. Returns the current char. */
static int peek(P *p)
{
	for (;;) {
		while (*p->s == ' ' || *p->s == '\t') p->s++;
		const unsigned char *u = (const unsigned char *) p->s;
		if (u[0] == 0xE2 && u[1] == 0x88 && u[2] == 0x92) return '-'; /* U+2212 minus */
		if (u[0] == 0xC3 && u[1] == 0x97) return '*';                 /* U+00D7 times */
		if (u[0] == 0xC2 && u[1] == 0xB7) return '*';                 /* U+00B7 middle dot */
		if (u[0] == 0xE2 && u[1] == 0x8B && u[2] == 0x85) return '*'; /* U+22C5 dot operator */
		if (u[0] == 0xC3 && u[1] == 0xB7) return '/';                 /* U+00F7 division */
		return *p->s;
	}
}

static void advance(P *p)
{
	const unsigned char *u = (const unsigned char *) p->s;
	if (u[0] == 0xE2) p->s += 3;
	else if (u[0] == 0xC3 || u[0] == 0xC2) p->s += 2;
	else p->s++;
}

static Expr *parse_sum(P *p);
static Expr *parse_unary(P *p);

static Expr *parse_primary(P *p)
{
	int c = peek(p);
	if (isdigit(c) || c == '.' || c == ',') {
		char        buf[64];
		size_t      n = 0;
		const char *s = p->s;
		while ((isdigit((unsigned char) *s) || *s == '.' || (*s == ',' && isdigit((unsigned char) s[1]))) && n < sizeof buf - 1) {
			buf[n++] = *s == ',' ? '.' : *s;
			s++;
		}
		if ((*s == 'e' || *s == 'E') && (isdigit((unsigned char) s[1]) || ((s[1] == '-' || s[1] == '+') && isdigit((unsigned char) s[2])))) {
			buf[n++] = *s++;
			if (*s == '-' || *s == '+') buf[n++] = *s++;
			while (isdigit((unsigned char) *s) && n < sizeof buf - 1) buf[n++] = *s++;
		}
		buf[n] = 0;
		char *end;
		double v = strtod(buf, &end);
		if (*end || n == 0) {
			fail(p, "bad number");
			return mk(E_NUM, NULL, NULL);
		}
		p->s    = s;
		Expr *e = mk(E_NUM, NULL, NULL);
		e->num  = v;
		return e;
	}
	if (c == '(') {
		advance(p);
		Expr *e = parse_sum(p);
		if (peek(p) != ')') fail(p, "missing ')'");
		else advance(p);
		return e;
	}
	if (isalpha(c)) {
		const char *s = p->s;
		while (isalpha((unsigned char) *s)) s++;
		size_t len = (size_t) (s - p->s);
		static const struct {
			const char *name;
			EFunc       fn;
		} fns[] = { { "sqrt", F_SQRT }, { "abs", F_ABS }, { "ln", F_LN }, { "log", F_LOG },
		            { "exp", F_EXP },   { "sin", F_SIN }, { "cos", F_COS }, { "tan", F_TAN } };
		for (size_t i = 0; i < MB_ARRAY_LEN(fns); i++) {
			if (strlen(fns[i].name) == len && !strncmp(p->s, fns[i].name, len)) {
				p->s    = s;
				Expr *e = mk(E_FUNC, parse_unary(p), NULL);
				e->fn   = fns[i].fn;
				return e;
			}
		}
		if (len >= 2 && !strncmp(p->s, "pi", 2)) {
			p->s += 2;
			Expr *e = mk(E_NUM, NULL, NULL);
			e->num  = M_PI;
			return e;
		}
		if (*p->s == 'x') {
			p->s++;
			return mk(E_X, NULL, NULL);
		}
		if (*p->s == 'e') {
			p->s++;
			Expr *e = mk(E_NUM, NULL, NULL);
			e->num  = M_E;
			return e;
		}
		fail(p, "unknown name");
		p->s = s;
		return mk(E_NUM, NULL, NULL);
	}
	fail(p, c ? "unexpected character" : "unexpected end");
	return mk(E_NUM, NULL, NULL);
}

static Expr *parse_power(P *p)
{
	Expr *base = parse_primary(p);
	if (peek(p) == '^') {
		advance(p);
		return mk(E_POW, base, parse_unary(p)); /* right associative */
	}
	return base;
}

static Expr *parse_unary(P *p)
{
	int c = peek(p);
	if (c == '-') {
		advance(p);
		return mk(E_NEG, parse_unary(p), NULL);
	}
	if (c == '+') {
		advance(p);
		return parse_unary(p);
	}
	return parse_power(p);
}

static Expr *parse_product(P *p)
{
	Expr *e = parse_unary(p);
	for (;;) {
		int c = peek(p);
		if (c == '*' || c == '/') {
			advance(p);
			e = mk(c == '*' ? E_MUL : E_DIV, e, parse_unary(p));
		} else if (c == '(' || isalpha(c) || (isdigit(c) && e->kind != E_NUM)) {
			e = mk(E_MUL, e, parse_power(p)); /* implicit multiplication */
		} else {
			return e;
		}
		if (p->err) return e;
	}
}

static Expr *parse_sum(P *p)
{
	Expr *e = parse_product(p);
	for (;;) {
		int c = peek(p);
		if (c != '+' && c != '-') return e;
		advance(p);
		e = mk(c == '+' ? E_ADD : E_SUB, e, parse_product(p));
		if (p->err) return e;
	}
}

Expr *expr_parse(const char *src, char **err)
{
	P     p = { src, NULL };
	Expr *e = parse_sum(&p);
	if (!p.err && peek(&p) != 0) fail(&p, "unexpected text after expression");
	if (p.err) {
		if (err) *err = p.err;
		else free(p.err);
		expr_free(e);
		return NULL;
	}
	if (err) *err = NULL;
	return e;
}

double expr_eval(const Expr *e, double x)
{
	switch (e->kind) {
	case E_NUM: return e->num;
	case E_X: return x;
	case E_NEG: return -expr_eval(e->l, x);
	case E_ADD: return expr_eval(e->l, x) + expr_eval(e->r, x);
	case E_SUB: return expr_eval(e->l, x) - expr_eval(e->r, x);
	case E_MUL: return expr_eval(e->l, x) * expr_eval(e->r, x);
	case E_DIV: {
		double d = expr_eval(e->r, x);
		return d == 0 ? NAN : expr_eval(e->l, x) / d;
	}
	case E_POW: return pow(expr_eval(e->l, x), expr_eval(e->r, x));
	case E_FUNC: {
		double a = expr_eval(e->l, x);
		switch (e->fn) {
		case F_SQRT: return a < 0 ? NAN : sqrt(a);
		case F_ABS: return fabs(a);
		case F_LN: return a <= 0 ? NAN : log(a);
		case F_LOG: return a <= 0 ? NAN : log10(a);
		case F_EXP: return exp(a);
		case F_SIN: return sin(a);
		case F_COS: return cos(a);
		case F_TAN: return tan(a);
		}
	}
	}
	return NAN;
}

bool expr_uses_x(const Expr *e)
{
	if (!e) return false;
	return e->kind == E_X || expr_uses_x(e->l) || expr_uses_x(e->r);
}

bool expr_eval_const(const char *src, double *out, char **err)
{
	Expr *e = expr_parse(src, err);
	if (!e) return false;
	if (expr_uses_x(e)) {
		if (err) *err = xstrdup("unexpected variable x");
		expr_free(e);
		return false;
	}
	*out = expr_eval(e, 0);
	expr_free(e);
	if (isnan(*out) || isinf(*out)) {
		if (err) *err = xstrdup("undefined value");
		return false;
	}
	return true;
}
