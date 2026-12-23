/*
 * main.c - entry point.
 *
 *   mathlab [--root DIR] [--data DIR]       run the app
 *   mathlab --check CONTENT_DIR             validate course files and exit
 *   mathlab --sim SCRIPT --shots DIR ...    (simulator build) scripted run
 *   mathlab --replay SESSION_DIR ...        (simulator build) replay a recorded session
 *
 * --record DIR records the session (input, timeouts, screen refreshes) into
 * DIR, with a copy of the data folder as it was at start (see
 * platform/session.h). Off unless asked for: a recording holds handwriting.
 * --preview DIR [--only COURSE[/LESSON]] (simulator build) renders every card.
 * --today DAYS pins the date (days since 1970-01-01), for tests.
 *
 * --root is the install folder holding fonts/ and content/ (default: the
 * folder of the executable). --data is where progress and scratch work are
 * saved (default: ROOT/data).
 */
#include "app.h"
#include "recog/recog.h"

#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void app_run(App *a);
int  lesson_preview_all(App *a, void (*save)(const Canvas *, const char *), const char *dir, const char *only);
#ifdef MB_SIM
void sim_save_png(const Canvas *c, const char *path);
#endif

static int check_content(const char *dir)
{
	ContentErrors errs = { 0 };
	Library       lib;
	library_load(&lib, dir, &errs);
	int items = 0, lessons = 0, tr[LANG_COUNT] = { 0 };
	for (int i = 0; i < lib.ncourses; i++) {
		lessons += lib.courses[i].nlessons;
		for (int j = 0; j < lib.courses[i].nlessons; j++) {
			items += lib.courses[i].lessons[j].nitems;
			for (int l = 1; l < LANG_COUNT; l++) tr[l] += lib.courses[i].lessons[j].tr[l] != NULL;
		}
	}
	for (int i = 0; i < errs.n; i++) fprintf(stderr, "%s\n", errs.msgs[i]);
	printf("%d course(s), %d lesson(s), %d item(s): %d error(s)\n", lib.ncourses, lessons, items, errs.n);
	for (int l = 1; l < LANG_COUNT; l++) printf("translations (%s): %d of %d lesson(s)\n", LANG_CODES[l], tr[l], lessons);
	int rc = errs.n ? 1 : 0;
	content_errors_free(&errs);
	library_free(&lib);
	return rc;
}

static char *exe_dir(const char *argv0)
{
	char buf[4096];
	ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
	if (n > 0) buf[n] = 0;
	else snprintf(buf, sizeof buf, "%s", argv0);
	return xstrdup(dirname(buf));
}

int main(int argc, char **argv)
{
	const char *root = NULL, *data = NULL, *record = NULL;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--check") && i + 1 < argc) return check_content(argv[i + 1]);
		if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
		else if (!strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
		else if (!strcmp(argv[i], "--record") && i + 1 < argc) record = argv[++i];
		else if (!strcmp(argv[i], "--today") && i + 1 < argc) today_set(atoi(argv[++i]));
		else if (!strcmp(argv[i], "--help")) {
			puts("usage: mathlab [--root DIR] [--data DIR] [--record DIR] [--today DAYS] | --check CONTENT_DIR");
			return 0;
		}
	}
	char *root_dir = root ? xstrdup(root) : exe_dir(argv[0]);
	App   app      = { 0 };
	app.data_dir   = data ? xstrdup(data) : path_join(root_dir, "data");
	dir_ensure(app.data_dir);
	char *log = path_join(app.data_dir, "mathlab.log");
	log_set_name("mathlab");
	log_open_file(log);
	free(log);

	char *fonts = path_join(root_dir, "fonts");
	if (!fonts_init(fonts)) {
		LOG_ERR("fonts missing in %s", fonts);
		return 1;
	}
	free(fonts);

	char *models = path_join(root_dir, "models");
	recog_load_models(models);
	free(models);

	char         *content = path_join(root_dir, "content");
	ContentErrors errs    = { 0 };
	library_load(&app.lib, content, &errs);
	for (int i = 0; i < errs.n; i++) LOG_WARN("%s", errs.msgs[i]);
	content_errors_free(&errs);
	free(content);

	char *prog = path_join(app.data_dir, "progress.txt");
	app.prog   = progress_load(prog);
	nb_settings_load(&app);
	app_settings_load(&app);
	recog_set_language(LANG_CODES[app.lang]);
	free(prog);
	char *mastery = path_join(app.data_dir, "mastery.txt");
	app.mastery   = mastery_load(mastery);
	free(mastery);

	if (!platform_init(argc, argv, &app.info)) return 1; /* a replay pins the date here */
	app.today = today_days();
	if (record) session_record_start(record, app.data_dir, &app.info, app.today);
	LOG_INFO("started on %s (%dx%d, %d dpi): %d course(s)", app.info.name, app.info.width, app.info.height, app.info.dpi, app.lib.ncourses);
	app.canvas = canvas_new(app.info.width, app.info.height);
	app.shown  = canvas_new(app.info.width, app.info.height);
	canvas_clear(app.shown, 0x80); /* unknown panel content: force the first refresh everywhere */
	app.ui.c   = app.canvas;
	app.ui.dpi = app.info.dpi;
	app.screen = SCR_HOME;

#ifdef MB_SIM
	const char *only = NULL;
	for (int i = 1; i + 1 < argc; i++)
		if (!strcmp(argv[i], "--only")) only = argv[i + 1];
	for (int i = 1; i < argc; i++)
		if (!strcmp(argv[i], "--preview") && i + 1 < argc) {
			int over = lesson_preview_all(&app, sim_save_png, argv[i + 1], only);
			printf("preview: %d panel(s) too tall\n", over);
			session_record_stop();
			platform_shutdown();
			return over ? 2 : 0;
		}
#endif
	app_run(&app);

	session_record_stop();
	platform_shutdown();
	progress_free(app.prog);
	mastery_free(app.mastery);
	library_free(&app.lib);
	canvas_free(app.canvas);
	canvas_free(app.shown);
	canvas_free(app.run.layer);
	fonts_shutdown();
	free(app.data_dir);
	free(root_dir);
	LOG_INFO("bye");
	return 0;
}
