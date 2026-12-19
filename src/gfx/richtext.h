/*
 * richtext.h - paragraphs of text with inline formulas.
 *
 * Markup (a deliberately small Markdown subset):
 *   *italic*   **bold**   $inline math$   $$display math$$   \$ for a dollar
 *   A line break in the source string ('\n') starts a new paragraph.
 *   A paragraph starting with "- " is a bullet point.
 *
 * Layout wraps the text to a width; drawing is then just blitting glyphs.
 */
#ifndef MB_RICHTEXT_H
#define MB_RICHTEXT_H

#include "canvas.h"
#include "font.h"

typedef struct RichText RichText;

typedef struct {
	int       px;         /* font size in pixels */
	FontStyle font;       /* base font (FONT_SERIF for content, FONT_SANS for UI) */
	int       width;      /* wrap width */
	bool      center;     /* centre each line */
	int       para_gap;   /* extra space between paragraphs, in pixels */
} RichStyle;

RichText *rich_layout(const char *src, RichStyle st, char **err);
int       rich_height(const RichText *rt);
int       rich_width(const RichText *rt); /* widest line */
void      rich_draw(Canvas *c, const RichText *rt, int x, int y, uint8_t v);
void      rich_free(RichText *rt);
/* Check that every formula in src parses; returns false and sets *err otherwise. */
bool      rich_validate(const char *src, char **err);

#endif
