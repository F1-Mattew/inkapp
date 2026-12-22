#include "../src/moteur.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int rates;
static void verifier(const char *nom, int ok) { if (!ok) rates++; printf("%s %s\n", ok ? "ok  " : "RATÉ", nom); }
static long perft(const Position *p, int d) {
    Coup l[256]; int n = coups_legaux(p, l); if (d == 1) return n;
    long t = 0; for (int i = 0; i < n; i++) { Position q; jouer(p, &q, l[i]); t += perft(&q, d - 1); } return t;
}
static void partie(int a, int b, int nb) { // a contre b, temps réduit
    int g = 0, nul = 0, pe = 0;
    for (int k = 0; k < nb; k++) {
        Position p; uint64_t cles[700]; int n = 0, res = 0; position_initiale(&p); cles[n++] = p.cle;
        while (n < 400) {
            Coup l[256]; int m = coups_legaux(&p, l), rep = 0;
            for (int i = 0; i < n; i++) rep += cles[i] == p.cle;
            if (!m) { res = en_echec(&p) ? -p.trait : 0; break; }
            if (rep >= 3 || p.calmes >= 100 || materiel_insuffisant(&p)) break;
            Niveau v = NIVEAUX[(p.trait > 0) == (k % 2) ? a : b]; v.secondes /= 40;
            Coup c = reflechir(&p, &v, cles, n, rand()); int ok = 0;
            for (int i = 0; i < m; i++) ok |= l[i] == c;
            if (!ok) { verifier("coup illégal du bot", 0); return; }
            Position q; jouer(&p, &q, c); p = q; cles[n++] = p.cle;
        }
        int moi = k % 2 ? 1 : -1; if (!res) nul++; else if (res == moi) g++; else pe++;
    }
    printf("%s contre %s : %d gagnées, %d nulles, %d perdues\n", NIVEAUX[a].nom, NIVEAUX[b].nom, g, nul, pe);
}
int main(int argc, char **argv) {
    if (argc == 4) { srand(5); partie(atoi(argv[1]), atoi(argv[2]), atoi(argv[3])); return rates; }
    struct { const char *f; int d; long n; } T[] = {
        { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609 },
        { "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603 },
        { "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 11030083 },
        { "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333 },
        { "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487 } };
    for (int i = 0; i < 5; i++) { Position p; char t[60]; lire_fen(&p, T[i].f); long n = perft(&p, T[i].d); sprintf(t, "perft %d : %ld", i + 1, n); verifier(t, n == T[i].n); }
    struct { const char *f, *c; } E[] = {
        { "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "Td8#" },
        { "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", "Dxf7#" },
        { "2rr3k/pp3pp1/1nnqbN1p/3pN3/2pP4/2P3Q1/PPB4P/R4RK1 w - - 0 1", "Dg6" },
        { "1k1r4/pp1b1R2/3q2pp/4p3/2B5/4Q3/PPP2B2/2K5 b - - 0 1", "Dd1+" } };
    for (int i = 0; i < 4; i++) { Position p; char t[16]; lire_fen(&p, E[i].f); Niveau v = NIVEAUX[5]; v.secondes = 4; Coup c = reflechir(&p, &v, 0, 0, 1); notation(&p, c, t);
        printf("%s (prof. %d, %ld positions) ", t, moteur_profondeur, moteur_noeuds); verifier(E[i].c, !strcmp(t, E[i].c)); }
    Position p; char t[16]; lire_fen(&p, "4k3/8/8/8/8/8/4K3/R6R w - - 0 1"); notation(&p, texte_coup(&p, "a1d1"), t); verifier(t, !strcmp(t, "Tad1"));
    lire_fen(&p, "r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"); notation(&p, texte_coup(&p, "e1c1"), t); verifier(t, !strcmp(t, "O-O-O"));
    position_initiale(&p); for (int i = 0; i < NB_NIVEAUX; i++) { reflechir(&p, &NIVEAUX[i], 0, 0, 3); printf("  %s : profondeur %d, %ld positions\n", NIVEAUX[i].nom, moteur_profondeur, moteur_noeuds); if (i == 4) break; }
    printf(rates ? "ÉCHEC\n" : "TOUT EST BON\n"); return rates;
}
