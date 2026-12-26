/*
 * sync.c - the Sync screen: send the notes, and choose, download and install
 * a version of the apps. Nothing of this starts by itself; opening the screen
 * only looks up which versions exist.
 *
 *   sync --root DIR --run DIR --adds DIR [--lang fr]   (simulator: --sim SCRIPT ...)
 *
 * ROOT holds fonts/ and sync/data/ (configuration, log, list of versions).
 * RUN, in /tmp on the Kobo, holds the helper (inkapp-sync) and what it says it
 * is doing, one file per verb. The helper is detached: a download goes on when
 * this screen closes. A lock that it inherits tells whether it is still there.
 * Exit code 10: another version is in place, start again (packaging/sync.sh).
 */
#include "gfx/font.h"
#include "platform/screen.h"
#include "platform/session.h"
#include "ui/ui.h"
#include "util/util.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define EXIT_AGAIN 10
#define MAX_VERSIONS 6 /* as many as the helper lists */

typedef enum { V_SEND, V_CHECK, V_GET, V_INSTALL, V_UNDO, V_ERASE, NVERBS } Verb;
static const char *const VERB[NVERBS] = { "send", "check", "get", "install", "undo", "erase" };

enum { ID_CLOSE = 1, ID_BACK, ID_SEND, ID_CHECK, ID_UNDO, ID_GET, ID_STOP, ID_ERASE, ID_INSTALL, ID_VERSION };

typedef struct {
	char *tag, *date, *notes; /* notes: one per line */
	long  size;
} Version;

typedef struct {
	char *root, *adds, *run, *config, *log, *list;
	bool  fr, wait_helper;
	bool  replay;           /* a recorded session: the helper is not run */
	bool  started[NVERBS];  /* since this screen opened */
	bool  running[NVERBS];
	char  state[NVERBS][128]; /* "CODE ARG", see helper/main.go */
	/* on the storage */
	Version v[MAX_VERSIONS];
	int     nv;
	char    installed[64], downloaded[64], previous[64], reverted[64], partial[64];
	int     percent; /* of `partial` */
	char    open[64]; /* the version shown alone, "" = the main page */
} Sync;

static const char *tr(const Sync *y, const char *en, const char *fr) { return y->fr ? fr : en; }

static const struct {
	const char *code, *en, *fr;
} FAILURE[] = {
	{ "setup", "Not set up yet (see docs/sync.md)", "Pas encore configuré (docs/sync.md)" },
	{ "wifi", "No Wi-Fi: open Sync from the Kobo menu", "Pas de Wi-Fi : ouvre Sync depuis le menu Kobo" },
	{ "token", "GitHub refused the key", "GitHub a refusé la clé" },
	{ "public", "That repository is public: nothing sent", "Ce dépôt est public : rien n'a été envoyé" },
	{ "clock", "The date of the Kobo is wrong", "La date de la Kobo est fausse" },
	{ "disk", "Storage error", "Erreur de stockage" },
	{ "space", "Not enough free space", "Pas assez de place libre" },
	{ "release", "This version cannot be installed", "Cette version ne peut pas être installée" },
	{ "damaged", "The download was damaged: download it again", "Téléchargement abîmé : télécharge-le à nouveau" },
	{ "limit", "GitHub is busy: try again in an hour", "GitHub est saturé : réessaie dans une heure" },
	{ "net", "The connection was lost", "Connexion perdue" },
	{ "cable", "Stopped by the USB cable", "Arrêté par le câble USB" },
	{ "stopped", "Stopped", "Arrêté" },
};

static const char *reason(const Sync *y, const char *code)
{
	for (size_t i = 0; i < MB_ARRAY_LEN(FAILURE); i++)
		if (!strcmp(FAILURE[i].code, code)) return tr(y, FAILURE[i].en, FAILURE[i].fr);
	return code;
}

static const char *failure(const Sync *y, const char *state)
{
	return str_starts_with(state, "fail ") ? reason(y, state + 5) : NULL;
}

/* ---- the helper ---- */

static char *run_file(const Sync *y, Verb v, const char *ext)
{
	return xasprintf("%s/%s%s", y->run, VERB[v], ext);
}

/* The lock of a verb, or -1 while its helper runs. */
static int take_lock(const Sync *y, Verb v)
{
	char *p  = run_file(y, v, ".lock");
	int   fd = open(p, O_RDWR | O_CREAT, 0644);
	free(p);
	if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0) {
		close(fd);
		fd = -1;
	}
	return fd;
}

static bool is_running(const Sync *y, Verb v)
{
	int fd = take_lock(y, v);
	if (fd >= 0) close(fd);
	return fd < 0;
}

static void start(Sync *y, Verb v, const char *version)
{
	if (y->replay) return;
	int lock = take_lock(y, v);
	if (lock < 0) return;
	LOG_INFO("%s %s", VERB[v], version ? version : "");
	char *state = run_file(y, v, "");
	unlink(state);
	free(state);
	char *helper = path_join(y->run, "inkapp-sync");
	pid_t pid    = fork();
	if (pid == 0) {
		setsid();
		if (fork() != 0) _exit(0); /* the grandchild belongs to nobody: it stays when we quit */
		int null = open("/dev/null", O_RDWR);
		for (int fd = 0; fd < 3; fd++) dup2(null, fd);
		for (int fd = 3; fd < 256; fd++) /* above all the touchscreen, which we hold for ourselves */
			if (fd != lock) close(fd);
		signal(SIGALRM, SIG_IGN); /* the app's watchdog is not the helper's */
		execl(helper, "inkapp-sync", VERB[v], "--adds", y->adds, "--config", y->config, "--run", y->run, "--log", y->log,
		      version ? "--version" : (char *) NULL, version, (char *) NULL);
		_exit(1);
	}
	if (pid > 0) waitpid(pid, NULL, 0);
	else LOG_ERR("fork failed (%s)", strerror(errno));
	close(lock); /* the helper has it now */
	free(helper);
	y->started[v] = true;
	/* tests: a quick helper is over before the next scripted tap */
	for (int i = 0; y->wait_helper && i < 100 && is_running(y, v); i++) nanosleep(&(struct timespec) { 0, 10 * 1000000 }, NULL);
}

/* Stops a download; what is there stays. */
static void stop(const Sync *y, Verb v)
{
	char *p   = run_file(y, v, ".pid");
	char *txt = file_read_all(p, NULL);
	int   pid = txt ? atoi(txt) : 0;
	free(p);
	free(txt);
	if (pid > 1 && is_running(y, v)) kill(pid, SIGTERM);
	for (int i = 0; i < 100 && is_running(y, v); i++) nanosleep(&(struct timespec) { 0, 10 * 1000000 }, NULL);
}

static bool any_running(const Sync *y)
{
	for (int v = 0; v < NVERBS; v++)
		if (y->running[v]) return true;
	return false;
}

/* ---- what is on the storage ---- */

static void read_word(const Sync *y, const char *name, char out[64])
{
	char *p = path_join(y->adds, name), *txt = file_read_all(p, NULL);
	out[0] = 0;
	if (txt) sscanf(txt, "%63s", out);
	free(p);
	free(txt);
}

static void free_versions(Sync *y)
{
	for (int i = 0; i < y->nv; i++) {
		free(y->v[i].tag);
		free(y->v[i].date);
		free(y->v[i].notes);
	}
	y->nv = 0;
}

/* data/releases.txt: "= TAG DATE SIZE", then its notes, each for one language or both (helper/releases.go) */
static void read_versions(Sync *y)
{
	free_versions(y);
	char  *txt = file_read_all(y->list, NULL), *save = NULL;
	StrBuf notes = { 0 };
	for (char *l = txt ? strtok_r(txt, "\n", &save) : NULL; l; l = strtok_r(NULL, "\n", &save)) {
		char tag[64], date[32];
		long size;
		if (sscanf(l, "= %63s %31s %ld", tag, date, &size) == 3) {
			if (y->nv == MAX_VERSIONS) break;
			y->v[y->nv++] = (Version) { .tag = xstrdup(tag), .date = xstrdup(date), .notes = xstrdup(""), .size = size };
		} else if (y->nv && (str_starts_with(l, "* ") || str_starts_with(l, y->fr ? "fr " : "en "))) {
			Version *v = &y->v[y->nv - 1];
			sb_appendf(&notes, "%s%s\n", v->notes, strchr(l, ' ') + 1);
			free(v->notes);
			v->notes = xstrdup(notes.data);
			sb_free(&notes);
			notes = (StrBuf) { 0 };
		}
	}
	free(txt);
}

static void refresh(Sync *y)
{
	for (int v = 0; v < NVERBS; v++) {
		y->running[v] = !y->replay && is_running(y, (Verb) v);
		char *p = run_file(y, (Verb) v, ""), *txt = file_read_all(p, NULL);
		snprintf(y->state[v], sizeof y->state[v], "%s", txt ? str_trim(txt) : "wait");
		free(p);
		free(txt);
		/* it died without a word */
		if (!y->running[v] && !str_starts_with(y->state[v], "ok") && !str_starts_with(y->state[v], "fail"))
			snprintf(y->state[v], sizeof y->state[v], "fail stopped");
	}
	read_word(y, "inkapp/version.txt", y->installed);
	read_word(y, ".inkapp-update/downloaded", y->downloaded);
	read_word(y, ".inkapp-update/old/inkapp/version.txt", y->previous);
	read_word(y, ".inkapp-update/reverted", y->reverted);
	read_word(y, ".inkapp-update/part/package", y->partial);
	y->percent = 0;
	if (y->partial[0]) {
		char       *p = path_join(y->adds, ".inkapp-update/part/package"), *txt = file_read_all(p, NULL);
		char       *z = path_join(y->adds, ".inkapp-update/part/zip");
		long        size = 0;
		struct stat st;
		if (txt && sscanf(txt, "%*s %ld", &size) == 1 && size > 0 && stat(z, &st) == 0)
			y->percent = (int) ((long long) st.st_size * 100 / size);
		free(p);
		free(txt);
		free(z);
	}
	read_versions(y);
}

static int compare(const char *a, const char *b)
{
	int x[3], z[3];
	if (sscanf(a, "v%d.%d.%d", &x[0], &x[1], &x[2]) != 3 || sscanf(b, "v%d.%d.%d", &z[0], &z[1], &z[2]) != 3) return 0;
	for (int i = 0; i < 3; i++)
		if (x[i] != z[i]) return x[i] > z[i] ? 1 : -1;
	return 0;
}

static bool getting(const Sync *y, const char *tag)
{
	return y->running[V_GET] && strstr(y->state[V_GET], tag) != NULL;
}

/* ---- drawing ---- */

/* Wrapped text from y down to `bottom`; returns the y after it. */
static int paragraph(UI *ui, int x, int y, int w, int bottom, int px, const char *text)
{
	int    step = px * 14 / 10;
	char  *copy = xstrdup(text), *save = NULL;
	StrBuf line = { 0 };
	for (char *word = strtok_r(copy, " ", &save); word || line.len;) {
		char *longer = word ? xasprintf("%s%s%s", line.len ? line.data : "", line.len ? " " : "", word) : NULL;
		if (longer && (!line.len || text_width(FONT_SANS, px, longer) <= (float) w)) {
			sb_free(&line);
			line = (StrBuf) { 0 };
			sb_append(&line, longer);
			word = strtok_r(NULL, " ", &save);
		} else {
			if (y + step > bottom) break;
			y += step;
			char *t = text_ellipsize(FONT_SANS, px, line.data, w);
			draw_text(ui->c, FONT_SANS, px, x, y, t, GRAY_BLACK);
			free(t);
			sb_free(&line);
			line = (StrBuf) { 0 };
		}
		free(longer);
	}
	sb_free(&line);
	free(copy);
	return y;
}

static char *day(const Sync *y, const char *iso)
{
	int Y, M, D;
	if (y->fr && sscanf(iso, "%d-%d-%d", &Y, &M, &D) == 3) return xasprintf("%02d/%02d/%d", D, M, Y);
	return xstrdup(iso);
}

static char *send_state(const Sync *y)
{
	const char *s = y->state[V_SEND], *f = failure(y, s), *arg = strchr(s, ' ');
	arg = arg ? arg + 1 : "";
	if (y->running[V_SEND] && str_starts_with(s, "models"))
		return xasprintf(tr(y, "Sent. Your handwriting models: %d %%", "Envoyé. Tes modèles d'écriture : %d %%"), atoi(arg) / 5 * 5);
	if (y->running[V_SEND])
		return str_starts_with(s, "run") ? xasprintf(tr(y, "Sending %s", "Envoi %s"), arg) : xstrdup(tr(y, "Waiting for Wi-Fi…", "En attente du Wi-Fi…"));
	if (y->started[V_SEND]) {
		if (f) return xstrdup(f);
		/* "ok FILES", then "new" when models came, or why they did not */
		int         n = atoi(arg);
		const char *models = strchr(arg, ' ');
		char       *sent = n ? xasprintf(tr(y, "Sent: %d file(s)", "Envoyé : %d fichier(s)"), n)
		                     : xstrdup(tr(y, "Everything was already sent", "Tout était déjà envoyé"));
		if (!models) return sent;
		char *both = !strcmp(models, " new")
		                 ? xasprintf(tr(y, "%s. New handwriting models are in place", "%s. Nouveaux modèles d'écriture en place"), sent)
		                 : xasprintf(tr(y, "%s. Handwriting models not received: %s", "%s. Modèles d'écriture non reçus : %s"), sent, reason(y, models + 1));
		free(sent);
		return both;
	}
	char       *p = path_join(y->root, "sync/data/sent.txt");
	struct stat st;
	char        when[64];
	bool        sent = stat(p, &st) == 0;
	free(p);
	if (!sent) return xstrdup(tr(y, "Sends your notes, fetches your handwriting models", "Envoie tes notes, reçoit tes modèles d'écriture"));
	strftime(when, sizeof when, y->fr ? "%d/%m/%Y %H:%M" : "%Y-%m-%d %H:%M", localtime(&st.st_mtime));
	return xasprintf(tr(y, "Last sent: %s", "Dernier envoi : %s"), when);
}

static char *apps_state(const Sync *y)
{
	const char *f = failure(y, y->state[V_CHECK]);
	if (y->running[V_UNDO]) return xstrdup(tr(y, "Going back…", "Retour en arrière…"));
	if (y->started[V_UNDO] && failure(y, y->state[V_UNDO])) return xstrdup(failure(y, y->state[V_UNDO]));
	if (y->reverted[0])
		return xasprintf(tr(y, "%s did not start: back to %s", "%s ne démarrait pas : retour à %s"), y->reverted, y->installed);
	if (y->running[V_CHECK]) return xstrdup(tr(y, "Looking for versions…", "Recherche des versions…"));
	if (y->started[V_CHECK] && f) return xstrdup(f);
	if (y->nv && compare(y->v[0].tag, y->installed) > 0) return xasprintf(tr(y, "%s is available", "%s est disponible"), y->v[0].tag);
	return xstrdup(y->nv ? tr(y, "Up to date", "À jour") : tr(y, "No version published yet", "Aucune version publiée"));
}

static char *version_tag(const Sync *y, const Version *v)
{
	if (!strcmp(v->tag, y->installed)) return xstrdup(tr(y, "Installed", "Installée"));
	if (!strcmp(v->tag, y->downloaded)) return xstrdup(tr(y, "Ready to install", "Prête à installer"));
	if (!strcmp(v->tag, y->partial)) return xasprintf("%d %%", y->percent / 5 * 5);
	if (compare(v->tag, y->installed) > 0) return xstrdup(tr(y, "New", "Nouvelle"));
	return xstrdup("");
}

static void header(UI *ui, bool back, bool can_leave, const char *title)
{
	Canvas *c = ui->c;
	if (can_leave) ui_icon_button(ui, ID_CLOSE, rect_make(c->w - dp(ui, 130), dp(ui, 20), dp(ui, 110), dp(ui, 110)), ICON_CLOSE, false, true);
	if (back && can_leave) ui_icon_button(ui, ID_BACK, rect_make(dp(ui, 20), dp(ui, 20), dp(ui, 110), dp(ui, 110)), ICON_BACK, false, true);
	draw_text(c, FONT_SERIF_BOLD, dp(ui, FS_TITLE), dp(ui, back ? 160 : 60), dp(ui, 105), title, GRAY_BLACK);
	canvas_hline(c, 0, c->w - 1, dp(ui, 150), dp(ui, 2), GRAY_LIGHT);
}

static void card(UI *ui, int top, const char *title, const char *line, const char *state, int id, const char *label, bool busy)
{
	Canvas *c = ui->c;
	Rect    r = rect_make(dp(ui, 40), top, c->w - dp(ui, 80), dp(ui, line ? 290 : 230));
	int     x = r.x + dp(ui, 40), bw = dp(ui, 300), w = r.w - bw - dp(ui, 110);
	canvas_round_rect(c, r, dp(ui, 24), GRAY_WHITE, dp(ui, 3), GRAY_LIGHT);
	draw_text(c, FONT_SANS_BOLD, dp(ui, FS_HEADING), x, top + dp(ui, 85), title, GRAY_BLACK);
	int at = top + dp(ui, 155);
	if (line) {
		draw_text(c, FONT_SANS, dp(ui, FS_LABEL), x, at, line, GRAY_BLACK);
		at += dp(ui, 65);
	}
	paragraph(ui, x, at - dp(ui, 47), w, top + r.h, dp(ui, FS_LABEL), state);
	ui_button(ui, id, rect_make(r.x + r.w - bw - dp(ui, 35), top + (r.h - dp(ui, 120)) / 2, bw, dp(ui, 120)), label, busy ? BTN_DISABLED : BTN_SECONDARY);
}

static void main_page(UI *ui, const Sync *y)
{
	Canvas *c    = ui->c;
	bool    busy = y->running[V_UNDO] || y->running[V_INSTALL];
	header(ui, false, !busy, tr(y, "Sync", "Synchroniser"));
	char *s = send_state(y), *a = apps_state(y);
	char *have = xasprintf(tr(y, "Installed: %s", "Installée : %s"), y->installed);
	card(ui, dp(ui, 190), tr(y, "My notes", "Mes notes"), NULL, s, ID_SEND, tr(y, "Send", "Envoyer"), y->running[V_SEND]);
	card(ui, dp(ui, 460), tr(y, "Apps", "Applications"), have, a, ID_CHECK, tr(y, "Look again", "Rechercher"), y->running[V_CHECK] || busy);
	free(s);
	free(a);
	free(have);
	int top = dp(ui, 790), h = dp(ui, 115);
	for (int i = 0; i < y->nv; i++, top += h) {
		const Version *v = &y->v[i];
		Rect           r = rect_make(dp(ui, 40), top, c->w - dp(ui, 80), h);
		char          *d = day(y, v->date), *t = version_tag(y, v);
		int            base = top + dp(ui, 72);
		draw_text(c, FONT_SANS_BOLD, dp(ui, FS_BODY), r.x + dp(ui, 40), base, v->tag, GRAY_BLACK);
		draw_text(c, FONT_SANS, dp(ui, FS_LABEL), r.x + dp(ui, 270), base, d, GRAY_DARK);
		draw_text(c, FONT_SANS_BOLD, dp(ui, FS_LABEL), r.x + r.w - dp(ui, 110) - text_width(FONT_SANS_BOLD, dp(ui, FS_LABEL), t), base, t, GRAY_BLACK);
		ui_icon(c, ICON_NEXT, rect_make(r.x + r.w - dp(ui, 90), top + dp(ui, 28), dp(ui, 60), dp(ui, 60)), GRAY_DARK);
		canvas_hline(c, r.x, r.x + r.w - 1, top + h - 1, dp(ui, 2), GRAY_LIGHT);
		if (!busy) ui_hit(ui, ID_VERSION + i, r);
		free(d);
		free(t);
	}
	if (y->previous[0] && !busy) {
		char *b = xasprintf(tr(y, "Go back to %s", "Revenir à %s"), y->previous);
		ui_button(ui, ID_UNDO, rect_make(dp(ui, 40), dp(ui, 1520), c->w - dp(ui, 80), dp(ui, 120)), b, BTN_SECONDARY);
		free(b);
	}
}

static void version_page(UI *ui, const Sync *y, const Version *v)
{
	Canvas *c       = ui->c;
	bool    current = !strcmp(v->tag, y->installed), ready = !strcmp(v->tag, y->downloaded);
	bool    part = !strcmp(v->tag, y->partial), busy = getting(y, v->tag), installing = y->running[V_INSTALL];
	int     x = dp(ui, 60), w = c->w - 2 * x, mb = (int) (v->size / 1000000);
	char   *title = xasprintf("Version %s", v->tag), *d = day(y, v->date);
	char   *sub = xasprintf(tr(y, "%s, %d MB", "%s, %d Mo"), d, MB_MAX(mb, 1));
	header(ui, true, !installing, title);
	draw_text(c, FONT_SANS, dp(ui, FS_LABEL), x, dp(ui, 225), sub, GRAY_DARK);
	draw_text(c, FONT_SANS_BOLD, dp(ui, FS_HEADING), x, dp(ui, 325), tr(y, "What is new", "Nouveautés"), GRAY_BLACK);
	char *notes = xstrdup(v->notes[0] ? v->notes : tr(y, "Nothing written", "Rien d'écrit")), *save = NULL;
	int   at = dp(ui, 340), bottom = dp(ui, 1080);
	for (char *l = strtok_r(notes, "\n", &save); l && at < bottom - dp(ui, 70); l = strtok_r(NULL, "\n", &save)) {
		canvas_fill_rect(c, rect_make(x, at + dp(ui, 34), dp(ui, 12), dp(ui, 12)), GRAY_BLACK);
		at = paragraph(ui, x + dp(ui, 40), at, w - dp(ui, 40), bottom, dp(ui, FS_LABEL), l) + dp(ui, 16);
	}
	free(notes);

	char       *say;
	const char *why = !y->running[V_GET] && part ? failure(y, y->state[V_GET]) : NULL;
	if (why && !strcmp(y->state[V_GET], "fail stopped")) why = tr(y, "Paused.", "En pause.");
	const char *bad = y->started[V_INSTALL] && !installing ? failure(y, y->state[V_INSTALL]) : NULL;
	int         pct = y->percent / 5 * 5; /* a step of 5 is enough for e-ink */
	if (installing) say = xstrdup(tr(y, "Installing: do not switch the Kobo off", "Installation : n'éteins pas la Kobo"));
	else if (current) say = xstrdup(tr(y, "This is the version in use", "C'est la version en cours"));
	else if (ready) say = xstrdup(tr(y, "Downloaded and checked. Nothing changes until you install it.", "Téléchargée et vérifiée. Rien ne change tant que tu ne l'installes pas."));
	else if (busy && str_starts_with(y->state[V_GET], "unpack")) say = xstrdup(tr(y, "Checking the download…", "Vérification du téléchargement…"));
	else if (busy && str_starts_with(y->state[V_GET], "again"))
		say = xasprintf(tr(y, "%d %%. The connection was lost: trying again…", "%d %%. Connexion perdue : nouvel essai…"), pct);
	else if (busy) say = xasprintf(tr(y, "%d %%. You can leave this page, it goes on.", "%d %%. Tu peux quitter cette page, ça continue."), pct);
	else if (part) say = xasprintf(tr(y, "%d %% downloaded. %s", "%d %% téléchargés. %s"), pct, why ? why : "");
	else if (bad) say = xstrdup(bad);
	else if (y->started[V_GET] && !y->running[V_GET] && failure(y, y->state[V_GET])) say = xstrdup(failure(y, y->state[V_GET]));
	else say = xstrdup(tr(y, "Not downloaded", "Pas téléchargée"));
	paragraph(ui, x, dp(ui, 1110), w, dp(ui, 1235), dp(ui, FS_LABEL), say);
	free(say);
	if (busy || part) ui_progress(c, rect_make(x, dp(ui, 1250), w, dp(ui, 14)), pct, 100);

	Rect b = rect_make(dp(ui, 40), dp(ui, 1310), c->w - dp(ui, 80), dp(ui, 140)), b2 = b;
	b2.y += dp(ui, 170);
	if (installing || current) {
	} else if (ready) {
		ui_button(ui, ID_INSTALL, b, tr(y, "Install now", "Installer maintenant"), BTN_PRIMARY);
		ui_button(ui, ID_ERASE, b2, tr(y, "Delete the download", "Effacer le téléchargement"), BTN_SECONDARY);
	} else if (busy) {
		ui_button(ui, ID_STOP, b, tr(y, "Pause", "Mettre en pause"), BTN_SECONDARY);
	} else if (y->running[V_GET]) {
		ui_button(ui, ID_GET, b, tr(y, "Another download is under way", "Un autre téléchargement est en cours"), BTN_DISABLED);
	} else if (part) {
		ui_button(ui, ID_GET, b, tr(y, "Continue", "Reprendre"), BTN_PRIMARY);
		ui_button(ui, ID_ERASE, b2, tr(y, "Delete the download", "Effacer le téléchargement"), BTN_SECONDARY);
	} else {
		char *label = xasprintf(tr(y, "Download (%d MB)", "Télécharger (%d Mo)"), MB_MAX(mb, 1));
		ui_button(ui, ID_GET, b, label, BTN_PRIMARY);
		free(label);
	}
	free(title);
	free(d);
	free(sub);
}

static const Version *opened(const Sync *y)
{
	for (int i = 0; i < y->nv; i++)
		if (!strcmp(y->v[i].tag, y->open)) return &y->v[i];
	return NULL;
}

static void render(UI *ui, const Sync *y)
{
	const Version *v = opened(y);
	ui_begin(ui);
	canvas_reset_clip(ui->c);
	canvas_clear(ui->c, GRAY_WHITE);
	if (v) version_page(ui, y, v);
	else main_page(ui, y);
}

/* Returns false to close the screen. */
static bool tap(Sync *y, int id)
{
	const Version *v = opened(y);
	if (id == ID_CLOSE) return false;
	if (id == ID_BACK) y->open[0] = 0;
	else if (id == ID_SEND) start(y, V_SEND, NULL);
	else if (id == ID_CHECK) start(y, V_CHECK, NULL);
	else if (id == ID_UNDO) start(y, V_UNDO, NULL);
	else if (id == ID_GET && v && !y->running[V_GET]) start(y, V_GET, v->tag);
	else if (id == ID_STOP) stop(y, V_GET);
	else if (id == ID_ERASE) {
		start(y, V_ERASE, NULL);
		for (int i = 0; i < 300 && is_running(y, V_ERASE); i++) nanosleep(&(struct timespec) { 0, 10 * 1000000 }, NULL);
	} else if (id == ID_INSTALL && !y->running[V_GET]) start(y, V_INSTALL, NULL);
	else if (id >= ID_VERSION && id < ID_VERSION + y->nv) snprintf(y->open, sizeof y->open, "%s", y->v[id - ID_VERSION].tag);
	return true;
}

int main(int argc, char **argv)
{
	const char *root = NULL, *run = NULL, *adds = NULL, *record = NULL;
	Sync        y = { 0 };
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--wait-helper")) y.wait_helper = true;
		if (!strcmp(argv[i], "--replay")) y.replay = true;
		if (i + 1 == argc) break;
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
	y.run    = xstrdup(run);
	y.config = path_join(data, "config.txt");
	y.log    = path_join(data, "sync.log");
	y.list   = path_join(data, "releases.txt");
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
	start(&y, V_CHECK, NULL);
	refresh(&y);
	render(&ui, &y);
	screen_update(&s, REFRESH_UI);

	int code = 0;
	for (;;) {
		Event ev;
		if (any_running(&y)) platform_stay_awake();
		/* once a second is plenty for e-ink */
		if (!session_wait_event(&ev, any_running(&y) ? 1000 : -1)) ev.type = EV_NONE;
		if (ev.type == EV_QUIT) break;
		if (ev.type == EV_RESUME) screen_invalidate(&s);
		if ((ev.type == EV_TOUCH_DOWN || ev.type == EV_PEN_DOWN) && !tap(&y, ui_hit_test(&ui, ev.x, ev.y))) break;
		refresh(&y);
		for (Verb v = V_INSTALL; v <= V_UNDO; v++)
			if (y.started[v] && !y.running[v] && str_starts_with(y.state[v], "ok")) code = EXIT_AGAIN;
		if (code) break;
		render(&ui, &y);
		screen_update(&s, REFRESH_UI);
	}
	LOG_INFO("closed (%d)", code);
	session_record_stop();
	platform_shutdown();
	screen_free(&s);
	fonts_shutdown();
	free_versions(&y);
	return code;
}
