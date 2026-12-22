/* palette.c - see palette.h */
#include "palette.h"

/* Kobo Advanced Notebook pen colours, in menu order. */
static const RGB PEN[PEN_COLOR_COUNT] = {
	{ 0x00, 0x00, 0x00 }, { 0xC6, 0x0C, 0x30 }, { 0xEE, 0x78, 0x30 }, { 0xFF, 0xD4, 0x4D }, { 0x00, 0x98, 0x5F },
	{ 0xA6, 0xFF, 0x00 }, { 0xEC, 0x94, 0xCE }, { 0x00, 0x65, 0xBD }, { 0x8D, 0x4C, 0xF6 }, { 0x94, 0x94, 0x94 },
};
/* Highlighter colours (drawn at 50% opacity); index 0 is the default gray. */
static const RGB HL[HL_COLOR_COUNT] = {
	{ 0x86, 0x86, 0x86 }, { 0xFB, 0xBC, 0x05 }, { 0xFF, 0x00, 0xFF }, { 0x00, 0xFF, 0xFF }, { 0x00, 0xFF, 0x00 },
};

/* Tint bytes: 1..9 = pen colours 1..9, 11..14 = highlighter colours 1..4 (already blended with white). */
enum { TINT_HL_BASE = 10 };

static RGB half(RGB c) { return (RGB) { (uint8_t) ((c.r + 255) / 2), (uint8_t) ((c.g + 255) / 2), (uint8_t) ((c.b + 255) / 2) }; }
static uint8_t luma(RGB c) { return (uint8_t) ((c.r * 299 + c.g * 587 + c.b * 114) / 1000); }

RGB tint_rgb(uint8_t tint, uint8_t gray)
{
	if (tint >= 1 && tint < PEN_COLOR_COUNT) return PEN[tint];
	if (tint > TINT_HL_BASE && tint < TINT_HL_BASE + HL_COLOR_COUNT) return half(HL[tint - TINT_HL_BASE]);
	return (RGB) { gray, gray, gray };
}

uint8_t tint_gray(uint8_t tint) { return luma(tint_rgb(tint, 0)); }

/* Black and gray need no tint: their gray value is exact. */
uint8_t pen_color_tint(int c) { return (c >= 1 && c < PEN_COLOR_COUNT - 1) ? (uint8_t) c : 0; }
uint8_t pen_color_gray(int c) { return luma(PEN[c >= 0 && c < PEN_COLOR_COUNT ? c : 0]); }
uint8_t hl_color_tint(int c) { return (c >= 1 && c < HL_COLOR_COUNT) ? (uint8_t) (TINT_HL_BASE + c) : 0; }
uint8_t hl_color_gray(int c) { return luma(half(HL[c >= 0 && c < HL_COLOR_COUNT ? c : 0])); }
