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
 * Sync (apps/sync) is part of inkapp: when ROOT/sync/sync.sh is there, it has
 * its own place at the bottom, with the version in use and the newer one that
 * Sync has seen, and a line of FILE that starts it is left out.
 *
 * The switch at the bottom turns the debug version (docs/debug.md) on and off:
 * it is on while DATA/debug exists. The launcher then prints "restart", and
 * inkapp.sh starts it again that way. On, the apps of ROOT/debug-apps.txt are
 * in the list too.
 *
 * English or French: the language chosen in Math Lab, which the button at the
 * top changes for both (.adds/mathlab/data/settings.txt).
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

#define SYNC_CMD "sync/sync.sh"
#define RESTART_CMD "restart" /* for inkapp.sh */

enum { ID_CLOSE = 1, ID_LANG, ID_SYNC, ID_DEBUG, ID_APP = 100 };

static AppEntry g_apps[MAX_APPS];
static int      g_napps;
static bool     g_fr, g_sync;
static char     g_version[64], g_newest[64]; /* installed; published, as far as Sync knows */
static char    *g_settings;

/* The apps that come with inkapp, in French (their names stay). */
static const struct {
	const char *en, *fr;
} FRENCH[] = {
	{ "Ideas to play with, and full courses", "Des idées à manipuler et des cours complets" },
	{ "Two players, or against a bot with six levels", "À deux, ou contre un robot à six niveaux" },
	{ "The old maths app, as it was", "L'ancienne app de maths, telle quelle" },
	{ "Records the session, to replay it on a computer", "Enregistre la séance, à rejouer sur un ordinateur" },
	{ "Both handwriting engines; runs in the background", "Les deux moteurs d'écriture ; tourne en arrière-plan" },
	{ "Debug mode", "Mode debug" },
	{ "Test tools and a technical log", "Outils de test et journal technique" },
	{ "Not installed", "Pas installée" },
	{ "No apps in apps.txt", "Aucune app dans apps.txt" },
};

static const char *tr(const char *en)
{
	for (size_t i = 0; g_fr && i < MB_ARRAY_LEN(FRENCH); i++)
		if (!strcmp(FRENCH[i].en, en)) return FRENCH[i].fr;
	return en;
}

static void read_language(void)
{
	char *txt = file_read_all(g_settings, NULL), *save = NULL;
	for (char *l = txt ? strtok_r(txt, "\n", &save) : NULL; l; l = strtok_r(NULL, "\n", &save))
		if (str_starts_with(l, "lang ")) g_fr = str_starts_with(l, "lang fr");
	free(txt);
}

/* Changes the "lang" line; the others are Math Lab's own. */
static void change_language(void)
{
	g_fr          = !g_fr;
	StrBuf out    = { 0 };
	char  *txt    = file_read_all(g_settings, NULL), *save = NULL;
	sb_appendf(&out, "lang %s\n", g_fr ? "fr" : "en");
	for (char *l = txt ? strtok_r(txt, "\n", &save) : NULL; l; l = strtok_r(NULL, "\n", &save))
		if (!str_starts_with(l, "lang ")) sb_appendf(&out, "%s\n", l);
	char *dir = xstrdup(g_settings);
	dir_ensure(dirname(dir));
	if (!file_write_atomic(g_settings, out.data, out.len)) LOG_WARN("cannot write %s", g_settings);
	free(dir);
	free(txt);
	sb_free(&out);
}

static void read_first(const char *root, const char *name, const char *format, char out[64])
{
	char *p = path_join(root, name), *txt = file_read_all(p, NULL);
	if (txt) sscanf(txt, format, out);
	free(p);
	free(txt);
}

static bool newer(const char *a, const char *b)
{
	int x[3], y[3];
	if (sscanf(a, "v%d.%d.%d", &x[0], &x[1], &x[2]) != 3 || sscanf(b, "v%d.%d.%d", &y[0], &y[1], &y[2]) != 3) return false;
	for (int i = 0; i < 3; i++)
		if (x[i] != y[i]) return x[i] > y[i];
	return false;
}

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
		if (g_sync && str_starts_with(str_trim(f[3]), SYNC_CMD)) continue; /* it has its own place */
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

static Rect sync_rect(const Canvas *c, const UI *ui)
{
	int m = dp(ui, 40), h = dp(ui, 150);
	return rect_make(m, c->h - h - m, c->w - 2 * m, h);
}

static void render_sync(Canvas *c, UI *ui)
{
	Rect    r    = sync_rect(c, ui);
	bool    pr   = ui->pressed == ID_SYNC, news = newer(g_newest, g_version);
	uint8_t fg   = pr ? GRAY_WHITE : GRAY_BLACK;
	char   *line = news ? xasprintf(g_fr ? "%s est disponible" : "%s is available", g_newest) : xasprintf("Version %s", g_version);
	int     px   = dp(ui, FS_LABEL);
	canvas_round_rect(c, r, dp(ui, 24), pr ? GRAY_BLACK : GRAY_WHITE, dp(ui, news ? 4 : 3), news ? GRAY_BLACK : GRAY_LIGHT);
	draw_text(c, FONT_SANS_BOLD, dp(ui, FS_BODY), r.x + dp(ui, 45), r.y + dp(ui, 90), g_fr ? "Synchroniser" : "Sync", fg);
	draw_text(c, news ? FONT_SANS_BOLD : FONT_SANS, px, r.x + r.w - dp(ui, 45) - text_width(news ? FONT_SANS_BOLD : FONT_SANS, px, line),
	          r.y + dp(ui, 88), line, pr ? GRAY_WHITE : news ? GRAY_BLACK : GRAY_DARK);
	ui_hit(ui, ID_SYNC, r);
	free(line);
}

static Rect debug_rect(const Canvas *c, const UI *ui)
{
	int m = dp(ui, 40), h = dp(ui, 104);
	return rect_make(m, (g_sync ? sync_rect(c, ui).y : c->h) - h - dp(ui, 10), c->w - 2 * m, h);
}

/* A quiet line with a switch: black, knob on the right when on. */
static void render_debug(Canvas *c, UI *ui)
{
	Rect r  = debug_rect(c, ui);
	bool on = debug_on() != (ui->pressed == ID_DEBUG); /* the tap shows at once */
	int  px = dp(ui, FS_LABEL), base = r.y + dp(ui, 64), x = r.x + dp(ui, 45);
	draw_text(c, FONT_SANS_BOLD, px, x, base, tr("Debug mode"), GRAY_DARK);
	x += (int) text_width(FONT_SANS_BOLD, px, tr("Debug mode")) + dp(ui, 30);
	draw_text(c, FONT_SANS, dp(ui, FS_SMALL), x, base, tr("Test tools and a technical log"), GRAY_DARK);
	Rect sw   = rect_make(r.x + r.w - dp(ui, 45 + 104), r.y + dp(ui, 24), dp(ui, 104), dp(ui, 56));
	int  k    = sw.h - dp(ui, 20);
	Rect knob = rect_make(on ? sw.x + sw.w - k - dp(ui, 10) : sw.x + dp(ui, 10), sw.y + dp(ui, 10), k, k);
	canvas_round_rect(c, sw, sw.h / 2, on ? GRAY_BLACK : GRAY_WHITE, dp(ui, 3), on ? GRAY_BLACK : GRAY_DARK);
	canvas_round_rect(c, knob, k / 2, on ? GRAY_WHITE : GRAY_DARK, 0, 0);
	ui_hit(ui, ID_DEBUG, r);
}

/* Written for debug.sh, which every start script reads. */
static void switch_debug(const char *datadir)
{
	char *p  = path_join(datadir, "debug");
	bool  ok = debug_on() ? unlink(p) == 0 || !file_exists(p) : file_write_atomic(p, "", 0);
	if (!ok) LOG_WARN("cannot change %s", p);
	free(p);
}

static void render(Screen *s, UI *ui)
{
	Canvas *c = s->canvas;
	ui_begin(ui);
	canvas_reset_clip(c);
	canvas_clear(c, GRAY_WHITE);
	ui_icon_button(ui, ID_CLOSE, rect_make(c->w - dp(ui, 130), dp(ui, 20), dp(ui, 110), dp(ui, 110)), ICON_CLOSE, false, true);
	draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_TITLE), dp(ui, 60), dp(ui, 105), debug_on() ? "inkapp debug" : "inkapp", GRAY_BLACK);
	ui_button(ui, ID_LANG, rect_make(c->w - dp(ui, 400), dp(ui, 30), dp(ui, 240), dp(ui, 90)), g_fr ? "English" : "Français", BTN_QUIET);
	if (g_sync) render_sync(c, ui);
	render_debug(c, ui);
	canvas_hline(c, 0, c->w - 1, dp(ui, 150), dp(ui, 2), GRAY_LIGHT);
	if (!g_napps) {
		draw_text_centered(c, FONT_SANS, dp(ui, FS_BODY), rect_make(0, dp(ui, 400), c->w, dp(ui, 60)), tr("No apps in apps.txt"), GRAY_DARK);
		return;
	}
	int m = dp(ui, 40), h = dp(ui, 210), gap = dp(ui, 30), y = dp(ui, 190);
	int bottom = debug_rect(c, ui).y;
	for (int i = 0; i < g_napps && y + h < bottom; i++, y += h + gap) {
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
		char *desc = text_ellipsize(FONT_SANS, dp(ui, FS_LABEL), tr(a->installed ? a->desc : "Not installed"), tw);
		draw_text(c, FONT_SANS, dp(ui, FS_LABEL), tx, r.y + dp(ui, 160), desc, pr ? GRAY_WHITE : a->installed ? GRAY_DARK : GRAY_MID);
		free(desc);
		if (a->installed) ui_hit(ui, ID_APP + i, r);
	}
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
	g_settings = path_join(rootdir, "../mathlab/data/settings.txt");
	read_language();
	g_sync = command_present(rootdir, SYNC_CMD);
	read_first(rootdir, "version.txt", "%63s", g_version);
	read_first(rootdir, "sync/data/releases.txt", "= %63s", g_newest);
	char *list = apps ? xstrdup(apps) : path_join(rootdir, "apps.txt");
	load_apps(list, rootdir);
	free(list);
	if (debug_on()) {
		char *more = path_join(rootdir, "debug-apps.txt");
		load_apps(more, rootdir);
		free(more);
	}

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

	int         chosen = -1;
	const char *cmd    = NULL;
	for (bool quit = false; !quit;) {
		Event ev;
		if (!session_wait_event(&ev, -1)) continue;
		switch (ev.type) {
		case EV_TOUCH_DOWN:
		case EV_PEN_DOWN: {
			int id = ui_hit_test(&ui, ev.x, ev.y);
			if (id == ID_LANG) {
				change_language();
				render(&s, &ui);
				screen_update(&s, REFRESH_UI);
				break;
			}
			if (id == ID_CLOSE || id == ID_SYNC || id == ID_DEBUG || (id >= ID_APP && id < ID_APP + g_napps)) {
				/* show the tap at once: the next screen takes a moment */
				ui.pressed = id;
				render(&s, &ui);
				screen_update(&s, REFRESH_FAST);
				quit = true;
				if (id >= ID_APP) chosen = id - ID_APP;
				cmd = id == ID_SYNC ? SYNC_CMD : id == ID_DEBUG ? RESTART_CMD : chosen >= 0 ? g_apps[chosen].cmd : NULL;
				if (id == ID_DEBUG) switch_debug(datadir);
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
	platform_keep_screen(cmd != NULL);
	platform_shutdown();
	screen_free(&s);
	fonts_shutdown();
	if (cmd) {
		LOG_INFO("starting %s", cmd);
		printf("%s\n", cmd);
		fflush(stdout);
	}
	free(datadir);
	free(rootdir);
	free(g_settings);
	return cmd ? 0 : 1;
}
