/* progress.c - see progress.h */
#include "progress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static const int INTERVALS[LEITNER_BOXES + 1] = { 0, 1, 3, 7, 16, 35 };

static uint32_t check_sum(const char *s, size_t n) /* FNV-1a */
{
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t) s[i]) * 16777619u;
	return h;
}

/* Is it a progress file, whole? Version 1 had no check sum: it is good if it is text. */
static bool is_whole(const char *text, size_t len)
{
	if (str_starts_with(text, "mathlab-progress 2\n")) {
		const char *last = strstr(text, "\ncheck ");
		return last && strtoul(last + 7, NULL, 16) == check_sum(text, (size_t) (last + 1 - text));
	}
	if (!str_starts_with(text, "mathlab-progress 1\n") && !str_starts_with(text, "mathbook-progress 1\n")) return false;
	for (size_t i = 0; i < len; i++)
		if ((unsigned char) text[i] < ' ' && text[i] != '\n') return false;
	return true;
}

static bool read_from(Progress *p, const char *path)
{
	size_t len;
	char  *text = file_read_all(path, &len);
	if (!text) return false;
	if (!is_whole(text, len)) {
		LOG_WARN("%s is damaged", path);
		free(text);
		return false;
	}
	char *save = NULL;
	for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		char key[512];
		int  a, b, c, d;
		if (sscanf(line, "lesson %511s %d %d %d", key, &a, &b, &c) == 4) {
			LessonProgress *l = progress_lesson(p, key, true);
			l->stars          = a;
			l->best_correct   = b;
			l->best_total     = c;
		} else if (sscanf(line, "item %511s %d %d %d %d", key, &a, &b, &c, &d) == 5) {
			ItemProgress *it = progress_item(p, key, true);
			it->box          = MB_CLAMP(a, 1, LEITNER_BOXES);
			it->due          = b;
			it->seen         = c;
			it->wrong        = d;
		} else if (sscanf(line, "streak %d %d", &a, &b) == 2) {
			p->streak   = a;
			p->last_day = b;
		} else if (sscanf(line, "resume %511s", key) == 1) {
			free(p->resume);
			p->resume = xstrdup(key);
		}
		/* unknown lines are ignored so that newer files still load */
	}
	free(text);
	return true;
}

Progress *progress_load(const char *path)
{
	Progress *p = xcalloc(1, sizeof *p);
	p->path     = xstrdup(path);
	p->whole    = read_from(p, path);
	if (!p->whole) {
		char *bak = xasprintf("%s.bak", path);
		if (read_from(p, bak)) LOG_WARN("progress read from %s", bak);
		free(bak);
	}
	return p;
}

/* Rename and not copy: the backup keeps its place on the disk, written on an
 * earlier day, so what damages today's files leaves it alone. */
static void keep_backup(const Progress *p)
{
	struct stat st;
	char       *bak = xasprintf("%s.bak", p->path);
	if (p->whole && stat(p->path, &st) == 0 && (st.st_mtime / 86400 != time(NULL) / 86400 || !file_exists(bak)))
		rename(p->path, bak);
	free(bak);
}

bool progress_save(Progress *p)
{
	StrBuf sb = { 0 };
	sb_append(&sb, "mathlab-progress 2\n");
	sb_appendf(&sb, "streak %d %d\n", p->streak, p->last_day);
	if (p->resume) sb_appendf(&sb, "resume %s\n", p->resume);
	for (int i = 0; i < p->nlessons; i++) {
		const LessonProgress *l = &p->lessons[i];
		sb_appendf(&sb, "lesson %s %d %d %d\n", l->key, l->stars, l->best_correct, l->best_total);
	}
	for (int i = 0; i < p->nitems; i++) {
		const ItemProgress *it = &p->items[i];
		sb_appendf(&sb, "item %s %d %d %d %d\n", it->key, it->box, it->due, it->seen, it->wrong);
	}
	sb_appendf(&sb, "check %08x\n", check_sum(sb.data, sb.len));
	keep_backup(p);
	bool ok  = file_write_atomic(p->path, sb.data, sb.len);
	p->whole = p->whole || ok;
	if (!ok) LOG_ERR("cannot save progress to %s", p->path);
	sb_free(&sb);
	return ok;
}

void progress_free(Progress *p)
{
	if (!p) return;
	for (int i = 0; i < p->nlessons; i++) free(p->lessons[i].key);
	for (int i = 0; i < p->nitems; i++) free(p->items[i].key);
	free(p->lessons);
	free(p->items);
	free(p->resume);
	free(p->path);
	free(p);
}

/* Keys must not contain spaces (the file is space-separated). */
static void sanitize(char *s)
{
	for (; *s; s++)
		if (*s == ' ' || *s == '\t') *s = '-';
}

char *progress_key(const char *course, const char *lesson, const char *item)
{
	char *k = item ? xasprintf("%s/%s/%s", course, lesson, item) : xasprintf("%s/%s", course, lesson);
	sanitize(k);
	return k;
}

LessonProgress *progress_lesson(Progress *p, const char *key, bool create)
{
	for (int i = 0; i < p->nlessons; i++)
		if (!strcmp(p->lessons[i].key, key)) return &p->lessons[i];
	if (!create) return NULL;
	p->lessons        = xrealloc(p->lessons, (size_t) (p->nlessons + 1) * sizeof(LessonProgress));
	LessonProgress *l = &p->lessons[p->nlessons++];
	memset(l, 0, sizeof *l);
	l->key = xstrdup(key);
	return l;
}

ItemProgress *progress_item(Progress *p, const char *key, bool create)
{
	for (int i = 0; i < p->nitems; i++)
		if (!strcmp(p->items[i].key, key)) return &p->items[i];
	if (!create) return NULL;
	p->items         = xrealloc(p->items, (size_t) (p->nitems + 1) * sizeof(ItemProgress));
	ItemProgress *it = &p->items[p->nitems++];
	memset(it, 0, sizeof *it);
	it->key = xstrdup(key);
	it->box = 1;
	return it;
}

void progress_record(Progress *p, const char *key, bool correct, bool in_review, int today)
{
	ItemProgress *it = progress_item(p, key, true);
	bool          is_new = it->seen == 0;
	it->seen++;
	if (!correct) {
		it->wrong++;
		it->box = 1;
	} else if (is_new) {
		it->box = 2; /* right on the first encounter: skip the 1-day box */
	} else if (in_review) {
		it->box = MB_MIN(it->box + 1, LEITNER_BOXES);
	}
	/* Outside review, a right answer to an item already scheduled keeps its box. */
	it->due = today + INTERVALS[it->box];
	progress_mark_practice(p, today);
}

int progress_stars_for(int correct, int total)
{
	if (total <= 0) return 3; /* a lesson with only explanations */
	double r = (double) correct / total;
	return r >= 0.9 ? 3 : r >= 0.6 ? 2 : 1;
}

int progress_finish_lesson(Progress *p, const char *key, int correct, int total, int today)
{
	LessonProgress *l     = progress_lesson(p, key, true);
	int             stars = progress_stars_for(correct, total);
	if (stars > l->stars || (stars == l->stars && correct > l->best_correct)) {
		l->stars        = stars;
		l->best_correct = correct;
		l->best_total   = total;
	}
	progress_mark_practice(p, today);
	return stars;
}

void progress_mark_practice(Progress *p, int today)
{
	if (p->last_day == today) return;
	p->streak   = (p->last_day == today - 1) ? p->streak + 1 : 1;
	p->last_day = today;
}

static const Progress *g_sort_p;
static int cmp_due(const void *a, const void *b)
{
	const ItemProgress *x = &g_sort_p->items[*(const int *) a], *y = &g_sort_p->items[*(const int *) b];
	if (x->due != y->due) return x->due - y->due;
	if (x->box != y->box) return x->box - y->box;
	return strcmp(x->key, y->key);
}

int progress_due(const Progress *p, int today, int max, int **out)
{
	int *idx = xmalloc((size_t) (p->nitems + 1) * sizeof(int));
	int  n   = 0;
	for (int i = 0; i < p->nitems; i++)
		if (p->items[i].due <= today) idx[n++] = i;
	g_sort_p = p;
	qsort(idx, (size_t) n, sizeof(int), cmp_due);
	if (n > max) n = max;
	*out = idx;
	return n;
}
