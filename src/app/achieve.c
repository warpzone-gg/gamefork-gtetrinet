/*
 * gtetrinet-ng — achievements per seat through the Warpzone kit (see achieve.h).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "achieve.h"
#include "i18n.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#if defined(GTN_WARPZONE) && !defined(GTN_BASELINE_OFF)
#include "warpzone.h"
#define GTN_ACH_WZ 1
#else
#define GTN_ACH_WZ 0
#endif

#define GAME "gtetrinet-ng"

/* Names and descriptions go through gtn_tr (i18n.c has them in six languages); the descriptor
 * repeats them for the launcher and the website. */
const gtn_ach_def gtn_ach_defs[ACH_COUNT] = {
    {"first-game", N_("First drop"), N_("Play a game to the end"), 5, "player", "0000010001000110"},
    {"first-win", N_("Last one standing"), N_("Win a game against at least one other player"), 10, "player", "4040444444440000"},
    {"tetris", N_("Four at once"), N_("Clear four lines with one piece"), 10, "player", "3331333133313331"},
    {"special", N_("Special delivery"), N_("Use a special"), 5, "player", "00000ac00nq00000"},
    {"immune", N_("Untouchable"), N_("Let Immunity stop a special sent at you"), 10, "player", "55555ii55ii55555"},
    {"lines-50", N_("Fifty lines"), N_("Clear 50 lines in one game"), 15, "player", "1111222233334444"},
    {"under-fire", N_("Under fire"), N_("Win a game after five specials from others hit you"), 20, "player", "a0b00a0b55555555"},
    {"full-house", N_("Full house"), N_("Win a game that started with six or more players"), 20, "player", "1234512345123451"},
    {"machine-breaker", N_("Machine breaker"), N_("Win a game against a Hard computer player"), 15, "player", "00000n0011111111"},
    {"team-win", N_("Team player"), N_("Win a game in a team with another player"), 10, "player", "1100112211220022"},
    {"ten-wins", N_("Ten wins"), N_("Win ten games"), 25, "player", "4004444404400440"},
    {"couch-party", N_("Couch party"), N_("Play a game with four or more people on one screen"), 10, "group", "1234123412340000"},
};

int (*gtn_ach_hook)(const char *acc, const char *id);
static int enabled = 1;
void gtn_ach_set_enabled(int on) { enabled = on; }

unsigned gtn_ach_check(const gtn_ach_game *g, const tn_events *ev, int lines, int ended, int won, int total_wins)
{
    unsigned m = 0;
    if (ev->clears != g->ev0.clears && ev->last_clear >= 4) m |= 1u << ACH_TETRIS;
    if (ev->specials != g->ev0.specials) m |= 1u << ACH_SPECIAL;
    if (ev->blocked != g->ev0.blocked) m |= 1u << ACH_IMMUNE;
    if (lines >= 50) m |= 1u << ACH_LINES_50;
    if (!ended) return m;
    m |= 1u << ACH_FIRST_GAME;
    if (g->couch >= 4) m |= 1u << ACH_COUCH;
    if (won && g->players >= 2) {
        m |= 1u << ACH_FIRST_WIN;
        if (ev->hits - g->ev0.hits >= 5) m |= 1u << ACH_UNDER_FIRE;
        if (g->players >= 6) m |= 1u << ACH_FULL_HOUSE;
        if (g->hard_bot) m |= 1u << ACH_MACHINE;
        if (g->teammates >= 1) m |= 1u << ACH_TEAM_WIN;
    }
    if (total_wins >= 10) m |= 1u << ACH_TEN_WINS;
    return m;
}

/* ---- toasts */
#define TOASTS 16
#define TOAST_MS 4000
static gtn_ach_toast toasts[TOASTS];
static int ntoasts;

const gtn_ach_toast *gtn_ach_toast_current(void) { return ntoasts ? &toasts[0] : NULL; }
int gtn_ach_toasts_pending(void) { return ntoasts; }
void gtn_ach_toasts_clear(void) { ntoasts = 0; }

void gtn_ach_tick(int dt_ms)
{
    if (!ntoasts || (toasts[0].ms -= dt_ms) > 0) return;
    memmove(&toasts[0], &toasts[1], sizeof toasts[0] * (size_t)--ntoasts);
}

static void toast(const char *who, int ach)
{
    if (ntoasts == TOASTS) return;
    gtn_ach_toast *t = &toasts[ntoasts++];
    snprintf(t->who, sizeof t->who, "%s", who ? who : "");
    t->ach = ach;
    t->ms = TOAST_MS;
}

/* ---- what an account has: Warpzone's journal on this machine (without Warpzone: what this
 * run unlocked, for tests and screenshots) */
static struct { char acc[40]; unsigned mask; Uint32 at; int valid; } cache;
#if !GTN_ACH_WZ
static struct { char acc[40]; unsigned mask; } local[16];
static void local_add(const char *acc, int ach)
{
    for (int i = 0; i < 16; i++) {
        if (!local[i].acc[0]) snprintf(local[i].acc, sizeof local[i].acc, "%s", acc);
        if (!strcmp(local[i].acc, acc)) { local[i].mask |= 1u << ach; return; }
    }
}
#endif

/* the ids in a JSON list of objects ([{"id":"x",...},...]), whatever the key order */
static unsigned parse_ids(const char *json)
{
    unsigned m = 0;
    for (const char *p = json; p && (p = strstr(p, "\"id\"")); ) {
        p += 4;
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (*p != ':') continue;
        p++;
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (*p != '"') continue;
        const char *e = strchr(++p, '"');
        if (!e) break;
        for (int i = 0; i < ACH_COUNT; i++)
            if (strlen(gtn_ach_defs[i].id) == (size_t)(e - p) && !strncmp(p, gtn_ach_defs[i].id, (size_t)(e - p))) m |= 1u << i;
        p = e + 1;
    }
    return m;
}

unsigned gtn_ach_earned(const char *acc)
{
    if (!acc || !acc[0]) return 0;
    Uint32 now = SDL_GetTicks();
    if (cache.valid && !strcmp(cache.acc, acc) && now - cache.at < 2000) return cache.mask;
    unsigned m = 0;
#if GTN_ACH_WZ
    char *l = wz_achievements_list(GAME, acc);
    m = parse_ids(l);
    if (l) wz_string_free(l);
#else
    for (int i = 0; i < 16; i++) if (local[i].acc[0] && !strcmp(local[i].acc, acc)) m = local[i].mask;
    (void)parse_ids;
#endif
    snprintf(cache.acc, sizeof cache.acc, "%s", acc);
    cache.mask = m;
    cache.at = now;
    cache.valid = 1;
    return m;
}

void gtn_ach_quit(void)
{
#if GTN_ACH_WZ
    if (wz_achievements_shutdown(GAME, 2000) < 0) SDL_Log("achievements at quit: %s", wz_last_error());
#endif
}

int gtn_ach_unlock(const char *acc, const char *who, enum gtn_ach id)
{
    if (!enabled || !acc || !acc[0] || id < 0 || id >= ACH_COUNT) return 0;
    int r;
    if (gtn_ach_hook) r = gtn_ach_hook(acc, gtn_ach_defs[id].id);
#if GTN_ACH_WZ
    else if ((r = wz_achievement_unlock(GAME, acc, gtn_ach_defs[id].id)) < 0)
        SDL_Log("achievement %s: %s", gtn_ach_defs[id].id, wz_last_error());
#else
    else r = 0;
    if (r == 1) local_add(acc, id);
#endif
    cache.valid = 0;
    if (r == 1) {
        SDL_Log("achievement %s for %s", gtn_ach_defs[id].id, who ? who : acc);
        toast(who, id);
    }
    return r;
}

/* ---- the game */

/* a person of this machine who plays the game on their own account */
static int earns(const gtn_local *p)
{
    return p->active && p->dev != DEV_BOT && p->ctl == CTL_PLAYER && !p->late && p->account[0] &&
           p->client.state == TN_CONNECTED;
}

void gtn_ach_game_start(gtn_app *a)
{
    int couch = 0, hard_bot = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        const gtn_local *p = &a->pl[i];
        if (!p->active || p->late || p->client.state != TN_CONNECTED || !p->client.playing) continue;
        if (p->dev == DEV_BOT) hard_bot |= a->settings.bot_level == TN_BOT_HARD || a->settings.bot_level == TN_BOT_EXPERT;
        else if (p->ctl == CTL_PLAYER) couch++;
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        memset(&p->ach, 0, sizeof p->ach);
        if (!enabled || !earns(p) || !p->client.playing) continue;
        const tn_client *c = &p->client;
        gtn_ach_game *g = &p->ach;
        g->on = 1;
        g->ev0 = c->ev;
        g->couch = couch;
        g->hard_bot = hard_bot;
        for (int s = 1; s <= TN_MAX_SLOTS; s++) {
            if (!c->slot[s].present || !c->slot[s].playing) continue;
            g->players++;
            if (s != c->me && c->team[0] && !strcmp(c->slot[s].team, c->team)) g->teammates++;
        }
    }
}

static void unlock_new(gtn_local *p, unsigned m)
{
    for (int k = 0; k < ACH_COUNT; k++)
        if ((m & (1u << k)) && !(p->ach.done & (1u << k))) {
            p->ach.done |= 1u << k;
            gtn_ach_unlock(p->account, p->nick, (enum gtn_ach)k);
        }
}

void gtn_ach_frame(gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->ach.on || !earns(p)) continue;
        unlock_new(p, gtn_ach_check(&p->ach, &p->client.ev, p->client.game.lines, 0, 0, 0));
    }
}

void gtn_ach_game_end(gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->ach.on) continue;
        if (earns(p)) {
            int won = p->client.ev.wins != p->ach.ev0.wins;
            unlock_new(p, gtn_ach_check(&p->ach, &p->client.ev, p->client.game.lines, 1, won, p->stats.wins));
        }
        p->ach.on = 0;
    }
}
