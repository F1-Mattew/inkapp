/* util.c - see util.h */
#include "util.h"

#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

Rect rect_union(Rect a, Rect b)
{
	if (rect_empty(a)) return b;
	if (rect_empty(b)) return a;
	int x0 = MB_MIN(a.x, b.x), y0 = MB_MIN(a.y, b.y);
	int x1 = MB_MAX(a.x + a.w, b.x + b.w), y1 = MB_MAX(a.y + a.h, b.y + b.h);
	return rect_make(x0, y0, x1 - x0, y1 - y0);
}

Rect rect_intersect(Rect a, Rect b)
{
	int x0 = MB_MAX(a.x, b.x), y0 = MB_MAX(a.y, b.y);
	int x1 = MB_MIN(a.x + a.w, b.x + b.w), y1 = MB_MIN(a.y + a.h, b.y + b.h);
	if (x1 <= x0 || y1 <= y0) return rect_make(0, 0, 0, 0);
	return rect_make(x0, y0, x1 - x0, y1 - y0);
}

Rect rect_inset(Rect r, int d) { return rect_make(r.x + d, r.y + d, r.w - 2 * d, r.h - 2 * d); }

static void oom(void)
{
	fputs("out of memory\n", stderr);
	abort();
}
void *xmalloc(size_t n)
{
	void *p = malloc(n ? n : 1);
	if (!p) oom();
	return p;
}
void *xcalloc(size_t n, size_t size)
{
	void *p = calloc(n ? n : 1, size ? size : 1);
	if (!p) oom();
	return p;
}
void *xrealloc(void *p, size_t n)
{
	p = realloc(p, n ? n : 1);
	if (!p) oom();
	return p;
}
char *xstrdup(const char *s) { return xstrndup(s, strlen(s)); }
char *xstrndup(const char *s, size_t n)
{
	char *d = xmalloc(n + 1);
	memcpy(d, s, n);
	d[n] = 0;
	return d;
}
char *xasprintf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	char *out = NULL;
	if (vasprintf(&out, fmt, ap) < 0) oom();
	va_end(ap);
	return out;
}

void sb_appendn(StrBuf *sb, const char *s, size_t n)
{
	if (sb->len + n + 1 > sb->cap) {
		sb->cap = MB_MAX(sb->cap * 2, sb->len + n + 64);
		sb->data = xrealloc(sb->data, sb->cap);
	}
	memcpy(sb->data + sb->len, s, n);
	sb->len += n;
	sb->data[sb->len] = 0;
}
void sb_append(StrBuf *sb, const char *s) { sb_appendn(sb, s, strlen(s)); }
void sb_appendf(StrBuf *sb, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	char *tmp = NULL;
	if (vasprintf(&tmp, fmt, ap) < 0) oom();
	va_end(ap);
	sb_append(sb, tmp);
	free(tmp);
}
void sb_free(StrBuf *sb)
{
	free(sb->data);
	sb->data = NULL;
	sb->len = sb->cap = 0;
}

char *file_read_all(const char *path, size_t *out_len)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	StrBuf sb = { 0 };
	char   buf[8192];
	size_t n;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0) sb_appendn(&sb, buf, n);
	fclose(f);
	if (!sb.data) sb_append(&sb, "");
	if (out_len) *out_len = sb.len;
	return sb.data;
}

bool file_write_atomic(const char *path, const void *data, size_t len)
{
	char *tmp = xasprintf("%s.tmp", path);
	int   fd  = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0) {
		free(tmp);
		return false;
	}
	const char *p    = data;
	size_t      left = len;
	while (left > 0) {
		ssize_t w = write(fd, p, left);
		if (w < 0) {
			if (errno == EINTR) continue;
			close(fd);
			unlink(tmp);
			free(tmp);
			return false;
		}
		p += w;
		left -= (size_t) w;
	}
	fsync(fd);
	close(fd);
	bool ok = rename(tmp, path) == 0;
	if (!ok) unlink(tmp);
	free(tmp);
	return ok;
}

bool file_exists(const char *path)
{
	struct stat st;
	return stat(path, &st) == 0;
}

bool dir_ensure(const char *path)
{
	char *p = xstrdup(path);
	for (char *s = p + 1; *s; s++) {
		if (*s == '/') {
			*s = 0;
			mkdir(p, 0755);
			*s = '/';
		}
	}
	int r = mkdir(p, 0755);
	bool ok = (r == 0 || errno == EEXIST);
	free(p);
	return ok;
}

bool disk_forget_cache(void)
{
	sync();
	int fd = open("/proc/sys/vm/drop_caches", O_WRONLY | O_CLOEXEC);
	if (fd < 0) return false;
	bool ok = write(fd, "1", 1) == 1;
	close(fd);
	return ok;
}

char *path_join(const char *a, const char *b)
{
	if (!a || !*a) return xstrdup(b);
	size_t la = strlen(a);
	return xasprintf("%s%s%s", a, a[la - 1] == '/' ? "" : "/", b);
}

char *str_trim(char *s)
{
	while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
	size_t n = strlen(s);
	while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n')) s[--n] = 0;
	return s;
}
char *exe_dir(const char *argv0)
{
	char    buf[4096];
	ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
	if (n > 0) buf[n] = 0;
	else snprintf(buf, sizeof buf, "%s", argv0);
	return xstrdup(dirname(buf));
}

bool str_starts_with(const char *s, const char *prefix) { return strncmp(s, prefix, strlen(prefix)) == 0; }
bool str_ends_with(const char *s, const char *suffix)
{
	size_t ls = strlen(s), lx = strlen(suffix);
	return ls >= lx && strcmp(s + ls - lx, suffix) == 0;
}

static uint32_t g_time_skew;
static bool     g_time_pinned;
static uint32_t g_time_pin;
static int      g_today_pin = -1;

uint32_t time_ms(void)
{
	if (g_time_pinned) return g_time_pin;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint32_t) (ts.tv_sec * 1000u + ts.tv_nsec / 1000000u) + g_time_skew;
}

void time_skip(uint32_t ms)
{
	if (g_time_pinned) g_time_pin += ms;
	else g_time_skew += ms;
}

void time_set(uint32_t ms)
{
	g_time_pinned = true;
	g_time_pin    = ms;
}

void today_set(int days) { g_today_pin = days; }

int today_days(void)
{
	if (g_today_pin >= 0) return g_today_pin;
	time_t    now = time(NULL);
	struct tm lt;
	localtime_r(&now, &lt);
	/* days_from_civil (Howard Hinnant), independent of timezone offsets */
	int      y   = lt.tm_year + 1900;
	unsigned m   = (unsigned) lt.tm_mon + 1, d = (unsigned) lt.tm_mday;
	y -= m <= 2;
	int      era = (y >= 0 ? y : y - 399) / 400;
	unsigned yoe = (unsigned) (y - era * 400);
	unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (int) doe - 719468;
}

static FILE *g_log_file;
static int g_debug = -1;
bool debug_on(void)
{
	const char *env = getenv("INKAPP_DEBUG");
	return g_debug >= 0 ? g_debug : env && *env;
}
void debug_set(bool on) { g_debug = on; }

static const char *g_log_name = "inkapp";
static void (*g_log_hook)(const char *level, const char *msg);
void        log_set_name(const char *name) { g_log_name = name; }
const char *log_name(void) { return g_log_name; }
void        log_set_hook(void (*hook)(const char *level, const char *msg)) { g_log_hook = hook; }
void log_open_file(const char *path) { g_log_file = fopen(path, "a"); }
void log_msg(const char *level, const char *fmt, ...)
{
	va_list ap;
	for (int i = 0; i < 2; i++) {
		FILE *out = i == 0 ? stderr : g_log_file;
		if (!out) continue;
		time_t    t = time(NULL);
		struct tm tm;
		localtime_r(&t, &tm);
		fprintf(out, "%02d:%02d:%02d [%s %s] ", tm.tm_hour, tm.tm_min, tm.tm_sec, g_log_name, level);
		va_start(ap, fmt);
		vfprintf(out, fmt, ap);
		va_end(ap);
		fputc('\n', out);
		fflush(out);
	}
	if (g_log_hook) {
		char msg[900];
		va_start(ap, fmt);
		vsnprintf(msg, sizeof msg, fmt, ap);
		va_end(ap);
		g_log_hook(level, msg);
	}
}
