/*
 * gtetrinet-ng — a simple computer player: picks the placement with the best heuristic
 * score (low stack, few holes, lines cleared) and uses specials on the strongest opponent.
 * Used by the lobby, the demo/screenshot mode and the tests. The offered strengths are a roster
 * of parameter sets whose ratings come from headless self-play (tools/selfplay, docs/BOTS.md).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef TN_BOT_H
#define TN_BOT_H

#include "tn_client.h"

/* What makes one bot differ from another. */
typedef struct tn_bot_params {
    int think_ms;        /* time between moves; smaller is stronger */
    int mistake_pct;     /* chance a piece goes somewhere other than the best place */
    /* placement score: weights of the summed column heights, lines cleared, holes and
     * bumpiness (all subtracted but lines), and of the deepest well kept open */
    int w_height, w_lines, w_holes, w_bump, w_well;
    /* specials: helpful ones go on ourselves above this stack height; harmful ones wait until
     * this many are in the inventory (1: at once) */
    int sp_self, sp_hoard;
} tn_bot_params;

typedef struct tn_bot {
    int think_ms;
    int timer;
    int goal_x, goal_orient, have_goal, piece_serial;
    int last_block, last_by;
    int mistake_pct;
    int w_height, w_lines, w_holes, w_bump, w_well;
    int sp_self, sp_hoard;
    unsigned rng;
} tn_bot;

/* The strengths offered in the lobby. The numbers are what settings and the sync JSON store
 * (0..2 since 0.1.11, so they keep their meaning for older versions); tn_bot_order() gives them
 * by rating. */
enum tn_bot_level {
    TN_BOT_EASY, TN_BOT_NORMAL, TN_BOT_HARD, TN_BOT_BEGINNER, TN_BOT_SKILLED, TN_BOT_EXPERT,
    TN_BOT_LEVELS
};

typedef struct tn_bot_profile {
    const char *id;      /* stable: settings.ini, bots/ratings.json */
    const char *name;    /* English; the game translates it */
    tn_bot_params p;
} tn_bot_profile;

extern const tn_bot_profile tn_bot_roster[TN_BOT_LEVELS];

/* The self-play rating of a level (Elo-like display value, 1500 = an unrated bot's mean),
 * and how many training games it rests on; 0 games: not rated. */
int tn_bot_rating(int level, int *games);
/* The levels sorted by rating, weakest first. */
void tn_bot_order(int order[TN_BOT_LEVELS]);
/* The next stronger level (after the strongest: the weakest). */
int tn_bot_next_level(int level);
/* Level of a roster id, -1 if unknown. */
int tn_bot_level_of(const char *id);

void tn_bot_init(tn_bot *b, int think_ms);
void tn_bot_init_params(tn_bot *b, const tn_bot_params *p, unsigned seed);
/* A lobby opponent: parameters of the roster entry; seed varies the mistakes. */
void tn_bot_init_level(tn_bot *b, int level, unsigned seed);
void tn_bot_update(tn_bot *b, tn_client *c, int dt_ms);

#endif
