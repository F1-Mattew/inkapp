// engine.h - chess rules and bots. No drawing here.
#ifndef ENGINE_H
#define ENGINE_H
#include <stdint.h>

// Square = file + 16 * rank (0x88 board: a1 = 0, h8 = 119). White pieces are positive, Black pieces negative.
enum { PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
typedef struct {
    signed char b[128];
    signed char turn;      // 1: White, -1: Black
    signed char ep;    // en passant square, or -1
    unsigned char castling;   // 1 = K, 2 = Q, 4 = k, 8 = q
    unsigned char halfmove;   // half-moves without a capture or a pawn move
    unsigned char kings[2];  // White, Black
    uint64_t key;
} Position;
typedef int Move;           // from | to << 7 | promotion << 14; 0 = none
#define MOVE_FROM(c) ((c) & 127)
#define MOVE_TO(c) ((c) >> 7 & 127)
#define MOVE_PROMO(c) ((c) >> 14)
#define ON_BOARD(s) (!((s) & 0x88))

typedef struct { const char *name; int depth, noise, blunder; double seconds; } Level;
extern const Level LEVELS[];
#define LEVEL_COUNT 6

void position_start(Position *p);
int position_from_fen(Position *p, const char *fen);
int legal_moves(const Position *p, Move *liste); // at most 256
int make_move(const Position *avant, Position *apres, Move c); // 0 if the king is left in check
int in_check(const Position *p);
int insufficient_material(const Position *p);
void move_to_uci(Move c, char *t);                 // "e2e4", "e7e8q"
Move move_from_uci(const Position *p, const char *t); // 0 if illegal
void move_to_san(const Position *p, Move c, char *t); // "Nf3", "exd5", "O-O", "Qh5#"

// seen: keys of the positions already reached in the game (repetitions).
Move engine_think(const Position *p, const Level *n, const uint64_t *seen, int n_seen, unsigned seed);
extern long engine_nodes;
extern int engine_depth, engine_score;
#endif
