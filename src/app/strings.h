/*
 * strings.h - every user-facing interface string in one place.
 *
 * To translate the interface, copy strings.c and change the values.
 * (Course text lives in content/ and is translated separately.)
 */
#ifndef MB_STRINGS_H
#define MB_STRINGS_H

typedef struct {
	const char *app_name;
	const char *continue_;
	const char *start;
	const char *next_step;
	const char *answer;
	const char *check;
	const char *solution;
	const char *got_it;
	const char *not_yet;
	const char *correct;
	const char *not_quite;
	const char *try_again;
	const char *the_answer_is;
	const char *hint;
	const char *why;
	const char *your_answer;
	const char *review;
	const char *review_due;   /* "%d to review" */
	const char *nothing_due;
	const char *resume;
	const char *courses;
	const char *lessons_done; /* "%d of %d lessons" */
	const char *minutes;      /* "%d min" */
	const char *streak;       /* "%d-day streak" */
	const char *lesson_done;
	const char *review_done;
	const char *score;        /* "%d of %d right the first time" */
	const char *scheduled;    /* "%d exercises will come back for review" */
	const char *next_lesson;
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
	const char *delete_, *done, *convert;
} Strings;

extern const Strings S;

#endif
