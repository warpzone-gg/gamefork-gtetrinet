/*
 * gtetrinet-ng — bot ratings: the OpenSkill port against the kit's reference numbers, the
 * self-play schedule, the rating book file, headless matches and the rated roster.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tn_bot.h"
#include "tn_rating.h"
#include "tn_selfplay.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); } } while (0)
#define NEAR(a, b, eps) (fabs((a) - (b)) < (eps))

static void test_openskill(void)
{
    /* openskill's README example, as the kit's own test: 1 vs 1, first wins */
    tn_rating r[4] = {{TN_RATING_MU, TN_RATING_SIGMA}, {TN_RATING_MU, TN_RATING_SIGMA}};
    unsigned ranks[4] = {0, 1};
    tn_rating_rate(r, ranks, 2, TN_RATING_TAU);
    CHECK(NEAR(r[0].mu, 27.6354, 1e-3) && NEAR(r[1].mu, 22.3646, 1e-3));
    CHECK(NEAR(r[0].sigma, 8.0659, 1e-3) && NEAR(r[0].sigma, r[1].sigma, 1e-9));
    tn_rating n[2] = {tn_rating_default(), tn_rating_default()};
    tn_rating_rate(n, ranks, 2, 0);
    CHECK(n[0].sigma < r[0].sigma);
    /* a tie between equals moves no mean but shrinks sigma */
    tn_rating t[2] = {tn_rating_default(), tn_rating_default()};
    unsigned tie[2] = {0, 0};
    tn_rating_rate(t, tie, 2, TN_RATING_TAU);
    CHECK(NEAR(t[0].mu, TN_RATING_MU, 1e-9) && NEAR(t[1].mu, TN_RATING_MU, 1e-9) && t[0].sigma < TN_RATING_SIGMA);
    /* four places in order */
    for (int i = 0; i < 4; i++) r[i] = tn_rating_default();
    unsigned four[4] = {0, 1, 2, 3};
    tn_rating_rate(r, four, 4, TN_RATING_TAU);
    CHECK(r[0].mu > r[1].mu && r[1].mu > r[2].mu && r[2].mu > r[3].mu);
    CHECK(tn_rating_display(tn_rating_default()) == 1500);   /* ordinal 25 - 3 * 25/3 = 0 */
}

static void test_book_and_schedule(const char *dir)
{
    const char *ids[3] = {"a", "b", "c"};
    tn_book b;
    memset(&b, 0, sizeof b);
    unsigned ranks[3] = {0, 1, 2};
    for (int i = 0; i < 20; i++) tn_book_record(&b, ids, ranks, 3);
    CHECK(b.n == 3 && b.matches == 20 && tn_book_games(&b, "a") == 20);
    CHECK(tn_rating_ordinal(tn_book_get(&b, "a")) > tn_rating_ordinal(tn_book_get(&b, "c")));
    char path[1024];
    snprintf(path, sizeof path, "%sratings.json", dir);
    CHECK(tn_book_save(&b, path) == 0);
    tn_book l;
    CHECK(tn_book_load(&l, path) == 0);
    CHECK(l.n == 3 && l.matches == 20 && tn_book_games(&l, "b") == 20);
    CHECK(NEAR(tn_book_get(&l, "c").mu, tn_book_get(&b, "c").mu, 1e-12));
    snprintf(path, sizeof path, "%snone.json", dir);
    remove(path);
    CHECK(tn_book_load(&l, path) == 0 && l.n == 0);   /* no file: an empty book */

    /* the same seed schedules the same matches; seat 0 goes to the least played bot */
    const char *four[4] = {"a", "b", "c", "d"};
    int m1[8 * 2], m2[8 * 2];
    uint64_t s1[8], s2[8];
    tn_selfplay_schedule(42, 3, four, 4, &b, 2, 8, m1, s1);
    tn_selfplay_schedule(42, 3, four, 4, &b, 2, 8, m2, s2);
    CHECK(!memcmp(m1, m2, sizeof m1) && !memcmp(s1, s2, sizeof s1));
    CHECK(m1[0] == 3 || m1[1] == 3);   /* "d" never played */
    for (int m = 0; m < 8; m++) CHECK(m1[2 * m] != m1[2 * m + 1]);
    CHECK(s1[0] == tn_seed_for(42, 24) && s1[0] != s1[1]);
}

static void test_matches(void)
{
    /* reproducible: the same seed plays the same game */
    const tn_bot_params *seats[4];
    for (int i = 0; i < 4; i++) seats[i] = &tn_bot_roster[TN_BOT_NORMAL].p;
    tn_selfplay_result a, b;
    CHECK(tn_selfplay_match(seats, 4, 5, 0, &a) == 0);
    CHECK(tn_selfplay_match(seats, 4, 5, 0, &b) == 0);
#ifndef __APPLE__
    /* macOS loopback does not always deliver within the same step, so a seed replays the same
     * game only on Linux and Windows (where the bots are trained) */
    CHECK(!memcmp(a.ranks, b.ranks, sizeof a.ranks) && a.sim_ms == b.sim_ms && !memcmp(a.lines, b.lines, sizeof a.lines));
#endif
    int first = 0;
    for (int i = 0; i < 4; i++) first += a.ranks[i] == 0;
    CHECK(first == 1 && !a.timed_out && a.sim_ms > 10000);
    /* Hard beats Beginner nearly always, under both rule sets */
    int wins = 0, games = 0;
    for (int s = 0; s < 8; s++) {
        const tn_bot_params *duel[2] = {&tn_bot_roster[s % 2 ? TN_BOT_HARD : TN_BOT_BEGINNER].p, &tn_bot_roster[s % 2 ? TN_BOT_BEGINNER : TN_BOT_HARD].p};
        tn_selfplay_result r;
        if (tn_selfplay_match(duel, 2, 100 + (uint64_t)s, s / 4, &r) != 0) continue;
        games++;
        wins += r.ranks[s % 2 ? 0 : 1] < r.ranks[s % 2 ? 1 : 0];
    }
    printf("hard beat beginner in %d of %d games\n", wins, games);
    CHECK(games == 8 && wins >= 6);
}

static void test_roster(void)
{
    /* every offered strength is rated, the order is by rating, and the names grow with it */
    int order[TN_BOT_LEVELS], prev = -1;
    tn_bot_order(order);
    for (int i = 0; i < TN_BOT_LEVELS; i++) {
        int games, r = tn_bot_rating(order[i], &games);
        printf("%-9s %d (%d games)\n", tn_bot_roster[order[i]].id, r, games);
        CHECK(games >= 100);
        CHECK(r > prev);
        prev = r;
    }
    static const int expect[TN_BOT_LEVELS] = {TN_BOT_BEGINNER, TN_BOT_EASY, TN_BOT_NORMAL, TN_BOT_SKILLED, TN_BOT_HARD, TN_BOT_EXPERT};
    CHECK(!memcmp(order, expect, sizeof order));
    CHECK(tn_bot_next_level(TN_BOT_EASY) == TN_BOT_NORMAL && tn_bot_next_level(TN_BOT_EXPERT) == TN_BOT_BEGINNER);
    CHECK(tn_bot_level_of("skilled") == TN_BOT_SKILLED && tn_bot_level_of("nope") == -1);
    /* the old numbers keep their meaning (settings sync with older versions) */
    CHECK(!strcmp(tn_bot_roster[0].id, "easy") && !strcmp(tn_bot_roster[1].id, "normal") && !strcmp(tn_bot_roster[2].id, "hard"));
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "./";
    if (tn_net_init() != 0) return 1;
    test_openskill();
    test_book_and_schedule(dir);
    test_matches();
    test_roster();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
