/*
 * progress.h - what the learner has done, saved in a small text file.
 *
 * Two mechanisms borrowed from apps that work:
 *   - Lesson mastery (Khan Academy / Duolingo): each lesson earns 1-3 stars
 *     from the share of exercises answered right on the first try.
 *   - Spaced review (Leitner boxes, as in Anki): every exercise is scheduled
 *     for review; a right answer pushes it further away (1, 3, 7, 16, 35
 *     days), a wrong answer brings it back tomorrow.
 */
#ifndef MB_PROGRESS_H
#define MB_PROGRESS_H

#include "util/util.h"

#define LEITNER_BOXES 5

typedef struct {
	char *key; /* course/lesson */
	int   stars;
	int   best_correct, best_total;
} LessonProgress;

typedef struct {
	char *key; /* course/lesson/item */
	int   box; /* 1..LEITNER_BOXES */
	int   due; /* day number (see today_days) */
	int   seen, wrong;
} ItemProgress;

typedef struct {
	char           *path;
	bool            whole;    /* the file on disk is a good one: worth a backup */
	LessonProgress *lessons;
	int             nlessons;
	ItemProgress   *items;
	int             nitems;
	int             streak;   /* consecutive days with practice */
	int             last_day; /* last day with practice */
	char           *resume;   /* course/lesson last opened */
} Progress;

/* Never NULL: missing file = empty progress. The Kobo has given back damaged
 * files after sharing its storage over USB (docs/research/DEVICE-FACTS.md, part
 * 13), so the file ends with a check sum; if it is wrong, the backup, PATH.bak,
 * is read instead. The first save of each day turns the file into the backup. */
Progress *progress_load(const char *path);
bool      progress_save(Progress *p);
void      progress_free(Progress *p);

char           *progress_key(const char *course, const char *lesson, const char *item); /* item may be NULL */
LessonProgress *progress_lesson(Progress *p, const char *key, bool create);
ItemProgress   *progress_item(Progress *p, const char *key, bool create);

/* An exercise was answered. in_review: answered from the review session. */
void progress_record(Progress *p, const char *item_key, bool correct, bool in_review, int today);
/* A lesson was finished with `correct` first-try answers out of `total` exercises. */
int  progress_finish_lesson(Progress *p, const char *lesson_key, int correct, int total, int today); /* returns stars */
void progress_mark_practice(Progress *p, int today);
/* Indices into p->items of items due for review, most urgent first. Caller frees. */
int  progress_due(const Progress *p, int today, int max, int **out);
int  progress_stars_for(int correct, int total);

#endif
