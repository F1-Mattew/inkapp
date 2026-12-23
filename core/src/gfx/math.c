/* math.c - see math.h
 *
 * Structure:
 *   1. the node tree and its constructors,
 *   2. the parser (TeX subset -> tree),
 *   3. layout (tree -> sizes and child offsets),
 *   4. drawing.
 */
#include "math.h"
#include "font.h"
#include "../util/utf8.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- 1. nodes ------------------------------------------------------------ */

typedef enum {
	MN_ROW,     /* sequence of children */
	MN_SYM,     /* one code point */
	MN_TEXT,    /* upright text (\text{...}, \ln, ...) */
	MN_SCRIPTS, /* base with superscript and/or subscript */
	MN_FRAC,
	MN_SQRT,
	MN_ACCENT,
	MN_DELIM,   /* \left( ... \right) */
	MN_BOXED,
	MN_MATRIX,  /* \mat{a & b \\ c & d}: kids row by row, extra1 = columns */
	MN_SPACE,
} NodeKind;

/* Spacing classes, after TeX. */
typedef enum { CL_ORD, CL_OP, CL_BIN, CL_REL, CL_OPEN, CL_CLOSE, CL_PUNCT } AtomClass;

typedef enum { ACC_BAR, ACC_HAT, ACC_TILDE, ACC_VEC, ACC_DOT } AccentKind;

struct MathNode {
	NodeKind   kind;
	AtomClass  cls;
	FontStyle  font;
	uint32_t   cp;        /* MN_SYM; MN_DELIM: open delimiter */
	uint32_t   cp2;       /* MN_DELIM: close delimiter */
	char      *text;      /* MN_TEXT */
	float      em;        /* MN_SPACE */
	AccentKind accent;    /* MN_ACCENT */
	bool       big_op;    /* MN_SYM: \sum, \prod, \int */
	bool       limits;    /* MN_SCRIPTS: limits drawn above/below (display big ops) */
	MathNode **kids;      /* MN_ROW children; other kinds use the fixed slots below */
	int        nkids, capkids;
	MathNode  *a, *b, *c; /* base/body, sup or numerator, sub or denominator */

	/* layout results */
	int px;
	int w, asc, desc;
	int ox, oy;      /* offset of this node inside its parent (oy: baseline shift, down positive) */
	int rule_t;      /* rule thickness used by frac/sqrt/accent */
	int extra1, extra2; /* kind-specific layout values */
};

static MathNode *node_new(NodeKind k)
{
	MathNode *n = xcalloc(1, sizeof *n);
	n->kind     = k;
	n->cls      = CL_ORD;
	n->font     = FONT_SERIF;
	return n;
}

static void row_add(MathNode *row, MathNode *kid)
{
	if (row->nkids == row->capkids) {
		row->capkids = row->capkids ? row->capkids * 2 : 8;
		row->kids    = xrealloc(row->kids, (size_t) row->capkids * sizeof *row->kids);
	}
	row->kids[row->nkids++] = kid;
}

void math_free(MathNode *n)
{
	if (!n) return;
	for (int i = 0; i < n->nkids; i++) math_free(n->kids[i]);
	free(n->kids);
	math_free(n->a);
	math_free(n->b);
	math_free(n->c);
	free(n->text);
	free(n);
}

static MathNode *sym(uint32_t cp, FontStyle f, AtomClass cl)
{
	MathNode *n = node_new(MN_SYM);
	n->cp       = cp;
	n->font     = f;
	n->cls      = cl;
	return n;
}

static MathNode *text_node(const char *s, FontStyle f)
{
	MathNode *n = node_new(MN_TEXT);
	n->text     = xstrdup(s);
	n->font     = f;
	return n;
}

/* ---- 2. parser ------------------------------------------------------------ */

typedef struct {
	const char *s;
	char       *err;
	bool        roman; /* inside \mathrm{} */
	bool        bold;  /* inside \mathbf{} */
} Parser;

typedef struct {
	const char *name;
	uint32_t    cp;
	AtomClass   cls;
	bool        italic;
} SymDef;

static const SymDef SYMBOLS[] = {
	/* Greek lower case: italic, as in TeX */
	{ "alpha", 0x3B1, CL_ORD, true }, { "beta", 0x3B2, CL_ORD, true }, { "gamma", 0x3B3, CL_ORD, true },
	{ "delta", 0x3B4, CL_ORD, true }, { "epsilon", 0x3B5, CL_ORD, true }, { "varepsilon", 0x3B5, CL_ORD, true },
	{ "zeta", 0x3B6, CL_ORD, true }, { "eta", 0x3B7, CL_ORD, true }, { "theta", 0x3B8, CL_ORD, true },
	{ "iota", 0x3B9, CL_ORD, true }, { "kappa", 0x3BA, CL_ORD, true }, { "lambda", 0x3BB, CL_ORD, true },
	{ "mu", 0x3BC, CL_ORD, true }, { "nu", 0x3BD, CL_ORD, true }, { "xi", 0x3BE, CL_ORD, true },
	{ "pi", 0x3C0, CL_ORD, true }, { "rho", 0x3C1, CL_ORD, true }, { "sigma", 0x3C3, CL_ORD, true },
	{ "tau", 0x3C4, CL_ORD, true }, { "phi", 0x3C6, CL_ORD, true }, { "varphi", 0x3C6, CL_ORD, true },
	{ "chi", 0x3C7, CL_ORD, true }, { "psi", 0x3C8, CL_ORD, true }, { "omega", 0x3C9, CL_ORD, true },
	/* Greek upper case: upright */
	{ "Gamma", 0x393, CL_ORD, false }, { "Delta", 0x394, CL_ORD, false }, { "Theta", 0x398, CL_ORD, false },
	{ "Lambda", 0x39B, CL_ORD, false }, { "Xi", 0x39E, CL_ORD, false }, { "Pi", 0x3A0, CL_ORD, false },
	{ "Sigma", 0x3A3, CL_ORD, false }, { "Phi", 0x3A6, CL_ORD, false }, { "Psi", 0x3A8, CL_ORD, false },
	{ "Omega", 0x3A9, CL_ORD, false },
	/* binary operators */
	{ "cdot", 0x22C5, CL_BIN, false }, { "times", 0xD7, CL_BIN, false }, { "div", 0xF7, CL_BIN, false },
	{ "pm", 0xB1, CL_BIN, false }, { "mp", 0x2213, CL_BIN, false }, { "ast", 0x2217, CL_BIN, false },
	{ "star", 0x22C6, CL_BIN, false }, { "circ", 0x2218, CL_BIN, false }, { "bullet", 0x2219, CL_BIN, false },
	{ "cup", 0x222A, CL_BIN, false }, { "cap", 0x2229, CL_BIN, false },
	/* relations */
	{ "le", 0x2264, CL_REL, false }, { "leq", 0x2264, CL_REL, false }, { "ge", 0x2265, CL_REL, false },
	{ "geq", 0x2265, CL_REL, false }, { "ne", 0x2260, CL_REL, false }, { "neq", 0x2260, CL_REL, false },
	{ "approx", 0x2248, CL_REL, false }, { "equiv", 0x2261, CL_REL, false }, { "sim", 0x223C, CL_REL, false },
	{ "propto", 0x221D, CL_REL, false }, { "to", 0x2192, CL_REL, false }, { "rightarrow", 0x2192, CL_REL, false },
	{ "leftarrow", 0x2190, CL_REL, false }, { "Rightarrow", 0x21D2, CL_REL, false },
	{ "implies", 0x21D2, CL_REL, false }, { "Leftarrow", 0x21D0, CL_REL, false },
	{ "iff", 0x21D4, CL_REL, false }, { "Leftrightarrow", 0x21D4, CL_REL, false },
	{ "mapsto", 0x21A6, CL_REL, false }, { "in", 0x2208, CL_REL, false }, { "notin", 0x2209, CL_REL, false },
	{ "subset", 0x2282, CL_REL, false }, { "mid", 0x2223, CL_REL, false },
	/* big operators */
	{ "sum", 0x2211, CL_OP, false }, { "prod", 0x220F, CL_OP, false }, { "int", 0x222B, CL_OP, false },
	/* ordinary symbols */
	{ "infty", 0x221E, CL_ORD, false }, { "partial", 0x2202, CL_ORD, false }, { "nabla", 0x2207, CL_ORD, false },
	{ "ldots", 0x2026, CL_ORD, false }, { "dots", 0x2026, CL_ORD, false }, { "cdots", 0x22EF, CL_ORD, false },
	{ "prime", 0x2032, CL_ORD, false }, { "forall", 0x2200, CL_ORD, false }, { "exists", 0x2203, CL_ORD, false },
	{ "neg", 0xAC, CL_ORD, false }, { "emptyset", 0x2205, CL_ORD, false }, { "checkmark", 0x2713, CL_ORD, false },
	{ "square", 0x25A1, CL_ORD, false }, { "degree", 0xB0, CL_ORD, false }, { "ell", 0x2113, CL_ORD, false },
	{ "{", '{', CL_OPEN, false }, { "}", '}', CL_CLOSE, false }, { "%", '%', CL_ORD, false },
	{ "#", '#', CL_ORD, false }, { "&", '&', CL_ORD, false }, { "_", '_', CL_ORD, false },
	{ "$", '$', CL_ORD, false }, { "|", 0x2016, CL_ORD, false }, { "lvert", '|', CL_OPEN, false },
	{ "rvert", '|', CL_CLOSE, false }, { "langle", 0x27E8, CL_OPEN, false }, { "rangle", 0x27E9, CL_CLOSE, false },
	{ "lfloor", 0x230A, CL_OPEN, false }, { "rfloor", 0x230B, CL_CLOSE, false },
	{ "lceil", 0x2308, CL_OPEN, false }, { "rceil", 0x2309, CL_CLOSE, false },
};

/* Named functions printed upright. The last group is a convenience for statistics. */
static const char *FUNCTIONS[] = {
	"ln", "log", "exp", "sin", "cos", "tan", "min", "max", "lim", "arg", "det",
	"Var", "Cov", "Cor", "E", "SE", "argmin", "argmax",
};

static void perr(Parser *p, const char *msg, const char *detail)
{
	if (!p->err) p->err = detail ? xasprintf("%s: %s", msg, detail) : xstrdup(msg);
}

static void skip_ws(Parser *p)
{
	while (*p->s == ' ' || *p->s == '\t' || *p->s == '\n' || *p->s == '\r') p->s++;
}

static MathNode *parse_row(Parser *p, char terminator);
static MathNode *parse_atom(Parser *p);

/* Read a command name after the backslash. */
static char *read_cmd(Parser *p)
{
	const char *start = p->s;
	if ((*p->s >= 'a' && *p->s <= 'z') || (*p->s >= 'A' && *p->s <= 'Z')) {
		while ((*p->s >= 'a' && *p->s <= 'z') || (*p->s >= 'A' && *p->s <= 'Z')) p->s++;
	} else if (*p->s) {
		p->s++;
	}
	return xstrndup(start, (size_t) (p->s - start));
}

/* A mandatory argument: a {group} or a single atom. */
static MathNode *parse_arg(Parser *p)
{
	skip_ws(p);
	if (*p->s == '{') {
		p->s++;
		MathNode *r = parse_row(p, '}');
		if (*p->s == '}') p->s++;
		else perr(p, "missing '}'", NULL);
		return r;
	}
	if (!*p->s) {
		perr(p, "missing argument", NULL);
		return node_new(MN_ROW);
	}
	return parse_atom(p);
}

/* \mat{a & b \\ c & d}: every row must have as many cells as the first. */
static MathNode *parse_matrix(Parser *p)
{
	MathNode *n = node_new(MN_MATRIX);
	int       cols = 0, col = 0;
	skip_ws(p);
	if (*p->s != '{') {
		perr(p, "expected '{'", NULL);
		return n;
	}
	do {
		p->s++; /* '{', '&' or the second backslash */
		row_add(n, parse_row(p, '&'));
		col++;
		bool end = *p->s != '&';
		if (end && cols && col != cols) perr(p, "rows of different lengths in \\mat", NULL);
		if (end) cols = col, col = 0;
		if (*p->s == '\\') p->s++;
		else if (*p->s != '&' && *p->s != '}') perr(p, "missing '}'", NULL);
	} while (!p->err && *p->s != '}');
	if (*p->s == '}') p->s++;
	n->extra1 = cols;
	return n;
}

/* Raw text argument for \text{...}. */
static char *parse_raw_group(Parser *p)
{
	skip_ws(p);
	if (*p->s != '{') {
		perr(p, "expected '{'", NULL);
		return xstrdup("");
	}
	p->s++;
	const char *start = p->s;
	int         depth = 1;
	while (*p->s) {
		if (*p->s == '{') depth++;
		if (*p->s == '}' && --depth == 0) break;
		p->s++;
	}
	char *out = xstrndup(start, (size_t) (p->s - start));
	if (*p->s == '}') p->s++;
	else perr(p, "missing '}'", NULL);
	return out;
}

static uint32_t parse_delim(Parser *p)
{
	skip_ws(p);
	if (*p->s == '\\') {
		p->s++;
		char *c = read_cmd(p);
		uint32_t cp = 0;
		if (!strcmp(c, "{")) cp = '{';
		else if (!strcmp(c, "}")) cp = '}';
		else if (!strcmp(c, "|")) cp = 0x2016;
		else if (!strcmp(c, "langle")) cp = 0x27E8;
		else if (!strcmp(c, "rangle")) cp = 0x27E9;
		else if (!strcmp(c, "lvert") || !strcmp(c, "rvert")) cp = '|';
		else perr(p, "unknown delimiter", c);
		free(c);
		return cp;
	}
	if (*p->s == '.') {
		p->s++;
		return 0; /* invisible */
	}
	if (*p->s) return utf8_next(&p->s);
	perr(p, "missing delimiter", NULL);
	return 0;
}

static MathNode *parse_command(Parser *p)
{
	char     *name = read_cmd(p);
	MathNode *n    = NULL;

	if (!strcmp(name, "frac") || !strcmp(name, "dfrac") || !strcmp(name, "tfrac")) {
		n    = node_new(MN_FRAC);
		n->b = parse_arg(p);
		n->c = parse_arg(p);
	} else if (!strcmp(name, "sqrt")) {
		n    = node_new(MN_SQRT);
		n->a = parse_arg(p);
	} else if (!strcmp(name, "bar") || !strcmp(name, "overline") || !strcmp(name, "hat") ||
	           !strcmp(name, "widehat") || !strcmp(name, "tilde") || !strcmp(name, "widetilde") ||
	           !strcmp(name, "vec") || !strcmp(name, "dot")) {
		n         = node_new(MN_ACCENT);
		n->accent = (name[0] == 'b' || name[0] == 'o') ? ACC_BAR
		            : (strstr(name, "hat"))            ? ACC_HAT
		            : (strstr(name, "tilde"))          ? ACC_TILDE
		            : (name[0] == 'v')                 ? ACC_VEC
		                                               : ACC_DOT;
		n->a = parse_arg(p);
	} else if (!strcmp(name, "mat")) {
		n = parse_matrix(p);
	} else if (!strcmp(name, "boxed")) {
		n    = node_new(MN_BOXED);
		n->a = parse_arg(p);
	} else if (!strcmp(name, "text") || !strcmp(name, "textrm") || !strcmp(name, "mbox")) {
		char *t = parse_raw_group(p);
		n       = text_node(t, FONT_SERIF);
		free(t);
	} else if (!strcmp(name, "textbf")) {
		char *t = parse_raw_group(p);
		n       = text_node(t, FONT_SERIF_BOLD);
		free(t);
	} else if (!strcmp(name, "textit")) {
		char *t = parse_raw_group(p);
		n       = text_node(t, FONT_SERIF_ITALIC);
		free(t);
	} else if (!strcmp(name, "operatorname")) {
		char *t = parse_raw_group(p);
		n       = text_node(t, FONT_SERIF);
		n->cls  = CL_OP;
		free(t);
	} else if (!strcmp(name, "mathrm") || !strcmp(name, "mathbf")) {
		bool old_r = p->roman, old_b = p->bold;
		if (name[4] == 'r') p->roman = true;
		else p->bold = true;
		n        = parse_arg(p);
		p->roman = old_r;
		p->bold  = old_b;
	} else if (!strcmp(name, "left")) {
		n      = node_new(MN_DELIM);
		n->cp  = parse_delim(p);
		n->a   = parse_row(p, 0);
		n->cls = CL_OPEN;
		/* parse_row stops at \right */
		if (str_starts_with(p->s, "\\right")) {
			p->s += 6;
			n->cp2 = parse_delim(p);
		} else {
			perr(p, "\\left without \\right", NULL);
		}
	} else if (!strcmp(name, "big") || !strcmp(name, "Big") || !strcmp(name, "bigg") || !strcmp(name, "Bigg") ||
	           !strcmp(name, "displaystyle") || !strcmp(name, "limits")) {
		/* accepted and ignored */
		n = node_new(MN_ROW);
	} else if (!strcmp(name, ",") || !strcmp(name, "thinspace")) {
		n     = node_new(MN_SPACE);
		n->em = 3.0f / 18.0f;
	} else if (!strcmp(name, ":") || !strcmp(name, ">")) {
		n     = node_new(MN_SPACE);
		n->em = 4.0f / 18.0f;
	} else if (!strcmp(name, ";")) {
		n     = node_new(MN_SPACE);
		n->em = 5.0f / 18.0f;
	} else if (!strcmp(name, "!")) {
		n     = node_new(MN_SPACE);
		n->em = -3.0f / 18.0f;
	} else if (!strcmp(name, " ")) {
		n     = node_new(MN_SPACE);
		n->em = 0.3f;
	} else if (!strcmp(name, "quad")) {
		n     = node_new(MN_SPACE);
		n->em = 1.0f;
	} else if (!strcmp(name, "qquad")) {
		n     = node_new(MN_SPACE);
		n->em = 2.0f;
	} else {
		for (size_t i = 0; i < MB_ARRAY_LEN(FUNCTIONS) && !n; i++)
			if (!strcmp(name, FUNCTIONS[i])) {
				n      = text_node(name, FONT_SERIF);
				n->cls = CL_OP;
			}
		for (size_t i = 0; i < MB_ARRAY_LEN(SYMBOLS) && !n; i++)
			if (!strcmp(name, SYMBOLS[i].name)) {
				n = sym(SYMBOLS[i].cp, SYMBOLS[i].italic && !p->roman ? FONT_SERIF_ITALIC : FONT_SERIF, SYMBOLS[i].cls);
				n->big_op = SYMBOLS[i].cls == CL_OP;
			}
		if (!n) {
			perr(p, "unknown command", name);
			n = node_new(MN_ROW);
		}
	}
	free(name);
	return n;
}

static AtomClass classify(uint32_t cp)
{
	switch (cp) {
	case '+': case 0x2212: case 0xB1: case 0xD7: case 0x22C5: case 0xB7: case '*': return CL_BIN;
	case '=': case '<': case '>': case 0x2264: case 0x2265: case 0x2260: case 0x2248: case 0x2192:
	case 0x21D2: case 0x21D4: case 0x27FA: case 0x2261: case ':': return CL_REL;
	case '(': case '[': return CL_OPEN;
	case ')': case ']': case '!': return CL_CLOSE;
	case ',': case ';': return CL_PUNCT;
	case 0x2211: case 0x220F: case 0x222B: return CL_OP;
	default: return CL_ORD;
	}
}

static bool is_letter(uint32_t cp)
{
	return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= 0x3B1 && cp <= 0x3C9);
}

static MathNode *parse_atom(Parser *p)
{
	skip_ws(p);
	if (*p->s == '\\') {
		p->s++;
		return parse_command(p);
	}
	if (*p->s == '{') {
		p->s++;
		MathNode *r = parse_row(p, '}');
		if (*p->s == '}') p->s++;
		else perr(p, "missing '}'", NULL);
		return r;
	}
	uint32_t cp = utf8_next(&p->s);
	if (cp == '-') cp = 0x2212; /* proper minus sign */
	if (cp == '*') cp = 0x22C5;
	FontStyle f = FONT_SERIF;
	if (p->bold) f = FONT_SERIF_BOLD;
	else if (is_letter(cp) && !p->roman) f = FONT_SERIF_ITALIC;
	MathNode *n = sym(cp, f, classify(cp));
	n->big_op   = n->cls == CL_OP;
	return n;
}

/* Attach a script to the last child of row. */
static void attach_script(Parser *p, MathNode *row, bool sup)
{
	MathNode *base;
	if (row->nkids == 0) {
		base = node_new(MN_ROW); /* empty base, e.g. "^2" at the start */
		row_add(row, base);
	}
	base = row->kids[row->nkids - 1];
	MathNode *s;
	if (base->kind == MN_SCRIPTS && (sup ? base->b == NULL : base->c == NULL)) {
		s = base;
	} else {
		s      = node_new(MN_SCRIPTS);
		s->a   = base;
		s->cls = base->cls;
		row->kids[row->nkids - 1] = s;
	}
	MathNode *arg = parse_arg(p);
	if (sup) {
		if (s->b) { /* x'^2: append to existing prime superscript */
			MathNode *r = node_new(MN_ROW);
			row_add(r, s->b);
			row_add(r, arg);
			s->b = r;
		} else s->b = arg;
	} else s->c = arg;
}

static MathNode *parse_row(Parser *p, char terminator)
{
	MathNode *row = node_new(MN_ROW);
	for (;;) {
		skip_ws(p);
		if (!*p->s || p->err) break;
		if (terminator && *p->s == terminator) break;
		if (terminator == '&' && (*p->s == '}' || str_starts_with(p->s, "\\\\"))) break; /* a matrix cell */
		if (*p->s == '}' && terminator != '}') {
			perr(p, "unexpected '}'", NULL);
			break;
		}
		if (str_starts_with(p->s, "\\right")) {
			if (terminator == 0) break; /* handled by \left */
		}
		if (*p->s == '^' || *p->s == '_') {
			bool sup = *p->s == '^';
			p->s++;
			attach_script(p, row, sup);
			continue;
		}
		if (*p->s == '\'') {
			/* f' -> f with a prime superscript */
			MathNode *prime = sym(0x2032, FONT_SERIF, CL_ORD);
			p->s++;
			if (row->nkids == 0) row_add(row, node_new(MN_ROW));
			MathNode *base = row->kids[row->nkids - 1];
			if (base->kind == MN_SCRIPTS && base->c == NULL && base->b) {
				MathNode *r = node_new(MN_ROW);
				row_add(r, base->b);
				row_add(r, prime);
				base->b = r;
			} else {
				MathNode *s = node_new(MN_SCRIPTS);
				s->a        = base;
				s->b        = prime;
				row->kids[row->nkids - 1] = s;
			}
			continue;
		}
		row_add(row, parse_atom(p));
	}
	return row;
}

MathNode *math_parse(const char *tex, char **err)
{
	Parser    p   = { .s = tex };
	MathNode *row = parse_row(&p, 0);
	if (!p.err && *p.s) perr(&p, "unexpected text", p.s);
	if (p.err) {
		if (err) *err = p.err;
		else free(p.err);
		math_free(row);
		return NULL;
	}
	if (err) *err = NULL;
	return row;
}

/* ---- 3. layout ------------------------------------------------------------ */

static int script_px(int px) { return MB_MAX(16, px * 7 / 10); }

/* Height of the math axis (centre of '+' and fraction bars) above the baseline. */
static int axis_height(int px)
{
	GlyphBounds b = font_glyph_bounds(FONT_SERIF, px, '+');
	int         a = -(b.y0 + b.y1) / 2;
	return a > 0 ? a : px / 4;
}

static int rule_thickness(int px) { return MB_MAX(2, (px + 8) / 17); }

static void layout(MathNode *n, int px, bool display);

/* Inter-atom spacing in 18ths of an em. */
static int spacing(AtomClass left, AtomClass right)
{
	if (right == CL_BIN || left == CL_BIN) return 4;
	if (right == CL_REL || left == CL_REL) return 5;
	if (left == CL_PUNCT) return 3;
	if ((left == CL_OP && right == CL_ORD) || (left == CL_ORD && right == CL_OP)) return 3;
	return 0;
}

/* \left( ... \right), with or without an exponent: opens on its left side, closes on its right one. */
static bool is_fence(const MathNode *n) { return n->kind == MN_DELIM || (n->kind == MN_SCRIPTS && n->a && n->a->kind == MN_DELIM); }

static void layout_row(MathNode *n, int px, bool display)
{
	int       x    = 0;
	AtomClass prev = CL_OPEN; /* so that a leading minus is unary */
	n->asc = n->desc = 0;
	for (int i = 0; i < n->nkids; i++) {
		MathNode *k = n->kids[i];
		layout(k, px, display);
		AtomClass cl = k->cls;
		/* Binary operator in unary position becomes ordinary. */
		if (cl == CL_BIN && (prev == CL_OPEN || prev == CL_BIN || prev == CL_REL || prev == CL_PUNCT || prev == CL_OP))
			cl = CL_ORD;
		if (i > 0 && k->kind != MN_SPACE) x += spacing(prev, cl) * px / 18;
		k->ox = x;
		k->oy = 0;
		x += k->w;
		n->asc  = MB_MAX(n->asc, k->asc);
		n->desc = MB_MAX(n->desc, k->desc);
		if (k->kind != MN_SPACE) prev = is_fence(k) ? CL_CLOSE : cl;
	}
	/* A trailing binary operator would also be unary-ish; nothing to do. */
	n->w = x;
	if (n->nkids == 0) {
		n->asc  = px / 2;
		n->desc = 0;
	}
}

void layout(MathNode *n, int px, bool display)
{
	n->px = px;
	switch (n->kind) {
	case MN_ROW: layout_row(n, px, display); break;

	case MN_SYM: {
		int gpx = px;
		if (n->cp == 0x2032) gpx = px * 14 / 10; /* primes are tiny glyphs: draw them larger */
		if (n->big_op) gpx = display ? px * 16 / 10 : px * 12 / 10;
		GlyphBounds b = font_glyph_bounds(n->font, gpx, n->cp);
		n->extra1     = gpx;
		n->w          = (int) lroundf(font_advance(n->font, gpx, n->cp));
		/* Italic letters lean right: add a little room so the next upright glyph does not touch. */
		if (n->font == FONT_SERIF_ITALIC) n->w += px / 20;
		n->asc  = MB_MAX(-b.y0, px * 45 / 100);
		n->desc = MB_MAX(b.y1, 0);
		if (n->big_op) {
			/* centre big operators on the axis */
			int ax    = axis_height(px);
			int mid   = (b.y0 + b.y1) / 2; /* negative = above baseline */
			n->extra2 = -ax - mid;         /* vertical shift applied when drawing */
			n->asc    = -(b.y0 + n->extra2);
			n->desc   = MB_MAX(b.y1 + n->extra2, 0);
		}
		break;
	}

	case MN_TEXT: {
		FontMetrics m = font_metrics(n->font, px);
		n->w          = (int) lroundf(text_width(n->font, px, n->text));
		n->asc        = m.ascent * 85 / 100;
		n->desc       = m.descent;
		break;
	}

	case MN_SPACE:
		n->w   = (int) lroundf(n->em * px);
		n->asc = n->desc = 0;
		break;

	case MN_SCRIPTS: {
		MathNode *base = n->a;
		layout(base, px, display);
		int  spx    = script_px(px);
		bool limits = display && base->kind == MN_SYM && base->big_op && base->cp != 0x222B;
		n->limits   = limits;
		if (n->b) layout(n->b, spx, false);
		if (n->c) layout(n->c, spx, false);
		base->ox = 0;
		base->oy = 0;
		if (limits) {
			int gap = px / 8;
			int w   = base->w;
			if (n->b) w = MB_MAX(w, n->b->w);
			if (n->c) w = MB_MAX(w, n->c->w);
			base->ox = (w - base->w) / 2;
			n->asc   = base->asc;
			n->desc  = base->desc;
			if (n->b) {
				n->b->ox = (w - n->b->w) / 2;
				n->b->oy = -(base->asc + gap + n->b->desc);
				n->asc   = base->asc + gap + n->b->desc + n->b->asc;
			}
			if (n->c) {
				n->c->ox = (w - n->c->w) / 2;
				n->c->oy = base->desc + gap + n->c->asc;
				n->desc  = base->desc + gap + n->c->asc + n->c->desc;
			}
			n->w = w;
			break;
		}
		int x    = base->w;
		int up   = 0, down = 0;
		if (n->b) up = MB_MAX(px * 38 / 100, base->asc - n->b->asc * 55 / 100);
		if (n->c) down = MB_MAX(px * 20 / 100, base->desc + n->c->asc * 45 / 100 - base->desc / 2);
		if (n->b && n->c) {
			/* keep a minimum gap between superscript and subscript */
			int gap = (up - n->b->desc) - (n->c->asc - down);
			int min = px / 6;
			if (gap < min) down += min - gap;
		}
		n->w    = x;
		n->asc  = base->asc;
		n->desc = base->desc;
		int italic_kern = (base->kind == MN_SYM && base->font == FONT_SERIF_ITALIC) ? px / 20 : 0;
		if (n->b) {
			n->b->ox = x + italic_kern;
			n->b->oy = -up;
			n->w     = MB_MAX(n->w, x + italic_kern + n->b->w);
			n->asc   = MB_MAX(n->asc, up + n->b->asc);
		}
		if (n->c) {
			n->c->ox = x - (italic_kern ? italic_kern / 2 : 0);
			n->c->oy = down;
			n->w     = MB_MAX(n->w, n->c->ox + n->c->w);
			n->desc  = MB_MAX(n->desc, down + n->c->desc);
		}
		n->w += px / 24;
		break;
	}

	case MN_FRAC: {
		int cpx = display ? px : MB_MAX(18, px * 85 / 100);
		layout(n->b, cpx, display);
		layout(n->c, cpx, display);
		int t   = rule_thickness(px);
		int gap = MB_MAX(2, px / 7);
		int pad = px / 8;
		int ax  = axis_height(px);
		int w   = MB_MAX(n->b->w, n->c->w) + 2 * pad;
		n->rule_t = t;
		n->b->ox  = (w - n->b->w) / 2;
		n->b->oy  = -(ax + t / 2 + gap + n->b->desc);
		n->c->ox  = (w - n->c->w) / 2;
		n->c->oy  = -ax + t - t / 2 + gap + n->c->asc;
		n->w      = w + px / 12; /* breathing room on both sides */
		n->b->ox += px / 24;
		n->c->ox += px / 24;
		n->asc  = -n->b->oy + n->b->asc;
		n->desc = n->c->oy + n->c->desc;
		break;
	}

	case MN_SQRT: {
		layout(n->a, px, display);
		int t      = rule_thickness(px);
		int gap    = MB_MAX(3, px / 8);
		int h      = n->a->asc + n->a->desc + gap;
		int sign_w = MB_MAX(px * 45 / 100, h * 35 / 100);
		n->rule_t  = t;
		n->extra1  = sign_w;
		n->a->ox   = sign_w + px / 12;
		n->a->oy   = 0;
		n->w       = n->a->ox + n->a->w + px / 10;
		n->asc     = n->a->asc + gap + t;
		n->desc    = n->a->desc + t;
		break;
	}

	case MN_ACCENT: {
		layout(n->a, px, display);
		int t     = rule_thickness(px);
		int gap   = MB_MAX(2, px / 9);
		int h     = n->accent == ACC_BAR ? t : n->accent == ACC_DOT ? px / 7 : px / 4;
		n->rule_t = t;
		n->a->ox  = 0;
		n->a->oy  = 0;
		n->w      = n->a->w;
		/* accent sits just above the body's real ink */
		int top   = n->a->asc;
		n->extra1 = top + gap; /* distance from baseline to accent bottom */
		n->extra2 = h;
		n->asc    = top + gap + h;
		n->desc   = n->a->desc;
		break;
	}

	case MN_BOXED: {
		layout(n->a, px, display);
		int pad   = px / 4;
		int t     = rule_thickness(px);
		n->rule_t = t;
		n->a->ox  = pad + t;
		n->a->oy  = 0;
		n->w      = n->a->w + 2 * (pad + t);
		n->asc    = n->a->asc + pad + t;
		n->desc   = n->a->desc + pad + t;
		break;
	}

	case MN_MATRIX: {
		int cols = n->extra1, rows = n->nkids / cols, gap = px * 6 / 10, x = px * 4 / 10;
		int asc = px * 7 / 10, desc = px / 4, ax = axis_height(px);
		for (int i = 0; i < n->nkids; i++) {
			layout(n->kids[i], px, false);
			asc  = MB_MAX(asc, n->kids[i]->asc);
			desc = MB_MAX(desc, n->kids[i]->desc);
		}
		int rh = asc + desc + px / 5, h = rows * rh; /* centred on the axis */
		for (int k = 0; k < cols; k++) {
			int w = 0;
			for (int r = 0; r < rows; r++) w = MB_MAX(w, n->kids[r * cols + k]->w);
			for (int r = 0; r < rows; r++) {
				MathNode *cell = n->kids[r * cols + k];
				cell->ox       = x + (w - cell->w) / 2;
				cell->oy       = -ax - h / 2 + r * rh + px / 10 + asc;
			}
			x += w + (k + 1 < cols ? gap : 0);
		}
		n->rule_t = rule_thickness(px);
		n->w      = x + px * 4 / 10;
		n->asc    = ax + h / 2;
		n->desc   = h - h / 2 - ax;
		break;
	}

	case MN_DELIM: {
		layout(n->a, px, display);
		int ax     = axis_height(px);
		/* delimiter must cover the body symmetrically around the axis */
		int half   = MB_MAX(n->a->asc - ax, n->a->desc + ax);
		half       = MB_MAX(half + px / 10, px * 55 / 100);
		int target = 2 * half;
		/* find the glyph size whose '(' is about `target` tall */
		GlyphBounds b  = font_glyph_bounds(FONT_SERIF, px, '(');
		int         gh = MB_MAX(1, b.y1 - b.y0);
		int         dpx = MB_MAX(px, px * target / gh);
		n->extra1       = dpx;
		n->extra2       = half;
		int lw = n->cp ? (int) font_advance(FONT_SERIF, dpx, n->cp) : 0;
		int rw = n->cp2 ? (int) font_advance(FONT_SERIF, dpx, n->cp2) : 0;
		/* very tall delimiters get proportionally too wide: cap their advance */
		lw        = MB_MIN(lw, px * 6 / 10);
		rw        = MB_MIN(rw, px * 6 / 10);
		n->rule_t = lw;
		n->a->ox  = lw;
		n->a->oy  = 0;
		n->w      = lw + n->a->w + rw;
		n->asc    = MB_MAX(n->a->asc, half + ax);
		n->desc   = MB_MAX(n->a->desc, half - ax);
		break;
	}
	}
}

MathBox math_layout(MathNode *n, int px, bool display)
{
	layout(n, px, display);
	MathBox b = { n->w, n->asc, n->desc };
	return b;
}

/* ---- 4. drawing ------------------------------------------------------------ */

/* Draw a delimiter glyph scaled to a target height, centred on the axis. */
static void draw_delim(Canvas *c, uint32_t cp, int dpx, int x, int axis_y, int max_w, uint8_t v)
{
	if (!cp) return;
	GlyphBounds b   = font_glyph_bounds(FONT_SERIF, dpx, cp);
	int         mid = (b.y0 + b.y1) / 2;
	int         adv = (int) font_advance(FONT_SERIF, dpx, cp);
	int         dx  = adv > max_w ? -(adv - max_w) / 2 : 0;
	draw_glyph(c, FONT_SERIF, dpx, (float) (x + dx), axis_y - mid, cp, v);
}

static void draw(Canvas *c, const MathNode *n, int x, int y, uint8_t v)
{
	x += n->ox;
	y += n->oy;
	switch (n->kind) {
	case MN_ROW:
		for (int i = 0; i < n->nkids; i++) draw(c, n->kids[i], x, y, v);
		break;
	case MN_SYM:
		draw_glyph(c, n->font, n->extra1, (float) x, y + (n->big_op ? n->extra2 : 0), n->cp, v);
		break;
	case MN_TEXT:
		draw_text(c, n->font, n->px, (float) x, y, n->text, v);
		break;
	case MN_SPACE: break;
	case MN_SCRIPTS:
		draw(c, n->a, x, y, v);
		if (n->b) draw(c, n->b, x, y, v);
		if (n->c) draw(c, n->c, x, y, v);
		break;
	case MN_FRAC: {
		int ax = axis_height(n->px);
		int t  = n->rule_t;
		canvas_fill_rect(c, rect_make(x + n->px / 24, y - ax - t / 2, n->w - n->px / 12, t), v);
		draw(c, n->b, x, y, v);
		draw(c, n->c, x, y, v);
		break;
	}
	case MN_SQRT: {
		int   t   = n->rule_t;
		float top = (float) (y - n->asc + t / 2.0f);
		float bot = (float) (y + n->a->desc);
		float sw  = (float) n->extra1;
		float mid = y - (n->a->asc) * 0.35f;
		/* the radical: short rising tick, long descent, long ascent, then the overbar */
		canvas_line(c, x + sw * 0.05f, mid + t, x + sw * 0.28f, mid - t * 0.5f, t, v);
		canvas_line(c, x + sw * 0.28f, mid - t * 0.5f, x + sw * 0.55f, bot, t * 1.6f, v);
		canvas_line(c, x + sw * 0.55f, bot, x + sw, top, t, v);
		canvas_fill_rect(c, rect_make(x + (int) sw, (int) (top - t / 2.0f), n->w - (int) sw - n->px / 20, t), v);
		draw(c, n->a, x, y, v);
		break;
	}
	case MN_ACCENT: {
		draw(c, n->a, x, y, v);
		int  t     = n->rule_t;
		int  w     = n->a->w;
		/* single italic letters: shift the accent right to follow the slant, trim the width */
		bool slant = n->a->kind == MN_SYM && n->a->font == FONT_SERIF_ITALIC;
		int  x0    = x + (slant ? n->px / 10 : n->px / 20);
		int  x1    = x + w - (slant ? n->px / 20 : n->px / 20);
		if (n->a->kind == MN_SCRIPTS) x1 = x + n->a->a->w; /* accent over the base only */
		int bottom = y - n->extra1;
		int h      = n->extra2;
		float cx   = (x0 + x1) / 2.0f;
		switch (n->accent) {
		case ACC_BAR: canvas_fill_rect(c, rect_make(x0, bottom - t, x1 - x0, t), v); break;
		case ACC_HAT: {
			float hw = MB_MAX((x1 - x0) / 2.0f, n->px * 0.22f);
			canvas_line(c, cx - hw, (float) bottom, cx, (float) (bottom - h), t, v);
			canvas_line(c, cx, (float) (bottom - h), cx + hw, (float) bottom, t, v);
			break;
		}
		case ACC_TILDE: {
			float hw = MB_MAX((x1 - x0) / 2.0f, n->px * 0.22f);
			float px0 = cx - hw, py0 = bottom - h / 2.0f;
			for (int i = 1; i <= 12; i++) {
				float u  = i / 12.0f;
				float px = cx - hw + 2 * hw * u;
				float py = bottom - h / 2.0f - sinf(u * 6.2831853f) * h / 2.0f;
				canvas_line(c, px0, py0, px, py, t, v);
				px0 = px;
				py0 = py;
			}
			break;
		}
		case ACC_VEC: {
			float yy = bottom - h / 2.0f;
			canvas_line(c, (float) x0, yy, (float) x1, yy, t, v);
			canvas_line(c, (float) x1 - h / 2.0f, yy - h / 2.5f, (float) x1, yy, t, v);
			canvas_line(c, (float) x1 - h / 2.0f, yy + h / 2.5f, (float) x1, yy, t, v);
			break;
		}
		case ACC_DOT: canvas_disc(c, cx, bottom - h / 2.0f, h / 2.0f, v); break;
		}
		break;
	}
	case MN_BOXED: {
		int t = n->rule_t;
		canvas_stroke_rect(c, rect_make(x, y - n->asc, n->w, n->asc + n->desc), t, v);
		draw(c, n->a, x, y, v);
		break;
	}
	case MN_MATRIX: {
		int t = n->rule_t, lip = n->px / 5, pad = n->px / 12, h = n->asc + n->desc, top = y - n->asc;
		for (int side = 0; side < 2; side++) {
			int bar = side ? x + n->w - pad - t : x + pad, in = side ? x + n->w - pad - lip : x + pad;
			canvas_fill_rect(c, rect_make(bar, top, t, h), v);
			canvas_fill_rect(c, rect_make(in, top, lip, t), v);
			canvas_fill_rect(c, rect_make(in, top + h - t, lip, t), v);
		}
		for (int i = 0; i < n->nkids; i++) draw(c, n->kids[i], x, y, v);
		break;
	}
	case MN_DELIM: {
		int ax = axis_height(n->px);
		int lw = n->rule_t;
		draw_delim(c, n->cp, n->extra1, x, y - ax, lw, v);
		draw(c, n->a, x, y, v);
		draw_delim(c, n->cp2, n->extra1, x + lw + n->a->w, y - ax, n->w - lw - n->a->w, v);
		break;
	}
	}
}

void math_draw(Canvas *c, const MathNode *n, int x, int baseline, uint8_t v) { draw(c, n, x - n->ox, baseline - n->oy, v); }
