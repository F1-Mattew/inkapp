/*
 * font.h - TrueType text rendering with a glyph cache (stb_truetype).
 *
 * Fonts are addressed by style. When a glyph is missing from a font, the
 * sans font is used as a fallback, so math symbols such as the summation
 * sign or the partial-derivative sign always render.
 */
#ifndef MB_FONT_H
#define MB_FONT_H

#include "canvas.h"

typedef enum {
	FONT_SERIF = 0,     /* body text */
	FONT_SERIF_ITALIC,  /* emphasis, math variables */
	FONT_SERIF_BOLD,    /* strong text, headings */
	FONT_SANS,          /* interface labels, symbol fallback */
	FONT_SANS_BOLD,     /* interface buttons */
	FONT_COUNT
} FontStyle;

typedef struct {
	int ascent;  /* above the baseline, positive */
	int descent; /* below the baseline, positive */
	int line_height;
} FontMetrics;

/* Ink bounds of a glyph relative to the pen position on the baseline (y grows down). */
typedef struct {
	int x0, y0, x1, y1;
} GlyphBounds;

bool        fonts_init(const char *font_dir);
void        fonts_shutdown(void);
bool        font_has_glyph(FontStyle s, uint32_t cp);
FontMetrics font_metrics(FontStyle s, int px);
float       font_advance(FontStyle s, int px, uint32_t cp);
GlyphBounds font_glyph_bounds(FontStyle s, int px, uint32_t cp);
float       text_width(FontStyle s, int px, const char *utf8);
/* Draw a single code point; returns the advance. */
float draw_glyph(Canvas *c, FontStyle s, int px, float x, int baseline, uint32_t cp, uint8_t v);
/* Draw a UTF-8 string; returns the total advance. */
float draw_text(Canvas *c, FontStyle s, int px, float x, int baseline, const char *utf8, uint8_t v);
/* Draw a string centred horizontally in r and vertically on its cap height. */
void  draw_text_centered(Canvas *c, FontStyle s, int px, Rect r, const char *utf8, uint8_t v);
/* Truncate with an ellipsis so the text fits max_w; returns a newly allocated string. */
char *text_ellipsize(FontStyle s, int px, const char *utf8, int max_w);

#endif
