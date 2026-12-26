/*
 * util.h - small helpers shared by every module.
 *
 * Keep this header tiny: only things that would otherwise be copy-pasted
 * across many files belong here.
 */
#ifndef MB_UTIL_H
#define MB_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MB_MIN(a, b) ((a) < (b) ? (a) : (b))
#define MB_MAX(a, b) ((a) > (b) ? (a) : (b))
#define MB_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define MB_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* An axis-aligned rectangle in screen pixels. */
typedef struct {
	int x, y, w, h;
} Rect;

static inline Rect rect_make(int x, int y, int w, int h)
{
	Rect r = { x, y, w, h };
	return r;
}
static inline bool rect_contains(Rect r, int px, int py)
{
	return px >= r.x && py >= r.y && px < r.x + r.w && py < r.y + r.h;
}
static inline bool rect_empty(Rect r) { return r.w <= 0 || r.h <= 0; }
Rect rect_union(Rect a, Rect b);
Rect rect_intersect(Rect a, Rect b);
Rect rect_inset(Rect r, int d);

/* Memory helpers that abort on allocation failure (we cannot recover anyway). */
void *xmalloc(size_t n);
void *xcalloc(size_t n, size_t size);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);

/* printf-style allocation. */
char *xasprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Growable byte string. */
typedef struct {
	char  *data;
	size_t len, cap;
} StrBuf;
void sb_append(StrBuf *sb, const char *s);
void sb_appendn(StrBuf *sb, const char *s, size_t n);
void sb_appendf(StrBuf *sb, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void sb_free(StrBuf *sb);

/* Files. */
char *file_read_all(const char *path, size_t *out_len); /* NUL-terminated, NULL on error */
/* Write a whole file atomically: temp file, fsync, rename. Returns true on success. */
bool  file_write_atomic(const char *path, const void *data, size_t len);
bool  file_exists(const char *path);
bool  dir_ensure(const char *path); /* mkdir -p */
/* Writes everything to the disk, then makes the kernel forget what it remembers of
 * it, so that a computer reading the storage over USB gets the files as they are
 * (docs/research/DEVICE-FACTS.md, part 14). Needs root. */
bool  disk_forget_cache(void);
char *path_join(const char *a, const char *b);
char *exe_dir(const char *argv0); /* the folder of the running program */

/* Strings. */
char *str_trim(char *s); /* in place, returns s advanced past leading space */
bool  str_starts_with(const char *s, const char *prefix);
bool  str_ends_with(const char *s, const char *suffix);

/* Time. */
uint32_t time_ms(void);  /* monotonic milliseconds */
void     time_skip(uint32_t ms); /* simulator and tests: pretend that time passed */
void     time_set(uint32_t ms);  /* session replay: from now on time_ms() returns exactly this */
int      today_days(void); /* days since 1970-01-01 in local time */
void     today_set(int days); /* session replay and tests: pin the date */

/* The debug version (docs/debug.md): INKAPP_DEBUG=1 in the environment. */
bool debug_on(void);
void debug_set(bool on); /* session replay: as when it was recorded */

/* Logging (stderr, and optionally a log file on device). */
void log_open_file(const char *path);
void        log_set_name(const char *name); /* tag of each line, "inkapp" by default */
const char *log_name(void);
/* Also send every log line to hook (the system trace), NULL to stop. */
void log_set_hook(void (*hook)(const char *level, const char *msg));
void log_msg(const char *level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#define LOG_INFO(...) log_msg("info", __VA_ARGS__)
#define LOG_WARN(...) log_msg("warn", __VA_ARGS__)
#define LOG_ERR(...) log_msg("error", __VA_ARGS__)

#endif
