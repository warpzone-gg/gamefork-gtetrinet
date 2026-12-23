/*
 * gtetrinet-ng — one headless bot match: the real server and one real client per seat over
 * loopback, driven in simulated time as fast as the machine goes (no window, sound or sleep).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef TN_SELFPLAY_H
#define TN_SELFPLAY_H

#include <stdint.h>
#include "tn_bot.h"

#define TN_SELFPLAY_MAX_MS (15 * 60 * 1000)   /* a match still running then ends in a tie */

typedef struct tn_selfplay_result {
    unsigned ranks[TN_MAX_SLOTS];   /* per seat: 0 = first, equal = tie */
    long sim_ms;                    /* simulated play time */
    unsigned lines[TN_MAX_SLOTS];   /* lines cleared per seat */
    int timed_out;
} tn_selfplay_result;

/* Plays one match of n bots (2..12). scenario 0 = classic 1.13 rules, 1 = TetriNET 2 rules.
 * 0 on success, -1 if it could not run (no loopback, a seat never got in). */
int tn_selfplay_match(const tn_bot_params *const *seats, int n, uint64_t seed, int scenario, tn_selfplay_result *out);

#endif
