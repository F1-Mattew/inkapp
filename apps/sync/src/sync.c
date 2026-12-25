/*
 * sync.c - the Sync screen: starts the network helper and shows what it does.
 *
 *   sync --root DIR --run DIR --adds DIR [--lang fr]   (simulator: --sim SCRIPT ...)
 *
 * ROOT holds fonts/ and sync/data/ (configuration and log); RUN holds the
 * helper (inkapp-sync) and the status file it writes, both in /tmp on the
 * Kobo. The sync starts by itself. The helper runs as the background job, so
 * closing the screen, a USB cable or a crash also stops it; a file is only
 * ever replaced whole, and the next sync finishes what was left.
 */
#include "gfx/font.h"
#include "platform/screen.h"
#include "platform/session.h"
#include "ui/ui.h"
#include "util/util.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { ID_CLOSE = 1, ID_AGAIN, ID_UNDO };

typedef struct {
	char *root, *adds, *helper, *status, *config, *log;
	bool  fr;
} Sync;

/* What the helper says: a code and an argument (apps/sync/helper/main.go). */
static const struct {
	const char *code, *en, *fr;
} TEXT[] = {
	{ "up wait", "Waiting for Wi-Fi…", "En attente du Wi-Fi…" },
	{ "up run", "Sending %s", "Envoi %s" },
	{ "up ok", "Sent: %s file(s)", "Envoyé : %s fichier(s)" },
	{ "up ok 0", "Everything was already sent", "Tout était déjà envoyé" },
	{ "up idle", "Nothing to send", "Rien à envoyer" },
	{ "down wait", "Waiting", "En attente" },
	{ "down check", "Looking for a new version…", "Recherche d'une nouvelle version…" },
	{ "down get", "Downloading: %s %%", "Téléchargement : %s %%" },
	{ "down install", "Installing…", "Installation…" },
	{ "down ok", "Version %s installed", "Version %s installée" },
	{ "down same", "Up to date (%s)", "À jour (%s)" },
	{ "down none", "No version published yet", "Aucune version publiée" },
	{ "down dev", "Hand-installed version: not updated", "Version installée à la main : pas de mise à jour" },
	{ "down skipped", "%s was set aside", "%s a été mise de côté" },
	{ "down undone", "Back to version %s", "Retour à la version %s" },
	{ "fail setup", "Not set up yet (see docs/sync.md)", "Pas encore configuré (docs/sync.md)" },
	{ "fail wifi", "No Wi-Fi: open Sync from the Kobo menu", "Pas de Wi-Fi : ouvre Sync depuis le menu Kobo" },
	{ "fail token", "GitHub refused the key", "GitHub a refusé la clé" },
	{ "fail public", "That repository is public: nothing sent", "Ce dépôt est public : rien n'a été envoyé" },
	{ "fail clock", "The date of the Kobo is wrong", "La date de la Kobo est fausse" },
	{ "fail disk", "Storage error", "Erreur de stockage" },
	{ "fail release", "This version cannot be installed", "Cette version ne peut pas être installée" },
	{ "fail net", "The connection was lost: try again", "Connexion perdue : réessaie" },
	{ "fail stopped", "Stopped before the end: try again", "Arrêté avant la fin : réessaie" },
};

static const char *text_of(const Sync *y, const char *code)
{
	for (size_t i = 0; i < MB_ARRAY_LEN(TEXT); i++)
		if (!strcmp(TEXT[i].code, code)) return y->fr ? TEXT[i].fr : TEXT[i].en;
	return NULL;
}

/* "ok 12" for direction "up" -> "Sent: 12 file(s)" */
static char *describe(const Sync *y, const char *dir, const char *state)
{
	char code[64], arg[64] = "", key[160];
	if (sscanf(state, "%63s %63[^\n]", code, arg) < 1) return xstrdup("");
	bool failed = !strcmp(code, "fail");
	snprintf(key, sizeof key, failed ? "%s %s" : "%s %s %s", failed ? "fail" : dir, failed ? arg : code, arg);
	const char *t = text_of(y, key);
	if (!t && !failed) {
		snprintf(key, sizeof key, "%s %s", dir, code);
		t = text_of(y, key);
	}
	if (!t) return xstrdup(state);
	/* the table's only conversions are one %s and %% */
	StrBuf b = { 0 };
	for (; *t; t++) {
		if (t[0] == '%' && t[1] == 's') sb_append(&b, arg), t++;
		else if (t[0] == '%' && t[1] == '%') sb_append(&b, "%"), t++;
		else sb_appendn(&b, t, 1);
	}
	return b.data ? b.data : xstrdup("");
}

/* The helper's two lines, "up STATE" and "down STATE". */
static void read_status(const Sync *y, char up[128], char down[128])
{
	char *txt = file_read_all(y->status, NULL), *save = NULL;
	for (char *l = txt ? strtok_r(txt, "\n", &save) : NULL; l; l = strtok_r(NULL, "\n", &save)) {
		if (str_starts_with(l, "up ")) snprintf(up, 128, "%s", l + 3);
		if (str_starts_with(l, "down ")) snprintf(down, 128, "%s", l + 5);
	}
	free(txt);
}

static bool finished(const char *state)
{
	static const char *const BUSY[] = { "wait", "run", "check", "get", "install" };
	for (size_t i = 0; i < MB_ARRAY_LEN(BUSY); i++)
		if (str_starts_with(state, BUSY[i])) return false;
	return true;
}

typedef struct {
	const Sync *y;
	const char *verb;
} Job;

/* In the child process: becomes the helper. Its exit ends the job. */
static int run_helper(void *arg)
{
	const Job *j  = arg;
	int        fd = open(j->y->log, O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (fd >= 0) dup2(fd, STDERR_FILENO);
	execl(j->y->helper, "inkapp-sync", j->verb, "--adds", j->y->adds, "--config", j->y->config, "--status", j->y->status, (char *) NULL);
	return 1;
}

static void start(const Sync *y, const char *verb)
{
	unlink(y->status);
	Job j = { y, verb };
	LOG_INFO("%s", verb);
	platform_job_start(run_helper, &j);
}

static bool can_undo(const Sync *y)
{
	char *p  = path_join(y->adds, ".inkapp-update/old/inkapp/version.txt");
	bool  ok = file_exists(p);
	free(p);
	return ok;
}

static void row(UI *ui, int y, const char *title, const char *state)
{
	Canvas *c = ui->c;
	Rect    r = rect_make(dp(ui, 40), y, c->w - dp(ui, 80), dp(ui, 250));
	canvas_round_rect(c, r, dp(ui, 24), GRAY_WHITE, dp(ui, 3), GRAY_LIGHT);
	draw_text(c, FONT_SANS_BOLD, dp(ui, FS_HEADING), r.x + dp(ui, 45), r.y + dp(ui, 100), title, GRAY_BLACK);
	char *t = text_ellipsize(FONT_SANS, dp(ui, FS_BODY), state, r.w - dp(ui, 90));
	draw_text(c, FONT_SANS, dp(ui, FS_BODY), r.x + dp(ui, 45), r.y + dp(ui, 180), t, GRAY_DARK);
	free(t);
}

static void render(Screen *s, UI *ui, const Sync *y, const char *up, const char *down)
{
	Canvas *c    = s->canvas;
	bool    busy = platform_job_running();
	ui_begin(ui);
	canvas_reset_clip(c);
	canvas_clear(c, GRAY_WHITE);
	ui_icon_button(ui, ID_CLOSE, rect_make(c->w - dp(ui, 130), dp(ui, 20), dp(ui, 110), dp(ui, 110)), ICON_CLOSE, false, true);
	draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_TITLE), dp(ui, 60), dp(ui, 105), y->fr ? "Synchroniser" : "Sync", GRAY_BLACK);
	canvas_hline(c, 0, c->w - 1, dp(ui, 150), dp(ui, 2), GRAY_LIGHT);
	char *u = describe(y, "up", up), *d = describe(y, "down", down);
	row(ui, dp(ui, 210), y->fr ? "Kobo → GitHub : notes, réponses, journaux" : "Kobo → GitHub: notes, answers, logs", u);
	row(ui, dp(ui, 500), y->fr ? "GitHub → Kobo : mise à jour des apps" : "GitHub → Kobo: app updates", d);
	free(u);
	free(d);
	Rect b = rect_make(dp(ui, 40), dp(ui, 830), c->w - dp(ui, 80), dp(ui, 140));
	const char *label = busy ? (y->fr ? "Synchronisation…" : "Syncing…") : (y->fr ? "Synchroniser" : "Sync now");
	ui_button(ui, ID_AGAIN, b, label, busy ? BTN_DISABLED : BTN_PRIMARY);
	if (!busy && can_undo(y)) {
		b.y += dp(ui, 180);
		ui_button(ui, ID_UNDO, b, y->fr ? "Revenir à la version précédente" : "Go back to the previous version", BTN_SECONDARY);
	}
}

int main(int argc, char **argv)
{
	const char *root = NULL, *run = NULL, *adds = NULL, *record = NULL;
	Sync        y = { 0 };
	for (int i = 1; i + 1 < argc; i++) {
		if (!strcmp(argv[i], "--root")) root = argv[++i];
		else if (!strcmp(argv[i], "--run")) run = argv[++i];
		else if (!strcmp(argv[i], "--adds")) adds = argv[++i];
		else if (!strcmp(argv[i], "--record")) record = argv[++i];
		else if (!strcmp(argv[i], "--lang")) y.fr = !strcmp(argv[++i], "fr");
	}
	if (!root || !run || !adds) {
		fputs("usage: sync --root DIR --run DIR --adds DIR [--lang fr] [--record DIR]\n", stderr);
		return 2;
	}
	log_set_name("sync");
	char *data = path_join(root, "sync/data");
	dir_ensure(data);
	y.root   = xstrdup(root);
	y.adds   = xstrdup(adds);
	y.helper = path_join(run, "inkapp-sync");
	y.status = path_join(run, "status");
	y.config = path_join(data, "config.txt");
	y.log    = path_join(data, "sync.log");
	log_open_file(y.log);
	char *fonts = path_join(root, "fonts");
	if (!fonts_init(fonts)) {
		LOG_ERR("fonts missing in %s", fonts);
		return 2;
	}
	free(fonts);

	PlatformInfo info;
	if (!platform_init(argc, argv, &info)) return 2;
	if (record) session_record_start(record, data, &info, today_days());
	Screen s;
	UI     ui = { 0 };
	screen_init(&s, &info);
	ui.c   = s.canvas;
	ui.dpi = info.dpi;
	char up[128] = "wait", down[128] = "wait";
	start(&y, "sync");
	render(&s, &ui, &y, up, down);
	screen_update(&s, REFRESH_UI);

	for (bool quit = false; !quit;) {
		Event ev;
		/* once a second is plenty for e-ink */
		if (!session_wait_event(&ev, platform_job_running() ? 1000 : -1)) ev.type = EV_NONE;
		const char *verb = NULL;
		switch (ev.type) {
		case EV_TOUCH_DOWN:
		case EV_PEN_DOWN: {
			int id = ui_hit_test(&ui, ev.x, ev.y);
			if (id == ID_CLOSE) quit = true;
			if (id == ID_AGAIN && !platform_job_running()) verb = "sync";
			if (id == ID_UNDO && !platform_job_running()) verb = "undo";
			break;
		}
		case EV_RESUME: screen_invalidate(&s); break;
		case EV_QUIT: quit = true; break;
		default: break;
		}
		if (quit) break;
		if (verb) {
			snprintf(up, sizeof up, "%s", !strcmp(verb, "undo") ? "idle" : "wait");
			snprintf(down, sizeof down, "wait");
			start(&y, verb);
		} else if (ev.type == EV_JOB || platform_job_running()) read_status(&y, up, down);
		if (ev.type == EV_JOB) { /* the helper ended: nothing may still look busy */
			if (!finished(up)) snprintf(up, sizeof up, "fail stopped");
			if (!finished(down)) snprintf(down, sizeof down, "fail stopped");
			LOG_INFO("up: %s, down: %s", up, down);
		}
		render(&s, &ui, &y, up, down);
		screen_update(&s, REFRESH_UI);
	}
	platform_job_cancel();
	session_record_stop();
	platform_shutdown();
	screen_free(&s);
	fonts_shutdown();
	return 0;
}
