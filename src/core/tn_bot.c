/*
 * gtetrinet-ng — a simple computer player.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tn_bot.h"

#include <string.h>

/* weights after the well-known El-Tetris style tuning */
#define CLASSIC_WEIGHTS 510, 760, 357, 184, 0, 8, 1

/* Easy is slow and drops one piece in four somewhere poor, which a beginner can beat; Hard
 * moves about as fast as a good human and never misplaces. Expert's weights come from
 * self-play (gtetrinet-ng-selfplay tune, docs/BOTS.md). Order: enum tn_bot_level. */
const tn_bot_profile tn_bot_roster[TN_BOT_LEVELS] = {
    {"easy", "Easy", {420, 25, CLASSIC_WEIGHTS}},
    {"normal", "Normal", {210, 6, CLASSIC_WEIGHTS}},
    {"hard", "Hard", {95, 0, CLASSIC_WEIGHTS}},
    {"beginner", "Beginner", {420, 60, CLASSIC_WEIGHTS}},
    {"skilled", "Skilled", {150, 2, CLASSIC_WEIGHTS}},
    /* tune --from expert --iterations 30 --games 256 --seed 13: 54.3 % in 512 fresh games
     * against the classic weights at the same speed */
    {"expert", "Expert", {70, 0, 628, 760, 357, 184, 111, 8, 1}},
};

/* Written by gtetrinet-ng-selfplay train --write-ratings: {id, display rating, games}. */
static const struct { const char *id; int rating, games; } ratings[] = {
#include "tn_bot_ratings.inc"
};

int tn_bot_level_of(const char *id)
{
    for (int i = 0; id && i < TN_BOT_LEVELS; i++)
        if (!strcmp(tn_bot_roster[i].id, id)) return i;
    return -1;
}

int tn_bot_rating(int level, int *games)
{
    if (games) *games = 0;
    if (level < 0 || level >= TN_BOT_LEVELS) return 0;
    for (size_t i = 0; i < sizeof ratings / sizeof ratings[0]; i++)
        if (ratings[i].id && !strcmp(ratings[i].id, tn_bot_roster[level].id)) {
            if (games) *games = ratings[i].games;
            return ratings[i].rating;
        }
    return 0;
}

void tn_bot_order(int order[TN_BOT_LEVELS])
{
    /* unrated levels keep their place behind the rated ones; equal ratings by enum order */
    for (int i = 0; i < TN_BOT_LEVELS; i++) order[i] = i;
    for (int i = 1; i < TN_BOT_LEVELS; i++)
        for (int k = i; k > 0; k--) {
            int ga, gb, ra = tn_bot_rating(order[k - 1], &ga), rb = tn_bot_rating(order[k], &gb);
            long ka = ga ? ra : 1000000L + order[k - 1], kb = gb ? rb : 1000000L + order[k];
            if (ka <= kb) break;
            int t = order[k]; order[k] = order[k - 1]; order[k - 1] = t;
        }
}

int tn_bot_next_level(int level)
{
    int order[TN_BOT_LEVELS];
    tn_bot_order(order);
    for (int i = 0; i < TN_BOT_LEVELS; i++)
        if (order[i] == level) return order[(i + 1) % TN_BOT_LEVELS];
    return order[0];
}

void tn_bot_init(tn_bot *b, int think_ms)
{
    static const tn_bot_params p = {0, 0, CLASSIC_WEIGHTS};
    tn_bot_init_params(b, &p, 0);
    b->think_ms = think_ms;
}

void tn_bot_init_params(tn_bot *b, const tn_bot_params *p, unsigned seed)
{
    memset(b, 0, sizeof *b);
    b->think_ms = p->think_ms;
    b->mistake_pct = p->mistake_pct;
    b->w_height = p->w_height;
    b->w_lines = p->w_lines;
    b->w_holes = p->w_holes;
    b->w_bump = p->w_bump;
    b->w_well = p->w_well;
    b->sp_self = p->sp_self;
    b->sp_hoard = p->sp_hoard;
    b->last_block = TN_NO_BLOCK;
    b->rng = seed * 2654435761u + 12345u;
}

void tn_bot_init_level(tn_bot *b, int level, unsigned seed)
{
    if (level < 0 || level >= TN_BOT_LEVELS) level = TN_BOT_NORMAL;
    tn_bot_init_params(b, &tn_bot_roster[level].p, seed);
}

static unsigned bot_rand(tn_bot *b)
{
    b->rng = b->rng * 1103515245u + 12345u;
    return (b->rng >> 16) & 0x7fff;
}

static int fits(const tn_game *g, int block, int orient, int bx, int by)
{
    const char (*sh)[4] = tn_game_shape(g, block, orient);
    const char (*f)[TN_FIELD_W] = g->field;
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < 4; x++) {
            if (!sh[y][x]) continue;
            int fx = bx + x, fy = by + y;
            if (fx < 0 || fx >= TN_FIELD_W || fy < 0 || fy >= TN_FIELD_H || f[fy][fx]) return 0;
        }
    return 1;
}

static long score_field(const tn_bot *b, const tn_field f)
{
    int heights[TN_FIELD_W], holes = 0, agg = 0, bump = 0, lines = 0, well = 0;
    for (int y = 0; y < TN_FIELD_H; y++) {
        int full = 1;
        for (int x = 0; x < TN_FIELD_W; x++) if (!f[y][x]) full = 0;
        lines += full;
    }
    for (int x = 0; x < TN_FIELD_W; x++) {
        int y = 0;
        while (y < TN_FIELD_H && !f[y][x]) y++;
        heights[x] = TN_FIELD_H - y;
        agg += heights[x];
        for (; y < TN_FIELD_H; y++) if (!f[y][x]) holes++;
    }
    for (int x = 0; x + 1 < TN_FIELD_W; x++) bump += heights[x] > heights[x + 1] ? heights[x] - heights[x + 1] : heights[x + 1] - heights[x];
    /* the deepest column lower than both neighbours, up to four: room for a tetris */
    for (int x = 0; x < TN_FIELD_W; x++) {
        int l = x > 0 ? heights[x - 1] : TN_FIELD_H, r = x + 1 < TN_FIELD_W ? heights[x + 1] : TN_FIELD_H;
        int d = (l < r ? l : r) - heights[x];
        if (d > 4) d = 4;
        if (d > well) well = d;
    }
    return -(long)b->w_height * agg + (long)b->w_lines * lines - (long)b->w_holes * holes - (long)b->w_bump * bump +
           (long)b->w_well * well;
}

static void choose(tn_bot *b, const tn_client *c)
{
    const tn_game *g = &c->game;
    long best = -0x7fffffffL;
    b->have_goal = 0;
    /* a mistake: every fitting place scores at random, so an arbitrary one wins */
    int mistake = b->mistake_pct > 0 && (int)(bot_rand(b) % 100) < b->mistake_pct;
    for (int o = 0; o < tn_game_orients(g, g->block); o++)
        for (int x = -3; x < TN_FIELD_W; x++) {
            if (!fits(g, g->block, o, x, 0)) continue;
            int y = 0;
            while (fits(g, g->block, o, x, y + 1)) y++;
            tn_field t;
            memcpy(t, g->field, sizeof t);
            const char (*sh)[4] = tn_game_shape(g, g->block, o);
            for (int r = 0; r < 4; r++)
                for (int q = 0; q < 4; q++)
                    if (sh[r][q]) t[y + r][x + q] = sh[r][q];
            long s = mistake ? (long)bot_rand(b) : score_field(b, t);
            if (s > best) { best = s; b->goal_x = x; b->goal_orient = o; b->have_goal = 1; }
        }
}

static int stack_height(const tn_field f)
{
    for (int y = 0; y < TN_FIELD_H; y++)
        for (int x = 0; x < TN_FIELD_W; x++)
            if (f[y][x]) return TN_FIELD_H - y;
    return 0;
}

/* Uses or discards the first special; 0 if it is kept for later (the bot goes on placing). */
static int use_special(const tn_bot *b, tn_client *c)
{
    int sb = tn_sb_from_cell(c->game.specials[0]);
    int good = sb == TN_SB_CLEARLINE || sb == TN_SB_NUKE || sb == TN_SB_GRAVITY || sb == TN_SB_SWITCH ||
               sb == TN_SB_IMMUNITY || sb == TN_SB_CLEARCOLUMN;
    if (good) {
        /* helpful ones on ourselves when the stack is high, switch onto the lowest opponent */
        if (sb == TN_SB_SWITCH) {
            int best = 0, low = TN_FIELD_H + 1;
            for (int i = 1; i <= TN_MAX_SLOTS; i++)
                if (i != c->me && c->slot[i].playing && stack_height((const char (*)[TN_FIELD_W])c->slot[i].field) < low) {
                    low = stack_height((const char (*)[TN_FIELD_W])c->slot[i].field);
                    best = i;
                }
            if (best && low + 4 < stack_height(c->game.field)) tn_client_special(c, best);
            else if (c->game.nspecials > 4) tn_client_action(c, TN_ACT_DISCARD);
            else return 0;
            return 1;
        }
        if (stack_height(c->game.field) > b->sp_self || c->game.nspecials > 4) { tn_client_special(c, c->me); return 1; }
        return 0;
    }
    /* harmful ones on the opponent with the highest stack */
    int best = 0, high = -1;
    for (int i = 1; i <= TN_MAX_SLOTS; i++)
        if (i != c->me && c->slot[i].playing && stack_height((const char (*)[TN_FIELD_W])c->slot[i].field) > high) {
            high = stack_height((const char (*)[TN_FIELD_W])c->slot[i].field);
            best = i;
        }
    /* a hoarder saves them up for one blow, unless somebody is close to losing already */
    if (best && c->game.nspecials < b->sp_hoard && high < 12) return 0;
    if (best) tn_client_special(c, best);
    else tn_client_action(c, TN_ACT_DISCARD);
    return 1;
}

void tn_bot_update(tn_bot *b, tn_client *c, int dt_ms)
{
    if (!c->playing || c->paused) return;
    b->timer -= dt_ms;
    if (b->timer > 0) return;
    b->timer = b->think_ms;
    if (c->game.nspecials > 0 && use_special(b, c)) return;
    tn_game *g = &c->game;
    if (g->block == TN_NO_BLOCK || c->spawn_wait > 0) { b->have_goal = 0; b->last_block = TN_NO_BLOCK; return; }
    /* a new piece (or the field changed under it): plan again */
    if (b->last_block != g->block || g->by < b->last_by || !b->have_goal) {
        choose(b, c);
        b->last_block = g->block;
    }
    b->last_by = g->by;
    if (!b->have_goal) { tn_client_action(c, TN_ACT_DROP); return; }
    if (g->orient != b->goal_orient) {
        int o = g->orient;
        tn_client_action(c, TN_ACT_ROT_CW);
        if (g->orient == o) { tn_client_action(c, TN_ACT_DROP); b->have_goal = 0; }
        return;
    }
    if (g->bx < b->goal_x) { int x = g->bx; tn_client_action(c, TN_ACT_RIGHT); if (g->bx == x) b->have_goal = 0; return; }
    if (g->bx > b->goal_x) { int x = g->bx; tn_client_action(c, TN_ACT_LEFT); if (g->bx == x) b->have_goal = 0; return; }
    tn_client_action(c, TN_ACT_DROP);
    b->have_goal = 0;
}
