/*
 * ui.h - a tiny immediate-mode widget kit tuned for e-ink.
 *
 * Each frame, screens draw their widgets and register tap targets with an
 * id. Input handling then asks which id is under the finger. Widgets are
 * high-contrast, large (at least 9 mm) and never animated.
 */
#ifndef MB_UI_H
#define MB_UI_H

#include "../gfx/canvas.h"
#include "../gfx/font.h"

#define UI_MAX_HITS 160

typedef struct {
	int  id;
	Rect r;
} UiHit;

typedef struct {
	Canvas *c;
	int     dpi;
	UiHit   hits[UI_MAX_HITS];
	int     nhits;
	int     pressed; /* id drawn in the pressed state, 0 = none */
} UI;

typedef enum {
	BTN_PRIMARY,   /* filled black, white label: the main action */
	BTN_SECONDARY, /* outlined */
	BTN_QUIET,     /* label only, light frame */
	BTN_DISABLED,
} ButtonStyle;

typedef enum {
	ICON_BACK, ICON_CLOSE, ICON_PEN, ICON_ERASER, ICON_UNDO, ICON_REDO, ICON_TRASH,
	ICON_PREV, ICON_NEXT, ICON_PLUS, ICON_CHECK, ICON_CROSS, ICON_CHEVRON_UP, ICON_CHEVRON_DOWN,
	ICON_BULB, ICON_STAR, ICON_STAR_EMPTY, ICON_BACKSPACE, ICON_FLAME, ICON_LASSO,
} Icon;

/* Sizes are designed at 300 dpi and scaled with dp(). */
static inline int dp(const UI *ui, int v) { return v * ui->dpi / 300; }

enum { /* font sizes at 300 dpi */
	FS_TITLE = 54,
	FS_HEADING = 46,
	FS_BODY = 40,
	FS_LABEL = 34,
	FS_SMALL = 28,
};

void ui_begin(UI *ui);
void ui_hit(UI *ui, int id, Rect r);
int  ui_hit_test(const UI *ui, int x, int y);
Rect ui_hit_rect(const UI *ui, int id);

void ui_button(UI *ui, int id, Rect r, const char *label, ButtonStyle st);
void ui_icon_button(UI *ui, int id, Rect r, Icon icon, bool selected, bool enabled);
void ui_icon(Canvas *c, Icon icon, Rect r, uint8_t v);
void ui_stars(Canvas *c, int x, int y, int size, int filled, int total);
/* Segmented progress bar: done segments filled, current outlined thick. */
void ui_progress(Canvas *c, Rect r, int done, int total);

#endif
