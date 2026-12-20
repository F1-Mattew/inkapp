/*
 * app.h - application state shared by the screens.
 *
 * Screens (home, course, lesson, summary) each provide a render function
 * that draws the whole screen from the state, and a tap handler. The app
 * core redraws after every change and sends only the pixels that changed
 * to the e-ink panel (see app_refresh), which keeps refreshes small and
 * avoids flashing.
 */
#ifndef MB_APP_H
#define MB_APP_H

#include "../content/content.h"
#include "../ink/ink.h"
#include "../learn/progress.h"
#include "../platform/platform.h"
#include "../ui/ui.h"

typedef enum { SCR_HOME, SCR_COURSE, SCR_LESSON, SCR_SUMMARY } ScreenId;

/* Tap target ids. Ranges are reserved for lists. */
enum {
	ID_NONE = 0,
	ID_BACK, ID_CLOSE, ID_CONTINUE, ID_HINT, ID_ANSWER, ID_NEXT_STEP, ID_SOLUTION, ID_GOT_IT, ID_NOT_YET,
	ID_TOOL_PEN, ID_TOOL_ERASER, ID_UNDO, ID_REDO, ID_CLEAR, ID_PAGE_PREV, ID_PAGE_NEXT, ID_PAGE_ADD,
	ID_COLLAPSE, ID_EXPAND, ID_REVIEW, ID_RESUME, ID_NEXT_LESSON, ID_LIST_PREV, ID_LIST_NEXT, ID_HOME,
	ID_KEY_CLOSE, ID_KEY_CHECK, ID_KEY_BACKSPACE, ID_PREV_ITEM,
	ID_KEY_BASE    = 200, /* + ASCII character */
	ID_CHOICE_BASE = 400, /* + choice index */
	ID_COURSE_BASE = 500, /* + course index */
	ID_LESSON_BASE = 1000 /* + lesson index */
};

typedef struct {
	Course *course;
	Lesson *lesson;
	int     item;
} SeqEntry;

typedef enum { TOOL_DRAW, TOOL_ERASE } InkTool;

/* What the learner did on an item, kept so that going back shows it as it was. */
typedef struct {
	bool     visited;
	int      revealed, hints, attempts;
	bool     done, correct, solution_open;
	unsigned wrong_mask;
	int      chosen;
	char     input[32];
	char    *feedback;
} ItemState;

typedef struct {
	bool      review;
	Course   *course;
	int       lesson_index; /* lesson mode */
	SeqEntry *seq;
	int       nseq, pos;
	int       first_try_correct, exercises;
	ItemState *states; /* one per entry of seq */

	/* state of the current item */
	int      revealed; /* steps shown */
	int      hints;    /* hints shown */
	int      attempts; /* wrong answers so far */
	bool     done;     /* answered / finished */
	bool     correct;
	unsigned wrong_mask; /* choices answered wrong */
	int      chosen;
	char     input[32];
	bool     keypad;
	bool     solution_open;
	bool     collapsed;
	char    *feedback; /* short message under the question */

	/* scratch paper */
	InkDoc  *ink;
	char    *ink_path;
	InkTool  tool;
	int      width_idx;
	bool     drawing, erasing, finger_pending;
	bool     shaped;              /* the stroke in progress snapped to a shape */
	int      hold_x, hold_y;      /* where the pen rests (shape recognition) */
	uint32_t hold_since;
	int      last_x, last_y;
	Rect     ink_dirty;
	uint32_t last_flush;
	Canvas  *layer; /* background + ink of the current page */
	bool     layer_valid;
	Rect     scratch;  /* visible writing area (from the last render) */
	Rect     writable; /* full writing area behind the panel */

	int stars; /* result, for the summary */
} Run;

typedef struct App {
	PlatformInfo info;
	Canvas      *canvas; /* what we draw */
	Canvas      *shown;  /* what the panel shows */
	UI           ui;
	Library      lib;
	Progress    *prog;
	char        *data_dir;
	ScreenId     screen;
	int          course;      /* selected course index */
	int          list_page;   /* page in long lists */
	Run          run;
	int          nav_count;   /* screen changes since the last full refresh */
	bool         want_full;
	bool         quit;
	bool         stylus_seen;
	int          today;
} App;

/* core */
void app_refresh(App *a, RefreshMode mode);
void app_navigated(App *a); /* call after switching screen or item */
void app_go(App *a, ScreenId s);
void app_present_rect(App *a, Rect r, RefreshMode mode);
void app_save(App *a);

/* screens */
void home_render(App *a);
void home_tap(App *a, int id);
void course_render(App *a);
void course_tap(App *a, int id);
void lesson_render(App *a);
void lesson_tap(App *a, int id);
void lesson_key(App *a, EventType key);
void summary_render(App *a);
void summary_tap(App *a, int id);

/* lessons */
void lesson_start(App *a, Course *c, int lesson_index);
void review_start(App *a);
void lesson_leave(App *a); /* save scratch work, free state */
bool lesson_ink_event(App *a, const Event *ev); /* true if consumed */
int  review_due_count(App *a);
int  course_next_lesson(App *a, Course *c); /* first lesson without stars, or -1 */

/* shared drawing helpers */
void draw_top_bar(App *a, const char *title, bool back, bool close);

#endif
