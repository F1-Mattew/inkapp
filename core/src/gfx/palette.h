/*
 * palette.h - the ink colours of the Kobo notebook.
 *
 * The canvas is grayscale. Coloured pixels also carry a "tint" byte that
 * names one of the colours below; the platform shows them in colour on
 * Kaleido panels, and grayscale screens simply use the gray value.
 *
 * Colours and their order come from the Kobo Advanced Notebook (firmware
 * 4.46): 10 pen colours, and 4 highlighter colours drawn at 50% opacity
 * (plus the default gray highlighter).
 */
#ifndef MB_PALETTE_H
#define MB_PALETTE_H

#include <stdint.h>

typedef struct {
	uint8_t r, g, b;
} RGB;

#define PEN_COLOR_COUNT 10 /* 0 = black ... 9 = gray */
#define HL_COLOR_COUNT 5   /* 0 = gray (default), then yellow, magenta, cyan, green */

/* What a tint byte looks like on screen. Tint 0 means "no colour: use the gray value". */
RGB     tint_rgb(uint8_t tint, uint8_t gray);
uint8_t tint_gray(uint8_t tint); /* luminance, for grayscale screens */

/* Tint and gray to draw with, for a pen colour or a highlighter colour. */
uint8_t pen_color_tint(int color);
uint8_t pen_color_gray(int color);
uint8_t hl_color_tint(int color);
uint8_t hl_color_gray(int color);

#endif
