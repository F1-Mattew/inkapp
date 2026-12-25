/*
 * ctc.h - from the scores of a line network to text or LaTeX.
 *
 * A line network gives, at every step, the log-probability of each token
 * (0 is "nothing new"). Several tokens in a row stand for one, so many paths
 * give the same text: the search adds them up, and for text it favours the
 * words of the lexicon.
 */
#ifndef MB_RECOG_CTC_H
#define MB_RECOG_CTC_H

#include <stdbool.h>

typedef struct Lexicon Lexicon;

/* Word list: lines "word count", lower case. Several files can be added to
 * one lexicon; `boost` is added to the log-frequency of that file's words. */
Lexicon *lex_new(void);
bool     lex_add_file(Lexicon *lx, const char *path, float boost);
int      lex_words(const Lexicon *lx);
void     lex_free(Lexicon *lx);
/* What the words of a text add to its score in ctc_search. */
float lex_score(const Lexicon *lx, const char *text);

/* The best readings of t steps x V tokens, best first: up to max malloc'ed
 * strings in out; returns how many. Text: words of the lexicon win (lx may be
 * NULL). LaTeX (lx unused): only well-formed formulas, possibly none. */
int ctc_search(const char *const *tok, int V, const float *lp, int t, const Lexicon *lx, bool latex, char **out, int max);

/* The text that n networks with the same tokens agree on, each with its own
 * number of steps: every one proposes readings, then all score them, and the
 * lexicon adds its word. No space is left before the signs of `tight`.
 * malloc'ed, "" when there is nothing to read. */
typedef struct {
	const float *lp;
	int          steps;
} CtcScores;
char *ctc_agree(const char *const *tok, int V, const CtcScores *r, int n, const Lexicon *lx, const char *tight);

/* Log-probability of the best path that reads exactly this text, -INFINITY
 * if there is none. */
float ctc_score(const char *const *tok, int V, const float *lp, int t, const char *text);

#endif
