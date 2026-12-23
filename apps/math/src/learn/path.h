/* path.h - what to do next: the lesson after this one, the course after this one. */
#ifndef MB_PATH_H
#define MB_PATH_H

#include "../content/content.h"
#include "progress.h"

/* The unfinished lesson to go on with: the search starts at the lesson last
 * opened, so that a learner who skipped chapters is not sent back to the first
 * one, then goes round. -1: every lesson has stars. */
int path_next_lesson(Progress *p, const Course *c);
/* The course after this one on the same side, short or full, or -1. */
int path_next_course(const Library *lib, int course);
/* What "Continue" opens: the course last opened, else the ones after it, else a
 * short course, else anything. false: everything is finished. */
bool path_resume(Progress *p, const Library *lib, int *course, int *lesson);

#endif
