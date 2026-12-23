/* mastery.c - see mastery.h */
#include "mastery.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IN_A_ROW 2

Mastery *mastery_load(const char *path)
{
	Mastery *m = xcalloc(1, sizeof *m);
	m->path    = xstrdup(path);
	char *text = file_read_all(path, NULL), *save = NULL;
	for (char *line = text ? strtok_r(text, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
		char id[64];
		int  level, streak, misses, tries;
		if (sscanf(line, "lab %63s %d %d %d %d", id, &level, &streak, &misses, &tries) != 5) continue;
		LabMastery *l = mastery_lab(m, id);
		l->level      = MB_MAX(level, 1);
		l->streak     = streak;
		l->misses     = misses;
		l->tries      = tries;
	}
	free(text);
	return m;
}

bool mastery_save(const Mastery *m)
{
	StrBuf b = { 0 };
	sb_append(&b, "mathlab-mastery 1\n");
	for (int i = 0; i < m->n; i++) {
		const LabMastery *l = &m->labs[i];
		sb_appendf(&b, "lab %s %d %d %d %d\n", l->id, l->level, l->streak, l->misses, l->tries);
	}
	bool ok = file_write_atomic(m->path, b.data, b.len);
	if (!ok) LOG_ERR("cannot save %s", m->path);
	sb_free(&b);
	return ok;
}

void mastery_free(Mastery *m)
{
	if (!m) return;
	for (int i = 0; i < m->n; i++) free(m->labs[i].id);
	free(m->labs);
	free(m->path);
	free(m);
}

LabMastery *mastery_lab(Mastery *m, const char *id)
{
	for (int i = 0; i < m->n; i++)
		if (!strcmp(m->labs[i].id, id)) return &m->labs[i];
	m->labs          = xrealloc(m->labs, (size_t) (m->n + 1) * sizeof *m->labs);
	m->labs[m->n]    = (LabMastery) { .id = xstrdup(id), .level = 1 };
	return &m->labs[m->n++];
}

void mastery_record(LabMastery *l, int level, int levels, bool first_try)
{
	if (first_try) {
		l->misses = 0;
		if (level < l->level) return; /* easier than the current level: proves nothing new */
		if (level > l->level) l->level = level, l->streak = 0;
		if (++l->streak >= IN_A_ROW && l->level < levels) l->level++, l->streak = 0;
	} else {
		l->streak = 0;
		if (level > l->level) return; /* harder than the current level: nothing lost */
		if (++l->misses >= IN_A_ROW && l->level > 1) l->level--, l->misses = 0;
	}
}
