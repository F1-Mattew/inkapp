/*
 * screen.h - what an app needs to draw a screen and send only what changed.
 *
 *   draw the whole screen into s->canvas, then screen_update(s, REFRESH_UI)
 *
 * screen_update compares the canvas with what the panel shows (s->shown),
 * groups the changed rows into bands and refreshes each band's changed
 * columns, so a new button at the bottom and a new line at the top do not
 * refresh everything between them. Fast (black/white) refreshes are
 * remembered and sent again properly at the next normal refresh. Every
 * refresh goes through the session recorder (session_present).
 */
#ifndef MB_PLATFORM_SCREEN_H
#define MB_PLATFORM_SCREEN_H

#include "platform.h"

typedef struct {
	Canvas      *canvas;    /* draw here */
	Canvas      *shown;     /* what the panel shows */
	Rect         fast_debt; /* refreshed with REFRESH_FAST since the last normal refresh */
	bool         want_full; /* next update is a full (flashing) refresh */
	PlatformInfo info;
} Screen;

void screen_init(Screen *s, const PlatformInfo *info);
void screen_free(Screen *s);
/* Sends what changed; REFRESH_FULL sends the whole screen with a flash. */
void screen_update(Screen *s, RefreshMode mode);
/* Sends one rectangle as it is in the canvas. */
void screen_present(Screen *s, Rect r, RefreshMode mode);
/* After EV_RESUME: the panel content is unknown, refresh everything. */
void screen_invalidate(Screen *s);

#endif
