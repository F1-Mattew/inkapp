// Règles des échecs et bots. Aucun affichage ici.
#ifndef MOTEUR_H
#define MOTEUR_H
#include <stdint.h>

// Case = colonne + 16 * rangée (a1 = 0, h8 = 119). Pièces positives pour les blancs, négatives pour les noirs.
enum { PION = 1, CAVALIER, FOU, TOUR, DAME, ROI };
typedef struct {
    signed char b[128];
    signed char trait;      // 1 : blancs, -1 : noirs
    signed char passant;    // case de prise en passant, ou -1
    unsigned char roques;   // 1 = K, 2 = Q, 4 = k, 8 = q
    unsigned char calmes;   // demi-coups sans prise ni pion
    unsigned char rois[2];  // blancs, noirs
    uint64_t cle;
} Position;
typedef int Coup;           // départ | arrivée << 7 | promotion << 14 ; 0 = aucun
#define DEPART(c) ((c) & 127)
#define ARRIVEE(c) ((c) >> 7 & 127)
#define PROMOTION(c) ((c) >> 14)
#define SUR(s) (!((s) & 0x88))

typedef struct { const char *nom; int profondeur, hasard, gaffe; double secondes; } Niveau;
extern const Niveau NIVEAUX[];
#define NB_NIVEAUX 6

void position_initiale(Position *p);
int lire_fen(Position *p, const char *fen);
int coups_legaux(const Position *p, Coup *liste); // au plus 256
int jouer(const Position *avant, Position *apres, Coup c); // 0 si le roi reste en échec
int en_echec(const Position *p);
int materiel_insuffisant(const Position *p);
void coup_texte(Coup c, char *t);                 // "e2e4", "e7e8q"
Coup texte_coup(const Position *p, const char *t); // 0 si illégal
void notation(const Position *p, Coup c, char *t); // "Cf3", "exd5", "O-O", "Dh5#"

// passe : clés des positions déjà vues dans la partie.
Coup reflechir(const Position *p, const Niveau *n, const uint64_t *passe, int nb_passe, unsigned graine);
extern long moteur_noeuds;
extern int moteur_profondeur, moteur_score;
#endif
