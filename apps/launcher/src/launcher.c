/*
 * launcher.c - "inkapp": the list of inkapp apps on the Kobo.
 *
 *   launcher [--root DIR] [--apps FILE] [--data DIR]   (simulator: --sim SCRIPT ...)
 *
 * Shows the apps listed in FILE (default ROOT/apps.txt), one per line:
 *
 *   name|icon|description|command
 *
 * icon is one character drawn large (e.g. ♚ or ∑); command is run by
 * /bin/sh from ROOT. Lines starting with # are ignored. An app whose
 * command starts with a path that does not exist is shown as not installed,
 * or not shown at all if its line starts with '?'.
 *
 * On a tap the launcher prints the command on stdout and exits 0; the close
 * button exits 1. inkapp.sh runs the command and shows the launcher again
 * when the app quits, so each program has the screen and the input devices
 * to itself while it runs (logs go to stderr and ROOT/data/launcher.log).
 */
#include "gfx/font.h"
#include "platform/screen.h"
#include "platform/session.h"
#include "ui/ui.h"
#include "util/utf8.h"
#include "util/util.h"

#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_APPS 24

typedef struct {
	char *name, *icon, *desc, *cmd;
	bool  installed;
} AppEntry;

enum { ID_CLOSE = 1, ID_APP = 100 };

static AppEntry g_apps[MAX_APPS];
static int      g_napps;

/* First word of the command, if it looks like a path: it must exist. */
static bool command_present(const char *root, const char *cmd)
{
	char first[1024];
	if (sscanf(cmd, "%1023s", first) != 1) return false;
	if (!strchr(first, '/')) return true; /* a plain command name: trust it */
	char *p  = first[0] == '/' ? xstrdup(first) : path_join(root, first);
	bool  ok = file_exists(p);
	free(p);
	return ok;
}

static void load_apps(const char *path, const char *root)
{
	char *txt = file_read_all(path, NULL);
	if (!txt) {
		LOG_ERR("cannot read %s", path);
		return;
	}
	char *save = NULL;
	for (char *line = strtok_r(txt, "\n", &save); line && g_napps < MAX_APPS; line = strtok_r(NULL, "\n", &save)) {
		line = str_trim(line);
		if (!*line || *line == '#') continue;
		bool  optional = *line == '?';
		char *f[4]     = { line + optional, NULL, NULL, NULL };
		int   n    = 1;
		for (; n < 4; n++) {
			char *bar = strchr(f[n - 1], '|');
			if (!bar) break;
			*bar = 0;
			f[n] = bar + 1;
		}
		if (n < 4) {
			LOG_WARN("%s: line ignored (expected name|icon|description|command): %s", path, line);
			continue;
		}
		if (optional && !command_present(root, str_trim(f[3]))) continue;
		AppEntry *a  = &g_apps[g_napps++];
		a->name      = xstrdup(str_trim(f[0]));
		a->icon      = xstrdup(str_trim(f[1]));
		a->desc      = xstrdup(str_trim(f[2]));
		a->cmd       = xstrdup(str_trim(f[3]));
		a->installed = command_present(root, a->cmd);
	}
	free(txt);
	LOG_INFO("%d app(s) in %s", g_napps, path);
}

static void render(Screen *s, UI *ui)
{
	Canvas *c = s->canvas;
	ui_begin(ui);
	canvas_reset_clip(c);
	canvas_clear(c, GRAY_WHITE);
	ui_icon_button(ui, ID_CLOSE, rect_make(c->w - dp(ui, 130), dp(ui, 20), dp(ui, 110), dp(ui, 110)), ICON_CLOSE, false, true);
	draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_TITLE), dp(ui, 60), dp(ui, 105), "inkapp", GRAY_BLACK);
	canvas_hline(c, 0, c->w - 1, dp(ui, 150), dp(ui, 2), GRAY_LIGHT);
	if (!g_napps) {
		draw_text_centered(c, FONT_SANS, dp(ui, FS_BODY), rect_make(0, dp(ui, 400), c->w, dp(ui, 60)), "No apps in apps.txt", GRAY_DARK);
		return;
	}
	int m = dp(ui, 40), h = dp(ui, 210), gap = dp(ui, 30), y = dp(ui, 190);
	for (int i = 0; i < g_napps && y + h < c->h; i++, y += h + gap) {
		AppEntry *a  = &g_apps[i];
		Rect      r  = rect_make(m, y, c->w - 2 * m, h);
		/* pressed (the tap that opens it): inverted, the classic e-ink feedback */
		bool      pr = ui->pressed == ID_APP + i;
		uint8_t   bg = pr ? GRAY_BLACK : GRAY_WHITE;
		uint8_t   fg = pr ? GRAY_WHITE : a->installed ? GRAY_BLACK : GRAY_MID;
		canvas_round_rect(c, r, dp(ui, 24), bg, dp(ui, a->installed ? 4 : 2), a->installed ? GRAY_BLACK : GRAY_LIGHT);
		Rect ic = rect_make(r.x + dp(ui, 25), r.y + dp(ui, 25), h - dp(ui, 50), h - dp(ui, 50));
		canvas_round_rect(c, ic, dp(ui, 20), pr ? GRAY_WHITE : a->installed ? GRAY_BLACK : GRAY_LIGHT, 0, 0);
		const char *ip = a->icon;
		uint32_t    cp = utf8_next(&ip);
		char        one[8] = { 0 };
		utf8_encode(cp, one);
		draw_text_centered(c, FONT_SANS_BOLD, ic.h * 6 / 10, ic, one, pr ? GRAY_BLACK : GRAY_WHITE);
		int   tx   = ic.x + ic.w + dp(ui, 35), tw = r.x + r.w - tx - dp(ui, 25);
		char *name = text_ellipsize(FONT_SANS_BOLD, dp(ui, FS_HEADING), a->name, tw);
		draw_text(c, FONT_SANS_BOLD, dp(ui, FS_HEADING), tx, r.y + dp(ui, 90), name, fg);
		free(name);
		char *desc = text_ellipsize(FONT_SANS, dp(ui, FS_LABEL), a->installed ? a->desc : "Not installed", tw);
		draw_text(c, FONT_SANS, dp(ui, FS_LABEL), tx, r.y + dp(ui, 160), desc, pr ? GRAY_WHITE : a->installed ? GRAY_DARK : GRAY_MID);
		free(desc);
		if (a->installed) ui_hit(ui, ID_APP + i, r);
	}
}

static char *exe_dir(const char *argv0)
{
	char    buf[4096];
	ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
	if (n > 0) buf[n] = 0;
	else snprintf(buf, sizeof buf, "%s", argv0);
	return xstrdup(dirname(buf));
}

int main(int argc, char **argv)
{
	const char *root = NULL, *apps = NULL, *data = NULL, *record = NULL;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
		else if (!strcmp(argv[i], "--apps") && i + 1 < argc) apps = argv[++i];
		else if (!strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
		else if (!strcmp(argv[i], "--record") && i + 1 < argc) record = argv[++i];
		else if (!strcmp(argv[i], "--help")) {
			puts("usage: launcher [--root DIR] [--apps FILE] [--data DIR] [--record DIR]");
			return 0;
		}
	}
	log_set_name("launcher");
	char *rootdir = root ? xstrdup(root) : exe_dir(argv[0]);
	char *datadir = data ? xstrdup(data) : path_join(rootdir, "data");
	dir_ensure(datadir);
	char *log = path_join(datadir, "launcher.log");
	log_open_file(log);
	free(log);
	char *fonts = path_join(rootdir, "fonts");
	if (!fonts_init(fonts)) {
		LOG_ERR("fonts missing in %s", fonts);
		return 2;
	}
	free(fonts);
	char *list = apps ? xstrdup(apps) : path_join(rootdir, "apps.txt");
	load_apps(list, rootdir);
	free(list);

	PlatformInfo info;
	if (!platform_init(argc, argv, &info)) return 2;
	if (record) session_record_start(record, datadir, &info, today_days());
	Screen s;
	UI     ui = { 0 };
	screen_init(&s, &info);
	ui.c   = s.canvas;
	ui.dpi = info.dpi;
	render(&s, &ui);
	screen_update(&s, REFRESH_UI);

	int chosen = -1;
	for (bool quit = false; !quit;) {
		Event ev;
		if (!session_wait_event(&ev, -1)) continue;
		switch (ev.type) {
		case EV_TOUCH_DOWN:
		case EV_PEN_DOWN: {
			int id = ui_hit_test(&ui, ev.x, ev.y);
			if (id == ID_CLOSE || (id >= ID_APP && id < ID_APP + g_napps)) {
				/* show the tap at once: the next screen takes a moment */
				ui.pressed = id;
				render(&s, &ui);
				screen_update(&s, REFRESH_FAST);
				quit = true;
				if (id != ID_CLOSE) chosen = id - ID_APP;
			}
			break;
		}
		case EV_RESUME:
			screen_invalidate(&s);
			render(&s, &ui);
			screen_update(&s, REFRESH_UI);
			break;
		case EV_QUIT: quit = true; break;
		default: break;
		}
	}
	session_record_stop();
	/* inside inkapp: starting an app leaves the list on screen for it to draw
	 * over; closing the list puts Nickel's screen back */
	platform_keep_screen(chosen >= 0);
	platform_shutdown();
	screen_free(&s);
	fonts_shutdown();
	if (chosen >= 0) {
		LOG_INFO("starting %s", g_apps[chosen].name);
		printf("%s\n", g_apps[chosen].cmd);
		fflush(stdout);
	}
	free(datadir);
	free(rootdir);
	return chosen >= 0 ? 0 : 1;
}
