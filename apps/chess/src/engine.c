#include "engine.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

const Level LEVELS[LEVEL_COUNT] = {
    // depth, deliberate error (centipawns), chance in 100 of a random move, time (s)
    { "Beginner", 1, 120, 30, 2 }, { "Easy", 2, 70, 8, 2 }, { "Medium", 3, 20, 0, 2 },
    { "Hard", 5, 0, 0, 2 }, { "Very hard", 8, 0, 0, 4 }, { "Expert", 40, 0, 0, 10 },
};

static const int PIECE_VALUE[7] = { 0, 100, 320, 330, 500, 900, 0 };
static const signed char SQUARE_BONUS[7][64] = { { 0 },
    { 0,0,0,0,0,0,0,0, 50,50,50,50,50,50,50,50, 10,10,20,30,30,20,10,10, 5,5,10,25,25,10,5,5,
      0,0,0,20,20,0,0,0, 5,-5,-10,0,0,-10,-5,5, 5,10,10,-20,-20,10,10,5, 0,0,0,0,0,0,0,0 },
    { -50,-40,-30,-30,-30,-30,-40,-50, -40,-20,0,0,0,0,-20,-40, -30,0,10,15,15,10,0,-30, -30,5,15,20,20,15,5,-30,
      -30,0,15,20,20,15,0,-30, -30,5,10,15,15,10,5,-30, -40,-20,0,5,5,0,-20,-40, -50,-40,-30,-30,-30,-30,-40,-50 },
    { -20,-10,-10,-10,-10,-10,-10,-20, -10,0,0,0,0,0,0,-10, -10,0,5,10,10,5,0,-10, -10,5,5,10,10,5,5,-10,
      -10,0,10,10,10,10,0,-10, -10,10,10,10,10,10,10,-10, -10,5,0,0,0,0,5,-10, -20,-10,-10,-10,-10,-10,-10,-20 },
    { 0,0,0,0,0,0,0,0, 5,10,10,10,10,10,10,5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5,
      -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, -5,0,0,0,0,0,0,-5, 0,0,0,5,5,0,0,0 },
    { -20,-10,-10,-5,-5,-10,-10,-20, -10,0,0,0,0,0,0,-10, -10,0,5,5,5,5,0,-10, -5,0,5,5,5,5,0,-5,
      0,0,5,5,5,5,0,-5, -10,5,5,5,5,5,0,-10, -10,0,5,0,0,0,0,-10, -20,-10,-10,-5,-5,-10,-10,-20 },
    { -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30, -30,-40,-40,-50,-50,-40,-40,-30,
      -20,-30,-30,-40,-40,-30,-30,-20, -10,-20,-20,-20,-20,-20,-20,-10, 20,20,0,0,0,0,20,20, 20,30,10,0,0,10,30,20 } };
static const signed char KING_ENDGAME[64] = { -50,-40,-30,-20,-20,-30,-40,-50, -30,-20,-10,0,0,-10,-20,-30, -30,-10,20,30,30,20,-10,-30,
    -30,-10,30,40,40,30,-10,-30, -30,-10,30,40,40,30,-10,-30, -30,-10,20,30,30,20,-10,-30, -30,-30,0,0,0,0,-30,-30, -50,-30,-30,-30,-30,-30,-30,-50 };

static const int KNIGHT_JUMPS[8] = { 33, 31, 18, 14, -33, -31, -18, -14 };
static const int DIRS[8] = { 17, 15, -17, -15, 16, 1, -16, -1 }; // 4 diagonals, then 4 straight lines

static uint64_t z_piece[13][128], z_ep[128], z_castling[16], z_turn;
static void init_keys(void) {
    if (z_turn) return;
    uint64_t s = 0x9E3779B97F4A7C15u;
#define NEXT_RANDOM (s ^= s << 13, s ^= s >> 7, s ^= s << 17)
    for (int i = 0; i < 13; i++) for (int j = 0; j < 128; j++) z_piece[i][j] = NEXT_RANDOM;
    for (int j = 0; j < 128; j++) z_ep[j] = NEXT_RANDOM;
    for (int j = 0; j < 16; j++) z_castling[j] = NEXT_RANDOM;
    z_turn = NEXT_RANDOM;
}

static int attacked(const Position *p, int s, int by) {
    int d = s - 16 * by;
    if ((ON_BOARD(d - 1) && p->b[d - 1] == PAWN * by) || (ON_BOARD(d + 1) && p->b[d + 1] == PAWN * by)) return 1;
    for (int i = 0; i < 8; i++) {
        int a = s + KNIGHT_JUMPS[i];
        if (ON_BOARD(a) && p->b[a] == KNIGHT * by) return 1;
        int slider = (i < 4 ? BISHOP : ROOK) * by;
        a = s + DIRS[i];
        if (ON_BOARD(a) && p->b[a] == KING * by) return 1;
        for (; ON_BOARD(a); a += DIRS[i])
            if (p->b[a]) { if (p->b[a] == slider || p->b[a] == QUEEN * by) return 1; break; }
    }
    return 0;
}

int in_check(const Position *p) { return attacked(p, p->kings[p->turn < 0], -p->turn); }

// The en passant square counts in the key only if a pawn can actually take.
static int ep_matters(const Position *p) {
    if (p->ep < 0) return 0;
    int d = p->ep - 16 * p->turn;
    return (ON_BOARD(d - 1) && p->b[d - 1] == PAWN * p->turn) || (ON_BOARD(d + 1) && p->b[d + 1] == PAWN * p->turn);
}

static uint64_t compute_key(const Position *p) {
    uint64_t k = z_castling[p->castling] ^ (p->turn < 0 ? z_turn : 0);
    for (int s = 0; s < 120; s++) if (ON_BOARD(s) && p->b[s]) k ^= z_piece[p->b[s] + 6][s];
    if (ep_matters(p)) k ^= z_ep[p->ep];
    return k;
}

int position_from_fen(Position *p, const char *f) {
    init_keys();
    memset(p, 0, sizeof *p);
    int c = 0, r = 7;
    for (; *f && *f != ' '; f++) {
        if (*f == '/') { c = 0; r--; continue; }
        if (*f >= '1' && *f <= '8') { c += *f - '0'; continue; }
        const char *names = "pnbrqk", *q = strchr(names, *f | 32);
        if (!q || c > 7 || r < 0) return 0;
        int piece = (int)(q - names) + 1, color = *f & 32 ? -1 : 1;
        p->b[c + 16 * r] = piece * color;
        if (piece == KING) p->kings[color < 0] = c + 16 * r;
        c++;
    }
    char turn = 'w', castling[8] = "-", ep[8] = "-";
    int halfmove = 0;
    sscanf(f, " %c %7s %7s %d", &turn, castling, ep, &halfmove);
    p->turn = turn == 'b' ? -1 : 1;
    p->castling = (strchr(castling, 'K') ? 1 : 0) | (strchr(castling, 'Q') ? 2 : 0) | (strchr(castling, 'k') ? 4 : 0) | (strchr(castling, 'q') ? 8 : 0);
    p->ep = ep[0] == '-' ? -1 : ep[0] - 'a' + 16 * (ep[1] - '1');
    p->halfmove = halfmove;
    p->key = compute_key(p);
    return 1;
}

void position_start(Position *p) { position_from_fen(p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

#define ADD_MOVE(d, a, pr) (l[n++] = (d) | (a) << 7 | (pr) << 14)
static int generate(const Position *p, Move *l, int captures_only) {
    int n = 0, t = p->turn;
    for (int d = 0; d < 120; d++) {
        if (!ON_BOARD(d)) { d += 7; continue; }
        int x = p->b[d] * t;
        if (x <= 0) continue;
        if (x == PAWN) {
            int a = d + 16 * t, promotes = a < 16 || a >= 112;
            if (!p->b[a]) {
                if (promotes) for (int pr = QUEEN; pr >= (captures_only ? QUEEN : KNIGHT); pr--) ADD_MOVE(d, a, pr);
                else if (!captures_only) {
                    ADD_MOVE(d, a, 0);
                    if (d >> 4 == (t > 0 ? 1 : 6) && !p->b[a + 16 * t]) ADD_MOVE(d, a + 16 * t, 0);
                }
            }
            for (int c = -1; c <= 1; c += 2) {
                int v = a + c;
                if (!ON_BOARD(v) || (p->b[v] * t >= 0 && v != p->ep)) continue;
                if (promotes) for (int pr = QUEEN; pr >= (captures_only ? QUEEN : KNIGHT); pr--) ADD_MOVE(d, v, pr);
                else ADD_MOVE(d, v, 0);
            }
        } else if (x == KNIGHT || x == KING) {
            const int *steps = x == KING ? DIRS : KNIGHT_JUMPS;
            for (int i = 0; i < 8; i++) {
                int a = d + steps[i];
                if (ON_BOARD(a) && (p->b[a] * t < 0 || (!p->b[a] && !captures_only))) ADD_MOVE(d, a, 0);
            }
            if (x == KING && !captures_only) {
                int rights = t > 0 ? p->castling & 3 : p->castling >> 2;
                if (rights && !attacked(p, d, -t)) {
                    if (rights & 1 && !p->b[d + 1] && !p->b[d + 2] && !attacked(p, d + 1, -t)) ADD_MOVE(d, d + 2, 0);
                    if (rights & 2 && !p->b[d - 1] && !p->b[d - 2] && !p->b[d - 3] && !attacked(p, d - 1, -t)) ADD_MOVE(d, d - 2, 0);
                }
            }
        } else {
            for (int i = x == ROOK ? 4 : 0; i < (x == BISHOP ? 4 : 8); i++)
                for (int a = d + DIRS[i]; ON_BOARD(a); a += DIRS[i]) {
                    if (p->b[a] * t > 0) break;
                    if (p->b[a] || !captures_only) ADD_MOVE(d, a, 0);
                    if (p->b[a]) break;
                }
        }
    }
    return n;
}

static int rights_lost(int s) {
    switch (s) { case 0: return 2; case 4: return 3; case 7: return 1; case 112: return 8; case 116: return 12; case 119: return 4; }
    return 0;
}

int make_move(const Position *before, Position *p, Move c) {
    *p = *before;
    int d = MOVE_FROM(c), a = MOVE_TO(c), t = before->turn, x = p->b[d], taken = p->b[a];
    uint64_t k = p->key ^ z_castling[p->castling] ^ z_turn;
    if (ep_matters(before)) k ^= z_ep[before->ep];
    k ^= z_piece[x + 6][d];
    if (taken) k ^= z_piece[taken + 6][a];
    int placed = MOVE_PROMO(c) ? MOVE_PROMO(c) * t : x;
    p->b[d] = 0; p->b[a] = placed;
    k ^= z_piece[placed + 6][a];
    p->halfmove = taken || x * t == PAWN ? 0 : before->halfmove < 250 ? before->halfmove + 1 : 250;
    p->ep = -1;
    if (x * t == PAWN) {
        if (a == before->ep) { p->b[a - 16 * t] = 0; k ^= z_piece[-PAWN * t + 6][a - 16 * t]; }
        if (abs(a - d) == 32) p->ep = (a + d) / 2;
    } else if (x * t == KING) {
        p->kings[t < 0] = a;
        if (abs(a - d) == 2) {
            int td = a > d ? d + 3 : d - 4, ta = (a + d) / 2;
            p->b[ta] = ROOK * t; p->b[td] = 0;
            k ^= z_piece[ROOK * t + 6][ta] ^ z_piece[ROOK * t + 6][td];
        }
    }
    p->castling &= ~(rights_lost(d) | rights_lost(a));
    p->turn = -t;
    if (attacked(p, p->kings[t < 0], -t)) return 0;
    k ^= z_castling[p->castling];
    if (ep_matters(p)) k ^= z_ep[p->ep];
    p->key = k;
    return 1;
}

int legal_moves(const Position *p, Move *l) {
    Move all[256];
    Position q;
    int n = generate(p, all, 0), m = 0;
    for (int i = 0; i < n; i++) if (make_move(p, &q, all[i])) l[m++] = all[i];
    return m;
}

int insufficient_material(const Position *p) {
    int minors = 0;
    for (int s = 0; s < 120; s++) {
        int x = ON_BOARD(s) ? abs(p->b[s]) : 0;
        if (x == KNIGHT || x == BISHOP) minors++;
        else if (x && x != KING) return 0;
    }
    return minors <= 1;
}

void move_to_uci(Move c, char *t) {
    int d = MOVE_FROM(c), a = MOVE_TO(c);
    sprintf(t, "%c%d%c%d", 'a' + (d & 7), (d >> 4) + 1, 'a' + (a & 7), (a >> 4) + 1);
    if (MOVE_PROMO(c)) { t[4] = "  nbrq"[MOVE_PROMO(c)]; t[5] = 0; }
}

Move move_from_uci(const Position *p, const char *t) {
    Move l[256];
    char u[8];
    int n = legal_moves(p, l);
    for (int i = 0; i < n; i++) { move_to_uci(l[i], u); if (!strcmp(u, t)) return l[i]; }
    return 0;
}

void move_to_san(const Position *p, Move c, char *t) {
    int d = MOVE_FROM(c), a = MOVE_TO(c), x = abs(p->b[d]);
    const char letters[] = "  NBRQK";
    if (x == KING && abs(a - d) == 2) t += sprintf(t, a > d ? "O-O" : "O-O-O");
    else {
        int capture = p->b[a] || (x == PAWN && a == p->ep);
        if (x == PAWN) { if (capture) *t++ = 'a' + (d & 7); }
        else {
            Move l[256];
            int n = legal_moves(p, l), ambiguous = 0, same_file = 0, same_rank = 0;
            for (int i = 0; i < n; i++) {
                int e = MOVE_FROM(l[i]);
                if (MOVE_TO(l[i]) != a || e == d || p->b[e] != p->b[d]) continue;
                ambiguous = 1; same_file |= (e & 7) == (d & 7); same_rank |= e >> 4 == d >> 4;
            }
            *t++ = letters[x];
            if (ambiguous && (!same_file || same_rank)) *t++ = 'a' + (d & 7);
            if (ambiguous && same_file) *t++ = '1' + (d >> 4);
        }
        if (capture) *t++ = 'x';
        *t++ = 'a' + (a & 7); *t++ = '1' + (a >> 4);
        if (MOVE_PROMO(c)) { *t++ = '='; *t++ = letters[MOVE_PROMO(c)]; }
    }
    Position q;
    Move l[256];
    if (make_move(p, &q, c) && in_check(&q)) *t++ = legal_moves(&q, l) ? '+' : '#';
    *t = 0;
}

// ---- Search ----
#define MATE 30000
#define INF 32000
#define PLY_MAX 90
typedef struct { uint64_t key; int move; short score; signed char depth, bound; } Entry; // bound: 1 exact, 2 lower, 3 upper
#define TT_SIZE (1 << 18)
static Entry *tt;
static Move killers[PLY_MAX + 2][2];
static int history[13][128];
static uint64_t path[1200];
static int path_len;
static double deadline;
static jmp_buf time_up;
long engine_nodes;
int engine_depth, engine_score;

static double clock_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void count_node(void) { if (!(++engine_nodes & 2047) && clock_now() > deadline) longjmp(time_up, 1); }

static int evaluate(const Position *p) {
    int mid = 0, end = 0, phase = 0, bishops[2] = { 0, 0 };
    unsigned char pawns[2][10] = { { 0 } };
    for (int s = 0; s < 120; s++) {
        if (!ON_BOARD(s)) { s += 7; continue; }
        if (abs(p->b[s]) == PAWN) pawns[p->b[s] < 0][(s & 7) + 1]++;
    }
    for (int s = 0; s < 120; s++) {
        if (!ON_BOARD(s)) { s += 7; continue; }
        int x = p->b[s];
        if (!x) continue;
        int t = x > 0 ? 1 : -1, g = abs(x), c = s & 7, r = s >> 4, sq64 = (t > 0 ? 7 - r : r) * 8 + c;
        int v = PIECE_VALUE[g] + SQUARE_BONUS[g][sq64], f = g == KING ? KING_ENDGAME[sq64] : v;
        const unsigned char *mine = pawns[t < 0], *theirs = pawns[t > 0];
        if (g == PAWN) {
            if (mine[c + 1] > 1) { v -= 8; f -= 15; }
            if (!mine[c] && !mine[c + 2]) { v -= 12; f -= 15; }
            int passed = 1, advance = t > 0 ? r : 7 - r;
            for (int rr = r + t; rr > 0 && rr < 7 && passed; rr += t)
                for (int cc = c - 1; cc <= c + 1; cc++)
                    if (cc >= 0 && cc < 8 && p->b[cc + 16 * rr] == -PAWN * t) passed = 0;
            if (passed) { v += advance * advance * 2; f += advance * advance * 5; }
        } else if (g == ROOK && !mine[c + 1]) { v += theirs[c + 1] ? 10 : 20; f += 10; }
        else if (g == KING) { for (int i = 0; i < 3; i++) if (!mine[c + i]) v -= 15; }
        if (g == BISHOP) bishops[t < 0]++;
        if (g == BISHOP || g == ROOK || g == QUEEN) { // mobility
            int m = 0;
            for (int i = g == ROOK ? 4 : 0; i < (g == BISHOP ? 4 : 8); i++)
                for (int a = s + DIRS[i]; ON_BOARD(a); a += DIRS[i]) { m++; if (p->b[a]) break; }
            v += g == QUEEN ? m : 3 * m; f += 2 * m;
        }
        phase += g == QUEEN ? 4 : g == ROOK ? 2 : g == KNIGHT || g == BISHOP ? 1 : 0;
        mid += t * v; end += t * f;
    }
    int pair = (bishops[0] > 1) * 30 - (bishops[1] > 1) * 30;
    mid += pair; end += pair;
    if (phase > 24) phase = 24;
    return (mid * phase + end * (24 - phase)) / 24 * p->turn + 8;
}

static void order_moves(const Position *p, const Move *l, int *order, int n, Move first, int ply) {
    for (int i = 0; i < n; i++) {
        int c = l[i], taken = abs(p->b[MOVE_TO(c)]);
        order[i] = c == first ? 1 << 30 : taken ? (1 << 28) + PIECE_VALUE[taken] * 16 - PIECE_VALUE[abs(p->b[MOVE_FROM(c)])]
            : MOVE_PROMO(c) == QUEEN ? 1 << 27 : c == killers[ply][0] ? (1 << 26) + 1 : c == killers[ply][1] ? 1 << 26
            : history[p->b[MOVE_FROM(c)] + 6][MOVE_TO(c)];
    }
}

static Move pick_next(Move *l, int *order, int i, int n) {
    int m = i;
    for (int j = i + 1; j < n; j++) if (order[j] > order[m]) m = j;
    int c = l[m], v = order[m];
    l[m] = l[i]; order[m] = order[i]; l[i] = c; order[i] = v;
    return c;
}

static int captures(const Position *p, int alpha, int beta, int ply) {
    count_node();
    int stand_pat = evaluate(p);
    if (stand_pat >= beta || ply >= PLY_MAX) return stand_pat;
    if (stand_pat > alpha) alpha = stand_pat;
    Move l[256];
    int order[256], n = generate(p, l, 1);
    order_moves(p, l, order, n, 0, ply);
    for (int i = 0; i < n; i++) {
        Position q;
        Move c = pick_next(l, order, i, n);
        if (!MOVE_PROMO(c) && stand_pat + PIECE_VALUE[abs(p->b[MOVE_TO(c)])] + 200 < alpha && p->b[MOVE_TO(c)]) continue;
        if (!make_move(p, &q, c)) continue;
        int s = -captures(&q, -beta, -alpha, ply + 1);
        if (s >= beta) return s;
        if (s > alpha) alpha = s;
    }
    return alpha;
}

static int repeated(const Position *p) {
    for (int i = path_len - 2, vus = 0; i >= 0 && vus <= p->halfmove; i--, vus++) if (path[i] == p->key) return 1;
    return 0;
}

static int search(const Position *p, int depth, int alpha, int beta, int ply, int null_ok) {
    if (p->halfmove >= 100 || repeated(p) || insufficient_material(p)) return 0;
    int check = in_check(p);
    if (check) depth++;
    if (depth <= 0 || ply >= PLY_MAX) return captures(p, alpha, beta, ply);
    count_node();
    Entry *e = &tt[p->key & (TT_SIZE - 1)];
    Move first = 0;
    if (e->key == p->key) {
        first = e->move;
        if (e->depth >= depth) {
            int s = e->score;
            if (s > MATE - 500) s -= ply; else if (s < 500 - MATE) s += ply;
            if (e->bound == 1 || (e->bound == 2 && s >= beta) || (e->bound == 3 && s <= alpha)) return s;
        }
    }
    if (null_ok && !check && depth >= 3 && beta < MATE - 500) { // null move, except in pawn endings
        int pieces = 0;
        for (int s = 0; s < 120; s++) if (ON_BOARD(s) && p->b[s] * p->turn > PAWN && p->b[s] * p->turn < KING) pieces++;
        if (pieces > 1 && evaluate(p) >= beta) {
            Position q = *p;
            q.turn = -q.turn; q.ep = -1; q.key = compute_key(&q);
            path[path_len++] = q.key;
            int s = -search(&q, depth - 3, -beta, 1 - beta, ply + 1, 0);
            path_len--;
            if (s >= beta) return s > MATE - 500 ? beta : s;
        }
    }
    Move l[256], best = 0;
    int order[256], n = generate(p, l, 0), legal = 0, alpha0 = alpha, top = -INF;
    order_moves(p, l, order, n, first, ply);
    for (int i = 0; i < n; i++) {
        Position q;
        Move c = pick_next(l, order, i, n);
        if (!make_move(p, &q, c)) continue;
        legal++;
        int quiet = !p->b[MOVE_TO(c)] && !MOVE_PROMO(c), s;
        path[path_len++] = q.key;
        if (legal == 1) s = -search(&q, depth - 1, -beta, -alpha, ply + 1, 1);
        else {
            int reduction = quiet && legal > 4 && depth >= 3 && !check ? 1 + (legal > 12) : 0;
            s = -search(&q, depth - 1 - reduction, -alpha - 1, -alpha, ply + 1, 1);
            if (s > alpha && (reduction || s < beta)) s = -search(&q, depth - 1, -beta, -alpha, ply + 1, 1);
        }
        path_len--;
        if (s > top) { top = s; best = c; }
        if (s > alpha) alpha = s;
        if (alpha >= beta) {
            if (quiet) {
                if (killers[ply][0] != c) { killers[ply][1] = killers[ply][0]; killers[ply][0] = c; }
                int *h = &history[p->b[MOVE_FROM(c)] + 6][MOVE_TO(c)];
                if ((*h += depth * depth) > 1 << 24) *h /= 2;
            }
            break;
        }
    }
    if (!legal) return check ? ply - MATE : 0;
    int stored = top > MATE - 500 ? top + ply : top < 500 - MATE ? top - ply : top;
    *e = (Entry){ p->key, best, stored, depth, top >= beta ? 2 : top > alpha0 ? 1 : 3 };
    return top;
}

Move engine_think(const Position *p, const Level *nv, const uint64_t *seen, int n_seen, unsigned seed) {
    static Move l[256], best;
    static int scores[256], jitter[256], n;
    srand(seed);
    n = legal_moves(p, l);
    if (!n) return 0;
    if (rand() % 100 < nv->blunder) return l[rand() % n];
    if (!tt) tt = malloc(sizeof(Entry) * TT_SIZE);
    if (!tt) return l[0];
    memset(tt, 0, sizeof(Entry) * TT_SIZE);
    memset(killers, 0, sizeof killers);
    memset(history, 0, sizeof history);
    if (n_seen > 1000) { seen += n_seen - 1000; n_seen = 1000; }
    memcpy(path, seen, sizeof *seen * n_seen);
    path_len = n_seen;
    if (!path_len || path[path_len - 1] != p->key) path[path_len++] = p->key;
    int base = path_len;
    for (int i = n - 1; i > 0; i--) { int j = rand() % (i + 1); Move c = l[i]; l[i] = l[j]; l[j] = c; }
    for (int i = 0; i < n; i++) jitter[i] = nv->noise ? rand() % nv->noise : 0;
    best = l[0];
    engine_nodes = 0; engine_depth = 0; engine_score = 0;
    deadline = clock_now() + nv->seconds;
    if (setjmp(time_up)) { path_len = base; return best; }
    for (int depth = 1; depth <= nv->depth; depth++) {
        int alpha = -INF, best_i = 0;
        for (int i = 0; i < n; i++) {
            Position q;
            make_move(p, &q, l[i]);
            path[path_len++] = q.key;
            int s;
            if (nv->noise) s = -search(&q, depth - 1, -INF, INF, 1, 1);
            else {
                s = i ? -search(&q, depth - 1, -alpha - 1, -alpha, 1, 1) : INF;
                if (s > alpha) s = -search(&q, depth - 1, -INF, -alpha, 1, 1);
            }
            path_len--;
            if (abs(s) < MATE - 500) s += jitter[i];
            scores[i] = s;
            // A better move found before time runs out counts already, except in the first iteration.
            if (s > alpha) { alpha = s; best_i = i; if (!nv->noise && depth > 1) best = l[i]; }
        }
        best = l[best_i];
        int b = jitter[best_i];
        for (int i = best_i; i > 0; i--) { l[i] = l[i - 1]; jitter[i] = jitter[i - 1]; }
        l[0] = best; jitter[0] = b;
        engine_depth = depth; engine_score = alpha;
        if (abs(alpha) > MATE - 500 || (n == 1 && depth > 3) || clock_now() > deadline - nv->seconds / 2) break;
    }
    return best;
}
