/*
 * gtetrinet-ng — headless bot matches (see tn_selfplay.h).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tn_selfplay.h"
#include "tn_server.h"

#include <stdio.h>
#include <string.h>

#define STEP_MS 10

/* One step of simulated time, then the messages it caused are handed on until nothing moves:
 * loopback delivers a send at once, so every run of a seed sees the same order. */
static void step(tn_server *s, tn_client *c, tn_bot *b, int n, int dt)
{
    if (b)
        for (int i = 0; i < n; i++) tn_bot_update(&b[i], &c[i], dt);
    tn_server_update(s, dt);
    for (int i = 0; i < n; i++) tn_client_update(&c[i], dt);
    for (int k = 0; k < 4; k++) {
        tn_server_update(s, 0);
        for (int i = 0; i < n; i++) tn_client_update(&c[i], 0);
    }
}

int tn_selfplay_match(const tn_bot_params *const *seats, int n, uint64_t seed, int scenario, tn_selfplay_result *out)
{
    memset(out, 0, sizeof *out);
    if (n < 2 || n > TN_MAX_SLOTS) return -1;
    static _Thread_local tn_server s;
    static _Thread_local tn_client c[TN_MAX_SLOTS];
    tn_bot b[TN_MAX_SLOTS];
    char err[160] = "";
    if (tn_server_start(&s, 0, 1, n > 6 ? TN_MAX_SLOTS : 6, err, sizeof err) != 0) return -1;
    if (scenario == 1) tn_rules_tn2(&s.rules);
    int ok = 1;
    for (int i = 0; i < n && ok; i++) {
        char nick[16];
        snprintf(nick, sizeof nick, "Bot%d", i + 1);
        tn_client_init(&c[i], nick, "", (uint32_t)(seed >> 32) ^ (uint32_t)seed ^ (uint32_t)(i * 7919));
        tn_bot_init_params(&b[i], seats[i], (unsigned)(seed >> 16) + 977u * (unsigned)i);
        tn_client_connect(&c[i], "127.0.0.1", s.port, 0);
        /* one at a time, so seat i always gets slot i + 1 */
        int t = 0;
        while (t < 5000 && (c[i].state != TN_CONNECTED || c[i].me == 0)) { step(&s, c, NULL, i + 1, 1); t++; }
        ok = c[i].state == TN_CONNECTED && c[i].me == i + 1;
    }
    if (ok) {
        for (int t = 0; t < 20; t++) step(&s, c, NULL, n, STEP_MS);
        tn_client_start_game(&c[0]);
        for (int t = 0; t < 500 && !c[0].ingame; t++) step(&s, c, NULL, n, STEP_MS);
        ok = c[0].ingame;
    }
    if (ok) {
        long ms = 0;
        while (c[0].ingame && ms < TN_SELFPLAY_MAX_MS) { step(&s, c, b, n, STEP_MS); ms += STEP_MS; }
        if (c[0].ingame) {
            out->timed_out = 1;
            tn_client_stop_game(&c[0]);
            for (int t = 0; t < 500 && c[0].ingame; t++) step(&s, c, NULL, n, STEP_MS);
        }
        out->sim_ms = ms;
        /* places from the first seat's view: everybody still in shares first place, then who
         * lost last ... first */
        int nsurv = 0, lost[TN_MAX_SLOTS + 1] = {0};
        for (int i = 0; i < c[0].nlost; i++) lost[c[0].lost_order[i]] = 1 + i;
        for (int i = 0; i < n; i++) nsurv += !lost[i + 1];
        for (int i = 0; i < n; i++) {
            out->ranks[i] = lost[i + 1] ? (unsigned)(nsurv + c[0].nlost - lost[i + 1]) : 0;
            out->lines[i] = c[i].lines_total;
        }
    }
    for (int i = 0; i < n; i++) tn_client_disconnect(&c[i]);
    tn_server_stop(&s);
    return ok ? 0 : -1;
}
