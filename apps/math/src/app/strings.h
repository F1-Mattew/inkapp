/*
 * strings.h - every user-facing interface string in one place.
 *
 * One table per language (see Lang in content.h). To add a language, add a
 * table in strings.c. Course text lives in content/ and is translated there.
 */
#ifndef MB_STRINGS_H
#define MB_STRINGS_H

#include "../content/content.h"

typedef struct {
	const char *app_name;
	const char *continue_;
	const char *start;
	const char *next_step;
	const char *next; /* on the keypad: the next empty cell */
	const char *answer;
	const char *check;
	const char *solution;
	const char *got_it;
	const char *not_yet;
	const char *correct;
	const char *not_quite;
	const char *try_again;
	const char *another;       /* one more problem of the same kind */
	const char *skip;
	const char *the_answer_is;
	const char *hint;
	const char *why;
	const char *your_answer;
	const char *review;
	const char *review_due;   /* "%d to review" */
	const char *nothing_due;
	const char *resume;
	const char *short_courses, *full_courses; /* the two sides of the home screen */
	const char *lessons_done; /* "%d of %d lessons" */
	const char *minutes;      /* "%d min" */
	const char *streak;       /* "%d-day streak" */
	const char *lesson_done;
	const char *review_done;
	const char *score;        /* "%d of %d right the first time" */
	const char *scheduled;    /* "%d exercises will come back for review" */
	const char *next_lesson, *next_course, *your_answers;
	const char *back_to_course;
	const char *back_home;
	const char *show_question;
	const char *did_you_get_it;
	const char *solution_title;
	const char *page;         /* "%d/%d" */
	const char *no_content;
	const char *step;         /* "Step %d" */
	const char *quit;
	const char *question_hidden;
	const char *pen_names[5];  /* ballpoint, fountain, calligraphy, brush, highlighter */
	const char *pen_title, *size_title, *color_title;
	const char *eraser_title, *erase_stroke, *erase_precise, *clear_page;
	const char *delete_, *done, *convert, *to_formula, *to_text, *reading;
	const char *language;      /* this language's own name: "English", "Français" */
	const char *translate_to;  /* short label of the button that shows this language: "EN", "FR" */
	const char *full_course;   /* top-bar button that opens the full course on this topic */
	const char *too_hard;      /* shown after a miss: open the full course */
	const char *lesson;        /* the same two, from an exercise set to the lesson of its own course */
	const char *too_hard_lesson;
	const char *back_to;       /* "Back to: %s" (the lesson you came from) */
} Strings;

extern const Strings  STRINGS[LANG_COUNT];
extern const Strings *g_strings; /* the interface language */
#define S (*g_strings)

void strings_set_lang(Lang lang);

#endif
