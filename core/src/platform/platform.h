/*
 * platform.h - the only interface between the app and the hardware.
 *
 * Two implementations exist:
 *   - platform/kobo: FBInk for the e-ink screen, evdev for touch, stylus
 *     and buttons. Used on the device.
 *   - platform/sim: a headless simulator that replays a script of input
 *     events and writes screenshots. Used for development and tests.
 *
 * The app draws into a full-screen Canvas and calls platform_present()
 * with the regions that changed and how they should be refreshed.
 */
#ifndef MB_PLATFORM_H
#define MB_PLATFORM_H

#include "../gfx/canvas.h"

typedef enum {
	EV_NONE = 0,
	EV_TOUCH_DOWN, /* finger */
	EV_TOUCH_MOVE,
	EV_TOUCH_UP,
	EV_PEN_DOWN,   /* stylus tip (or eraser end) touching the screen */
	EV_PEN_MOVE,
	EV_PEN_UP,
	EV_KEY_NEXT,   /* page-turn button: forward */
	EV_KEY_PREV,   /* page-turn button: back */
	EV_KEY_POWER,  /* power button or sleep cover: the device is about to sleep */
	EV_QUIT,       /* the platform asks the app to quit (signal, end of script) */
	EV_SUSPEND,    /* the system (Nickel) took the screen, e.g. its sleep screen: save everything */
	EV_RESUME,     /* we have the screen again (woke up): repaint all of it */
	EV_JOB,        /* the background job finished: x holds its result (platform_job_start) */
} EventType;

typedef enum { PEN_TIP, PEN_ERASER, PEN_HIGHLIGHTER } PenTool;

typedef struct {
	EventType type;
	int       x, y;     /* screen pixels */
	int       pressure; /* 0..255, stylus only */
	PenTool   tool;     /* stylus only */
	uint32_t  time;     /* milliseconds */
} Event;

typedef enum {
	REFRESH_UI,   /* clean grayscale update without flashing (text, buttons) */
	REFRESH_FAST, /* fastest update (ink strokes, things being dragged): draws black and white, leaves a pixel alone when asked for gray */
	REFRESH_FULL, /* flashing full refresh that removes ghosting */
} RefreshMode;

typedef struct {
	int  width, height; /* portrait screen size in pixels */
	int  dpi;
	bool has_stylus;
	const char *name;   /* device name for logs */
} PlatformInfo;

/* Initialise; returns false if the screen or input cannot be opened. */
bool platform_init(int argc, char **argv, PlatformInfo *info);
/* Copy `r` of the canvas to the screen and refresh it. */
void platform_present(const Canvas *c, Rect r, RefreshMode mode);
/* Wait up to timeout_ms (-1 = forever) for an event. Returns false on timeout. */
bool platform_wait_event(Event *ev, int timeout_ms);
/* Restore the screen and release input devices. */
void platform_shutdown(void);
/* Inside inkapp (INKAPP_CHAIN set by inkapp.sh), a program leaves its last
 * frame on screen when it quits, for the next one to draw over: Nickel's
 * screen is put back only when the launcher closes, which calls this with
 * false. Without INKAPP_CHAIN the screen is always given back. */
void platform_keep_screen(bool keep);

/* Something is under way that sleep would interrupt, although nobody touches
 * the screen: counts as activity. Cheap, call it as often as needed. */
void platform_stay_awake(void);

/* Background job (job.c, shared by every platform): run fn(arg) in a child
 * process, so the screen keeps answering while it works (a chess bot, a
 * recogniser). Its int result arrives as an EV_JOB event. One job at a time:
 * starting a job cancels the previous one. In a session replay the job is
 * not run; the recorded result is delivered instead, so replays stay exact.
 * fn must not touch the screen or input devices. */
bool platform_job_start(int (*fn)(void *arg), void *arg);
void platform_job_cancel(void);
bool platform_job_running(void);
/* For platform implementations. */
int  job_fd(void);              /* readable when the result is ready, -1 if no job */
bool job_collect(Event *ev);    /* reads the result into an EV_JOB event, ends the job */
void job_set_replay(bool on);   /* jobs are not run (session replay) */

#endif
