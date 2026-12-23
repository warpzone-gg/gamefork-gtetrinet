/*
 * gtetrinet-ng — achievements (Warpzone kit, docs/kit.md#achievements): our own TetriNET
 * achievements, earned per seat on the seat's Warpzone account, offline too. The ids, points
 * and scopes are those of packaging/warpzone/gtetrinet-ng.toml's [[achievements]]; names and
 * descriptions are translated through i18n.c (test_achieve checks both agree). Icons are our
 * own, 4x4 TetriNET cells. Computer-played seats, guests and demos earn nothing.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GTN_ACHIEVE_H
#define GTN_ACHIEVE_H

#include "app.h"

enum gtn_ach {
    ACH_FIRST_GAME, ACH_FIRST_WIN, ACH_TETRIS, ACH_SPECIAL, ACH_IMMUNE, ACH_LINES_50,
    ACH_UNDER_FIRE, ACH_FULL_HOUSE, ACH_MACHINE, ACH_TEAM_WIN, ACH_TEN_WINS, ACH_COUCH,
    ACH_COUNT
};

typedef struct gtn_ach_def {
    const char *id;          /* descriptor id */
    const char *name, *desc; /* English, the i18n keys */
    int points;
    const char *scope;       /* "player" or "group" */
    const char *icon;        /* 16 TetriNET field characters, rows top to bottom ('0' empty) */
} gtn_ach_def;
extern const gtn_ach_def gtn_ach_defs[ACH_COUNT];

/* The decision, without I/O: which achievements (bit per enum gtn_ach) a seat has earned now.
 * ended: the game is over; won: the seat (or its team) won it; total_wins: the account's wins
 * counted so far, this game included. */
unsigned gtn_ach_check(const gtn_ach_game *g, const tn_events *ev, int lines, int ended, int won, int total_wins);

/* main.c: a game started (every seat takes its snapshot), every frame of it, and its end
 * (after the progress was counted) */
void gtn_ach_game_start(gtn_app *a);
void gtn_ach_frame(gtn_app *a);
void gtn_ach_game_end(gtn_app *a);
void gtn_ach_set_enabled(int on);   /* demos and artwork: off */
/* At quit: lets an unlock of the last moments finish sending (up to 2 s; what is not sent stays
 * in the journal for the next run or the launcher). */
void gtn_ach_quit(void);

/* Unlocks on an account; 1 when it is new here (a toast is queued with who's name). */
int gtn_ach_unlock(const char *acc, const char *who, enum gtn_ach id);
/* tests: unlocks go here instead of Warpzone (return as wz_achievement_unlock) */
extern int (*gtn_ach_hook)(const char *acc, const char *id);

/* the account's achievements on this machine, bit per enum gtn_ach (cached for a moment) */
unsigned gtn_ach_earned(const char *acc);

/* toasts: the newest unlocks, shown one after another */
typedef struct gtn_ach_toast { char who[TN_NICK_MAX]; int ach; int ms; } gtn_ach_toast;
const gtn_ach_toast *gtn_ach_toast_current(void);
void gtn_ach_tick(int dt_ms);
int gtn_ach_toasts_pending(void);
void gtn_ach_toasts_clear(void);

#endif
