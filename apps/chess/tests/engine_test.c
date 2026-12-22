#include "../src/engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int failures;
static void expect(const char *name, int ok) { if (!ok) failures++; printf("%s %s\n", ok ? "ok  " : "FAIL", name); }
static long perft(const Position *p, int d) {
    Move l[256]; int n = legal_moves(p, l); if (d == 1) return n;
    long t = 0; for (int i = 0; i < n; i++) { Position q; make_move(p, &q, l[i]); t += perft(&q, d - 1); } return t;
}
static void play_games(int a, int b, int count) { // level a against level b, with less time
    int won = 0, draws = 0, lost = 0;
    for (int k = 0; k < count; k++) {
        Position p; uint64_t keys[700]; int n = 0, result = 0; position_start(&p); keys[n++] = p.key;
        while (n < 400) {
            Move l[256]; int m = legal_moves(&p, l), rep = 0;
            for (int i = 0; i < n; i++) rep += keys[i] == p.key;
            if (!m) { result = in_check(&p) ? -p.turn : 0; break; }
            if (rep >= 3 || p.halfmove >= 100 || insufficient_material(&p)) break;
            Level v = LEVELS[(p.turn > 0) == (k % 2) ? a : b]; v.seconds /= 40;
            Move c = engine_think(&p, &v, keys, n, rand()); int ok = 0;
            for (int i = 0; i < m; i++) ok |= l[i] == c;
            if (!ok) { expect("illegal move from the bot", 0); return; }
            Position q; make_move(&p, &q, c); p = q; keys[n++] = p.key;
        }
        int mine = k % 2 ? 1 : -1; if (!result) draws++; else if (result == mine) won++; else lost++;
    }
    printf("%s vs %s: %d won, %d drawn, %d lost\n", LEVELS[a].name, LEVELS[b].name, won, draws, lost);
}
int main(int argc, char **argv) {
    if (argc == 4) { srand(5); play_games(atoi(argv[1]), atoi(argv[2]), atoi(argv[3])); return failures; }
    struct { const char *f; int d; long n; } T[] = {
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609 },
        { "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603 },
        { "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083 },
        { "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333 },
        { "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487 } };
    for (int i = 0; i < 5; i++) { Position p; char t[60]; position_from_fen(&p, T[i].f); long n = perft(&p, T[i].d); sprintf(t, "perft %d: %ld", i + 1, n); expect(t, n == T[i].n); }
    struct { const char *f, *c; } E[] = {
        { "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "Rd8#" },
        { "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", "Qxf7#" },
        { "2rr3k/pp3pp1/1nnqbN1p/3pN3/2pP4/2P3Q1/PPB4P/R4RK1 w - - 0 1", "Qg6" },
        { "1k1r4/pp1b1R2/3q2pp/4p3/2B5/4Q3/PPP2B2/2K5 b - - 0 1", "Qd1+" } };
    for (int i = 0; i < 4; i++) { Position p; char t[16]; position_from_fen(&p, E[i].f); Level v = LEVELS[5]; v.seconds = 4; Move c = engine_think(&p, &v, 0, 0, 1); move_to_san(&p, c, t);
        printf("%s (depth %d, %ld positions) ", t, engine_depth, engine_nodes); expect(E[i].c, !strcmp(t, E[i].c)); }
    Position p; char t[16]; position_from_fen(&p, "4k3/8/8/8/8/8/4K3/R6R w - - 0 1"); move_to_san(&p, move_from_uci(&p, "a1d1"), t); expect(t, !strcmp(t, "Rad1"));
    position_from_fen(&p, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"); move_to_san(&p, move_from_uci(&p, "e1c1"), t); expect(t, !strcmp(t, "O-O-O"));
    position_start(&p); for (int i = 0; i < LEVEL_COUNT; i++) { engine_think(&p, &LEVELS[i], 0, 0, 3); printf("  %s: depth %d, %ld positions\n", LEVELS[i].name, engine_depth, engine_nodes); if (i == 4) break; }
    printf(failures ? "FAILED\n" : "ALL GOOD\n"); return failures;
}
