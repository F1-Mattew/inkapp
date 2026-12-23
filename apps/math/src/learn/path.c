#include "path.h"

#include <stdlib.h>
#include <string.h>

/* Is this the lesson last opened? */
static bool last_opened(const Progress *p, const Course *c, const Lesson *l)
{
	if (!p->resume) return false;
	char *k    = progress_key(c->id, l->id, NULL);
	bool  same = !strcmp(k, p->resume);
	free(k);
	return same;
}

static bool finished(Progress *p, const Course *c, const Lesson *l)
{
	char           *k  = progress_key(c->id, l->id, NULL);
	LessonProgress *lp = progress_lesson(p, k, false);
	free(k);
	return lp && lp->stars > 0;
}

int path_next_lesson(Progress *p, const Course *c)
{
	int from = 0;
	for (int i = 0; i < c->nlessons; i++)
		if (last_opened(p, c, &c->lessons[i])) from = i;
	for (int k = 0; k < c->nlessons; k++) {
		int i = (from + k) % c->nlessons;
		if (!finished(p, c, &c->lessons[i])) return i;
	}
	return -1;
}

int path_next_course(const Library *lib, int course)
{
	for (int i = course + 1; i < lib->ncourses; i++)
		if (lib->courses[i].kind == lib->courses[course].kind) return i;
	return -1;
}

static bool offer(Progress *p, const Library *lib, int ci, int *course, int *lesson)
{
	int li = path_next_lesson(p, &lib->courses[ci]);
	if (li < 0) return false;
	*course = ci;
	*lesson = li;
	return true;
}

bool path_resume(Progress *p, const Library *lib, int *course, int *lesson)
{
	int last = -1, li;
	if (p->resume && !library_find(lib, p->resume, &last, &li)) last = -1;
	for (int ci = last; ci >= 0; ci = path_next_course(lib, ci))
		if (offer(p, lib, ci, course, lesson)) return true;
	for (int any = 0; any < 2; any++)
		for (int ci = 0; ci < lib->ncourses; ci++)
			if ((any || lib->courses[ci].kind == COURSE_SHORT) && offer(p, lib, ci, course, lesson)) return true;
	return false;
}
