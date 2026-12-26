/*
 * sim.c - headless simulator.
 *
 * Usage: mathlab --sim SCRIPT [--shots DIR] [--size WxH] ...
 *
 * SCRIPT is a text file, one command per line:
 *   tap X Y              finger tap
 *   pen X1 Y1 X2 Y2 ...  a stylus stroke through the given points
 *   erase X1 Y1 X2 Y2 .. a stroke with the stylus eraser end
 *   highlight X1 Y1 ...  a stroke with the stylus button held (highlighter)
 *   shape X1 Y1 ...      a pen stroke that rests 0.7 s before lifting (shape recognition)
 *   wait MS              let MS milliseconds pass with no input
 *   swipe X1 Y1 X2 Y2    a finger sliding from one point to another
 *   hold X1 Y1 X2 Y2 ..  a stylus stroke that stays down, to see something being dragged
 *   lift X Y             the stylus leaves
 *   next | prev | power  physical buttons
 *   shot NAME            save the current screen as DIR/NAME.png
 *   # ...                comment
 * Each command is delivered after the app has processed the previous one.
 * When the script ends, the simulator sends EV_QUIT.
 *
 * Or: mathlab --replay SESSION_DIR --data COPY_OF_START_DATA [--shots DIR]
 * replays a recorded session (see platform/session.h) with its clock and
 * date, and checks every screen refresh against the recording: same region,
 * same mode, same pixels. Differences are logged; the exit code is then 3.
 *
 * Background jobs (platform_job_start) finish before the next scripted
 * command; in a replay they are not run and the recorded result is used.
 */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../../third_party/stb/stb_image_write.h"
#pragma GCC diagnostic pop

#include "../platform.h"
#include "../../gfx/palette.h"
#include "../session.h"
#include "../trace.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Canvas *g_screen;      /* what the "panel" currently shows */
static FILE   *g_script;
static char   *g_shots = ".";
static Event   g_queue[4096];
static int     g_qhead, g_qtail;
static int     g_presents, g_full;
static uint32_t g_clock = 1000;

void sim_save_png(const Canvas *c, const char *path);

/* Replay of a recorded session. */
static FILE *g_replay;
static char  g_rline[512];
static bool  g_rpending; /* g_rline holds a line not consumed yet */
static int   g_rlineno, g_rchecked, g_rdiff;

static bool replay_next(void)
{
	if (g_rpending) {
		g_rpending = false;
		return true;
	}
	while (g_replay && fgets(g_rline, sizeof g_rline, g_replay)) {
		g_rlineno++;
		g_rline[strcspn(g_rline, "\n")] = 0;
		if (g_rline[0]) return true;
	}
	return false;
}

static void replay_diff(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void replay_diff(const char *fmt, ...)
{
	if (++g_rdiff > 20) return;
	char    msg[512];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(msg, sizeof msg, fmt, ap);
	va_end(ap);
	LOG_WARN("replay: line %d: %s", g_rlineno, msg);
	if (g_rdiff == 1) {
		char *path = xasprintf("%s/replay-first-difference.png", g_shots);
		sim_save_png(g_screen, path);
		LOG_WARN("replay: screen at the first difference saved as %s", path);
		free(path);
	}
}

static bool replay_open(const char *dir, int *w, int *h)
{
	char *path = path_join(dir, "session.rec");
	g_replay   = fopen(path, "r");
	if (!g_replay) {
		LOG_ERR("cannot open %s", path);
		free(path);
		return false;
	}
	free(path);
	if (!replay_next() || strcmp(g_rline, "inkapp-session 1") != 0) {
		LOG_ERR("replay: not a session recording (version 1)");
		return false;
	}
	debug_set(false);
	while (replay_next()) {
		int a, b, today;
		if (sscanf(g_rline, "screen %d %d", &a, &b) == 2) *w = a, *h = b;
		else if (sscanf(g_rline, "today %d", &today) == 1) today_set(today);
		else if (!strcmp(g_rline, "debug")) debug_set(true);
		else {
			g_rpending = true;
			break;
		}
	}
	return true;
}

/* The app refreshed the screen: compare with the next recorded refresh. */
static void replay_present(const Canvas *c, Rect r, RefreshMode mode)
{
	uint32_t crc = session_region_crc(c, r);
	if (!replay_next() || g_rline[0] != 'P') {
		g_rpending = g_rline[0] != 0;
		replay_diff("extra refresh %d,%d %dx%d %s, not in the recording", r.x, r.y, r.w, r.h, session_mode_name(mode));
		return;
	}
	unsigned t, ecrc;
	int      x, y, w, h;
	char     m[16];
	g_rchecked++;
	if (sscanf(g_rline, "P %u %d %d %d %d %15s %x", &t, &x, &y, &w, &h, m, &ecrc) != 7) {
		replay_diff("bad line '%s'", g_rline);
		return;
	}
	if (x != r.x || y != r.y || w != r.w || h != r.h || session_mode_parse(m) != (int) mode)
		replay_diff("refresh %d,%d %dx%d %s, recorded %d,%d %dx%d %s", r.x, r.y, r.w, r.h, session_mode_name(mode), x, y,
		            w, h, m);
	else if (crc != ecrc) replay_diff("refresh %d,%d %dx%d %s: pixels differ (crc %08x, recorded %08x)", x, y, w, h, m, crc, ecrc);
}

/* The app waits: give it the next recorded event or timeout, at its time. */
static bool replay_wait(Event *ev, int timeout_ms)
{
	while (replay_next()) {
		char     name[32];
		unsigned t, evtime;
		int      x, y, p, tool, rtimeout;
		if (g_rline[0] == 'P') {
			replay_diff("missing refresh: %s", g_rline);
			continue;
		}
		if (sscanf(g_rline, "T %u %d", &t, &rtimeout) == 2) {
			if (rtimeout != timeout_ms) replay_diff("waits %d ms, recorded %d ms", timeout_ms, rtimeout);
			time_set(t);
			return false;
		}
		if (sscanf(g_rline, "E %u %31s %d %d %d %d %u %d", &t, name, &x, &y, &p, &tool, &evtime, &rtimeout) == 8) {
			if (rtimeout != timeout_ms) replay_diff("waits %d ms, recorded %d ms", timeout_ms, rtimeout);
			time_set(t);
			*ev = (Event) { .type = session_event_parse(name), .x = x, .y = y, .pressure = p, .tool = (PenTool) tool, .time = evtime };
			if (ev->type == EV_JOB) {
				if (!platform_job_running()) replay_diff("job result, but the app started no job");
				platform_job_cancel();
			}
			return true;
		}
		if (!strncmp(g_rline, "end", 3)) break;
		replay_diff("bad line '%s'", g_rline);
	}
	*ev = (Event) { .type = EV_QUIT };
	return true;
}

static void enqueue(Event e)
{
	e.time = (g_clock += 16);
	g_queue[g_qtail++ % 4096] = e;
}

bool platform_init(int argc, char **argv, PlatformInfo *info)
{
	int         w = 1264, h = 1680; /* Kobo Libra Colour */
	const char *script = NULL, *replay = NULL;
	/* the system trace, only when asked for (INKAPP_TRACE=FILE) */
	if (trace_open(getenv("INKAPP_TRACE"), log_name())) trace_line("app", "start (simulator)");
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--sim") && i + 1 < argc) script = argv[++i];
		else if (!strcmp(argv[i], "--replay") && i + 1 < argc) replay = argv[++i];
		else if (!strcmp(argv[i], "--shots") && i + 1 < argc) g_shots = argv[++i];
		else if (!strcmp(argv[i], "--size") && i + 1 < argc) sscanf(argv[++i], "%dx%d", &w, &h);
	}
	if (script) {
		g_script = fopen(script, "r");
		if (!g_script) {
			LOG_ERR("cannot open script %s", script);
			return false;
		}
	}
	if (replay && !replay_open(replay, &w, &h)) return false;
	job_set_replay(replay != NULL);
	dir_ensure(g_shots);
	g_screen         = canvas_new(w, h);
	info->width      = w;
	info->height     = h;
	info->dpi        = 300;
	info->has_stylus = true;
	info->name       = "simulator";
	return true;
}

void platform_present(const Canvas *c, Rect r, RefreshMode mode)
{
	/* like the real panel: the fast waveform draws black and white, and leaves a pixel alone when asked for gray */
	for (int y = r.y; mode == REFRESH_FAST && y < r.y + r.h; y++)
		for (int x = r.x; x < r.x + r.w; x++) {
			size_t i = (size_t) y * (size_t) c->w + (size_t) x;
			if (!c->tint[i] && (c->px[i] >> 4 == 0 || c->px[i] >> 4 == 15)) g_screen->px[i] = c->px[i], g_screen->tint[i] = 0;
		}
	if (mode != REFRESH_FAST) canvas_copy_rect(g_screen, c, r);
	if (g_replay) replay_present(c, r, mode);
	g_presents++;
	if (mode == REFRESH_FULL) g_full++;
}

static void parse_points_hold(char *args, EventType down, PenTool tool, int hold_ms)
{
	int   x, y, n = 0;
	char *p = args;
	int   consumed;
	while (sscanf(p, "%d %d%n", &x, &y, &consumed) == 2) {
		Event e = { .type = n == 0 ? down : down + 1, .x = x, .y = y, .pressure = 160, .tool = tool };
		enqueue(e);
		p += consumed;
		n++;
	}
	if (n && hold_ms) enqueue((Event) { .type = EV_NONE, .pressure = hold_ms }); /* time passes */
	if (n) {
		Event e = { .type = down + 2, .x = x, .y = y, .tool = tool };
		enqueue(e);
	}
}

static void parse_points(char *args, EventType down, PenTool tool) { parse_points_hold(args, down, tool, 0); }

/* Gray PNG, or RGB when the canvas holds coloured ink. */
void sim_save_png(const Canvas *c, const char *path)
{
	if (!canvas_has_tint(c, rect_make(0, 0, c->w, c->h))) {
		stbi_write_png(path, c->w, c->h, 1, c->px, c->w);
		return;
	}
	uint8_t *rgb = xmalloc((size_t) c->w * (size_t) c->h * 3);
	for (size_t i = 0; i < (size_t) c->w * (size_t) c->h; i++) {
		RGB v = tint_rgb(c->tint[i], c->px[i]);
		rgb[3 * i] = v.r, rgb[3 * i + 1] = v.g, rgb[3 * i + 2] = v.b;
	}
	stbi_write_png(path, c->w, c->h, 3, rgb, c->w * 3);
	free(rgb);
}

/* Read script lines until at least one event is queued (or the script ends). */
static bool refill(void)
{
	char line[4096];
	while (g_script && g_qhead == g_qtail && fgets(line, sizeof line, g_script)) {
		char *t = str_trim(line);
		if (!*t || *t == '#') continue;
		int x, y;
		if (sscanf(t, "tap %d %d", &x, &y) == 2) {
			Event d = { .type = EV_TOUCH_DOWN, .x = x, .y = y };
			Event u = { .type = EV_TOUCH_UP, .x = x, .y = y };
			enqueue(d);
			enqueue(u);
		} else if (str_starts_with(t, "pen ")) {
			parse_points(t + 4, EV_PEN_DOWN, PEN_TIP);
		} else if (str_starts_with(t, "hold ")) {
			parse_points(t + 5, EV_PEN_DOWN, PEN_TIP);
			g_qtail--; /* without the end */
		} else if (sscanf(t, "lift %d %d", &x, &y) == 2) {
			enqueue((Event) { .type = EV_PEN_UP, .x = x, .y = y });
		} else if (str_starts_with(t, "highlight ")) {
			parse_points(t + 10, EV_PEN_DOWN, PEN_HIGHLIGHTER);
		} else if (str_starts_with(t, "shape ")) {
			parse_points_hold(t + 6, EV_PEN_DOWN, PEN_TIP, 700);
		} else if (str_starts_with(t, "swipe ")) {
			parse_points(t + 6, EV_TOUCH_DOWN, PEN_TIP);
		} else if (sscanf(t, "wait %d", &x) == 1) {
			enqueue((Event) { .type = EV_NONE, .pressure = x });
		} else if (str_starts_with(t, "erase ")) {
			parse_points(t + 6, EV_PEN_DOWN, PEN_ERASER);
		} else if (!strcmp(t, "next")) {
			enqueue((Event) { .type = EV_KEY_NEXT });
		} else if (!strcmp(t, "prev")) {
			enqueue((Event) { .type = EV_KEY_PREV });
		} else if (!strcmp(t, "power")) {
			enqueue((Event) { .type = EV_KEY_POWER });
		} else if (str_starts_with(t, "shot ")) {
			char *path = xasprintf("%s/%s.png", g_shots, str_trim(t + 5));
			sim_save_png(g_screen, path);
			LOG_INFO("screenshot %s", path);
			free(path);
		} else {
			LOG_WARN("sim: unknown command '%s'", t);
		}
	}
	return g_qhead != g_qtail;
}

bool platform_wait_event(Event *ev, int timeout_ms)
{
	if (g_replay) return replay_wait(ev, timeout_ms);
	/* A running job finishes before the next scripted input: scripts stay
	 * deterministic whatever the speed of the machine. */
	if (job_fd() >= 0) {
		while (!job_collect(ev)) {}
		return true;
	}
	if (g_qhead == g_qtail && !refill()) {
		*ev = (Event) { .type = EV_QUIT };
		return true;
	}
	*ev = g_queue[g_qhead++ % 4096];
	if (ev->type == EV_NONE) { /* a pause: the app sees a timeout */
		time_skip((uint32_t) ev->pressure);
		return false;
	}
	return true;
}

void platform_keep_screen(bool keep) { (void) keep; }

void platform_stay_awake(void) { }

void platform_shutdown(void)
{
	LOG_INFO("sim: %d presents (%d full refreshes)", g_presents, g_full);
	if (g_script) fclose(g_script);
	int diff = g_rdiff;
	if (g_replay) {
		while (replay_next())
			if (g_rline[0] == 'P') replay_diff("missing refresh: %s", g_rline);
		diff = g_rdiff;
		char *path = xasprintf("%s/replay-end.png", g_shots);
		sim_save_png(g_screen, path);
		free(path);
		fclose(g_replay);
		LOG_INFO("replay: %d refreshes checked, %d difference(s)", g_rchecked, diff);
		printf("replay: %d refreshes checked, %d difference(s)\n", g_rchecked, diff);
	}
	canvas_free(g_screen);
	if (diff) exit(3);
}

/* Used by `mathlab --preview DIR` (simulator build only). */

