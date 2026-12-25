/*
 * kobo.c - the Kobo implementation of platform.h.
 *
 * Screen: FBInk (https://github.com/NiLuJe/FBInk). The app runs on top of
 * the stock Kobo interface (Nickel) without stopping it: we save the
 * framebuffer at start and restore it when we quit.
 *
 * Input: raw evdev. Touch/stylus and button devices are grabbed
 * (EVIOCGRAB) so that Nickel does not react to taps meant for us.
 *
 * Nickel keeps running behind us and sometimes draws on the screen (Wi-Fi
 * pop-ups, its status bar). We keep a copy of what we showed and, when the
 * app is idle, compare it with the framebuffer: anything Nickel painted over
 * is put back with a gentle refresh (see guard_screen).
 *
 * Safety nets:
 *   - a watchdog quits if the main loop stops responding for 30 s,
 *   - sleep: Nickel keeps the power button and its auto-sleep timer. When it
 *     draws its sleep screen over the whole display, the guard leaves it
 *     there and the app saves everything (EV_SUSPEND). Auto-sleep is also
 *     predicted from Nickel's own setting, so the guard is already off when
 *     Nickel draws its sleep screen (see auto_sleep_due). While asleep the
 *     device wakes up briefly every minute or so with the screen off: that
 *     is not a reason to come back. The app comes back (EV_RESUME, same
 *     card) when Nickel replaces its sleep screen (a real wake), or when the
 *     screen is touched (see watch_away).
 *   - quitting: the input devices are released only once the stylus and the
 *     fingers have left the glass (see release_inputs). Released earlier, the
 *     rest of the tap went to Nickel, which took it as a tap of its own and
 *     opened the book under it (seen in the 22 Dec device test).
 *
 * Everything that happens is also written to the system trace (trace.h):
 * every raw input frame, the grabs, what the guard saw, crashes.
 */
#include "../platform.h"
#include "../trace.h"

#include "fbink.h"
#include "../../gfx/palette.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

/* Our own input_event: the kernel's native layout on this device. Avoids any
 * mismatch with 64-bit time_t in the C library headers. */
typedef struct {
	unsigned long sec, usec;
	uint16_t      type, code;
	int32_t       value;
} RawEvent;

#define MAX_SLOTS 10
#define MAX_DEVS 8

typedef struct {
	int  id; /* tracking id, -1 = no contact */
	int  x, y, pressure, tool;
} Slot;

typedef struct {
	int  fd;
	bool is_touch;
	int  xmin, xmax, ymin, ymax, pmax;
	int  cur_slot;
	Slot slots[MAX_SLOTS];
	/* single-touch/wacom style stylus reporting */
	bool st_pen_protocol; /* this device reports the stylus with BTN_TOOL_PEN */
	bool st_tool_pen, st_tool_rubber, st_touch;
	int  st_x, st_y, st_p;
	char name[48];
	char frame[480]; /* raw events since the last SYN_REPORT, for the trace */
	int  frame_n;
} Dev;

static int         g_fbfd = -1;
static FBInkConfig g_cfg;
static FBInkState  g_state;
static FBInkDump   g_dump;
static bool        g_have_dump;
static bool        g_keep_screen; /* quit without putting Nickel's screen back (platform_keep_screen) */
static Dev         g_devs[MAX_DEVS];
static int         g_ndevs;
static uint8_t    *g_tmp;
static size_t      g_tmp_cap;
static volatile sig_atomic_t g_quit;
static int         g_w, g_h;
static uint8_t     g_canon_rota;

/* pointer state */
static bool     g_pen_down, g_finger_down, g_eraser_button, g_highlight_button;
static int      g_finger_slot = -1, g_finger_dev = -1;
static uint32_t g_last_pen_ms;
static int      g_last_x, g_last_y;

/* event queue */
static Event g_q[256];
static int   g_qh, g_qt;

/* sleep detection */
static long long g_sleep_offset_ms;

/* screen guard: what we last showed, to undo Nickel's drawing */
static uint8_t  *g_shadow, *g_shadow_tint;
static uint8_t  *g_fbmem;
static size_t    g_fbsize;
static bool      g_guard;
static uint32_t  g_last_input_ms, g_last_guard_ms, g_guard_pause_until;
static int       g_guard_streak;
/* Nickel has the screen (its sleep screen): no guarding until we come back */
static bool      g_away;
/* While away: 1 = waiting for Nickel's sleep screen, 2 = it is up (snapshot
 * soon), 3 = snapshot taken: we come back when the screen moves away from it
 * (Nickel redraws on a real wake; it does not on the short "dark" wake-ups it
 * makes while asleep). */
static int       g_away_state;
static uint32_t  g_away_check_ms;
static uint8_t  *g_away_snap;
static void      step_aside(int state);
static void      log_contacts_at_grab(Dev *d, int dev_index);
static bool      g_swallow;          /* drop the touch that brought us back */
static uint32_t  g_wake_grace_until; /* just woke up: repaint whatever Nickel draws */

/* input diagnostics: the first events of each kind go to the log */
static int g_diag_count;
static void diag(const char *what, int dev, int type, int code, int value)
{
	if (g_diag_count >= 300) return;
	g_diag_count++;
	LOG_INFO("input dev%d %s type=%d code=%d value=%d", dev, what, type, code, value);
}

static void push(Event e)
{
	e.time = time_ms();
	if (g_qt - g_qh >= 256) return; /* drop on overflow: never block input */
	g_q[g_qt++ % 256] = e;
}

static void on_signal(int sig) { g_quit = sig; }

static void on_watchdog(int sig)
{
	(void) sig;
	/* The main loop is stuck. Exiting releases the input grabs, so the Kobo stays usable. */
	static const char msg[] = "[inkapp] watchdog: main loop stuck, exiting\n";
	if (write(2, msg, sizeof msg - 1) < 0) { /* nothing we can do */ }
	_exit(3);
}

static long long clock_ms(clockid_t id)
{
	struct timespec ts;
	clock_gettime(id, &ts);
	return (long long) ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static bool test_bit(const unsigned long *bits, int bit)
{
	return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1;
}

static void open_inputs(void)
{
	for (int i = 0; i < 32 && g_ndevs < MAX_DEVS; i++) {
		char path[64];
		snprintf(path, sizeof path, "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		unsigned long evbits[(EV_MAX + 8 * sizeof(long)) / (8 * sizeof(long))]   = { 0 };
		unsigned long absbits[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = { 0 };
		unsigned long keybits[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = { 0 };
		char          name[128] = "?";
		ioctl(fd, EVIOCGNAME(sizeof name), name);
		ioctl(fd, EVIOCGBIT(0, sizeof evbits), evbits);
		if (test_bit(evbits, EV_ABS)) ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absbits), absbits);
		if (test_bit(evbits, EV_KEY)) ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keybits), keybits);
		/* A touch panel or digitizer: multitouch positions, or single-touch positions
		 * with a touch/pen button. This leaves out the accelerometer ("kx122-accel"),
		 * which also reports ABS_X/ABS_Y and would keep us awake for nothing. */
		bool touch = test_bit(evbits, EV_ABS) &&
		             (test_bit(absbits, ABS_MT_POSITION_X) ||
		              (test_bit(absbits, ABS_X) && test_bit(evbits, EV_KEY) &&
		               (test_bit(keybits, BTN_TOUCH) || test_bit(keybits, BTN_TOOL_PEN))));
		bool keys  = test_bit(evbits, EV_KEY) && (test_bit(keybits, KEY_POWER) || test_bit(keybits, 193) ||
		                                         test_bit(keybits, 194) || test_bit(keybits, KEY_PAGEUP) ||
		                                         test_bit(keybits, KEY_PAGEDOWN));
		if (!touch && !keys) {
			close(fd);
			continue;
		}
		Dev *d = &g_devs[g_ndevs++];
		memset(d, 0, sizeof *d);
		d->fd       = fd;
		d->is_touch = touch;
		snprintf(d->name, sizeof d->name, "%s", name);
		for (int s = 0; s < MAX_SLOTS; s++) d->slots[s].id = -1;
		if (touch) {
			struct input_absinfo ai;
			int ax = test_bit(absbits, ABS_MT_POSITION_X) ? ABS_MT_POSITION_X : ABS_X;
			int ay = test_bit(absbits, ABS_MT_POSITION_Y) ? ABS_MT_POSITION_Y : ABS_Y;
			if (ioctl(fd, EVIOCGABS(ax), &ai) == 0) {
				d->xmin = ai.minimum;
				d->xmax = ai.maximum;
			}
			if (ioctl(fd, EVIOCGABS(ay), &ai) == 0) {
				d->ymin = ai.minimum;
				d->ymax = ai.maximum;
			}
			int ap = test_bit(absbits, ABS_MT_PRESSURE) ? ABS_MT_PRESSURE : ABS_PRESSURE;
			if (ioctl(fd, EVIOCGABS(ap), &ai) == 0) d->pmax = ai.maximum;
		}
		/* The power button alone ("bd71828-pwrkey") is read without grabbing it:
		 * Nickel must keep it to put the device to sleep. On 4.46 Nickel holds
		 * it exclusively anyway (measured: the grab always failed), and where
		 * it does not, a grab would stop the Kobo from ever sleeping. */
		bool page_keys  = test_bit(keybits, 193) || test_bit(keybits, 194) || test_bit(keybits, KEY_PAGEUP) ||
		                  test_bit(keybits, KEY_PAGEDOWN);
		bool power_only = keys && !touch && !page_keys;
		const char *grab = "read only";
		if (!power_only) grab = ioctl(fd, EVIOCGRAB, 1) == 0 ? "grabbed" : "held by another process (Nickel)";
		LOG_INFO("input %s \"%s\": %s%s x=[%d,%d] y=[%d,%d] p=%d, %s", path, name, touch ? "touch " : "",
		         keys ? "keys" : "", d->xmin, d->xmax, d->ymin, d->ymax, d->pmax, grab);
		if (touch) log_contacts_at_grab(d, g_ndevs - 1);
	}
}

/* Raw panel coordinates -> portrait screen pixels. */
static void map_point(const Dev *d, int rx, int ry, int *ox, int *oy)
{
	int x = rx - d->xmin, y = ry - d->ymin;
	int xr = d->xmax - d->xmin, yr = d->ymax - d->ymin;
	if (g_state.touch_swap_axes) {
		int t = x;
		x     = y;
		y     = t;
		t     = xr;
		xr    = yr;
		yr    = t;
	}
	if (g_state.touch_mirror_x) x = xr - x;
	if (g_state.touch_mirror_y) y = yr - y;
	/* canonical portrait size */
	int cw = (g_canon_rota & 1) ? g_h : g_w;
	int ch = (g_canon_rota & 1) ? g_w : g_h;
	int px = xr > 0 ? (int) ((long long) x * (cw - 1) / xr) : x;
	int py = yr > 0 ? (int) ((long long) y * (ch - 1) / yr) : y;
	/* follow the current screen rotation */
	switch (g_canon_rota) {
	case FB_ROTATE_UR: *ox = px; *oy = py; break;
	case FB_ROTATE_UD: *ox = cw - 1 - px; *oy = ch - 1 - py; break;
	case FB_ROTATE_CW: *ox = ch - 1 - py; *oy = px; break;
	default: /* CCW */ *ox = py; *oy = cw - 1 - px; break;
	}
	*ox = MB_CLAMP(*ox, 0, g_w - 1);
	*oy = MB_CLAMP(*oy, 0, g_h - 1);
}

/* Tool types reported by Elan panels in ABS_MT_TOOL_TYPE (Kobo Stylus 2:
 * eraser end = 2, button held = 3, as in KOReader's input.lua). */
enum { TOOL_FINGER = 0, TOOL_PEN = 1, TOOL_ERASER = 2, TOOL_HIGHLIGHTER = 3 };

static PenTool pen_tool(int panel_tool, bool rubber)
{
	if (rubber || panel_tool == TOOL_ERASER || g_eraser_button) return PEN_ERASER;
	if (panel_tool == TOOL_HIGHLIGHTER || g_highlight_button) return PEN_HIGHLIGHTER;
	return PEN_TIP;
}

static int scale_pressure(const Dev *d, int p)
{
	if (d->pmax <= 0) return 160;
	return MB_CLAMP(p * 255 / d->pmax, 0, 255);
}

static void emit_pen(EventType t, int x, int y, int p, PenTool tool)
{
	Event e = { .type = t, .x = x, .y = y, .pressure = p, .tool = tool };
	push(e);
	g_last_pen_ms = time_ms();
}

/* Turn the multitouch state of a device into app events after a SYN_REPORT. */
static void sync_device(Dev *d, int dev_index)
{
	/* 1. stylus via single-touch reporting (BTN_TOOL_PEN + BTN_TOUCH), as on Wacom-style digitizers */
	if (d->st_pen_protocol) {
		bool in_range = d->st_tool_pen || d->st_tool_rubber;
		bool contact  = in_range && d->st_touch;
		PenTool tool = pen_tool(TOOL_PEN, d->st_tool_rubber);
		int  x, y;
		map_point(d, d->st_x, d->st_y, &x, &y);
		if (contact && !g_pen_down) {
			g_pen_down = true;
			emit_pen(EV_PEN_DOWN, x, y, scale_pressure(d, d->st_p), tool);
		} else if (contact && (x != g_last_x || y != g_last_y)) {
			emit_pen(EV_PEN_MOVE, x, y, scale_pressure(d, d->st_p), tool);
		} else if (!contact && g_pen_down) {
			g_pen_down = false;
			emit_pen(EV_PEN_UP, g_last_x, g_last_y, 0, tool);
		}
		if (contact) {
			g_last_x = x;
			g_last_y = y;
		}
		if (in_range || contact) return; /* hovering pen: ignore fingers (palm rejection) */
	}

	/* 2. multitouch slots */
	int pen_slot = -1;
	for (int s = 0; s < MAX_SLOTS; s++)
		if (d->slots[s].id >= 0 && d->slots[s].tool != TOOL_FINGER) pen_slot = s;

	if (pen_slot >= 0 && d->pmax > 0 && d->slots[pen_slot].pressure <= 0) {
		/* The pen hovers above the glass: the panel tracks it, but it only writes
		 * on contact (pressure > 0), like the Kobo notebook. KOReader does the same. */
		if (g_pen_down) {
			g_pen_down = false;
			emit_pen(EV_PEN_UP, g_last_x, g_last_y, 0, pen_tool(TOOL_PEN, false));
		}
		g_last_pen_ms = time_ms();
		return; /* a hovering pen also means a resting palm: ignore fingers */
	}
	if (pen_slot >= 0) {
		Slot *sl = &d->slots[pen_slot];
		int   x, y;
		map_point(d, sl->x, sl->y, &x, &y);
		PenTool tool = pen_tool(sl->tool, false);
		if (g_finger_down) { /* the pen wins over a resting palm */
			g_finger_down = false;
			push((Event) { .type = EV_TOUCH_UP, .x = -1, .y = -1 });
		}
		if (!g_pen_down) {
			g_pen_down = true;
			emit_pen(EV_PEN_DOWN, x, y, scale_pressure(d, sl->pressure), tool);
		} else if (x != g_last_x || y != g_last_y) {
			emit_pen(EV_PEN_MOVE, x, y, scale_pressure(d, sl->pressure), tool);
		}
		g_last_x = x;
		g_last_y = y;
		return;
	}
	if (g_pen_down && !d->st_pen_protocol) {
		g_pen_down = false;
		emit_pen(EV_PEN_UP, g_last_x, g_last_y, 0, pen_tool(TOOL_PEN, false));
		return;
	}
	if (g_pen_down) return;

	/* 3. finger: follow one contact; ignore fingers right after the pen (palm rejection) */
	if (g_finger_down && g_finger_dev == dev_index) {
		Slot *sl = &d->slots[g_finger_slot];
		int   x, y;
		if (sl->id < 0) {
			g_finger_down = false;
			push((Event) { .type = EV_TOUCH_UP, .x = g_last_x, .y = g_last_y });
			return;
		}
		map_point(d, sl->x, sl->y, &x, &y);
		if (x != g_last_x || y != g_last_y) push((Event) { .type = EV_TOUCH_MOVE, .x = x, .y = y });
		g_last_x = x;
		g_last_y = y;
		return;
	}
	if (!g_finger_down && time_ms() - g_last_pen_ms > 400) {
		for (int s = 0; s < MAX_SLOTS; s++) {
			Slot *sl = &d->slots[s];
			if (sl->id < 0 || sl->tool != TOOL_FINGER) continue;
			int x, y;
			map_point(d, sl->x, sl->y, &x, &y);
			g_finger_down = true;
			g_finger_slot = s;
			g_finger_dev  = dev_index;
			g_last_x      = x;
			g_last_y      = y;
			push((Event) { .type = EV_TOUCH_DOWN, .x = x, .y = y });
			return;
		}
	}
}

/* Nickel counts the time since the last input it saw to decide when to
 * auto-sleep (PowerManager::timeLastUsed, checked in
 * N3PowerWorkflowManager::pollBattery). We grab the touchscreen, so it sees
 * nothing while the learner writes. A "ntp" line on its hardware FIFO makes
 * it post a TimeEvent, which resets that time (found in libnickel 4.46).
 * Done at most once a minute, only after real input, never blocking. */
static uint32_t g_last_poke_ms;
static bool     g_poke_off;

/* Activity Nickel knows about (boot-time clock, counts suspended time like
 * Nickel's wall clock): app start, then each poke. */
static long long g_nickel_used_ms;
/* Nickel's auto-sleep delay, from its settings (0: never). */
static long long g_auto_sleep_ms;

static void keep_nickel_awake(void)
{
	uint32_t now = time_ms();
	if (g_poke_off || g_away || (g_last_poke_ms && now - g_last_poke_ms < 60000)) return;
	g_last_poke_ms = now ? now : 1;
	/* FW 4.x creates the FIFO in /tmp; later firmware set-ups use /run/kobo/udev. */
	static const char *const fifos[] = { "/tmp/nickel-hardware-status", "/run/kobo/udev/fifo" };
	static const char       *fifo;
	int                      fd = -1;
	for (int i = 0; i < 2 && fd < 0; i++) {
		if (fifo && fifo != fifos[i]) continue;
		fd = open(fifos[i], O_WRONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd >= 0 && !fifo) {
			fifo = fifos[i];
			LOG_INFO("keep awake: using Nickel's FIFO %s", fifo);
		}
	}
	if (fd < 0) {
		LOG_WARN("keep awake: cannot open Nickel's FIFO (%s): auto-sleep may interrupt", strerror(errno));
		g_poke_off = true;
		return;
	}
	ssize_t w = write(fd, "ntp\n", 4);
	close(fd);
	if (w == 4) g_nickel_used_ms = clock_ms(CLOCK_BOOTTIME);
	static bool logged;
	if (!logged) {
		LOG_INFO("keep awake: told Nickel there is activity (%zd)", w);
		logged = true;
	}
}

void platform_stay_awake(void) { keep_nickel_awake(); }

/* [PowerOptions] AutoSleepMinutes in Nickel's settings (5 when absent, 0 = never). */
static long long read_auto_sleep_ms(void)
{
	FILE *f = fopen("/mnt/onboard/.kobo/Kobo/Kobo eReader.conf", "r");
	if (!f) return 5 * 60000LL;
	char line[256];
	bool in_power = false;
	int  minutes  = 5;
	while (fgets(line, sizeof line, f)) {
		if (line[0] == '[') in_power = !strncmp(line, "[PowerOptions]", 14);
		else if (in_power && sscanf(line, "AutoSleepMinutes=%d", &minutes) == 1) break;
	}
	fclose(f);
	return minutes > 0 ? minutes * 60000LL : 0;
}

/* Nickel is about to auto-sleep: no input it knows of for almost its delay.
 * Step aside a little early, so that the guard never paints the app back
 * over Nickel's sleep screen in the moment before the device suspends. */
static bool auto_sleep_due(void)
{
	/* without the pokes Nickel's time is unknown: rely on the guard alone */
	if (!g_auto_sleep_ms || g_away || g_poke_off) return false;
	return clock_ms(CLOCK_BOOTTIME) - g_nickel_used_ms > g_auto_sleep_ms - 20000;
}

/* The power button or the sleep cover: Nickel is about to show its sleep
 * screen and suspend. Let it, and save. */
static void going_to_sleep(void)
{
	LOG_INFO("power button / sleep cover: stepping aside");
	if (!g_away) step_aside(1);
}

/* ---- raw input in the trace: one line per input frame ---- */

static void frame_add(Dev *d, const RawEvent *ev)
{
	if (!trace_on() || d->frame_n >= (int) sizeof d->frame - 24) return;
	d->frame_n += trace_input_token(d->frame + d->frame_n, sizeof d->frame - (size_t) d->frame_n, ev->type, ev->code,
	                                ev->value);
}
static void frame_flush(Dev *d, int dev_index, const char *extra)
{
	if (trace_on() && d->frame_n) trace_line("in", "d%d%s%s", dev_index, d->frame, extra ? extra : "");
	d->frame_n  = 0;
	d->frame[0] = 0;
}

/* Is the stylus or a finger on (or, for the stylus, near) the glass? */
static bool contact_now(bool count_hover)
{
	for (int i = 0; i < g_ndevs; i++) {
		const Dev *d = &g_devs[i];
		if (!d->is_touch) continue;
		/* BTN_TOUCH means contact only on single-touch styluses: the Libra
		 * Colour's panel sets it as soon as the stylus is in range (seen in
		 * the trace: TOUCH=1 with MP=0 while hovering), so multitouch panels
		 * go by the slots' pressure below */
		if (d->st_pen_protocol && (d->st_touch || (count_hover && (d->st_tool_pen || d->st_tool_rubber))))
			return true;
		for (int s = 0; s < MAX_SLOTS; s++) {
			const Slot *sl = &d->slots[s];
			if (sl->id < 0) continue;
			bool hover = sl->tool != TOOL_FINGER && d->pmax > 0 && sl->pressure <= 0;
			if (!hover || count_hover) return true;
		}
	}
	return false;
}

/* What the panel was doing when we took it: a contact already under way
 * was seen by Nickel when it started, and Nickel will not see it end. */
static void log_contacts_at_grab(Dev *d, int dev_index)
{
	struct {
		uint32_t code;
		int32_t  v[MAX_SLOTS];
	} ids = { .code = ABS_MT_TRACKING_ID };
	if (ioctl(d->fd, EVIOCGMTSLOTS(sizeof ids), &ids) < 0) return;
	int n = 0;
	for (int s = 0; s < MAX_SLOTS; s++) {
		d->slots[s].id = ids.v[s];
		n += ids.v[s] >= 0;
	}
	if (n) LOG_INFO("input dev%d: %d contact(s) already on the panel when we took it (Nickel saw them start)", dev_index, n);
}

static void handle_raw(Dev *d, int dev_index, const RawEvent *ev)
{
	if (!(ev->type == EV_SYN && ev->code == SYN_REPORT)) frame_add(d, ev);
	g_last_input_ms = time_ms();
	keep_nickel_awake();
	switch (ev->type) {
	case EV_ABS: {
		Slot *sl = &d->slots[MB_CLAMP(d->cur_slot, 0, MAX_SLOTS - 1)];
		switch (ev->code) {
		case ABS_MT_SLOT: d->cur_slot = MB_CLAMP(ev->value, 0, MAX_SLOTS - 1); break;
		case ABS_MT_TRACKING_ID:
			sl->id = ev->value;
			sl->pressure = 0; /* a new contact starts without pressure (a pen may only hover) */
			if (ev->value < 0) sl->tool = TOOL_FINGER; /* reset for the next contact */
			break;
		case ABS_MT_POSITION_X: sl->x = ev->value; break;
		case ABS_MT_POSITION_Y: sl->y = ev->value; break;
		case ABS_MT_PRESSURE: sl->pressure = ev->value; break;
		case ABS_MT_TOOL_TYPE:
			if (sl->tool != ev->value) diag("tool", dev_index, ev->type, ev->code, ev->value);
			sl->tool = ev->value;
			break;
		case ABS_X: d->st_x = ev->value; break;
		case ABS_Y: d->st_y = ev->value; break;
		case ABS_PRESSURE: d->st_p = ev->value; break;
		}
		break;
	}
	case EV_KEY:
		if (ev->code != BTN_TOUCH) diag("key", dev_index, ev->type, ev->code, ev->value);
		switch (ev->code) {
		case BTN_TOOL_PEN:
			d->st_pen_protocol = true;
			d->st_tool_pen     = ev->value != 0;
			break;
		case BTN_TOOL_RUBBER:
			d->st_pen_protocol = true;
			d->st_tool_rubber  = ev->value != 0;
			break;
		case BTN_TOUCH: d->st_touch = ev->value != 0; break;
		case BTN_STYLUS: g_eraser_button = ev->value != 0; break;     /* Kobo Stylus 2: eraser end */
		case BTN_STYLUS2: g_highlight_button = ev->value != 0; break; /* Kobo Stylus 2: button */
		case KEY_POWER:
			if (ev->value == 1) going_to_sleep();
			break;
		case 59: /* sleep cover (KEY_F1) */
		case 35: /* sleep cover (KEY_H) on some models */
			if (ev->value == 1) going_to_sleep();
			break;
		case 193: case KEY_PAGEUP:
			if (ev->value == 1) push((Event) { .type = EV_KEY_PREV });
			break;
		case 194: case KEY_PAGEDOWN:
			if (ev->value == 1) push((Event) { .type = EV_KEY_NEXT });
			break;
		}
		break;
	case EV_SYN:
		if (ev->code == SYN_REPORT) {
			frame_flush(d, dev_index, NULL);
			if (d->is_touch) sync_device(d, dev_index);
		} else if (ev->code == SYN_DROPPED) {
			LOG_WARN("input dev%d: the kernel dropped events (SYN_DROPPED)", dev_index);
		}
		break;
	case EV_MSC: break;
	default: diag("other", dev_index, ev->type, ev->code, ev->value); break;
	}
}

/* Firmware version and model id from .kobo/version, for logs: what changed
 * after a firmware update is the first question when something breaks.
 * The line is "serial,kernel,firmware,...,model": the serial is never logged. */
static void log_firmware(void)
{
	char  line[256] = "";
	FILE *f         = fopen("/mnt/onboard/.kobo/version", "r");
	if (!f || !fgets(line, sizeof line, f)) {
		LOG_WARN("firmware: .kobo/version not readable");
		if (f) fclose(f);
		return;
	}
	fclose(f);
	line[strcspn(line, "\r\n")] = 0;
	char *field[8] = { 0 };
	int   n        = 0;
	for (char *p = line; p && n < 8; n++) {
		field[n] = p;
		p        = strchr(p, ',');
		if (p) *p++ = 0;
	}
	const char *model = n >= 6 ? field[n - 1] : "?";
	const char *id    = strrchr(model, '-');
	LOG_INFO("firmware %s, kernel %s, model id %s", n > 2 ? field[2] : "?", n > 1 ? field[1] : "?", id ? id + 1 : model);
}

/* From the crash handler: give the input devices back to Nickel at once
 * (ioctl and close are safe in a signal handler). */
static pid_t g_main_pid;
static void  crash_cleanup(void)
{
	/* a background job (fork) shares our grabs: its crash must not release them */
	if (getpid() != g_main_pid) return;
	for (int i = 0; i < g_ndevs; i++) {
		ioctl(g_devs[i].fd, EVIOCGRAB, 0);
		close(g_devs[i].fd);
	}
	g_ndevs = 0;
}

/* Quitting: keep the devices until the stylus tip and the fingers are off
 * the glass, then give them back. A tap that quits the app (the launcher
 * starting an app, a close button) acts on touch-down: released at once,
 * the rest of that tap went to Nickel, which saw the stylus lift and took it
 * as its own tap on whatever is under it (a book on its home screen).
 * A hovering stylus is waited for a little longer, then let go. */
/* Gives the panel back to Nickel once nothing touches it. hover_ms: how
 * long to wait, after the last contact, for a hovering stylus to go away
 * (the Libra Colour's stylus is seen up to about 1 cm above the glass). */
static void release_inputs(uint32_t hover_ms)
{
	uint32_t start = time_ms(), lifted = 0;
	bool     waited = false;
	for (;;) {
		uint32_t now = time_ms();
		bool     touching = contact_now(false), near = contact_now(true);
		if (touching) lifted = 0;
		else if (!lifted) lifted = now;
		if (!near) break;
		if (!touching && now - lifted >= hover_ms) break;
		if (now - start >= 5000) {
			LOG_WARN("input: still touching after 5 s, releasing anyway");
			break;
		}
		waited = true;
		struct pollfd pfd[MAX_DEVS];
		for (int i = 0; i < g_ndevs; i++) pfd[i] = (struct pollfd) { .fd = g_devs[i].fd, .events = POLLIN };
		if (poll(pfd, (nfds_t) g_ndevs, 50) <= 0) continue;
		for (int i = 0; i < g_ndevs; i++) {
			RawEvent buf[64];
			ssize_t  got;
			while ((got = read(g_devs[i].fd, buf, sizeof buf)) > 0)
				for (size_t k = 0; k < (size_t) got / sizeof(RawEvent); k++) handle_raw(&g_devs[i], i, &buf[k]);
		}
	}
	if (waited)
		LOG_INFO("input: waited %u ms for the stylus/finger to leave before giving the panel back%s",
		         time_ms() - start, contact_now(true) ? " (stylus still hovering)" : "");
	for (int i = 0; i < g_ndevs; i++) {
		frame_flush(&g_devs[i], i, " (before release)");
		ioctl(g_devs[i].fd, EVIOCGRAB, 0);
		close(g_devs[i].fd);
	}
	if (g_ndevs) trace_line("input", "released %d device(s)", g_ndevs);
	g_ndevs = 0;
}

/* Reads what the panel sent while we were not listening, keeping the slot
 * state right, and drops the events: the screen was not ours to tap yet. */
static void drain_inputs(void)
{
	for (int i = 0; i < g_ndevs; i++) {
		RawEvent buf[64];
		ssize_t  got;
		while ((got = read(g_devs[i].fd, buf, sizeof buf)) > 0)
			for (size_t k = 0; k < (size_t) got / sizeof(RawEvent); k++) handle_raw(&g_devs[i], i, &buf[k]);
	}
	if (g_qh != g_qt) LOG_INFO("input: %u event(s) from before our first frame dropped", (unsigned) (g_qt - g_qh));
	g_qh = g_qt;
}

/* One flash to white before our first frame, which flashes again: a single
 * flash leaves a shadow of what was there on this panel (the list's black
 * icons, NickelMenu's menu: seen on the Libra Colour, 22 Dec 2026). */
static void flash_white(const char *why)
{
	FBInkConfig cfg = g_cfg;
	cfg.is_flashing = true;
	cfg.wfm_mode    = WFM_GC16;
	fbink_cls(g_fbfd, &cfg, NULL, false);
	fbink_wait_for_complete(g_fbfd, LAST_MARKER);
	trace_line("app", "screen flashed white (%s)", why);
}

/* A cheap fingerprint of the framebuffer: one pixel in 16 each way. */
static uint32_t fb_fingerprint(const uint8_t *fb, size_t size)
{
	uint32_t h      = 2166136261u;
	size_t   stride = g_state.scanline_stride, bpp = g_state.bpp / 8 ? g_state.bpp / 8 : 1;
	for (size_t y = 0; y < (size_t) g_h; y += 16)
		for (size_t x = 0; x < (size_t) g_w; x += 16) {
			size_t o = y * stride + x * bpp;
			if (o + bpp > size) return h;
			for (size_t k = 0; k < bpp; k++) h = (h ^ fb[o + k]) * 16777619u;
		}
	return h;
}

/* Until Nickel has stopped drawing (250 ms without a change, at most 1.5 s)
 * and the panel has finished its refreshes. */
static void wait_for_nickel_screen(void)
{
	size_t         size = 0;
	const uint8_t *fb   = fbink_get_fb_pointer(g_fbfd, &size);
	long long      t0 = clock_ms(CLOCK_MONOTONIC), still_since = t0;
	if (fb && size) {
		uint32_t last = fb_fingerprint(fb, size);
		while (clock_ms(CLOCK_MONOTONIC) - still_since < 250 && clock_ms(CLOCK_MONOTONIC) - t0 < 1500) {
			struct timespec ts = { 0, 50 * 1000000L };
			nanosleep(&ts, NULL);
			uint32_t now = fb_fingerprint(fb, size);
			if (now != last) still_since = clock_ms(CLOCK_MONOTONIC);
			last = now;
		}
	}
	int rc = fbink_wait_for_any_complete(g_fbfd); /* MediaTek only: every pending refresh, Nickel's too */
	/* the fifth test: rc != 0 every time, so the panel's own wait is not
	 * available here; the 250 ms of stillness did the job (no shadow seen) */
	trace_line("app", "waited %lld ms for Nickel to finish drawing (panel wait: %s)", clock_ms(CLOCK_MONOTONIC) - t0,
	           rc == 0 ? "done" : strerror(-rc));
}

/* Nickel's screen in a file, for the programs that follow inside inkapp. */
#define DUMP_MAGIC 0x494e4b31u /* "INK1" */
typedef struct {
	uint32_t  magic, header_size;
	uint32_t  stride, size, w, h;
	FBInkRect area;
	uint8_t   rota, bpp, is_full;
} DumpHeader;

static void save_dump(const char *path)
{
	DumpHeader h = { .magic = DUMP_MAGIC, .header_size = sizeof h, .stride = (uint32_t) g_dump.stride,
		             .size = (uint32_t) g_dump.size, .w = (uint32_t) g_w, .h = (uint32_t) g_h, .area = g_dump.area,
		             .rota = g_dump.rota, .bpp = g_dump.bpp, .is_full = g_dump.is_full };
	char tmp[600];
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	FILE *f  = fopen(tmp, "wb");
	bool  ok = f && fwrite(&h, sizeof h, 1, f) == 1 && fwrite(g_dump.data, 1, g_dump.size, f) == g_dump.size;
	if (f) ok = (fclose(f) == 0) && ok;
	if (ok) ok = rename(tmp, path) == 0;
	if (!ok) {
		unlink(tmp);
		LOG_WARN("inkapp: cannot save Nickel's screen to %s", path);
	}
}

static bool load_dump(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	DumpHeader h;
	bool       ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == DUMP_MAGIC && h.header_size == sizeof h &&
	          h.w == (uint32_t) g_w && h.h == (uint32_t) g_h && h.size > 0 && h.size <= 64u * 1024 * 1024;
	unsigned char *data = ok ? malloc(h.size) : NULL;
	ok                  = data && fread(data, 1, h.size, f) == h.size;
	fclose(f);
	if (!ok) {
		free(data);
		LOG_WARN("inkapp: %s is not a screen saved for this display, ignored", path);
		return false;
	}
	memset(&g_dump, 0, sizeof g_dump);
	g_dump.data    = data;
	g_dump.stride  = h.stride;
	g_dump.size    = h.size;
	g_dump.area    = h.area;
	g_dump.rota    = h.rota;
	g_dump.bpp     = h.bpp;
	g_dump.is_full = h.is_full;
	g_have_dump    = true;
	return true;
}

/* ---- USB cable ----
 * When a computer is plugged in, Nickel offers to share the storage. It can
 * only unmount it if nothing of ours holds it: our programs run from it and
 * write to it. A program still running then (the watcher, on 22 Dec 2026)
 * left the Kobo and the computer both writing to it, and the files the Kobo
 * wrote afterwards were lost. So: any charger "online" value changing to
 * non-zero (2 for a computer) and every inkapp program quits, gives Nickel
 * its screen back (its USB dialog is under ours), and tells inkapp.sh to stop
 * (INKAPP_USB_FLAG). */
#define MAX_ONLINE 6
static char      g_online_path[MAX_ONLINE][128], g_online_val[MAX_ONLINE][16];
static int       g_nonline;
static bool      g_usb_quit;
static long long g_online_next_ms;

static bool read_line(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	ssize_t got = read(fd, out, n - 1);
	close(fd);
	if (got <= 0) return false;
	out[got] = 0;
	out[strcspn(out, "\n")] = 0;
	return true;
}

static void usb_watch_init(void)
{
	DIR *d = opendir("/sys/class/power_supply");
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d)) && g_nonline < MAX_ONLINE) {
		if (e->d_name[0] == '.') continue;
		snprintf(g_online_path[g_nonline], sizeof g_online_path[0], "/sys/class/power_supply/%.60s/online", e->d_name);
		if (read_line(g_online_path[g_nonline], g_online_val[g_nonline], sizeof g_online_val[0])) g_nonline++;
	}
	closedir(d);
}

/* true once a cable has been plugged in since we started */
static bool usb_plugged(void)
{
	if (g_usb_quit) return true;
	long long now = clock_ms(CLOCK_MONOTONIC);
	if (now < g_online_next_ms) return false;
	g_online_next_ms = now + 500;
	for (int i = 0; i < g_nonline; i++) {
		char v[16];
		if (!read_line(g_online_path[i], v, sizeof v) || !strcmp(v, g_online_val[i])) continue;
		trace_line("power", "%s: %s -> %s", g_online_path[i], g_online_val[i], v);
		bool plugged = strcmp(v, "0") != 0;
		snprintf(g_online_val[i], sizeof g_online_val[i], "%s", v);
		if (!plugged) continue;
		LOG_INFO("a cable was plugged in: quitting, so that Nickel can share the storage");
		g_usb_quit    = true;
		g_keep_screen = false;
		const char *flag = getenv("INKAPP_USB_FLAG");
		if (flag && *flag) {
			int fd = open(flag, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
			if (fd >= 0) close(fd);
		}
		return true;
	}
	return false;
}

void platform_keep_screen(bool keep)
{
	const char *chain = getenv("INKAPP_CHAIN");
	g_keep_screen     = keep && chain && *chain && !g_usb_quit;
}

bool platform_init(int argc, char **argv, PlatformInfo *info)
{
	const char *tp = getenv("INKAPP_TRACE");
	if (trace_open(tp ? tp : "/mnt/onboard/.adds/inkapp-trace/trace.log", log_name())) {
		char cmd[400] = "";
		for (int i = 0; i < argc; i++)
			snprintf(cmd + strlen(cmd), sizeof cmd - strlen(cmd), "%s%s", i ? " " : "", argv[i]);
		trace_line("app", "start: %s (parent %d)", cmd, (int) getppid());
	}
	g_main_pid = getpid();
	trace_install_crash_handler(crash_cleanup);
	g_fbfd = fbink_open();
	if (g_fbfd < 0) {
		LOG_ERR("cannot open the framebuffer");
		return false;
	}
	g_cfg.is_quiet = true;
	if (fbink_init(g_fbfd, &g_cfg) < 0) {
		LOG_ERR("FBInk init failed");
		return false;
	}
	fbink_get_state(&g_cfg, &g_state);
	g_w          = (int) g_state.screen_width;
	g_h          = (int) g_state.screen_height;
	g_canon_rota = fbink_rota_native_to_canonical(g_state.current_rota);
	log_firmware();
	LOG_INFO("screen %dx%d dpi %d rota native %u canonical %u, device %s (%s), touch swap=%d mx=%d my=%d", g_w, g_h,
	         g_state.screen_dpi, g_state.current_rota, g_canon_rota, g_state.device_name, g_state.device_codename,
	         g_state.touch_swap_axes, g_state.touch_mirror_x, g_state.touch_mirror_y);

	/* Take the panel first: the waits and the white flash below take up to
	 * 0.8 s, and in the sixth test the stylus, still hovering after the
	 * NickelMenu tap, reached Nickel during that time (65 events). */
	open_inputs();
	if (g_ndevs == 0) LOG_WARN("no input device found");

	/* Save what Nickel is showing so we can put it back when we quit. Inside
	 * inkapp the first program saves it to a file; the next ones find the
	 * screen showing the previous program, so they take Nickel's from there. */
	const char *chain = getenv("INKAPP_CHAIN");
	if (chain && *chain && load_dump(chain)) {
		LOG_INFO("inkapp: Nickel's screen comes from %s", chain);
		flash_white("the previous inkapp program's frame was on it");
	} else {
		/* Started from Nickel: NickelMenu is still taking its menu off the
		 * screen (seen in the trace: its last refresh 100-350 ms before our
		 * first frame). Let Nickel finish, so that the screen we save has no
		 * menu on it and our first frame does not race Nickel's refresh. */
		wait_for_nickel_screen();
		g_have_dump = fbink_dump(g_fbfd, &g_dump) == 0;
		if (chain && *chain && g_have_dump) save_dump(chain);
		flash_white("Nickel's screen, and its menu's shadow, were on it");
	}
	g_keep_screen = chain && *chain;
	usb_watch_init();
	drain_inputs(); /* what was touched before our first frame is not for us */


	/* screen guard (32bpp framebuffers in the usual layout only) */
	g_fbmem = fbink_get_fb_pointer(g_fbfd, &g_fbsize);
	if (g_fbmem && g_state.bpp == 32 && !g_state.is_ntx_quirky_landscape &&
	    (size_t) g_state.scanline_stride * (size_t) g_h <= g_fbsize && g_state.scanline_stride >= (uint32_t) g_w * 4) {
		g_shadow      = xcalloc((size_t) g_w * (size_t) g_h, 1);
		g_shadow_tint = xcalloc((size_t) g_w * (size_t) g_h, 1);
		g_guard  = getenv("INKAPP_NO_GUARD") == NULL;
		g_poke_off = getenv("INKAPP_NO_KEEPAWAKE") != NULL;
	}
	LOG_INFO("screen guard %s (bpp %u, stride %u, fb %zu bytes)", g_guard ? "on" : "off", g_state.bpp,
	         g_state.scanline_stride, g_fbsize);

	struct sigaction sa = { 0 };
	sa.sa_handler       = on_signal;
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	sa.sa_handler = on_watchdog;
	sigaction(SIGALRM, &sa, NULL);
	alarm(30);

	g_sleep_offset_ms = clock_ms(CLOCK_BOOTTIME) - clock_ms(CLOCK_MONOTONIC);
	g_nickel_used_ms  = clock_ms(CLOCK_BOOTTIME); /* the tap that opened the app */
	g_auto_sleep_ms   = read_auto_sleep_ms();
	LOG_INFO("Nickel auto-sleep after %lld min", g_auto_sleep_ms / 60000);

	info->width      = g_w;
	info->height     = g_h;
	info->dpi        = g_state.screen_dpi ? g_state.screen_dpi : 300;
	info->has_stylus = true;
	info->name       = g_state.device_name;
	return true;
}

/* Send a rectangle to the panel: gray, or RGB when it holds coloured ink
 * (tint != NULL). stride = pixels per row of src/tint. */
static void blit(const uint8_t *src, const uint8_t *tint, int stride, Rect r, RefreshMode mode)
{
	bool   color = false;
	if (tint)
		for (int y = 0; y < r.h && !color; y++) {
			const uint8_t *t = tint + (size_t) (r.y + y) * stride + r.x;
			for (int x = 0; x < r.w; x++)
				if (t[x]) {
					color = true;
					break;
				}
		}
	size_t bpp  = color ? 3 : 1;
	size_t need = (size_t) r.w * (size_t) r.h * bpp;
	if (need > g_tmp_cap) {
		g_tmp     = xrealloc(g_tmp, need);
		g_tmp_cap = need;
	}
	for (int y = 0; y < r.h; y++) {
		const uint8_t *s = src + (size_t) (r.y + y) * stride + r.x;
		uint8_t       *d = g_tmp + (size_t) y * r.w * bpp;
		if (!color) {
			memcpy(d, s, (size_t) r.w);
			continue;
		}
		const uint8_t *t = tint + (size_t) (r.y + y) * stride + r.x;
		for (int x = 0; x < r.w; x++) {
			RGB c = tint_rgb(t[x], s[x]);
			d[3 * x] = c.r, d[3 * x + 1] = c.g, d[3 * x + 2] = c.b;
		}
	}

	FBInkConfig cfg  = g_cfg;
	cfg.no_refresh   = true;
	cfg.ignore_alpha = true;
	if (fbink_print_raw_data(g_fbfd, g_tmp, r.w, r.h, need, (short) r.x, (short) r.y, &cfg) < 0) {
		LOG_WARN("fbink_print_raw_data failed");
		return;
	}
	cfg.no_refresh  = false;
	/* The Kaleido colour waveforms (GCC16, GLRC16) must be sent as FULL
	 * updates on MediaTek Kobos (FBInk's note in fbink.c; KOReader does the
	 * same in framebuffer_mxcfb.lua). GLRC16 itself does not flash. */
	cfg.is_flashing = mode == REFRESH_FULL || (color && mode != REFRESH_FAST);
	if (mode == REFRESH_FAST) cfg.wfm_mode = WFM_DU;
	else if (color) cfg.wfm_mode = mode == REFRESH_FULL ? WFM_GCC16 : WFM_GLRC16; /* Kaleido colour waveforms */
	else cfg.wfm_mode = mode == REFRESH_FULL ? WFM_GC16 : WFM_GL16;
	fbink_refresh(g_fbfd, (uint32_t) r.y, (uint32_t) r.x, (uint32_t) r.w, (uint32_t) r.h, &cfg);
}

void platform_present(const Canvas *c, Rect r, RefreshMode mode)
{
	r = rect_intersect(r, rect_make(0, 0, c->w, c->h));
	if (rect_empty(r)) return;
	if (g_shadow && c->w == g_w && c->h == g_h)
		for (int y = r.y; y < r.y + r.h; y++) {
			memcpy(g_shadow + (size_t) y * g_w + r.x, c->px + (size_t) y * c->w + r.x, (size_t) r.w);
			memcpy(g_shadow_tint + (size_t) y * g_w + r.x, c->tint + (size_t) y * c->w + r.x, (size_t) r.w);
		}
	blit(c->px, c->tint, c->w, r, mode);
}

/* Green channel of the framebuffer on the guard's sample grid. */
enum { SAMPLE_SY = 4, SAMPLE_SX = 8 };
static int fb_samples(void) { return ((g_h + SAMPLE_SY - 1) / SAMPLE_SY) * ((g_w + SAMPLE_SX - 1) / SAMPLE_SX); }
static void fb_sample(uint8_t *dst)
{
	int k = 0;
	for (int y = 0; y < g_h; y += SAMPLE_SY) {
		const uint8_t *row = g_fbmem + (size_t) y * g_state.scanline_stride;
		for (int x = 0; x < g_w; x += SAMPLE_SX) dst[k++] = row[(size_t) x * 4 + 1];
	}
}
/* Share of samples (in %) that differ from ref (ref NULL: from what we showed). */
static int fb_changed_pct(const uint8_t *ref)
{
	int bad = 0, total = 0, k = 0;
	for (int y = 0; y < g_h; y += SAMPLE_SY) {
		const uint8_t *row = g_fbmem + (size_t) y * g_state.scanline_stride;
		const uint8_t *exp = g_shadow + (size_t) y * g_w;
		const uint8_t *et  = g_shadow_tint + (size_t) y * g_w;
		for (int x = 0; x < g_w; x += SAMPLE_SX, k++) {
			int v    = row[(size_t) x * 4 + 1];
			int want = ref ? ref[k] : et[x] ? tint_rgb(et[x], exp[x]).g : exp[x];
			total++;
			bad += abs(v - want) > 40;
		}
	}
	return total ? bad * 100 / total : 0;
}

/* Nickel takes the screen for its sleep screen: stop guarding and save. */
static void step_aside(int state)
{
	g_away          = true;
	g_away_state    = state;
	g_away_check_ms = time_ms() + (state == 2 ? 2000 : 0); /* let the sleep screen finish drawing */
	push((Event) { .type = EV_SUSPEND });
}

/* Come back: the app redraws everything (EV_RESUME). */
static void take_back(Event *ev, uint32_t grace_ms)
{
	g_away              = false;
	g_away_state        = 0;
	g_guard_streak      = 0;
	g_guard_pause_until = 0;
	g_wake_grace_until  = time_ms() + grace_ms;
	*ev                 = (Event) { .type = EV_RESUME };
}

/* While away, once a second: has Nickel shown its sleep screen, and has it
 * left it again (a real wake)? */
static bool watch_away(Event *ev)
{
	if (!g_away || !g_shadow || (int32_t) (time_ms() - g_away_check_ms) < 0) return false;
	g_away_check_ms = time_ms() + 1000;
	if (g_away_state == 1) {
		int pct = fb_changed_pct(NULL);
		if (pct >= 20) {
			LOG_INFO("Nickel's sleep screen is up (%d%% of the screen changed)", pct);
			g_away_state    = 2;
			g_away_check_ms = time_ms() + 2000;
		}
	} else if (g_away_state == 2) {
		if (!g_away_snap) g_away_snap = malloc((size_t) fb_samples());
		if (g_away_snap) {
			fb_sample(g_away_snap);
			g_away_state = 3;
		}
	} else if (g_away_state == 3) {
		int pct = fb_changed_pct(g_away_snap);
		if (pct >= 20) {
			LOG_INFO("Nickel left its sleep screen (%d%% changed): awake, taking the screen back", pct);
			take_back(ev, 6000); /* Nickel redraws after waking: keep repairing */
			return true;
		}
	}
	return false;
}

/* Compare a sample of the framebuffer with what we showed, and put back
 * whatever someone else (Nickel) painted over. */
static void guard_screen(void)
{
	enum { SY = 4, SX = 8, TOL = 40 };
	const FBInkState *st = &g_state;
	int  minx = g_w, miny = g_h, maxx = -1, maxy = -1, bad = 0, total = 0;
	for (int y = 0; y < g_h; y += SY) {
		const uint8_t *row = g_fbmem + (size_t) y * st->scanline_stride;
		const uint8_t *exp = g_shadow + (size_t) y * g_w;
		const uint8_t *et  = g_shadow_tint + (size_t) y * g_w;
		for (int x = 0; x < g_w; x += SX) {
			total++;
			int v    = row[(size_t) x * 4 + 1]; /* BGRA: green channel */
			int want = et[x] ? tint_rgb(et[x], exp[x]).g : exp[x];
			if (abs(v - want) > TOL) {
				bad++;
				minx = MB_MIN(minx, x);
				maxx = MB_MAX(maxx, x);
				miny = MB_MIN(miny, y);
				maxy = MB_MAX(maxy, y);
			}
		}
	}
	static bool first = true;
	if (first) {
		first = false;
		/* Right after our own first full refresh the framebuffer must match. If
		 * not, the memory layout is not what we think: switch the guard off. */
		if (bad > total / 50) {
			LOG_WARN("screen guard: framebuffer layout not understood (%d/%d differ), guard off", bad, total);
			g_guard = false;
			return;
		}
	}
	if (!bad) {
		g_guard_streak = 0;
		return;
	}
	/* Most of the screen changed at once: Nickel's sleep screen (power
	 * button, sleep cover or auto-sleep). Leave it, save, and wait. */
	/* (Sleep screens seen on the Libra Colour changed 37-41% of the samples:
	 * white areas match our paper. Pop-ups and the status bar stay far below
	 * 15% and never span the whole screen.) */
	bool whole = maxx - minx > g_w * 8 / 10 && maxy - miny > g_h * 8 / 10;
	if ((bad * 5 > total || (whole && bad * 8 > total)) && (int32_t) (time_ms() - g_wake_grace_until) >= 0) {
		LOG_INFO("screen guard: Nickel drew over %d%% of the screen (sleep screen): stepping aside", bad * 100 / total);
		step_aside(2);
		return;
	}
	Rect r = rect_intersect(rect_make(minx - SX, miny - SY, maxx - minx + 2 * SX + 1, maxy - miny + 2 * SY + 1),
	                        rect_make(0, 0, g_w, g_h));
	LOG_INFO("screen guard: restoring %dx%d at %d,%d (%d samples changed)", r.w, r.h, r.x, r.y, bad);
	blit(g_shadow, g_shadow_tint, g_w, r, REFRESH_UI);
	if (++g_guard_streak >= 5) {
		/* something keeps drawing: do not fight it, look again in a while */
		g_guard_pause_until = time_ms() + 10000;
		g_guard_streak      = 0;
	}
}

bool platform_wait_event(Event *ev, int timeout_ms)
{
	uint32_t start = time_ms();
	for (;;) {
		if (g_quit) {
			static bool told;
			if (!told) LOG_INFO("signal %d: quitting", (int) g_quit);
			told = true;
			*ev = (Event) { .type = EV_QUIT };
			return true;
		}
		if (usb_plugged()) {
			*ev = (Event) { .type = EV_QUIT };
			return true;
		}
		if (g_qh != g_qt) {
			*ev = g_q[g_qh++ % 256];
			bool down = ev->type == EV_TOUCH_DOWN || ev->type == EV_PEN_DOWN;
			bool up   = ev->type == EV_TOUCH_UP || ev->type == EV_PEN_UP;
			if (g_away && down) { /* a touch while Nickel's screen is up: come back */
				LOG_INFO("touched while away: taking the screen back");
				take_back(ev, 3000);
				g_swallow           = true;
				g_last_poke_ms      = 0;
				keep_nickel_awake(); /* this touch is activity too */
				*ev                 = (Event) { .type = EV_RESUME };
				return true;
			}
			if (g_swallow) {
				if (up) g_swallow = false;
				continue;
			}
			return true;
		}
		/* The device was suspended. Nickel suspends the CPU for a few seconds
		 * at a time while nothing happens ("light suspend"), and while asleep
		 * it wakes up now and then without turning the screen on ("dark"
		 * wake-ups, about every 80 s). Neither is a reason to take the screen:
		 * a real wake is seen on the screen (watch_away) or by a touch. */
		long long off = clock_ms(CLOCK_BOOTTIME) - clock_ms(CLOCK_MONOTONIC);
		if (off - g_sleep_offset_ms > 3000) {
			LOG_INFO("%s of %lld s", g_away ? "suspended" : "light suspend", (off - g_sleep_offset_ms) / 1000);
			g_sleep_offset_ms = off;
		}
		if (watch_away(ev)) return true;
		alarm(30); /* we are alive */

		if (auto_sleep_due()) {
			LOG_INFO("no input for %lld s: Nickel is about to auto-sleep, stepping aside",
			         (clock_ms(CLOCK_BOOTTIME) - g_nickel_used_ms) / 1000);
			step_aside(1);
			continue;
		}

		uint32_t now = time_ms();
		if (g_guard && !g_away && now - g_last_input_ms > 400 && now - g_last_guard_ms > 700 && (int32_t) (now - g_guard_pause_until) >= 0) {
			g_last_guard_ms = now;
			guard_screen();
		}

		int wait = g_guard ? 350 : 1000;
		if (timeout_ms >= 0) {
			int left = timeout_ms - (int) (time_ms() - start);
			if (left <= 0) return false;
			wait = MB_MIN(wait, left);
		}
		struct pollfd pfd[MAX_DEVS + 1];
		for (int i = 0; i < g_ndevs; i++) {
			pfd[i].fd     = g_devs[i].fd;
			pfd[i].events = POLLIN;
		}
		pfd[g_ndevs] = (struct pollfd) { .fd = job_fd(), .events = POLLIN }; /* ignored when -1 */
		int n = poll(pfd, (nfds_t) g_ndevs + 1, wait);
		if (n < 0 && errno != EINTR) return false;
		if (n > 0 && (pfd[g_ndevs].revents & (POLLIN | POLLHUP)) && job_collect(ev)) return true;
		for (int i = 0; i < g_ndevs && n > 0; i++) {
			if (!(pfd[i].revents & POLLIN)) continue;
			RawEvent buf[64];
			ssize_t  got;
			while ((got = read(g_devs[i].fd, buf, sizeof buf)) > 0) {
				for (size_t k = 0; k < (size_t) got / sizeof(RawEvent); k++) handle_raw(&g_devs[i], i, &buf[k]);
			}
		}
	}
}

void platform_shutdown(void)
{
	alarm(0);
	if (g_keep_screen) release_inputs(600); /* the next program grabs the panel at once */
	if (g_fbfd >= 0 && g_keep_screen) {
		/* inside inkapp: the next program draws over our last frame, once the
		 * panel has finished showing it */
		fbink_wait_for_complete(g_fbfd, LAST_MARKER);
		if (g_have_dump) fbink_free_dump_data(&g_dump);
		fbink_close(g_fbfd);
		g_fbfd = -1;
		trace_line("app", "screen left for the next inkapp program");
	}
	if (g_fbfd >= 0) {
		if (g_have_dump) {
			FBInkConfig cfg = g_cfg;
			cfg.no_refresh  = true;
			fbink_restore(g_fbfd, &cfg, &g_dump);
			fbink_free_dump_data(&g_dump);
		}
		/* one clean flashing refresh so that nothing of the app stays on screen */
		FBInkConfig cfg = g_cfg;
		cfg.is_flashing = true;
		cfg.wfm_mode    = WFM_GC16;
		fbink_refresh(g_fbfd, 0, 0, 0, 0, &cfg); /* 0x0 = full screen */
		fbink_close(g_fbfd);
		g_fbfd = -1;
	}
	/* Nickel's screen first, the panel after: the closing tap shows at once,
	 * and a second tap made meanwhile (seen in the fifth test: the stylus
	 * touched again 350 ms after the release, on Nickel's top bar) is ours
	 * to swallow, as long as the stylus stays near the glass (2 s at most). */
	if (!g_keep_screen) release_inputs(2000);
	free(g_tmp);
	g_tmp = NULL;
	free(g_shadow);
	free(g_shadow_tint);
	free(g_away_snap);
	g_away_snap = NULL;
	g_shadow = g_shadow_tint = NULL;
	g_guard  = false;
	if (!g_keep_screen) {
		trace_line("app", "screen given back to Nickel");
		if (!disk_forget_cache()) LOG_WARN("the kernel's disk cache could not be dropped: %s", strerror(errno));
	}
}
