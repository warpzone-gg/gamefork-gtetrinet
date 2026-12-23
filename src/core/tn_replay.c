/*
 * gtetrinet-ng — replays: the viewer's state of a game and the records that change it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tn_replay.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Records: one letter, then numbers or cells.
 *   N<level>  a game starts at this level     I  a game runs (joined during it)
 *   E  the game ended    P0/P1  pause off/on  (these four come from the server's seat)
 *   J  joins   L  leaves   T<team>  team number (0 none)   X  lost   W  won
 *   F<cells>  field update (tn_field_encode)   S<to><sb>  special on slot to ('0'+to, 'A'+sb)
 *   V<level>  level                           (these from the seat of the slot they concern) */

void tn_rp_state_clear(tn_rp_state *s)
{
    memset(s, 0, sizeof *s);
}

static int num(const uint8_t *p, size_t n, int lo, int hi)
{
    if (n == 0 || n > 4) return -1;
    int v = 0;
    for (size_t i = 0; i < n; i++) {
        if (p[i] < '0' || p[i] > '9') return -1;
        v = v * 10 + (p[i] - '0');
    }
    return v < lo || v > hi ? -1 : v;
}

int tn_rp_apply(tn_rp_state *s, uint32_t seat, const uint8_t *rec, size_t len)
{
    if (len == 0 || len > TN_RP_RECORD_MAX) return -1;
    const uint8_t *p = rec + 1;
    size_t n = len - 1;
    if (seat == TN_RP_SERVER_SEAT) {
        switch (rec[0]) {
        case 'N': {
            int level = num(p, n, 0, 100);
            if (level < 0) return -1;
            s->ingame = 1;
            s->paused = 0;
            s->winner = 0;
            s->nattacks = 0;
            for (int i = 1; i <= TN_MAX_SLOTS; i++) {
                tn_rp_slot *sl = &s->slot[i];
                memset(sl->field, 0, sizeof sl->field);
                sl->playing = sl->present;
                sl->level = (uint8_t)level;
                sl->specials = 0;
            }
            return 0;
        }
        case 'I': if (n) return -1; s->ingame = 1; s->paused = 0; return 0;
        case 'E': if (n) return -1; s->ingame = 0; s->paused = 0; return 0;
        case 'P':
            if (n != 1 || (p[0] != '0' && p[0] != '1')) return -1;
            s->paused = p[0] == '1';
            return 0;
        case 'S': break;   /* a special from the server */
        default: return -1;
        }
    }
    if (seat > TN_MAX_SLOTS) return -1;
    int from = seat == TN_RP_SERVER_SEAT ? 0 : (int)seat + 1;
    tn_rp_slot *sl = from ? &s->slot[from] : NULL;
    switch (rec[0]) {
    case 'J':
        if (n || !sl) return -1;
        memset(sl, 0, sizeof *sl);
        sl->present = 1;
        return 0;
    case 'L':
        if (n || !sl) return -1;
        memset(sl, 0, sizeof *sl);
        return 0;
    case 'T': {
        int t = num(p, n, 0, TN_MAX_SLOTS);
        if (t < 0 || !sl) return -1;
        sl->team = (uint8_t)t;
        return 0;
    }
    case 'X': if (n || !sl) return -1; sl->playing = 0; return 0;
    case 'W': if (n || !sl) return -1; s->winner = (uint8_t)from; return 0;
    case 'V': {
        int v = num(p, n, 0, 100);
        if (v < 0 || !sl) return -1;
        sl->level = (uint8_t)v;
        return 0;
    }
    case 'F': {
        if (!sl || n == 0) return -1;
        char data[TN_RP_RECORD_MAX + 1];
        memcpy(data, p, n);
        data[n] = 0;
        return tn_field_apply(sl->field, data);
    }
    case 'S': {
        if (n != 2 || p[0] < '0' || p[0] > '0' + TN_MAX_SLOTS || p[1] < 'A' || p[1] >= 'A' + TN_SB_COUNT) return -1;
        tn_rp_attack at = {(uint8_t)from, (uint8_t)(p[0] - '0'), (uint8_t)(p[1] - 'A')};
        memmove(&s->attack[1], &s->attack[0], sizeof s->attack[0] * (TN_RP_ATTACKS - 1));
        s->attack[0] = at;
        if (s->nattacks < TN_RP_ATTACKS) s->nattacks++;
        if (sl && sl->specials < 0xffff) sl->specials++;
        return 0;
    }
    default: return -1;
    }
}

size_t tn_rp_snapshot(const tn_rp_state *s, uint8_t *buf, size_t cap)
{
    if (!buf) return TN_RP_SNAPSHOT_SIZE;
    if (cap < TN_RP_SNAPSHOT_SIZE) return 0;
    uint8_t *p = buf;
    *p++ = TN_RP_FORMAT;
    *p++ = s->ingame; *p++ = s->paused; *p++ = s->winner; *p++ = s->nattacks;
    for (int i = 0; i < TN_RP_ATTACKS; i++) {
        *p++ = s->attack[i].from; *p++ = s->attack[i].to; *p++ = s->attack[i].sb;
    }
    for (int i = 1; i <= TN_MAX_SLOTS; i++) {
        const tn_rp_slot *sl = &s->slot[i];
        *p++ = sl->present; *p++ = sl->playing; *p++ = sl->team; *p++ = sl->level;
        *p++ = (uint8_t)(sl->specials & 0xff); *p++ = (uint8_t)(sl->specials >> 8);
        memcpy(p, sl->field, TN_FIELD_W * TN_FIELD_H);
        p += TN_FIELD_W * TN_FIELD_H;
    }
    return (size_t)(p - buf);
}

int tn_rp_restore(tn_rp_state *s, const uint8_t *buf, size_t len)
{
    if (len != TN_RP_SNAPSHOT_SIZE || buf[0] != TN_RP_FORMAT) return -1;
    tn_rp_state t;
    memset(&t, 0, sizeof t);
    const uint8_t *p = buf + 1;
    t.ingame = *p++ != 0; t.paused = *p++ != 0; t.winner = *p++; t.nattacks = *p++;
    if (t.winner > TN_MAX_SLOTS || t.nattacks > TN_RP_ATTACKS) return -1;
    for (int i = 0; i < TN_RP_ATTACKS; i++) {
        t.attack[i].from = *p++; t.attack[i].to = *p++; t.attack[i].sb = *p++;
        if (t.attack[i].from > TN_MAX_SLOTS || t.attack[i].to > TN_MAX_SLOTS || t.attack[i].sb >= TN_SB_COUNT) return -1;
    }
    for (int i = 1; i <= TN_MAX_SLOTS; i++) {
        tn_rp_slot *sl = &t.slot[i];
        sl->present = *p++ != 0; sl->playing = *p++ != 0; sl->team = *p++; sl->level = *p++;
        sl->specials = (uint16_t)(p[0] | p[1] << 8);
        p += 2;
        if (sl->team > TN_MAX_SLOTS || sl->level > 100) return -1;
        for (int k = 0; k < TN_FIELD_W * TN_FIELD_H; k++)
            if (p[k] >= TN_CELLS) return -1;
        memcpy(sl->field, p, TN_FIELD_W * TN_FIELD_H);
        p += TN_FIELD_W * TN_FIELD_H;
    }
    *s = t;
    return 0;
}

uint64_t tn_rp_checksum(const tn_rp_state *s)
{
    uint8_t b[TN_RP_SNAPSHOT_SIZE];
    size_t n = tn_rp_snapshot(s, b, sizeof b);
    uint64_t h = 0xcbf29ce484222325ull;   /* FNV-1a */
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001b3ull; }
    return h;
}

int tn_rp_players(const tn_rp_state *s)
{
    int k = 0;
    for (int i = 1; i <= TN_MAX_SLOTS; i++) k += s->slot[i].present && s->slot[i].playing;
    return k;
}

enum tn_rp_kind tn_rp_kind(const uint8_t *rec, size_t len, int *to, int *sb)
{
    if (len == 0) return TN_RP_OTHER;
    switch (rec[0]) {
    case 'N': return TN_RP_NEWGAME;
    case 'X': return TN_RP_LOST;
    case 'W': return TN_RP_WON;
    case 'S':
        if (len != 3) return TN_RP_OTHER;
        if (to) *to = rec[1] - '0';
        if (sb) *sb = rec[2] - 'A';
        return TN_RP_SPECIAL;
    default: return TN_RP_OTHER;
    }
}

/* ---------------------------------------------------------------- the recorder */

static void push(tn_rp_recorder *r, uint32_t seat, const char *rec, size_t len)
{
    /* the recorder's state follows every record, so field diffs are taken against it */
    if (tn_rp_apply(&r->state, seat, (const uint8_t *)rec, len) != 0) return;
    if (r->nq == r->capq) {
        size_t cap = r->capq ? r->capq * 2 : 64;
        tn_rp_queued *q = realloc(r->q, cap * sizeof *q);
        if (!q) return;
        r->q = q;
        r->capq = cap;
    }
    if (r->nbuf + len > r->capbuf) {
        size_t cap = r->capbuf ? r->capbuf : 4096;
        while (cap < r->nbuf + len) cap *= 2;
        uint8_t *b = realloc(r->buf, cap);
        if (!b) return;
        r->buf = b;
        r->capbuf = cap;
    }
    memcpy(r->buf + r->nbuf, rec, len);
    r->q[r->nq++] = (tn_rp_queued){seat, r->nbuf, len};
    r->nbuf += len;
}

int tn_rp_recorder_team(tn_rp_recorder *r, const char *team)
{
    if (!team || !team[0]) return 0;
    for (int i = 0; i < r->nteams; i++)
        if (strcmp(r->teams[i], team) == 0) return i + 1;
    if (r->nteams == TN_MAX_SLOTS) return 0;
    size_t n = strlen(team);
    if (n >= TN_TEAM_MAX) n = TN_TEAM_MAX - 1;
    memcpy(r->teams[r->nteams], team, n);
    r->teams[r->nteams][n] = 0;
    return ++r->nteams;
}

void tn_rp_recorder_init(tn_rp_recorder *r, const tn_client *c)
{
    memset(r, 0, sizeof *r);
    tn_rp_state *s = &r->state;
    s->ingame = c->ingame != 0;
    s->paused = c->paused != 0;
    for (int i = 1; i <= TN_MAX_SLOTS; i++) {
        const tn_slot *cs = &c->slot[i];
        if (!cs->present) continue;
        tn_rp_slot *sl = &s->slot[i];
        sl->present = 1;
        sl->playing = cs->playing != 0;
        sl->team = (uint8_t)tn_rp_recorder_team(r, cs->team);
        sl->level = (uint8_t)(cs->level < 0 ? 0 : cs->level > 100 ? 100 : cs->level);
        for (int y = 0; y < TN_FIELD_H; y++)
            for (int x = 0; x < TN_FIELD_W; x++) {
                int v = cs->field[y][x];
                sl->field[y][x] = (char)(v >= 0 && v < TN_CELLS ? v : 0);
            }
    }
    if (c->me >= 1 && c->me <= TN_MAX_SLOTS && c->playing) {
        /* our own field as we drew it last (without the falling piece, as the others see it) */
        memcpy(s->slot[c->me].field, c->slot[c->me].field, sizeof(tn_field));
    }
}

void tn_rp_recorder_free(tn_rp_recorder *r)
{
    free(r->q);
    free(r->buf);
    memset(r, 0, sizeof *r);
}

size_t tn_rp_recorder_take(tn_rp_recorder *r, const tn_rp_queued **q, const uint8_t **buf)
{
    size_t n = r->nq;
    *q = r->q;
    *buf = r->buf;
    r->nq = 0;
    r->nbuf = 0;
    return n;
}

static int slot_arg(const char **rest)
{
    char w[16];
    *rest = tn_word(*rest, w, sizeof w);
    if (!w[0]) return -1;
    for (const char *p = w; *p; p++) if (*p < '0' || *p > '9') return -1;
    int n = atoi(w);
    return n >= 0 && n <= TN_MAX_SLOTS ? n : -1;
}

void tn_rp_recorder_message(tn_rp_recorder *r, const char *msg, int out)
{
    char cmd[32], rec[TN_RP_RECORD_MAX];
    const char *rest = tn_word(msg, cmd, sizeof cmd);
    int n;
    if (strcmp(cmd, "playernum") == 0 || strcmp(cmd, ")#)(!@(*3") == 0) {
        if (out || (n = atoi(rest)) < 1 || n > TN_MAX_SLOTS) return;
        if (!r->state.slot[n].present) push(r, (uint32_t)(n - 1), "J", 1);
        return;
    }
    if (strcmp(cmd, "playerjoin") == 0 || strcmp(cmd, "playerleave") == 0) {
        if (out || (n = slot_arg(&rest)) < 1) return;
        push(r, (uint32_t)(n - 1), cmd[6] == 'j' ? "J" : "L", 1);
        return;
    }
    if (strcmp(cmd, "team") == 0) {
        if ((n = slot_arg(&rest)) < 1) return;
        while (*rest == ' ') rest++;
        push(r, (uint32_t)(n - 1), rec, (size_t)snprintf(rec, sizeof rec, "T%d", tn_rp_recorder_team(r, rest)));
        return;
    }
    if (strcmp(cmd, "newgame") == 0 || strcmp(cmd, "*******") == 0 || strcmp(cmd, "btrixnewgame") == 0) {
        if (out) return;
        tn_rules ru;
        tn_rules_parse(&ru, rest);
        push(r, TN_RP_SERVER_SEAT, rec, (size_t)snprintf(rec, sizeof rec, "N%d", ru.level));
        return;
    }
    if (out) {
        /* what we send that the server does not echo: our field, specials, level, loss */
        if (strcmp(cmd, "f") && strcmp(cmd, "sb") && strcmp(cmd, "lvl") && strcmp(cmd, "playerlost")) return;
    }
    if (strcmp(cmd, "ingame") == 0) { push(r, TN_RP_SERVER_SEAT, "I", 1); return; }
    if (strcmp(cmd, "endgame") == 0) { push(r, TN_RP_SERVER_SEAT, "E", 1); return; }
    if (strcmp(cmd, "pause") == 0) { push(r, TN_RP_SERVER_SEAT, atoi(rest) ? "P1" : "P0", 2); return; }
    if (strcmp(cmd, "playerlost") == 0 || strcmp(cmd, "playerwon") == 0) {
        if ((n = slot_arg(&rest)) < 1) return;
        if (cmd[6] == 'l' && !r->state.slot[n].playing) return;   /* the server repeats ours */
        push(r, (uint32_t)(n - 1), cmd[6] == 'l' ? "X" : "W", 1);
        return;
    }
    if (strcmp(cmd, "lvl") == 0) {
        if ((n = slot_arg(&rest)) < 1) return;
        long v = strtol(rest, NULL, 10);
        push(r, (uint32_t)(n - 1), rec, (size_t)snprintf(rec, sizeof rec, "V%d", v < 0 ? 0 : v > 100 ? 100 : (int)v));
        return;
    }
    if (strcmp(cmd, "f") == 0) {
        if ((n = slot_arg(&rest)) < 1) return;
        while (*rest == ' ') rest++;
        tn_field now;
        memcpy(now, r->state.slot[n].field, sizeof now);
        tn_field_apply(now, rest);
        /* only cells: the update as our encoder writes it, whatever came in */
        rec[0] = 'F';
        tn_field_encode(now, r->state.slot[n].field, 0, rec + 1, sizeof rec - 1);
        if (rec[1]) push(r, (uint32_t)(n - 1), rec, strlen(rec));
        return;
    }
    if (strcmp(cmd, "sb") == 0) {
        char id[8];
        int to = slot_arg(&rest);
        if (to < 0) return;
        rest = tn_word(rest, id, sizeof id);
        int from = slot_arg(&rest), sb = tn_sb_from_id(id);
        if (from < 0 || sb < 0) return;
        rec[0] = 'S'; rec[1] = (char)('0' + to); rec[2] = (char)('A' + sb);
        push(r, from ? (uint32_t)(from - 1) : TN_RP_SERVER_SEAT, rec, 3);
        return;
    }
}

void tn_rp_tap(void *user, const char *msg, int out)
{
    tn_rp_recorder_message((tn_rp_recorder *)user, msg, out);
}
