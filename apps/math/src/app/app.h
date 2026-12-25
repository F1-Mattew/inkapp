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
#include "ink/ink.h"
#include "../learn/mastery.h"
#include "../learn/progress.h"
#include "platform/session.h"
#include "ui/ui.h"

typedef enum { SCR_HOME, SCR_COURSE, SCR_LESSON, SCR_SUMMARY } ScreenId;

/* Tap target ids. Ranges are reserved for lists. */
enum {
	ID_NONE = 0,
	ID_BACK, ID_CLOSE, ID_CONTINUE, ID_HINT, ID_ANSWER, ID_NEXT_STEP, ID_SOLUTION, ID_GOT_IT, ID_NOT_YET,
	ID_TOOL_PEN, ID_TOOL_LASSO, ID_TOOL_ERASER, ID_MENU_BG, ID_ERASE_STROKE, ID_ERASE_PRECISE, ID_SEL_DELETE,
	ID_SEL_DONE, ID_SEL_CONVERT, ID_SEL_TEXT, ID_UNDO, ID_REDO, ID_CLEAR, ID_PAGE_PREV, ID_PAGE_NEXT, ID_PAGE_ADD,
	ID_COLLAPSE, ID_EXPAND, ID_REVIEW, ID_RESUME, ID_NEXT_LESSON, ID_NEXT_COURSE, ID_LIST_PREV, ID_LIST_NEXT, ID_HOME,
	ID_KEY_CLOSE, ID_KEY_CHECK, ID_KEY_BACKSPACE, ID_PREV_ITEM, ID_TRANSLATE, ID_SEE_COURSE, ID_BACK_TO_LESSON,
	ID_LAB_CHECK, ID_LAB_AGAIN,
	ID_KEY_BASE    = 200, /* + ASCII character */
	ID_CHOICE_BASE = 400, /* + choice index */
	ID_COURSE_BASE = 500, /* + course index */
	ID_LESSON_BASE = 1000, /* + lesson index */
	ID_PEN_TYPE_BASE  = 9000, /* + InkPen */
	ID_PEN_SIZE_BASE  = 9010, /* + size index */
	ID_PEN_COLOR_BASE = 9020, /* + colour index */
	ID_LANG_BASE      = 9100, /* + Lang */
	ID_LAB_STEP_BASE  = 9200, /* + 2 * parameter, + 1 for the + button */
};

typedef struct {
	Course *course;
	Lesson *lesson;
	int     item;
} SeqEntry;

/* The scratch paper tools, as in the Kobo Advanced Notebook. */
typedef enum { NB_PEN, NB_LASSO, NB_ERASER } NbTool;
typedef enum { ERASE_STROKE, ERASE_PRECISE } EraseMode;
typedef enum { MENU_NONE, MENU_PEN, MENU_ERASER } NbMenu;

#define NB_SIZES 5

/* Notebook settings: kept between items and sessions (data/notebook.txt). */
typedef struct {
	int tool;            /* NbTool */
	int pen;             /* InkPen chosen in the pen menu */
	int size[5];         /* size index (0..NB_SIZES-1) for each InkPen */
	int color;           /* colour of the writing pens (0..9) */
	int hl_color;        /* highlighter colour (0..4) */
	int erase_mode;      /* EraseMode */
} NbSettings;

/* What the learner did on an item, kept so that going back shows it as it was. */
typedef struct {
	bool     visited;
	int      revealed, hints, attempts;
	bool     done, correct, solution_open;
	unsigned wrong_mask;
	int      chosen;
	char     input[32];
	char    *feedback;
	Lab      lab;
	bool     lab_again;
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
	bool     keypad; /* for the answer of a number question, or a cell of a lab */
	bool     solution_open;
	bool     collapsed;
	bool     translated; /* this card is shown in the other language (the translate button) */
	char    *feedback; /* short message under the question */

	/* interactive exercise (labcard.c) */
	Lab      lab;
	LabView  view;             /* what the last drawing left to grab */
	Rect     lab_area;         /* view and steppers on screen */
	int      lab_held;         /* spot under the pen + 1, 0 = none */
	bool     lab_drags;        /* ... and it follows the pen */
	bool     lab_choosing;     /* ... unless the pen goes the other way: it came down between two */
	bool     lab_pending;      /* the pen moved since the last drawing */
	bool     lab_again;        /* extra practice: the card has its result already */
	int      lab_x, lab_y, lab_dx, lab_dy;
	uint32_t lab_start;
	int      lab_moves;        /* since the last check */

	/* scratch paper */
	InkDoc  *ink;
	char    *ink_path;
	NbMenu   menu;             /* open tool menu */
	bool     drawing, erasing, finger_pending;
	int      erase_mode;       /* of the gesture in progress */
	/* lasso */
	bool      lassoing;        /* drawing the loop */
	InkPoint *loop;
	int       nloop, loop_cap;
	int      *sel, nsel;       /* selected strokes */
	bool      reading;         /* turning them into text, which takes seconds */
	Rect      sel_box;
	int       drag;            /* 0 none, 1 move, 2 resize */
	int       drag_x, drag_y;  /* where the drag started */
	Rect      drag_shown;      /* outline drawn during the drag */
	/* finger swipe on the paper (page change) */
	int       swipe_x, swipe_y;
	bool      swiping;
	/* finger double-tap on writing: convert it (time and place of the last tap) */
	uint32_t  tap_ms;
	int       tap_x, tap_y;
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

	int  stars;        /* result, for the summary */
	char answers[160]; /* of the "ask" cards: "2 A, 3 C" */
} Run;

typedef struct App {
	PlatformInfo info;
	Canvas      *canvas; /* what we draw */
	Canvas      *shown;  /* what the panel shows */
	UI           ui;
	Library      lib;
	Progress    *prog;
	Mastery     *mastery;
	char        *data_dir;
	ScreenId     screen;
	int          course;      /* selected course index */
	int          list_page;   /* page in long lists */
	/* the lesson left for a full course ("Course" button): the course screen offers to go back to it */
	bool         has_back;
	int          back_course, back_lesson;
	int          see_lesson;  /* the chapter it was left for, outlined in the course list */
	Run          run;
	int          nav_count;   /* screen changes since the last full refresh */
	bool         want_full;
	Rect         ink_debt;    /* fresh ink sent fast: soft edges and dots around it are settled once the pen rests */
	bool         quit;
	bool         stylus_seen;
	NbSettings   nb;
	Lang         lang;        /* interface and course language (data/settings.txt) */
	int          today;
} App;

/* core */
void app_refresh(App *a, RefreshMode mode);
void app_navigated(App *a); /* call after switching screen or item */
void app_go(App *a, ScreenId s);
void app_present_rect(App *a, Rect r, RefreshMode mode);
void app_present_ink(App *a, Rect r); /* fresh pen ink: fast waveform, no settling needed */
void app_save(App *a);

/* settings (data/settings.txt) */
void app_settings_load(App *a);
void app_settings_save(App *a);
void app_set_lang(App *a, Lang lang);
Lang lang_other(Lang lang); /* the language the translate button switches to */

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
void lesson_save(App *a);  /* save everything (going to sleep), stay in the lesson */
void lesson_feedback(App *a, const char *msg);  /* the line under the exercise, NULL to clear */
void lesson_outcome(App *a, bool success);      /* the exercise is over: score, review date, save */
/* interactive exercises (labcard.c) */
void labcard_enter(App *a, const ItemState *st);  /* a new problem, or the one left in st */
void exercise_answered(App *a, bool success);     /* the same for an exercise */
void labcard_answered(App *a);                    /* an "ask" card: log what was seen */
int  labcard_draw(App *a, int x, int y, int w);   /* returns its height */
bool labcard_tap(App *a, int id);                 /* true if the id was one of its buttons */
bool labcard_ready(App *a);                       /* something new to check, and no cell empty */
bool labcard_event(App *a, const Event *ev);      /* true if consumed; NULL = nothing for a while */
/* scratch paper (notebook.c) */
void nb_settings_load(App *a);
void nb_settings_save(App *a);
void nb_item_reset(App *a);                 /* a new item: close menus, drop the selection */
void nb_free(App *a);
void nb_layer_paint(App *a, Rect area);
void nb_layer_rebuild(App *a);
int  nb_draw_tools(App *a, int x, int y, int s); /* toolbar part; returns the next x */
void nb_draw_overlay(App *a);               /* menus and the lasso selection, drawn last */
bool nb_tap(App *a, int id);                /* true if the id was a notebook control */
bool nb_convert(App *a, const int *sel, int n);      /* handwriting -> formula; true if converted */
bool nb_convert_text(App *a, const int *sel, int n); /* handwriting -> text, line by line */
bool lesson_ink_event(App *a, const Event *ev); /* true if consumed */
int  review_due_count(App *a);

/* shared drawing helpers */
void draw_top_bar(App *a, const char *title, int title_end); /* back arrow and title; the title stops at title_end */

#endif
