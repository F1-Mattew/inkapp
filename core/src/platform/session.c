/* session.c - session recorder (see session.h). */
#include "session.h"
#include "trace.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static FILE *g_rec;
static int   g_lines;

static const char *const EVENT_NAMES[] = {
	[EV_NONE] = "none",           [EV_TOUCH_DOWN] = "touch-down", [EV_TOUCH_MOVE] = "touch-move",
	[EV_TOUCH_UP] = "touch-up",   [EV_PEN_DOWN] = "pen-down",     [EV_PEN_MOVE] = "pen-move",
	[EV_PEN_UP] = "pen-up",       [EV_KEY_NEXT] = "key-next",     [EV_KEY_PREV] = "key-prev",
	[EV_KEY_POWER] = "key-power", [EV_QUIT] = "quit",             [EV_SUSPEND] = "suspend",
	[EV_RESUME] = "resume",       [EV_JOB] = "job",
};
#define NEVENTS ((int) (sizeof EVENT_NAMES / sizeof EVENT_NAMES[0]))

static const char *const MODE_NAMES[] = { [REFRESH_UI] = "ui", [REFRESH_FAST] = "fast", [REFRESH_FULL] = "full" };

const char *session_event_name(EventType t) { return (int) t >= 0 && (int) t < NEVENTS ? EVENT_NAMES[t] : "none"; }

EventType session_event_parse(const char *name)
{
	for (int i = 0; i < NEVENTS; i++)
		if (!strcmp(name, EVENT_NAMES[i])) return (EventType) i;
	return EV_NONE;
}

const char *session_mode_name(RefreshMode m) { return (int) m >= 0 && (int) m < 3 ? MODE_NAMES[m] : "ui"; }

int session_mode_parse(const char *name)
{
	for (int i = 0; i < 3; i++)
		if (!strcmp(name, MODE_NAMES[i])) return i;
	return -1;
}

static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n)
{
	static uint32_t table[256];
	if (!table[1])
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t c = i;
			for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
			table[i] = c;
		}
	for (size_t i = 0; i < n; i++) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
	return crc;
}

uint32_t session_region_crc(const Canvas *c, Rect r)
{
	r = rect_intersect(r, rect_make(0, 0, c->w, c->h));
	uint32_t crc = 0xFFFFFFFFu;
	for (int y = r.y; y < r.y + r.h; y++) {
		crc = crc_update(crc, &c->px[(size_t) y * (size_t) c->w + (size_t) r.x], (size_t) r.w);
		if (c->tint) crc = crc_update(crc, &c->tint[(size_t) y * (size_t) c->w + (size_t) r.x], (size_t) r.w);
	}
	return crc ^ 0xFFFFFFFFu;
}

static void rec_line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void rec_line(const char *fmt, ...)
{
	if (!g_rec) return;
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_rec, fmt, ap);
	va_end(ap);
	fputc('\n', g_rec);
	if (++g_lines % 256 == 0) fflush(g_rec);
}

static bool copy_file(const char *from, const char *to)
{
	FILE *in = fopen(from, "rb");
	if (!in) return false;
	FILE *out = fopen(to, "wb");
	if (!out) {
		fclose(in);
		return false;
	}
	char   buf[65536];
	size_t n;
	bool   ok = true;
	while ((n = fread(buf, 1, sizeof buf, in)) > 0)
		if (fwrite(buf, 1, n, out) != n) ok = false;
	fclose(in);
	if (fclose(out) != 0) ok = false;
	return ok;
}

/* Copy a folder tree, leaving out logs, recordings and the folder SKIP
 * (the recording itself, when it sits inside the data folder). */
static bool copy_tree(const char *from, const char *to, const char *skip, int depth)
{
	if (depth > 8 || !dir_ensure(to)) return false;
	DIR *d = opendir(from);
	if (!d) return false;
	bool           ok = true;
	struct dirent *e;
	while ((e = readdir(d))) {
		const char *n = e->d_name;
		if (n[0] == '.' || !strcmp(n, "sessions") || str_ends_with(n, ".log")) continue;
		char       *src = path_join(from, n), *dst = path_join(to, n);
		char        real[PATH_MAX];
		struct stat st;
		bool        skipped = skip && realpath(src, real) && !strcmp(real, skip);
		if (!skipped && stat(src, &st) == 0) {
			if (S_ISDIR(st.st_mode)) ok &= copy_tree(src, dst, skip, depth + 1);
			else if (S_ISREG(st.st_mode)) ok &= copy_file(src, dst);
		}
		free(src);
		free(dst);
	}
	closedir(d);
	return ok;
}

bool session_record_start(const char *dir, const char *data_dir, const PlatformInfo *info, int today)
{
	char *start = path_join(dir, "start-data");
	char *path  = path_join(dir, "session.rec");
	char  skip[PATH_MAX];
	bool  ok    = dir_ensure(dir) && realpath(dir, skip) && copy_tree(data_dir, start, skip, 0);
	if (ok) g_rec = fopen(path, "w");
	if (!ok || !g_rec) LOG_ERR("session: cannot record into %s (%s)", dir, strerror(errno));
	else {
		rec_line("inkapp-session 1");
		rec_line("screen %d %d %d %d %s", info->width, info->height, info->dpi, info->has_stylus ? 1 : 0, info->name);
		rec_line("today %d", today);
		if (debug_on()) rec_line("debug");
		fflush(g_rec);
		LOG_INFO("session: recording into %s", dir);
	}
	free(start);
	free(path);
	return g_rec != NULL;
}

void session_record_stop(void)
{
	if (!g_rec) return;
	rec_line("end %u", time_ms());
	fclose(g_rec);
	g_rec = NULL;
	LOG_INFO("session: %d lines recorded", g_lines);
}

void session_present(const Canvas *c, Rect r, RefreshMode mode)
{
	platform_present(c, r, mode);
	static bool shown;
	if (!shown) { /* a new version that gets here works: it stays (apps/sync/packaging/trial.sh) */
		const char *trial = getenv("INKAPP_TRIAL");
		if (trial && *trial) unlink(trial);
		shown = true;
	}
	if (trace_on()) trace_line("present", "%d,%d %dx%d %s", r.x, r.y, r.w, r.h, session_mode_name(mode));
	if (g_rec)
		rec_line("P %u %d %d %d %d %s %08x", time_ms(), r.x, r.y, r.w, r.h, session_mode_name(mode),
		         session_region_crc(c, r));
}

bool session_wait_event(Event *ev, int timeout_ms)
{
	bool got = platform_wait_event(ev, timeout_ms);
	if (got && trace_on()) {
		if (ev->type == EV_PEN_MOVE || ev->type == EV_TOUCH_MOVE)
			trace_line("ev", "%s %d,%d p=%d", session_event_name(ev->type), ev->x, ev->y, ev->pressure);
		else
			trace_line("ev", "%s %d,%d p=%d tool=%d", session_event_name(ev->type), ev->x, ev->y, ev->pressure,
			           (int) ev->tool);
	}
	if (!g_rec) return got;
	if (!got) {
		rec_line("T %u %d", time_ms(), timeout_ms);
		fflush(g_rec); /* idle moments are cheap places to save the file */
	} else {
		rec_line("E %u %s %d %d %d %d %u %d", time_ms(), session_event_name(ev->type), ev->x, ev->y, ev->pressure,
		         (int) ev->tool, ev->time, timeout_ms);
		if (ev->type == EV_SUSPEND || ev->type == EV_KEY_POWER || ev->type == EV_QUIT) fflush(g_rec);
	}
	return got;
}
