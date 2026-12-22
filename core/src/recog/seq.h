/*
 * seq.h - line recogniser: a small neural network reads a whole line of
 * strokes at once and writes its tokens (LaTeX for formulas, characters for
 * text), with no separate segmentation step.
 *
 *   ink features (seq_features) -> 2 convolutions -> bidirectional LSTM
 *   -> one score per token and per time step -> CTC decoding
 *
 * Trained offline with tools/seqrec/ (formulas: Google's MathWriting; text:
 * French and English lines made from real handwritten letters), stored as an
 * int8 .seq file (layout in tools/seqrec/export_seq.py) that is loaded at run
 * time from the models/ folder. The preprocessing must match
 * tools/seqrec/ink.py exactly.
 */
#ifndef MB_RECOG_SEQ_H
#define MB_RECOG_SEQ_H

#include "recog.h"

#define SEQ_NFEAT 4

typedef struct SeqModel SeqModel;
typedef struct Lexicon  Lexicon;

/* Features of an ink in writing order: malloc'ed (*n x SEQ_NFEAT). */
float *seq_features(const RStroke *s, int ns, int *n);

SeqModel   *seq_load(const char *path); /* NULL if missing or invalid */
void        seq_free(SeqModel *m);
int         seq_vocab(const SeqModel *m); /* tokens, the blank (0) included */
const char *seq_token(const SeqModel *m, int k);
bool        seq_is_text(const SeqModel *m);

/* Log-probabilities, malloc'ed (*tout x seq_vocab). */
float *seq_run(const SeqModel *m, const float *feat, int n, int *tout);
/* How many runs fell back from ExecuTorch to the C network (0 without it). */
int seq_et_fallbacks(void);

/* Best path decoding, tokens joined into a LaTeX string (malloc'ed). */
char *seq_decode_latex(const SeqModel *m, const float *lp, int t);

/* Word list: lines "word count", lower case. Several files can be added to
 * one lexicon; `boost` is added to the log-frequency of that file's words. */
Lexicon *lex_new(void);
bool     lex_add_file(Lexicon *lx, const char *path, float boost);
int      lex_words(const Lexicon *lx);
void     lex_free(Lexicon *lx);

/* Beam search for text, favouring words of the lexicon (may be NULL). */
char *seq_decode_text(const SeqModel *m, const float *lp, int t, const Lexicon *lx);

#endif
