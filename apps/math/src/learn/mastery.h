/*
 * mastery.h - which level of each lab the learner is at.
 *
 * Two problems in a row solved at the first try, without a hint, open the
 * next level; two missed in a row go back one. Spaced review (progress.h)
 * decides when a card comes back, this decides how hard it is then.
 *
 * Saved as text, one line per lab: "lab ID LEVEL STREAK MISSES TRIES".
 */
#ifndef MB_MASTERY_H
#define MB_MASTERY_H

#include "util/util.h"

typedef struct {
	char *id;
	int   level;  /* 1 = the easiest */
	int   streak; /* solved at the first try, in a row, at this level */
	int   misses; /* missed in a row */
	int   tries;  /* answers checked so far */
} LabMastery;

typedef struct {
	char       *path;
	LabMastery *labs;
	int         n;
} Mastery;

Mastery    *mastery_load(const char *path);
bool        mastery_save(const Mastery *m);
void        mastery_free(Mastery *m);
LabMastery *mastery_lab(Mastery *m, const char *id); /* level 1 if new */
/* A problem of this level (out of levels) is finished. */
void mastery_record(LabMastery *l, int level, int levels, bool first_try);

#endif
