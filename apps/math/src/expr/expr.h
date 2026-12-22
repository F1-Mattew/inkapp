/*
 * expr.h - arithmetic expressions with one variable x.
 *
 * Used for two things:
 *   - checking numeric answers ("7/2", "3,5", "-0.4", "sqrt(2)" all work),
 *   - plotting curves in figures ("(x-3)^2 + 1").
 * Supports + - * / ^, parentheses, implicit multiplication ("2x", "3(x+1)"),
 * the constants pi and e, and sqrt, abs, ln, log, exp, sin, cos, tan.
 * A comma between digits is read as a decimal separator.
 */
#ifndef MB_EXPR_H
#define MB_EXPR_H

#include <stdbool.h>

typedef struct Expr Expr;

Expr  *expr_parse(const char *src, char **err);
double expr_eval(const Expr *e, double x); /* NAN when undefined */
void   expr_free(Expr *e);
bool   expr_uses_x(const Expr *e);
/* Parse and evaluate an expression without x. */
bool   expr_eval_const(const char *src, double *out, char **err);

#endif
