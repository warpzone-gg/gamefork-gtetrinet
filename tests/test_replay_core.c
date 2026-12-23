/* SPDX-License-Identifier: GPL-2.0-or-later
 * Replays, core: the recorder turns a client's message stream into records that hold no
 * names, team names, chat or other text a player wrote; applying the records reproduces the
 * recorder's state; snapshots go back and forth and refuse what is not ours. */
#include "tn_replay.h"

#include <stdio.h>
#include <string.h>

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #c); } } while (0)

static const char *const secrets[] = {"Max", "Nora", "Red", "Secret", "Evil", "hello", "Mallory", "Hi"};

static int contains(const uint8_t *b, size_t n, const char *w)
{
    size_t l = strlen(w);
    for (size_t i = 0; i + l <= n; i++)
        if (!memcmp(b + i, w, l)) return 1;
    return 0;
}

int main(void)
{
    static tn_client c;
    tn_client_init(&c, "Max", "Red", 7);
    c.state = TN_CONNECTED;
    c.me = 1;
    snprintf(c.slot[1].nick, sizeof c.slot[1].nick, "Max");
    snprintf(c.slot[1].team, sizeof c.slot[1].team, "Red");
    c.slot[1].present = 1;
    snprintf(c.slot[2].nick, sizeof c.slot[2].nick, "Nora");
    snprintf(c.slot[2].team, sizeof c.slot[2].team, "Red");
    c.slot[2].present = 1;

    static tn_rp_recorder r;
    tn_rp_recorder_init(&r, &c);
    CHECK(r.state.slot[1].present && r.state.slot[2].present && !r.state.slot[3].present);
    CHECK(r.state.slot[1].team == 1 && r.state.slot[2].team == 1);
    tn_rp_state start = r.state;

    /* a whole field for slot 2: a column of colour 3 */
    char full[TN_FIELD_W * TN_FIELD_H + 1];
    for (int i = 0; i < TN_FIELD_W * TN_FIELD_H; i++) full[i] = (i % TN_FIELD_W) == 0 ? '3' : '0';
    full[TN_FIELD_W * TN_FIELD_H] = 0;
    char msg[600];
    const char *stream[] = {
        "playerjoin 3 Evil\"Mallory",
        "team 3 Secret",
        "pline 2 hello everybody",
        "plineact 3 waves at Max",
        "newgame 0 3 2 1 1 1 18 1111111111111112222222222222223333333333333344444444444444555555555555556666666666666677777777777777 1111111111111111111122222222222222222223333333333333333333444444444444444444455555555555556666666666666666667777777777777778888888888888888889999999999999999999 1 1",
        NULL, /* f 2 full */
        "f 3 Hi Max, Nora",           /* text where cells belong: only cells come out */
        "sb 0 cs2 2",
        "sb 3 a 2",
        "sb 2 n 0",
        "lvl 2 5",
        "lvl 0 0",                    /* the server asks who we are: nothing */
        "playerlost 3",
        "playerlost 3",               /* the server repeats it: once */
        "gmsg <Nora> hello",
        "playerwon 2",
        "endgame",
        "winlist pJan;3 tRed;2",
        "pause 1",
        "pause 0",
        "playerleave 3",
    };
    for (size_t i = 0; i < sizeof stream / sizeof *stream; i++) {
        if (!stream[i]) { snprintf(msg, sizeof msg, "f 2 %s", full); tn_rp_recorder_message(&r, msg, 0); continue; }
        tn_rp_recorder_message(&r, stream[i], 0);
    }
    /* what we send: our field, a special, our level; the rest (chat, team, start) is ignored */
    tn_rp_recorder_message(&r, "f 1 #33", 1);
    tn_rp_recorder_message(&r, "sb 2 r 1", 1);
    tn_rp_recorder_message(&r, "lvl 1 4", 1);
    tn_rp_recorder_message(&r, "pline 1 hello from Max", 1);
    tn_rp_recorder_message(&r, "startgame 1 1", 1);
    tn_rp_recorder_message(&r, "team 1 Secret", 1);

    const tn_rp_queued *q;
    const uint8_t *buf;
    size_t n = tn_rp_recorder_take(&r, &q, &buf);
    CHECK(n >= 15);
    tn_rp_state replayed = start;
    int lost = 0, won = 0, specials = 0, newgame = 0;
    for (size_t i = 0; i < n; i++) {
        const uint8_t *d = buf + q[i].off;
        for (size_t k = 0; k < sizeof secrets / sizeof *secrets; k++)
            if (contains(d, q[i].len, secrets[k])) { fprintf(stderr, "record %zu holds %s: %.*s\n", i, secrets[k], (int)q[i].len, (const char *)d); CHECK(0); }
        CHECK(q[i].seat <= TN_RP_SERVER_SEAT);
        CHECK(tn_rp_apply(&replayed, q[i].seat, d, q[i].len) == 0);
        int to = -1, sb = -1;
        switch (tn_rp_kind(d, q[i].len, &to, &sb)) {
        case TN_RP_LOST: lost++; CHECK(q[i].seat == 2); break;
        case TN_RP_WON: won++; CHECK(q[i].seat == 1); break;
        case TN_RP_SPECIAL: specials++; CHECK(to >= 0 && to <= TN_MAX_SLOTS && sb >= 0 && sb < TN_SB_COUNT); break;
        case TN_RP_NEWGAME: newgame++; CHECK(q[i].seat == TN_RP_SERVER_SEAT); break;
        default: break;
        }
    }
    CHECK(lost == 1 && won == 1 && specials == 4 && newgame == 1);
    uint8_t s1[TN_RP_SNAPSHOT_SIZE], s2[TN_RP_SNAPSHOT_SIZE];
    CHECK(tn_rp_snapshot(&replayed, NULL, 0) == TN_RP_SNAPSHOT_SIZE);
    CHECK(tn_rp_snapshot(&replayed, s1, sizeof s1) == TN_RP_SNAPSHOT_SIZE);
    CHECK(tn_rp_snapshot(&r.state, s2, sizeof s2) == TN_RP_SNAPSHOT_SIZE);
    CHECK(memcmp(s1, s2, sizeof s1) == 0);
    CHECK(tn_rp_checksum(&replayed) == tn_rp_checksum(&r.state));

    /* what the stream said */
    const tn_rp_state *st = &r.state;
    CHECK(!st->ingame && !st->paused && st->winner == 2);
    CHECK(st->slot[2].level == 5 && st->slot[1].level == 4);
    CHECK(st->slot[2].field[5][0] == 3 && st->slot[2].field[5][1] == 0);
    CHECK(st->slot[1].field[0][0] == 2);  /* "#33": cell 2 ('!' + 2) at x 0, y 0 */
    CHECK(!st->slot[3].present);          /* left at the end */
    CHECK(st->slot[2].specials == 2 && st->slot[1].specials == 1);
    CHECK(st->slot[1].team == 2);         /* "Secret" became team 2 */
    CHECK(st->nattacks == 4 && st->attack[0].from == 1 && st->attack[0].to == 2 && st->attack[0].sb == TN_SB_CLEARRANDOM);
    CHECK(st->attack[1].from == 0 && st->attack[1].to == 2 && st->attack[1].sb == TN_SB_NUKE);

    /* snapshots: back and forth, nothing else */
    tn_rp_state back;
    CHECK(tn_rp_restore(&back, s1, sizeof s1) == 0);
    CHECK(tn_rp_checksum(&back) == tn_rp_checksum(&replayed));
    CHECK(tn_rp_restore(&back, s1, sizeof s1 - 1) == -1);
    s1[0] = 99;
    CHECK(tn_rp_restore(&back, s1, sizeof s1) == -1);
    s1[0] = TN_RP_FORMAT;
    s1[TN_RP_SNAPSHOT_SIZE - 1] = TN_CELLS;
    CHECK(tn_rp_restore(&back, s1, sizeof s1) == -1);
    CHECK(tn_rp_snapshot(&replayed, s1, 10) == 0);

    /* malformed records are refused and change nothing */
    tn_rp_state before = replayed;
    const char *bad[] = {"", "Q", "N", "N101", "Nx", "E1", "P2", "J1", "T13", "V101", "Sz", "S0Z", "F"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        CHECK(tn_rp_apply(&replayed, 1, (const uint8_t *)bad[i], strlen(bad[i])) == -1);
    CHECK(tn_rp_apply(&replayed, TN_RP_SERVER_SEAT, (const uint8_t *)"J", 1) == -1);
    CHECK(tn_rp_apply(&replayed, TN_RP_SERVER_SEAT + 1, (const uint8_t *)"J", 1) == -1);
    CHECK(tn_rp_apply(&replayed, TN_RP_SERVER_SEAT, (const uint8_t *)"N101", 4) == -1);
    CHECK(memcmp(&before, &replayed, sizeof before) == 0);

    /* the tap on a client: what it gets and what it sends */
    static tn_rp_recorder r2;
    tn_rp_recorder_init(&r2, &c);
    c.tap = tn_rp_tap;
    c.tap_user = &r2;
    tn_client_handle(&c, "playerjoin 4 Mallory");
    tn_client_handle(&c, "pline 4 hello");
    n = tn_rp_recorder_take(&r2, &q, &buf);
    CHECK(n == 1 && q[0].seat == 3 && q[0].len == 1 && buf[q[0].off] == 'J');
    tn_rp_recorder_free(&r2);
    tn_rp_recorder_free(&r);

    printf("replay_core: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
