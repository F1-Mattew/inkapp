#include "moteur.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

const Niveau NIVEAUX[NB_NIVEAUX] = {
    // profondeur, erreur volontaire (centipions), chance sur 100 de jouer au hasard, temps
    { "Débutant", 1, 120, 30, 2 }, { "Facile", 2, 70, 8, 2 }, { "Moyen", 3, 20, 0, 2 },
    { "Difficile", 5, 0, 0, 2 }, { "Très difficile", 8, 0, 0, 4 }, { "Expert", 40, 0, 0, 10 },
};

static const int VALEUR[7] = { 0, 100, 320, 330, 500, 900, 0 };
static const signed char BONUS[7][64] = { { 0 },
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
static const signed char ROI_FINALE[64] = { -50,-40,-30,-20,-20,-30,-40,-50, -30,-20,-10,0,0,-10,-20,-30, -30,-10,20,30,30,20,-10,-30,
    -30,-10,30,40,40,30,-10,-30, -30,-10,30,40,40,30,-10,-30, -30,-10,20,30,30,20,-10,-30, -30,-30,0,0,0,0,-30,-30, -50,-30,-30,-30,-30,-30,-30,-50 };

static const int SAUTS[8] = { 33, 31, 18, 14, -33, -31, -18, -14 };
static const int DIRS[8] = { 17, 15, -17, -15, 16, 1, -16, -1 }; // 4 diagonales, puis 4 droites

static uint64_t z_piece[13][128], z_passant[128], z_roques[16], z_trait;
static void preparer_cles(void) {
    if (z_trait) return;
    uint64_t s = 0x9E3779B97F4A7C15u;
#define SUIVANT (s ^= s << 13, s ^= s >> 7, s ^= s << 17)
    for (int i = 0; i < 13; i++) for (int j = 0; j < 128; j++) z_piece[i][j] = SUIVANT;
    for (int j = 0; j < 128; j++) z_passant[j] = SUIVANT;
    for (int j = 0; j < 16; j++) z_roques[j] = SUIVANT;
    z_trait = SUIVANT;
}

static int attaquee(const Position *p, int s, int par) {
    int d = s - 16 * par;
    if ((SUR(d - 1) && p->b[d - 1] == PION * par) || (SUR(d + 1) && p->b[d + 1] == PION * par)) return 1;
    for (int i = 0; i < 8; i++) {
        int a = s + SAUTS[i];
        if (SUR(a) && p->b[a] == CAVALIER * par) return 1;
        int glisseur = (i < 4 ? FOU : TOUR) * par;
        a = s + DIRS[i];
        if (SUR(a) && p->b[a] == ROI * par) return 1;
        for (; SUR(a); a += DIRS[i])
            if (p->b[a]) { if (p->b[a] == glisseur || p->b[a] == DAME * par) return 1; break; }
    }
    return 0;
}

int en_echec(const Position *p) { return attaquee(p, p->rois[p->trait < 0], -p->trait); }

// La prise en passant ne compte dans la clé que si un pion peut vraiment la faire.
static int passant_utile(const Position *p) {
    if (p->passant < 0) return 0;
    int d = p->passant - 16 * p->trait;
    return (SUR(d - 1) && p->b[d - 1] == PION * p->trait) || (SUR(d + 1) && p->b[d + 1] == PION * p->trait);
}

static uint64_t calculer_cle(const Position *p) {
    uint64_t k = z_roques[p->roques] ^ (p->trait < 0 ? z_trait : 0);
    for (int s = 0; s < 120; s++) if (SUR(s) && p->b[s]) k ^= z_piece[p->b[s] + 6][s];
    if (passant_utile(p)) k ^= z_passant[p->passant];
    return k;
}

int lire_fen(Position *p, const char *f) {
    preparer_cles();
    memset(p, 0, sizeof *p);
    int c = 0, r = 7;
    for (; *f && *f != ' '; f++) {
        if (*f == '/') { c = 0; r--; continue; }
        if (*f >= '1' && *f <= '8') { c += *f - '0'; continue; }
        const char *noms = "pnbrqk", *q = strchr(noms, *f | 32);
        if (!q || c > 7 || r < 0) return 0;
        int piece = (int)(q - noms) + 1, coul = *f & 32 ? -1 : 1;
        p->b[c + 16 * r] = piece * coul;
        if (piece == ROI) p->rois[coul < 0] = c + 16 * r;
        c++;
    }
    char trait = 'w', roques[8] = "-", passant[8] = "-";
    int calmes = 0;
    sscanf(f, " %c %7s %7s %d", &trait, roques, passant, &calmes);
    p->trait = trait == 'b' ? -1 : 1;
    p->roques = (strchr(roques, 'K') ? 1 : 0) | (strchr(roques, 'Q') ? 2 : 0) | (strchr(roques, 'k') ? 4 : 0) | (strchr(roques, 'q') ? 8 : 0);
    p->passant = passant[0] == '-' ? -1 : passant[0] - 'a' + 16 * (passant[1] - '1');
    p->calmes = calmes;
    p->cle = calculer_cle(p);
    return 1;
}

void position_initiale(Position *p) { lire_fen(p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

#define AJOUTER(d, a, pr) (l[n++] = (d) | (a) << 7 | (pr) << 14)
static int generer(const Position *p, Coup *l, int prises) {
    int n = 0, t = p->trait;
    for (int d = 0; d < 120; d++) {
        if (!SUR(d)) { d += 7; continue; }
        int x = p->b[d] * t;
        if (x <= 0) continue;
        if (x == PION) {
            int a = d + 16 * t, fin = a < 16 || a >= 112;
            if (!p->b[a]) {
                if (fin) for (int pr = DAME; pr >= (prises ? DAME : CAVALIER); pr--) AJOUTER(d, a, pr);
                else if (!prises) {
                    AJOUTER(d, a, 0);
                    if (d >> 4 == (t > 0 ? 1 : 6) && !p->b[a + 16 * t]) AJOUTER(d, a + 16 * t, 0);
                }
            }
            for (int c = -1; c <= 1; c += 2) {
                int v = a + c;
                if (!SUR(v) || (p->b[v] * t >= 0 && v != p->passant)) continue;
                if (fin) for (int pr = DAME; pr >= (prises ? DAME : CAVALIER); pr--) AJOUTER(d, v, pr);
                else AJOUTER(d, v, 0);
            }
        } else if (x == CAVALIER || x == ROI) {
            const int *pas = x == ROI ? DIRS : SAUTS;
            for (int i = 0; i < 8; i++) {
                int a = d + pas[i];
                if (SUR(a) && (p->b[a] * t < 0 || (!p->b[a] && !prises))) AJOUTER(d, a, 0);
            }
            if (x == ROI && !prises) {
                int droits = t > 0 ? p->roques & 3 : p->roques >> 2;
                if (droits && !attaquee(p, d, -t)) {
                    if (droits & 1 && !p->b[d + 1] && !p->b[d + 2] && !attaquee(p, d + 1, -t)) AJOUTER(d, d + 2, 0);
                    if (droits & 2 && !p->b[d - 1] && !p->b[d - 2] && !p->b[d - 3] && !attaquee(p, d - 1, -t)) AJOUTER(d, d - 2, 0);
                }
            }
        } else {
            for (int i = x == TOUR ? 4 : 0; i < (x == FOU ? 4 : 8); i++)
                for (int a = d + DIRS[i]; SUR(a); a += DIRS[i]) {
                    if (p->b[a] * t > 0) break;
                    if (p->b[a] || !prises) AJOUTER(d, a, 0);
                    if (p->b[a]) break;
                }
        }
    }
    return n;
}

static int droits_perdus(int s) {
    switch (s) { case 0: return 2; case 4: return 3; case 7: return 1; case 112: return 8; case 116: return 12; case 119: return 4; }
    return 0;
}

int jouer(const Position *av, Position *p, Coup c) {
    *p = *av;
    int d = DEPART(c), a = ARRIVEE(c), t = av->trait, x = p->b[d], pris = p->b[a];
    uint64_t k = p->cle ^ z_roques[p->roques] ^ z_trait;
    if (passant_utile(av)) k ^= z_passant[av->passant];
    k ^= z_piece[x + 6][d];
    if (pris) k ^= z_piece[pris + 6][a];
    int pose = PROMOTION(c) ? PROMOTION(c) * t : x;
    p->b[d] = 0; p->b[a] = pose;
    k ^= z_piece[pose + 6][a];
    p->calmes = pris || x * t == PION ? 0 : av->calmes < 250 ? av->calmes + 1 : 250;
    p->passant = -1;
    if (x * t == PION) {
        if (a == av->passant) { p->b[a - 16 * t] = 0; k ^= z_piece[-PION * t + 6][a - 16 * t]; }
        if (abs(a - d) == 32) p->passant = (a + d) / 2;
    } else if (x * t == ROI) {
        p->rois[t < 0] = a;
        if (abs(a - d) == 2) {
            int td = a > d ? d + 3 : d - 4, ta = (a + d) / 2;
            p->b[ta] = TOUR * t; p->b[td] = 0;
            k ^= z_piece[TOUR * t + 6][ta] ^ z_piece[TOUR * t + 6][td];
        }
    }
    p->roques &= ~(droits_perdus(d) | droits_perdus(a));
    p->trait = -t;
    if (attaquee(p, p->rois[t < 0], -t)) return 0;
    k ^= z_roques[p->roques];
    if (passant_utile(p)) k ^= z_passant[p->passant];
    p->cle = k;
    return 1;
}

int coups_legaux(const Position *p, Coup *l) {
    Coup tous[256];
    Position q;
    int n = generer(p, tous, 0), m = 0;
    for (int i = 0; i < n; i++) if (jouer(p, &q, tous[i])) l[m++] = tous[i];
    return m;
}

int materiel_insuffisant(const Position *p) {
    int legeres = 0;
    for (int s = 0; s < 120; s++) {
        int x = SUR(s) ? abs(p->b[s]) : 0;
        if (x == CAVALIER || x == FOU) legeres++;
        else if (x && x != ROI) return 0;
    }
    return legeres <= 1;
}

void coup_texte(Coup c, char *t) {
    int d = DEPART(c), a = ARRIVEE(c);
    sprintf(t, "%c%d%c%d", 'a' + (d & 7), (d >> 4) + 1, 'a' + (a & 7), (a >> 4) + 1);
    if (PROMOTION(c)) { t[4] = "  nbrq"[PROMOTION(c)]; t[5] = 0; }
}

Coup texte_coup(const Position *p, const char *t) {
    Coup l[256];
    char u[8];
    int n = coups_legaux(p, l);
    for (int i = 0; i < n; i++) { coup_texte(l[i], u); if (!strcmp(u, t)) return l[i]; }
    return 0;
}

void notation(const Position *p, Coup c, char *t) {
    int d = DEPART(c), a = ARRIVEE(c), x = abs(p->b[d]);
    const char lettres[] = "  CFTDR";
    if (x == ROI && abs(a - d) == 2) t += sprintf(t, a > d ? "O-O" : "O-O-O");
    else {
        int prise = p->b[a] || (x == PION && a == p->passant);
        if (x == PION) { if (prise) *t++ = 'a' + (d & 7); }
        else {
            Coup l[256];
            int n = coups_legaux(p, l), autre = 0, col = 0, ran = 0;
            for (int i = 0; i < n; i++) {
                int e = DEPART(l[i]);
                if (ARRIVEE(l[i]) != a || e == d || p->b[e] != p->b[d]) continue;
                autre = 1; col |= (e & 7) == (d & 7); ran |= e >> 4 == d >> 4;
            }
            *t++ = lettres[x];
            if (autre && (!col || ran)) *t++ = 'a' + (d & 7);
            if (autre && col) *t++ = '1' + (d >> 4);
        }
        if (prise) *t++ = 'x';
        *t++ = 'a' + (a & 7); *t++ = '1' + (a >> 4);
        if (PROMOTION(c)) { *t++ = '='; *t++ = lettres[PROMOTION(c)]; }
    }
    Position q;
    Coup l[256];
    if (jouer(p, &q, c) && en_echec(&q)) *t++ = coups_legaux(&q, l) ? '+' : '#';
    *t = 0;
}

// ---- Recherche ----
#define MAT 30000
#define INFINI 32000
#define PLY_MAX 90
typedef struct { uint64_t cle; int coup; short score; signed char profondeur, genre; } Entree; // genre : 1 exact, 2 au moins, 3 au plus
#define NB_ENTREES (1 << 18)
static Entree *table;
static Coup tueurs[PLY_MAX + 2][2];
static int histoire[13][128];
static uint64_t chemin[1200];
static int nb_chemin;
static double limite;
static jmp_buf temps_ecoule;
long moteur_noeuds;
int moteur_profondeur, moteur_score;

static double horloge(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void compter(void) { if (!(++moteur_noeuds & 2047) && horloge() > limite) longjmp(temps_ecoule, 1); }

static int evaluer(const Position *p) {
    int milieu = 0, finale = 0, phase = 0, fous[2] = { 0, 0 };
    unsigned char pions[2][10] = { { 0 } };
    for (int s = 0; s < 120; s++) {
        if (!SUR(s)) { s += 7; continue; }
        if (abs(p->b[s]) == PION) pions[p->b[s] < 0][(s & 7) + 1]++;
    }
    for (int s = 0; s < 120; s++) {
        if (!SUR(s)) { s += 7; continue; }
        int x = p->b[s];
        if (!x) continue;
        int t = x > 0 ? 1 : -1, g = abs(x), c = s & 7, r = s >> 4, vue = (t > 0 ? 7 - r : r) * 8 + c;
        int v = VALEUR[g] + BONUS[g][vue], f = g == ROI ? ROI_FINALE[vue] : v;
        const unsigned char *moi = pions[t < 0], *lui = pions[t > 0];
        if (g == PION) {
            if (moi[c + 1] > 1) { v -= 8; f -= 15; }
            if (!moi[c] && !moi[c + 2]) { v -= 12; f -= 15; }
            int passe = 1, avance = t > 0 ? r : 7 - r;
            for (int rr = r + t; rr > 0 && rr < 7 && passe; rr += t)
                for (int cc = c - 1; cc <= c + 1; cc++)
                    if (cc >= 0 && cc < 8 && p->b[cc + 16 * rr] == -PION * t) passe = 0;
            if (passe) { v += avance * avance * 2; f += avance * avance * 5; }
        } else if (g == TOUR && !moi[c + 1]) { v += lui[c + 1] ? 10 : 20; f += 10; }
        else if (g == ROI) { for (int i = 0; i < 3; i++) if (!moi[c + i]) v -= 15; }
        if (g == FOU) fous[t < 0]++;
        if (g == FOU || g == TOUR || g == DAME) { // mobilité
            int m = 0;
            for (int i = g == TOUR ? 4 : 0; i < (g == FOU ? 4 : 8); i++)
                for (int a = s + DIRS[i]; SUR(a); a += DIRS[i]) { m++; if (p->b[a]) break; }
            v += g == DAME ? m : 3 * m; f += 2 * m;
        }
        phase += g == DAME ? 4 : g == TOUR ? 2 : g == CAVALIER || g == FOU ? 1 : 0;
        milieu += t * v; finale += t * f;
    }
    int paire = (fous[0] > 1) * 30 - (fous[1] > 1) * 30;
    milieu += paire; finale += paire;
    if (phase > 24) phase = 24;
    return (milieu * phase + finale * (24 - phase)) / 24 * p->trait + 8;
}

static void noter(const Position *p, const Coup *l, int *notes, int n, Coup premier, int ply) {
    for (int i = 0; i < n; i++) {
        int c = l[i], pris = abs(p->b[ARRIVEE(c)]);
        notes[i] = c == premier ? 1 << 30 : pris ? (1 << 28) + VALEUR[pris] * 16 - VALEUR[abs(p->b[DEPART(c)])]
            : PROMOTION(c) == DAME ? 1 << 27 : c == tueurs[ply][0] ? (1 << 26) + 1 : c == tueurs[ply][1] ? 1 << 26
            : histoire[p->b[DEPART(c)] + 6][ARRIVEE(c)];
    }
}

static Coup choisir(Coup *l, int *notes, int i, int n) {
    int m = i;
    for (int j = i + 1; j < n; j++) if (notes[j] > notes[m]) m = j;
    int c = l[m], v = notes[m];
    l[m] = l[i]; notes[m] = notes[i]; l[i] = c; notes[i] = v;
    return c;
}

static int captures(const Position *p, int alpha, int beta, int ply) {
    compter();
    int calme = evaluer(p);
    if (calme >= beta || ply >= PLY_MAX) return calme;
    if (calme > alpha) alpha = calme;
    Coup l[256];
    int notes[256], n = generer(p, l, 1);
    noter(p, l, notes, n, 0, ply);
    for (int i = 0; i < n; i++) {
        Position q;
        Coup c = choisir(l, notes, i, n);
        if (!PROMOTION(c) && calme + VALEUR[abs(p->b[ARRIVEE(c)])] + 200 < alpha && p->b[ARRIVEE(c)]) continue;
        if (!jouer(p, &q, c)) continue;
        int s = -captures(&q, -beta, -alpha, ply + 1);
        if (s >= beta) return s;
        if (s > alpha) alpha = s;
    }
    return alpha;
}

static int repetee(const Position *p) {
    for (int i = nb_chemin - 2, vus = 0; i >= 0 && vus <= p->calmes; i--, vus++) if (chemin[i] == p->cle) return 1;
    return 0;
}

static int chercher(const Position *p, int prof, int alpha, int beta, int ply, int nul_permis) {
    if (p->calmes >= 100 || repetee(p) || materiel_insuffisant(p)) return 0;
    int echec = en_echec(p);
    if (echec) prof++;
    if (prof <= 0 || ply >= PLY_MAX) return captures(p, alpha, beta, ply);
    compter();
    Entree *e = &table[p->cle & (NB_ENTREES - 1)];
    Coup premier = 0;
    if (e->cle == p->cle) {
        premier = e->coup;
        if (e->profondeur >= prof) {
            int s = e->score;
            if (s > MAT - 500) s -= ply; else if (s < 500 - MAT) s += ply;
            if (e->genre == 1 || (e->genre == 2 && s >= beta) || (e->genre == 3 && s <= alpha)) return s;
        }
    }
    if (nul_permis && !echec && prof >= 3 && beta < MAT - 500) { // coup nul, sauf en finale de pions
        int pieces = 0;
        for (int s = 0; s < 120; s++) if (SUR(s) && p->b[s] * p->trait > PION && p->b[s] * p->trait < ROI) pieces++;
        if (pieces > 1 && evaluer(p) >= beta) {
            Position q = *p;
            q.trait = -q.trait; q.passant = -1; q.cle = calculer_cle(&q);
            chemin[nb_chemin++] = q.cle;
            int s = -chercher(&q, prof - 3, -beta, 1 - beta, ply + 1, 0);
            nb_chemin--;
            if (s >= beta) return s > MAT - 500 ? beta : s;
        }
    }
    Coup l[256], meilleur = 0;
    int notes[256], n = generer(p, l, 0), legaux = 0, depart = alpha, top = -INFINI;
    noter(p, l, notes, n, premier, ply);
    for (int i = 0; i < n; i++) {
        Position q;
        Coup c = choisir(l, notes, i, n);
        if (!jouer(p, &q, c)) continue;
        legaux++;
        int calme = !p->b[ARRIVEE(c)] && !PROMOTION(c), s;
        chemin[nb_chemin++] = q.cle;
        if (legaux == 1) s = -chercher(&q, prof - 1, -beta, -alpha, ply + 1, 1);
        else {
            int moins = calme && legaux > 4 && prof >= 3 && !echec ? 1 + (legaux > 12) : 0;
            s = -chercher(&q, prof - 1 - moins, -alpha - 1, -alpha, ply + 1, 1);
            if (s > alpha && (moins || s < beta)) s = -chercher(&q, prof - 1, -beta, -alpha, ply + 1, 1);
        }
        nb_chemin--;
        if (s > top) { top = s; meilleur = c; }
        if (s > alpha) alpha = s;
        if (alpha >= beta) {
            if (calme) {
                if (tueurs[ply][0] != c) { tueurs[ply][1] = tueurs[ply][0]; tueurs[ply][0] = c; }
                int *h = &histoire[p->b[DEPART(c)] + 6][ARRIVEE(c)];
                if ((*h += prof * prof) > 1 << 24) *h /= 2;
            }
            break;
        }
    }
    if (!legaux) return echec ? ply - MAT : 0;
    int garde = top > MAT - 500 ? top + ply : top < 500 - MAT ? top - ply : top;
    *e = (Entree){ p->cle, meilleur, garde, prof, top >= beta ? 2 : top > depart ? 1 : 3 };
    return top;
}

Coup reflechir(const Position *p, const Niveau *nv, const uint64_t *passe, int nb_passe, unsigned graine) {
    static Coup l[256], meilleur;
    static int scores[256], bruit[256], n;
    srand(graine);
    n = coups_legaux(p, l);
    if (!n) return 0;
    if (rand() % 100 < nv->gaffe) return l[rand() % n];
    if (!table) table = malloc(sizeof(Entree) * NB_ENTREES);
    if (!table) return l[0];
    memset(table, 0, sizeof(Entree) * NB_ENTREES);
    memset(tueurs, 0, sizeof tueurs);
    memset(histoire, 0, sizeof histoire);
    if (nb_passe > 1000) { passe += nb_passe - 1000; nb_passe = 1000; }
    memcpy(chemin, passe, sizeof *passe * nb_passe);
    nb_chemin = nb_passe;
    if (!nb_chemin || chemin[nb_chemin - 1] != p->cle) chemin[nb_chemin++] = p->cle;
    int base = nb_chemin;
    for (int i = n - 1; i > 0; i--) { int j = rand() % (i + 1); Coup c = l[i]; l[i] = l[j]; l[j] = c; }
    for (int i = 0; i < n; i++) bruit[i] = nv->hasard ? rand() % nv->hasard : 0;
    meilleur = l[0];
    moteur_noeuds = 0; moteur_profondeur = 0; moteur_score = 0;
    limite = horloge() + nv->secondes;
    if (setjmp(temps_ecoule)) { nb_chemin = base; return meilleur; }
    for (int prof = 1; prof <= nv->profondeur; prof++) {
        int alpha = -INFINI, mieux = 0;
        for (int i = 0; i < n; i++) {
            Position q;
            jouer(p, &q, l[i]);
            chemin[nb_chemin++] = q.cle;
            int s;
            if (nv->hasard) s = -chercher(&q, prof - 1, -INFINI, INFINI, 1, 1);
            else {
                s = i ? -chercher(&q, prof - 1, -alpha - 1, -alpha, 1, 1) : INFINI;
                if (s > alpha) s = -chercher(&q, prof - 1, -INFINI, -alpha, 1, 1);
            }
            nb_chemin--;
            if (abs(s) < MAT - 500) s += bruit[i];
            scores[i] = s;
            // Un coup meilleur trouvé avant la fin du temps compte déjà, sauf au premier tour.
            if (s > alpha) { alpha = s; mieux = i; if (!nv->hasard && prof > 1) meilleur = l[i]; }
        }
        meilleur = l[mieux];
        int b = bruit[mieux];
        for (int i = mieux; i > 0; i--) { l[i] = l[i - 1]; bruit[i] = bruit[i - 1]; }
        l[0] = meilleur; bruit[0] = b;
        moteur_profondeur = prof; moteur_score = alpha;
        if (abs(alpha) > MAT - 500 || (n == 1 && prof > 3) || horloge() > limite - nv->secondes / 2) break;
    }
    return meilleur;
}
