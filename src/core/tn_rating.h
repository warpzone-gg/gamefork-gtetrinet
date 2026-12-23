/*
 * gtetrinet-ng — bot ratings from self-play: OpenSkill (Weng–Lin Plackett–Luce), the self-play
 * schedule and the difficulty ladder, ported from the Warpzone kit's bots module (the same
 * model, defaults, seeds and JSON files: bots/registry.json, bots/ratings.json), since the game
 * links only the kit's C library, which has no bots API.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef TN_RATING_H
#define TN_RATING_H

#include <stdint.h>

#define TN_RATING_MU 25.0
#define TN_RATING_SIGMA (25.0 / 3.0)
#define TN_RATING_BETA (TN_RATING_SIGMA / 2.0)
#define TN_RATING_KAPPA 0.0001
#define TN_RATING_TAU (25.0 / 300.0)

typedef struct tn_rating { double mu, sigma; } tn_rating;

tn_rating tn_rating_default(void);
/* mu - 3 sigma: what ladders sort by */
double tn_rating_ordinal(tn_rating r);
/* Elo-like: 1500 + 40 * ordinal */
long tn_rating_display(tn_rating r);

/* One match between n players (one per team): ranks[i] is player i's place, 0 = first, equal =
 * tie. Updates r in place; tau = 0 leaves out the dynamics. n <= 64. */
void tn_rating_rate(tn_rating *r, const unsigned *ranks, int n, double tau);

/* SplitMix64 and the kit's per-match seed */
uint64_t tn_splitmix(uint64_t *state);
uint64_t tn_splitmix_below(uint64_t *state, uint64_t n);
uint64_t tn_seed_for(uint64_t base, uint64_t index);

/* A rating book: ratings and games per bot id. */
#define TN_BOOK_MAX 64
typedef struct tn_book_entry { char id[32]; tn_rating r; uint64_t games; } tn_book_entry;
typedef struct tn_book { tn_book_entry e[TN_BOOK_MAX]; int n; uint64_t matches; } tn_book;

tn_rating tn_book_get(const tn_book *b, const char *id);
uint64_t tn_book_games(const tn_book *b, const char *id);
/* Records one free-for-all match; ids[i] placed ranks[i]. */
void tn_book_record(tn_book *b, const char *const *ids, const unsigned *ranks, int n);
/* JSON in the kit's RatingBook format. Load: 0 ok (a missing file is an empty book), -1 error. */
int tn_book_load(tn_book *b, const char *path);
int tn_book_save(const tn_book *b, const char *path);

/* The kit's SelfPlay::schedule for free-for-all: bots[] by id, seats per match; writes count
 * matches of seats ids each (indices into bots) to out[count * seats] and their seeds. */
void tn_selfplay_schedule(uint64_t base_seed, uint64_t round, const char *const *bots, int nbots,
                          const tn_book *book, int seats, int count, int *out, uint64_t *seeds);

#endif
