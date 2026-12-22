/*
 * chess.c - Échecs: two players on one Kobo, or against a bot.
 *
 *   chess [--root DIR] [--data DIR] [--record DIR]   (simulator: --sim SCRIPT ...)
 *
 * The rules and the bots are moteur.c (unchanged from the first version of
 * this app); this file is the interface, built on inkapp's core: canvas,
 * fonts (DejaVu Sans has the chess pieces), ui, the screen helper and a
 * background job for the bot, so the screen keeps answering while it thinks
 * and "Annuler" can stop it. The game is saved after every move in
 * DATA/chess.txt. Sessions can be recorded and replayed like Math Workbook's
 * (docs/recording.md); the bot's moves are part of the recording.
 */
#include "moteur.h"

#include "gfx/font.h"
#include "platform/screen.h"
#include "platform/session.h"
#include "ui/ui.h"
#include "util/util.h"

#include <libgen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_PLY 600

typedef enum { SCR_MENU, SCR_SETUP, SCR_GAME } ScreenId;
typedef enum { MODE_TWO, MODE_BOT } Mode;

enum { /* hit ids */
	ID_BACK = 1, ID_RESUME, ID_TWO, ID_BOT, ID_START, ID_WHITE, ID_BLACK,
	ID_UNDO, ID_FLIP, ID_NEW,
	ID_LEVEL   = 100, /* + level */
	ID_PROMO   = 200, /* + piece */
	ID_SQUARE  = 300, /* + 0x88 square */
};

typedef struct {
	Position pos[MAX_PLY + 1]; /* pos[i] = position after i plies */
	Coup     moves[MAX_PLY];
	char     san[MAX_PLY][12];
	int      n;
} Game;

typedef struct {
	Screen   s;
	UI       ui;
	ScreenId scr;
	char    *save_path;
	bool     quit;
	/* game */
	Game     g;
	bool     started; /* a game exists (can be resumed) */
	Mode     mode;
	int      level;
	int      human;   /* 1 white, -1 black (bot games) */
	bool     flip;    /* black at the bottom */
	unsigned seed;
	int      sel;     /* selected square, -1 = none */
	int      promo_from, promo_to; /* waiting for a promotion choice, -1 = no */
	bool     thinking;
	int      moves_since_full;
} Chess;

static Chess g_c;

/* ---- game ---- */

static const Position *cur(const Chess *c) { return &c->g.pos[c->g.n]; }

static int repetitions(const Game *g)
{
	int r = 0;
	for (int i = g->n; i >= 0; i--) r += g->pos[i].cle == g->pos[g->n].cle;
	return r;
}

/* Result text, or NULL while the game goes on. */
static const char *game_over(const Chess *c)
{
	const Position *p = cur(c);
	Coup            l[256];
	if (!coups_legaux(p, l)) {
		if (!en_echec(p)) return "Pat : partie nulle";
		return p->trait > 0 ? "Échec et mat : les Noirs gagnent" : "Échec et mat : les Blancs gagnent";
	}
	if (repetitions(&c->g) >= 3) return "Partie nulle (répétition)";
	if (p->calmes >= 100) return "Partie nulle (50 coups)";
	if (materiel_insuffisant(p)) return "Partie nulle (matériel insuffisant)";
	return NULL;
}

static void save_game(const Chess *c)
{
	StrBuf sb = { 0 };
	sb_appendf(&sb, "inkapp-chess 1\nmode %s\nlevel %d\nhuman %c\nflip %d\nseed %u\nmoves", c->mode == MODE_BOT ? "bot" : "two",
	           c->level, c->human > 0 ? 'w' : 'b', c->flip, c->seed);
	for (int i = 0; i < c->g.n; i++) {
		char t[8];
		coup_texte(c->g.moves[i], t);
		sb_appendf(&sb, " %s", t);
	}
	sb_append(&sb, "\n");
	if (!file_write_atomic(c->save_path, sb.data, sb.len)) LOG_WARN("cannot save %s", c->save_path);
	sb_free(&sb);
}

static void new_game(Chess *c, Mode mode)
{
	c->mode = mode;
	c->g.n  = 0;
	position_initiale(&c->g.pos[0]);
	c->sel = c->promo_from = c->promo_to = -1;
	c->started                         = true;
	c->seed                            = time_ms();
	c->flip                            = mode == MODE_BOT && c->human < 0;
	c->moves_since_full                = 0;
}

static bool push_move(Chess *c, Coup m)
{
	Game *g = &c->g;
	if (g->n >= MAX_PLY) return false;
	notation(&g->pos[g->n], m, g->san[g->n]);
	if (!jouer(&g->pos[g->n], &g->pos[g->n + 1], m)) return false;
	g->moves[g->n++] = m;
	c->moves_since_full++;
	return true;
}

static void load_game(Chess *c)
{
	char *txt = file_read_all(c->save_path, NULL);
	if (!txt || !str_starts_with(txt, "inkapp-chess 1")) {
		free(txt);
		return;
	}
	c->human = 1;
	new_game(c, MODE_TWO);
	for (char *line = strtok(txt, "\n"); line; line = strtok(NULL, "\n")) {
		char w[16];
		int  v;
		if (sscanf(line, "mode %15s", w) == 1) c->mode = strcmp(w, "bot") ? MODE_TWO : MODE_BOT;
		else if (sscanf(line, "level %d", &v) == 1) c->level = v >= 0 && v < NB_NIVEAUX ? v : 0;
		else if (sscanf(line, "human %15s", w) == 1) c->human = w[0] == 'b' ? -1 : 1;
		else if (sscanf(line, "flip %d", &v) == 1) c->flip = v;
		else if (sscanf(line, "seed %u", (unsigned *) &v) == 1) c->seed = (unsigned) v;
		else if (str_starts_with(line, "moves")) {
			char *save = NULL;
			for (char *t = strtok_r(line + 5, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
				Coup m = texte_coup(cur(c), t);
				if (!m || !push_move(c, m)) {
					LOG_WARN("%s: illegal move %s, game cut there", c->save_path, t);
					break;
				}
			}
		}
	}
	c->moves_since_full = 0;
	free(txt);
	LOG_INFO("game resumed: %d move(s)", c->g.n);
}

/* ---- bot (runs in a child process: platform_job_start) ---- */

static struct {
	Position p;
	Niveau   nv;
	uint64_t keys[MAX_PLY + 1];
	int      nkeys;
	unsigned seed;
} g_bot;

static int bot_job(void *arg)
{
	(void) arg;
	return reflechir(&g_bot.p, &g_bot.nv, g_bot.keys, g_bot.nkeys, g_bot.seed);
}

static void bot_cancel(Chess *c)
{
	if (c->thinking) platform_job_cancel();
	c->thinking = false;
}

static void maybe_start_bot(Chess *c)
{
	if (c->mode != MODE_BOT || c->thinking || game_over(c) || cur(c)->trait == c->human) return;
	g_bot.p  = *cur(c);
	g_bot.nv = NIVEAUX[c->level];
	for (int i = 0; i <= c->g.n; i++) g_bot.keys[i] = c->g.pos[i].cle;
	g_bot.nkeys = c->g.n + 1;
	g_bot.seed  = c->seed + (unsigned) c->g.n;
	c->thinking = platform_job_start(bot_job, NULL);
	if (!c->thinking) LOG_ERR("cannot start the bot");
}

static void bot_done(Chess *c, int move)
{
	c->thinking = false;
	Coup l[256];
	int  n = coups_legaux(cur(c), l), ok = 0;
	for (int i = 0; i < n; i++) ok |= l[i] == move;
	if (!ok) {
		LOG_ERR("bot returned an illegal move (%d)", move);
		return;
	}
	push_move(c, move);
	save_game(c);
}

/* ---- drawing ---- */

typedef struct {
	int x, y, sq;
} Board;

static Board board_geom(const Chess *c)
{
	int  w = c->s.canvas->w, h = c->s.canvas->h;
	int  sq = MB_MIN(w - 2 * dp(&c->ui, 32), h - dp(&c->ui, 600)) / 8;
	Board b = { (w - 8 * sq) / 2, dp(&c->ui, 160), sq };
	return b;
}

static Rect square_rect(const Chess *c, const Board *b, int s)
{
	int col = s & 7, row = s >> 4;
	int x = c->flip ? 7 - col : col, y = c->flip ? row : 7 - row;
	return rect_make(b->x + x * b->sq, b->y + y * b->sq, b->sq, b->sq);
}

static const uint32_t GLYPH_WHITE[7] = { 0, 0x2659, 0x2658, 0x2657, 0x2656, 0x2655, 0x2654 };

static void draw_piece(Canvas *cv, int piece, Rect r)
{
	int        kind = abs(piece), px = r.h * 86 / 100;
	uint32_t   outline = GLYPH_WHITE[kind], solid = outline + 6;
	GlyphBounds gb     = font_glyph_bounds(FONT_SANS, px, solid);
	float      x       = r.x + (r.w - (gb.x1 - gb.x0)) / 2.0f - gb.x0;
	int        base    = r.y + (r.h - (gb.y1 - gb.y0)) / 2 - gb.y0;
	if (piece > 0) { /* white piece: white body, black outline */
		draw_glyph(cv, FONT_SANS, px, x, base, solid, GRAY_WHITE);
		draw_glyph(cv, FONT_SANS, px, x, base, outline, GRAY_BLACK);
	} else draw_glyph(cv, FONT_SANS, px, x, base, solid, GRAY_BLACK);
}

static void top_bar(Chess *c, const char *title)
{
	UI *ui = &c->ui;
	ui_icon_button(ui, ID_BACK, rect_make(dp(ui, 20), dp(ui, 20), dp(ui, 110), dp(ui, 110)), ICON_BACK, false, true);
	draw_text_centered(c->s.canvas, FONT_SANS_BOLD, dp(ui, FS_HEADING), rect_make(0, dp(ui, 20), c->s.canvas->w, dp(ui, 110)),
	                   title, GRAY_BLACK);
	canvas_hline(c->s.canvas, 0, c->s.canvas->w - 1, dp(ui, 140), dp(ui, 2), GRAY_LIGHT);
}

static void render_menu(Chess *c)
{
	UI  *ui = &c->ui;
	int  w = c->s.canvas->w, bw = dp(ui, 820), bh = dp(ui, 140), x = (w - bw) / 2, y = dp(ui, 420);
	top_bar(c, "Échecs");
	Rect pic = rect_make((w - dp(ui, 240)) / 2, dp(ui, 170), dp(ui, 240), dp(ui, 240));
	draw_piece(c->s.canvas, ROI, pic);
	if (c->started && !game_over(c)) {
		ui_button(ui, ID_RESUME, rect_make(x, y, bw, bh), "Reprendre la partie", BTN_PRIMARY);
		y += bh + dp(ui, 40);
	}
	ui_button(ui, ID_TWO, rect_make(x, y, bw, bh), "Deux joueurs", c->started && !game_over(c) ? BTN_SECONDARY : BTN_PRIMARY);
	y += bh + dp(ui, 40);
	ui_button(ui, ID_BOT, rect_make(x, y, bw, bh), "Contre le bot", BTN_SECONDARY);
}

static void render_setup(Chess *c)
{
	UI *ui = &c->ui;
	int w = c->s.canvas->w, m = dp(ui, 60), gap = dp(ui, 30), bw = (w - 2 * m - gap) / 2, bh = dp(ui, 130);
	top_bar(c, "Contre le bot");
	int y = dp(ui, 200);
	draw_text(c->s.canvas, FONT_SANS_BOLD, dp(ui, FS_BODY), m, y + dp(ui, 40), "Niveau", GRAY_BLACK);
	y += dp(ui, 80);
	for (int i = 0; i < NB_NIVEAUX; i++) {
		Rect r = rect_make(m + (i % 2) * (bw + gap), y + (i / 2) * (bh + gap), bw, bh);
		ui_button(ui, ID_LEVEL + i, r, NIVEAUX[i].nom, i == c->level ? BTN_PRIMARY : BTN_SECONDARY);
	}
	y += 3 * (bh + gap) + dp(ui, 50);
	draw_text(c->s.canvas, FONT_SANS_BOLD, dp(ui, FS_BODY), m, y + dp(ui, 40), "Vous jouez", GRAY_BLACK);
	y += dp(ui, 80);
	ui_button(ui, ID_WHITE, rect_make(m, y, bw, bh), "Les Blancs", c->human > 0 ? BTN_PRIMARY : BTN_SECONDARY);
	ui_button(ui, ID_BLACK, rect_make(m + bw + gap, y, bw, bh), "Les Noirs", c->human < 0 ? BTN_PRIMARY : BTN_SECONDARY);
	ui_button(ui, ID_START, rect_make(m, c->s.canvas->h - dp(ui, 200), w - 2 * m, dp(ui, 140)), "Commencer", BTN_PRIMARY);
}

static void render_game(Chess *c)
{
	UI             *ui = &c->ui;
	Canvas         *cv = c->s.canvas;
	const Position *p  = cur(c);
	Board           b  = board_geom(c);
	char            title[64];
	if (c->mode == MODE_BOT) snprintf(title, sizeof title, "Contre le bot : %s", NIVEAUX[c->level].nom);
	else snprintf(title, sizeof title, "Deux joueurs");
	top_bar(c, title);

	/* legal destinations of the selected piece */
	bool dest[128] = { false };
	if (c->sel >= 0) {
		Coup l[256];
		int  n = coups_legaux(p, l);
		for (int i = 0; i < n; i++)
			if (DEPART(l[i]) == c->sel) dest[ARRIVEE(l[i])] = true;
	}
	int last_from = c->g.n ? DEPART(c->g.moves[c->g.n - 1]) : -1, last_to = c->g.n ? ARRIVEE(c->g.moves[c->g.n - 1]) : -1;
	for (int s = 0; s < 120; s++) {
		if (!SUR(s)) continue;
		Rect r    = square_rect(c, &b, s);
		bool dark = ((s & 7) + (s >> 4)) % 2 == 0;
		canvas_fill_rect(cv, r, dark ? GRAY_MID : GRAY_WHITE);
		if (s == last_from || s == last_to) canvas_stroke_rect(cv, rect_inset(r, dp(ui, 4)), dp(ui, 6), GRAY_DARK);
		if (s == c->sel) canvas_stroke_rect(cv, r, dp(ui, 12), GRAY_BLACK);
		if (p->b[s]) draw_piece(cv, p->b[s], r);
		if (dest[s]) {
			if (p->b[s]) canvas_stroke_rect(cv, rect_inset(r, dp(ui, 8)), dp(ui, 8), GRAY_BLACK);
			else canvas_disc(cv, r.x + r.w / 2.0f, r.y + r.h / 2.0f, b.sq * 0.14f, GRAY_BLACK);
		}
		ui_hit(ui, ID_SQUARE + s, r);
	}
	canvas_stroke_rect(cv, rect_make(b.x - dp(ui, 3), b.y - dp(ui, 3), 8 * b.sq + dp(ui, 6), 8 * b.sq + dp(ui, 6)), dp(ui, 3), GRAY_BLACK);
	/* files and ranks */
	int fs = dp(ui, FS_SMALL);
	for (int i = 0; i < 8; i++) {
		char t[2] = { (char) ('a' + (c->flip ? 7 - i : i)), 0 };
		draw_text_centered(cv, FONT_SANS, fs, rect_make(b.x + i * b.sq, b.y + 8 * b.sq + dp(ui, 6), b.sq, dp(ui, 40)), t, GRAY_DARK);
	}

	/* status */
	int         y   = b.y + 8 * b.sq + dp(ui, 70);
	const char *end = game_over(c);
	char        status[96];
	if (end) snprintf(status, sizeof status, "%s", end);
	else if (c->thinking) snprintf(status, sizeof status, "Le bot réfléchit…");
	else if (c->mode == MODE_BOT) snprintf(status, sizeof status, "À vous de jouer%s", en_echec(p) ? " : échec !" : "");
	else snprintf(status, sizeof status, "Aux %s de jouer%s", p->trait > 0 ? "Blancs" : "Noirs", en_echec(p) ? " : échec !" : "");
	draw_text_centered(cv, FONT_SANS_BOLD, dp(ui, FS_BODY), rect_make(0, y, cv->w, dp(ui, 60)), status, GRAY_BLACK);
	/* last moves */
	if (c->g.n) {
		StrBuf sb    = { 0 };
		int    first = MB_MAX(0, c->g.n - 4) & ~1;
		for (int i = first; i < c->g.n; i++) {
			if (i % 2 == 0) sb_appendf(&sb, "%s%d. ", i > first ? "   " : "", i / 2 + 1);
			sb_appendf(&sb, "%s ", c->g.san[i]);
		}
		draw_text_centered(cv, FONT_SANS, dp(ui, FS_LABEL), rect_make(0, y + dp(ui, 70), cv->w, dp(ui, 50)), sb.data, GRAY_DARK);
		sb_free(&sb);
	}
	/* buttons */
	int m = dp(ui, 40), gap = dp(ui, 24), bw = (cv->w - 2 * m - 2 * gap) / 3, bh = dp(ui, 120), by = cv->h - bh - dp(ui, 40);
	ui_button(ui, ID_UNDO, rect_make(m, by, bw, bh), "Annuler", c->g.n ? BTN_SECONDARY : BTN_DISABLED);
	ui_button(ui, ID_FLIP, rect_make(m + bw + gap, by, bw, bh), "Tourner", BTN_SECONDARY);
	ui_button(ui, ID_NEW, rect_make(m + 2 * (bw + gap), by, bw, bh), "Rejouer", BTN_SECONDARY);

	/* promotion choice */
	if (c->promo_from >= 0) {
		int  pw = 4 * b.sq + dp(ui, 60), ph = b.sq + dp(ui, 140);
		Rect box = rect_make((cv->w - pw) / 2, b.y + 4 * b.sq - ph / 2, pw, ph);
		canvas_round_rect(cv, box, dp(ui, 20), GRAY_WHITE, dp(ui, 5), GRAY_BLACK);
		draw_text_centered(cv, FONT_SANS_BOLD, dp(ui, FS_LABEL), rect_make(box.x, box.y + dp(ui, 15), box.w, dp(ui, 60)), "Promotion", GRAY_BLACK);
		const int pieces[4] = { DAME, TOUR, FOU, CAVALIER };
		for (int i = 0; i < 4; i++) {
			Rect r = rect_make(box.x + dp(ui, 30) + i * b.sq, box.y + dp(ui, 100), b.sq, b.sq);
			canvas_stroke_rect(cv, rect_inset(r, dp(ui, 6)), dp(ui, 3), GRAY_MID);
			draw_piece(cv, pieces[i] * p->trait, r);
			ui_hit(ui, ID_PROMO + pieces[i], r);
		}
	}
}

static void render(Chess *c)
{
	ui_begin(&c->ui);
	canvas_reset_clip(c->s.canvas);
	canvas_clear(c->s.canvas, GRAY_WHITE);
	switch (c->scr) {
	case SCR_MENU: render_menu(c); break;
	case SCR_SETUP: render_setup(c); break;
	case SCR_GAME: render_game(c); break;
	}
}

static void refresh(Chess *c)
{
	render(c);
	/* moving pieces leaves ghosts on e-ink: clean the screen now and then */
	RefreshMode mode = REFRESH_UI;
	if (c->scr == SCR_GAME && c->moves_since_full >= 12) {
		mode                = REFRESH_FULL;
		c->moves_since_full = 0;
	}
	screen_update(&c->s, mode);
}

static void go(Chess *c, ScreenId s)
{
	c->scr       = s;
	c->s.want_full = true; /* a new screen: one clean refresh */
}

/* ---- input ---- */

static void tap_square(Chess *c, int s)
{
	const Position *p = cur(c);
	if (game_over(c) || c->thinking || (c->mode == MODE_BOT && p->trait != c->human)) return;
	if (c->sel >= 0 && s != c->sel) {
		Coup l[256], found = 0;
		int  n = coups_legaux(p, l), promo = 0;
		for (int i = 0; i < n; i++)
			if (DEPART(l[i]) == c->sel && ARRIVEE(l[i]) == s) {
				found = l[i];
				promo |= PROMOTION(l[i]) != 0;
			}
		if (found && promo) {
			c->promo_from = c->sel;
			c->promo_to   = s;
			return;
		}
		if (found) {
			push_move(c, found);
			c->sel = -1;
			save_game(c);
			maybe_start_bot(c);
			return;
		}
	}
	c->sel = (p->b[s] * p->trait > 0 && s != c->sel) ? s : -1;
}

static void choose_promotion(Chess *c, int piece)
{
	Coup l[256];
	int  n = coups_legaux(cur(c), l);
	for (int i = 0; i < n; i++)
		if (DEPART(l[i]) == c->promo_from && ARRIVEE(l[i]) == c->promo_to && PROMOTION(l[i]) == piece) {
			push_move(c, l[i]);
			save_game(c);
			break;
		}
	c->promo_from = c->promo_to = c->sel = -1;
	maybe_start_bot(c);
}

static void undo(Chess *c)
{
	bool was_thinking = c->thinking;
	bot_cancel(c);
	int back = 1;
	/* against the bot, go back to the human's last turn */
	if (c->mode == MODE_BOT && !was_thinking && cur(c)->trait == c->human && c->g.n >= 2) back = 2;
	c->g.n = MB_MAX(0, c->g.n - back);
	c->sel = c->promo_from = c->promo_to = -1;
	save_game(c);
	maybe_start_bot(c); /* the bot plays first when the human has black */
}

static void tap(Chess *c, int x, int y)
{
	int id = ui_hit_test(&c->ui, x, y);
	if (c->scr == SCR_GAME && c->promo_from >= 0) {
		if (id > ID_PROMO && id <= ID_PROMO + ROI) choose_promotion(c, id - ID_PROMO);
		else c->promo_from = c->promo_to = -1; /* tap outside: cancel */
		return;
	}
	switch (c->scr) {
	case SCR_MENU:
		if (id == ID_BACK) c->quit = true;
		else if (id == ID_RESUME) {
			go(c, SCR_GAME);
			maybe_start_bot(c);
		} else if (id == ID_TWO) {
			new_game(c, MODE_TWO);
			save_game(c);
			go(c, SCR_GAME);
		} else if (id == ID_BOT) go(c, SCR_SETUP);
		break;
	case SCR_SETUP:
		if (id == ID_BACK) go(c, SCR_MENU);
		else if (id >= ID_LEVEL && id < ID_LEVEL + NB_NIVEAUX) c->level = id - ID_LEVEL;
		else if (id == ID_WHITE) c->human = 1;
		else if (id == ID_BLACK) c->human = -1;
		else if (id == ID_START) {
			new_game(c, MODE_BOT);
			save_game(c);
			go(c, SCR_GAME);
			maybe_start_bot(c);
		}
		break;
	case SCR_GAME:
		if (id == ID_BACK) {
			bot_cancel(c);
			go(c, SCR_MENU);
		} else if (id == ID_UNDO && c->g.n) undo(c);
		else if (id == ID_FLIP) {
			c->flip = !c->flip;
			save_game(c);
		} else if (id == ID_NEW) {
			bot_cancel(c);
			go(c, c->mode == MODE_BOT ? SCR_SETUP : SCR_GAME);
			if (c->mode == MODE_TWO) {
				new_game(c, MODE_TWO);
				save_game(c);
			}
		} else if (id >= ID_SQUARE && id < ID_SQUARE + 128) tap_square(c, id - ID_SQUARE);
		break;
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
	const char *root = NULL, *data = NULL, *record = NULL;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
		else if (!strcmp(argv[i], "--data") && i + 1 < argc) data = argv[++i];
		else if (!strcmp(argv[i], "--record") && i + 1 < argc) record = argv[++i];
		else if (!strcmp(argv[i], "--help")) {
			puts("usage: chess [--root DIR] [--data DIR] [--record DIR]");
			return 0;
		}
	}
	log_set_name("chess");
	Chess *c       = &g_c;
	char  *rootdir = root ? xstrdup(root) : exe_dir(argv[0]);
	char  *datadir = data ? xstrdup(data) : path_join(rootdir, "data");
	dir_ensure(datadir);
	char *log = path_join(datadir, "chess.log");
	log_open_file(log);
	free(log);
	char *fonts = path_join(rootdir, "fonts");
	if (!fonts_init(fonts)) {
		LOG_ERR("fonts missing in %s", fonts);
		return 1;
	}
	free(fonts);
	if (!font_has_glyph(FONT_SANS, 0x265A)) LOG_WARN("the sans font has no chess pieces");

	c->save_path = path_join(datadir, "chess.txt");
	c->human     = 1;
	c->level     = 2;
	c->sel = c->promo_from = c->promo_to = -1;
	load_game(c);

	PlatformInfo info;
	if (!platform_init(argc, argv, &info)) return 1;
	if (record) session_record_start(record, datadir, &info, today_days());
	LOG_INFO("started on %s (%dx%d, %d dpi)", info.name, info.width, info.height, info.dpi);
	screen_init(&c->s, &info);
	c->ui.c   = c->s.canvas;
	c->ui.dpi = info.dpi;
	c->scr    = SCR_MENU;
	refresh(c);

	while (!c->quit) {
		Event ev;
		if (!session_wait_event(&ev, -1)) continue;
		switch (ev.type) {
		case EV_TOUCH_DOWN:
		case EV_PEN_DOWN: tap(c, ev.x, ev.y); break;
		case EV_JOB:
			if (c->thinking) bot_done(c, ev.x);
			break;
		case EV_RESUME: screen_invalidate(&c->s); break;
		case EV_SUSPEND:
		case EV_KEY_POWER:
			if (c->started) save_game(c);
			continue;
		case EV_QUIT: c->quit = true; break;
		default: continue;
		}
		if (!c->quit) refresh(c);
	}
	bot_cancel(c);
	if (c->started) save_game(c);
	session_record_stop();
	platform_shutdown();
	screen_free(&c->s);
	fonts_shutdown();
	free(c->save_path);
	free(datadir);
	free(rootdir);
	LOG_INFO("bye");
	return 0;
}
