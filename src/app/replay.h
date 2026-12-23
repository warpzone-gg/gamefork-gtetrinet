/*
 * gtetrinet-ng — replays through the Warpzone kit (docs/kit.md#replays): every game played here
 * is recorded into <warpzone home>/replays/gtetrinet-ng/<started>.wzreplay, and the Replays
 * screen plays them back with every field. The game's state for the kit is the viewer's state
 * of src/core/tn_replay.h; its inputs are the records of the message stream of the first local
 * player's client (what the server said, and what that client sent), 20 ticks per second.
 * Builds without libwarpzone record nothing and list no replays.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GTN_REPLAY_H
#define GTN_REPLAY_H

#include "app.h"
#include "tn_replay.h"

int gtn_replay_available(void);       /* built with the kit */
void gtn_replay_set_enabled(int on);  /* demos and artwork: off */

/* main.c: a game started, every frame of the session, the game ended (or the session stopped) */
void gtn_replay_begin(gtn_app *a);
void gtn_replay_frame(gtn_app *a, int dt_ms);
void gtn_replay_end(gtn_app *a);
int gtn_replay_recording(void);
const char *gtn_replay_last_file(void);   /* the newest file this run wrote, "" none */

/* the list of replays on this machine, newest first */
#define GTN_REPLAY_FILES 50
typedef struct gtn_replay_file {
    char path[600];
    long long started;                    /* unix time */
    unsigned long long ticks;
    int players;
    char names[160];                      /* "Max, Nora, CPU_3" */
} gtn_replay_file;

/* The viewer: what ui.c draws */
typedef struct gtn_replay_view {
    int open;
    tn_rp_state st;
    char names[TN_MAX_SLOTS + 1][TN_NICK_MAX];
    unsigned long long tick, end_tick;
    int speed;                            /* index into 1/2x, 1x, 2x, 4x, 8x */
    int paused, desync, truncated;
    long long started;
    int launched;                         /* opened by the launcher (--warpzone-replay) */
    int live;                             /* watching a room as it plays (spectator) */
    int waiting;                          /* live: nothing to show yet */
    int nmarks;                           /* losses and wins on the time bar */
    struct { unsigned long long tick; int seat; int won; } mark[2 * TN_MAX_SLOTS * 4];
    int acc_ms;
} gtn_replay_view;
extern gtn_replay_view gtn_rv;

extern gtn_replay_file gtn_replay_files[GTN_REPLAY_FILES];
extern int gtn_replay_nfiles, gtn_replay_sel;

void gtn_replay_scan(void);               /* fills gtn_replay_files */
int gtn_replay_open(const char *path);    /* 0 opened (gtn_rv), -1 not a replay of ours */
void gtn_replay_close(void);
void gtn_replay_view_update(int dt_ms);   /* plays on at the chosen speed */
void gtn_replay_seek_ms(long long delta_ms);
int gtn_replay_speed_permille(void);
/* The Warpzone kit's home folder (where the launcher keeps replays and mods); -1 without the kit. */
int gtn_kit_home(char *out, size_t n);
/* the folder of the replays (created); "" when there is none */
const char *gtn_replay_dir(void);
/* tests: the files go here instead */
void gtn_replay_set_dir(const char *dir);

/* main.c: screens */
void gtn_replays_open(gtn_app *a);        /* the list (SCR_REPLAYS) */
void gtn_replays_button(gtn_app *a, enum gtn_btn b);
void gtn_replay_button(gtn_app *a, enum gtn_btn b);
/* the launcher's --warpzone-replay <file>: straight into the viewer */
void gtn_replay_launch(gtn_app *a, int argc, char **argv);

/* The room we host, live to whoever watches it (the kit's spectator feed, the same records as a
 * replay over the Warpzone peer channel, delay 2 s, ranked 120 s). warpzone.c: every frame while
 * hosting a room (client: the wz_client), the spectators coming and going, the room closed. */
void gtn_live_frame(gtn_app *a, void *client, int dt_ms, const char *match_id);
void gtn_live_spectator(uint32_t peer, int joined);
void gtn_live_end(void);
int gtn_live_on(void);
const char *gtn_live_path(void);   /* tests: the stream's file while it runs */
/* Watching a room: gtn_rv in live mode, fed with what arrives on the spectator channel
 * (-1: it cannot be followed), the names the host sends */
void gtn_spectate_begin(void);
int gtn_spectate_data(const void *d, size_t n);
void gtn_spectate_names(const char names[][TN_NICK_MAX]);
void gtn_spectate_end(void);

#endif
