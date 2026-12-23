/*
 * gtetrinet-ng — replays of TetriNET games: what a viewer sees of a game (every field, level,
 * team, special and the winner), the records that change it, and a recorder that turns the
 * message stream of one client into those records. No I/O and no Warpzone here: the app hands
 * the records and the state to the Warpzone kit's replay writer and player (src/app/replay.c).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Records name players by seat (slot - 1) only and never hold text a player wrote: nicknames
 * and team names stay out (teams become numbers in order of appearance), chat is dropped, and a
 * field update is re-encoded from the field it produced, so whatever a server sends, only
 * protocol cells end up in a replay. Names go in the replay header's participants.
 */
#ifndef TN_REPLAY_H
#define TN_REPLAY_H

#include <stddef.h>
#include <stdint.h>
#include "tn_client.h"

#define TN_RP_TICK_MS 50                  /* 20 ticks per second */
#define TN_RP_TICK_RATE (1000 / TN_RP_TICK_MS)
#define TN_RP_SERVER_SEAT TN_MAX_SLOTS     /* seat of what the server says to everybody */
#define TN_RP_ATTACKS 4
#define TN_RP_FORMAT 1                    /* first byte of a snapshot */

typedef struct tn_rp_slot {
    uint8_t present, playing, team, level;
    uint16_t specials;                    /* specials this player used in the game */
    tn_field field;
} tn_rp_slot;

typedef struct tn_rp_attack { uint8_t from, to, sb; } tn_rp_attack;  /* slots; to 0 = all */

typedef struct tn_rp_state {
    uint8_t ingame, paused, winner;       /* winner: slot, 0 none yet */
    uint8_t nattacks;                     /* attack[0] is the newest */
    tn_rp_attack attack[TN_RP_ATTACKS];
    tn_rp_slot slot[TN_MAX_SLOTS + 1];    /* 1..TN_MAX_SLOTS */
} tn_rp_state;

/* Snapshot size; the encoding is the same on every platform (bytes, little endian). */
#define TN_RP_SNAPSHOT_SIZE (1 + 4 + TN_RP_ATTACKS * 3 + TN_MAX_SLOTS * (6 + TN_FIELD_W * TN_FIELD_H))

/* One record: what one seat (or the server) did. Sizes: a whole field in 264 cells plus a
 * little; a diff is never longer than that (tn_field_encode falls back to the whole field). */
#define TN_RP_RECORD_MAX (TN_FIELD_W * TN_FIELD_H * 3 + 16)

void tn_rp_state_clear(tn_rp_state *s);
/* Applies one record. Returns 0, or -1 when the record is malformed (ignored). */
int tn_rp_apply(tn_rp_state *s, uint32_t seat, const uint8_t *rec, size_t len);
size_t tn_rp_snapshot(const tn_rp_state *s, uint8_t *buf, size_t cap); /* buf NULL: the size */
int tn_rp_restore(tn_rp_state *s, const uint8_t *buf, size_t len);
uint64_t tn_rp_checksum(const tn_rp_state *s);
int tn_rp_players(const tn_rp_state *s);   /* slots still playing */

/* What happened in a record, for the timeline (events) of a replay. */
enum tn_rp_kind { TN_RP_OTHER, TN_RP_NEWGAME, TN_RP_LOST, TN_RP_WON, TN_RP_SPECIAL };
enum tn_rp_kind tn_rp_kind(const uint8_t *rec, size_t len, int *to, int *sb);

/* The recorder: hand it every message one client gets and sends (tn_client.tap). Records wait
 * in a queue until the app takes them, one tick at a time. */
typedef struct tn_rp_queued { uint32_t seat; size_t off, len; } tn_rp_queued;
typedef struct tn_rp_recorder {
    tn_rp_state state;                    /* after every record so far */
    char teams[TN_MAX_SLOTS][TN_TEAM_MAX];/* team names seen, index + 1 = team number */
    int nteams;
    tn_rp_queued *q; size_t nq, capq;
    uint8_t *buf; size_t nbuf, capbuf;
} tn_rp_recorder;

/* Starts from what a client knows now (who is in, teams, fields, levels, game running). */
void tn_rp_recorder_init(tn_rp_recorder *r, const tn_client *c);
void tn_rp_recorder_free(tn_rp_recorder *r);
/* A message the client got (out 0) or sent (out 1), without the 0xFF terminator. */
void tn_rp_recorder_message(tn_rp_recorder *r, const char *msg, int out);
/* Takes the queue: n records, each with seat, bytes and length; valid until the next call. */
size_t tn_rp_recorder_take(tn_rp_recorder *r, const tn_rp_queued **q, const uint8_t **buf);
/* the team number a team name got (0: no team) */
int tn_rp_recorder_team(tn_rp_recorder *r, const char *team);

/* tn_client.tap for a recorder: user is the tn_rp_recorder */
void tn_rp_tap(void *user, const char *msg, int out);

#endif
