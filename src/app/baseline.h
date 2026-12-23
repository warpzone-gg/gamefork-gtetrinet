/*
 * gtetrinet-ng — the Warpzone baseline (docs/warpzone-game.md of the platform): the common
 * settings of all games, controller glyphs that follow the input in use, one Warpzone account
 * per seat with its player settings, progress and settings synced to the account, and the warp
 * state ("play again with the same settings"). Builds without libwarpzone keep keycap hints
 * drawn by the game and leave the rest out.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GTN_BASELINE_H
#define GTN_BASELINE_H

#include "app.h"
#include "render.h"

/* ---- common settings (the launcher's, for every game) */
typedef struct gtn_common {
    int have;                /* read from Warpzone's settings.json (or its defaults) */
    int display;             /* 0 windowed, 1 borderless fullscreen, 2 fullscreen */
    int w, h;                /* 0: the desktop size */
    float effects;           /* amplitude 0..1, master x effects */
    char lang[16];           /* "auto" or a language tag */
} gtn_common;
void gtn_common_read(gtn_common *c);

/* ---- input mode: controller glyphs while a controller is in use, keycaps after the keyboard */
void gtn_im_init(int touch_device);
void gtn_im_pad_connected(SDL_JoystickID pad);
void gtn_im_pad_removed(void);
void gtn_im_pad(SDL_JoystickID pad);
void gtn_im_key(void);
void gtn_im_mouse(float dx, float dy);
void gtn_im_touch(void);
int gtn_im_hints(void);      /* 1 keycaps, 2 controller glyphs */
void gtn_im_force(int hints);/* tests and screenshots: 1 or 2, 0 follows the input again */

/* Text with glyphs: "{pad|key}" draws the controller glyphs (comma-separated names as in
 * warpzone.h: south, east, west, north, lb, rb, menu, view, dpad-updown, ...) or the keycaps
 * (key:enter, key:esc, key:S, ...) that fit the input in use. Returns the width drawn. */
int gtn_rich_width(int scale, const char *s);
int gtn_rich(int x, int y, int scale, gtn_color c, const char *s);
/* Fits into maxw: smaller scale first, then whole hints ("   " separated) left out. */
void gtn_rich_fit(int x, int y, int scale, int maxw, gtn_color c, const char *s);
void gtn_rich_center(int cx, int y, int scale, int maxw, gtn_color c, const char *s);
void gtn_glyphs_quit(void);

/* ---- accounts per seat */
#define GTN_ACCOUNTS 16
typedef struct gtn_account {
    char id[40];
    char name[GTN_NAME_MAX]; /* username, else the name still being claimed; "" for a new primary */
    int conflict;            /* the name turned out to be taken: ask for another */
    int registered;
} gtn_account;
int gtn_acc_available(void);
/* the machine's own account (Warpzone's "primary") */
int gtn_acc_is_primary(const char *id);
/* every account on this machine, most recently used first */
int gtn_acc_list(gtn_account *out, int max);
int gtn_acc_find(const char *id, gtn_account *out);
/* the same list, kept for a few seconds (the screens ask every frame) */
int gtn_acc_cached(const gtn_account **out);
void gtn_acc_invalidate(void);
/* adds the account of a link code (worker thread); seat who then takes it */
void gtn_acc_link(gtn_app *a, int who, const char *code);
/* main.c: seat who plays as account id from now on (its name, team and progress) */
void gtn_seat_account(gtn_app *a, int who, const char *id);
int gtn_acc_create(const char *name, gtn_account *out);
int gtn_acc_rename(const char *id, const char *name);
void gtn_acc_touch(const char *id);
/* the account's player settings for this game ({"team":...}), "" when none */
void gtn_acc_player_get(const char *id, char *team, size_t n);
void gtn_acc_player_set(const char *id, const char *team);
/* JSON ["id",...] of the registered seat accounts besides the primary (wz_set_local_players) */
void gtn_acc_local_players(const gtn_app *a, char *out, size_t n);

/* ---- save data per account (2026-11-06): the game's own options (settings.ini) live in
 * the Warpzone save folder of the account that decides: seat 1's, else the machine's current
 * player (the launcher's player switch). Builds without Warpzone keep the preference folder. */
/* before the settings are first read: picks the folder; an older version's settings.ini from
 * the preference folder goes to the first account that asks, once */
void gtn_saves_begin(int argc, char **argv);
/* the account whose folder holds the settings now, "" when they are in the preference folder */
const char *gtn_saves_account(void);
/* seat 1 plays as id now: saves the settings to the old folder, makes id the current player
 * and points the settings at its folder. 1 when it switched (the caller loads them). */
int gtn_saves_follow(gtn_app *a, const char *id);

/* ---- sync: per account "stats" (progress, asked before upload) and, for the account of the
 * save folder (else the primary one), "settings" (queued at once). Network calls run on a worker thread. */
void gtn_stats_get(const char *acc, gtn_stats *st);
/* one game of one seat, as it is added to its account's stats */
typedef struct gtn_game_result { int won, lines, tetrises, specials, score; } gtn_game_result;
void gtn_stats_add(const char *acc, const gtn_game_result *g);
void gtn_sync_start(gtn_app *a);             /* at start: reconcile names, fetch the primary */
void gtn_sync_fetch(const char *acc);        /* a seat chose this account */
void gtn_sync_update(gtn_app *a);            /* every frame: results, settings to push */
/* On quit: asks about uploading progress when needed. 1 = ready to exit. */
int gtn_sync_quit(gtn_app *a);
void gtn_sync_shutdown(void);

/* a question drawn over every screen: A yes, B no, Y always */
typedef struct gtn_prompt {
    int active;
    int kind;                /* 1 use newer remote progress, 2 upload progress */
    char acc[40], who[GTN_NAME_MAX], device[48];
    long ago_s;              /* -1 unknown */
} gtn_prompt;
const gtn_prompt *gtn_prompt_current(void);
void gtn_prompt_answer(gtn_app *a, enum gtn_btn b);

/* ---- warp mode */
/* the warp launch: 1 when the game should start straight into a game */
int gtn_warp_launch(int argc, char **argv, char players[][40], int max, int *n, char devices[][64]);
/* the settings of the last game this set of players played, applied to a->settings and the
 * computer players to add; 0 when there is none */
int gtn_warp_load(gtn_app *a, int *bots, int *bot_level);
void gtn_warp_save(gtn_app *a);
/* games all players here can switch to: [{"id","name","installed"}] (scans: worker thread) */
void gtn_switch_request(void);
int gtn_switch_list(char ids[][48], char names[][64], int max);  /* -1 while scanning */
int gtn_switch_to(gtn_app *a, const char *id);  /* 0: started, exit now */
/* the warp menu's rows (resume, change mode, switch game, players, quit): the label and the
 * glyphs of its button as rich text ("{south|key:esc}") */
void gtn_menu_action(int row, char *label, size_t n, char *glyphs, size_t gn);
/* a hint bar's text ("A/Enter: join   B: back") as rich text with glyphs */
void gtn_hint_rich(const char *text, char *out, size_t n);
/* the controller of a seat as Warpzone names devices: "keyboard", "pad:<guid>#<n>" */
void gtn_device_name(const gtn_local *p, char *out, size_t n);

#endif
