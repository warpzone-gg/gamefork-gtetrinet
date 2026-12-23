/*
 * gtetrinet-ng-selfplay — headless self-play for the computer players (docs/BOTS.md).
 *
 *   train  rate the roster's bots against each other (OpenSkill), write bots/ratings.json,
 *          bots/registry.json and the table the game shows (src/core/tn_bot_ratings.inc)
 *   tune   look for better placement weights by playing a candidate against the current best
 *   match  one match, for a look at the speed
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tn_rating.h"
#include "tn_selfplay.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static double wall(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* ---------------------------------------------------------------- parallel matches */

typedef struct job {
    const tn_bot_params *seats[TN_MAX_SLOTS];
    int n, scenario, failed;
    uint64_t seed;
    tn_selfplay_result res;
} job;

static job *jobs;
static int njobs, next_job;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void *worker(void *arg)
{
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&lock);
        int i = next_job < njobs ? next_job++ : -1;
        pthread_mutex_unlock(&lock);
        if (i < 0) return NULL;
        jobs[i].failed = tn_selfplay_match(jobs[i].seats, jobs[i].n, jobs[i].seed, jobs[i].scenario, &jobs[i].res) != 0;
    }
}

/* Runs every job on threads; results stay in job order. */
static void run_jobs(job *j, int n, int threads)
{
    jobs = j; njobs = n; next_job = 0;
    if (threads > n) threads = n;
    if (threads < 1) threads = 1;
    pthread_t t[256];
    if (threads > 256) threads = 256;
    for (int i = 0; i < threads; i++) pthread_create(&t[i], NULL, worker, NULL);
    for (int i = 0; i < threads; i++) pthread_join(t[i], NULL);
}

static int default_threads(void)
{
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n < 1 ? 1 : n > 64 ? 64 : (int)n;
}

/* ---------------------------------------------------------------- files */

static void params_json(FILE *f, const tn_bot_params *p)
{
    fprintf(f, "{ \"think_ms\": %d, \"mistake_pct\": %d, \"w_height\": %d, \"w_lines\": %d, \"w_holes\": %d, \"w_bump\": %d, \"w_well\": %d, \"sp_self\": %d, \"sp_hoard\": %d }",
            p->think_ms, p->mistake_pct, p->w_height, p->w_lines, p->w_holes, p->w_bump, p->w_well, p->sp_self, p->sp_hoard);
}

static int write_registry(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "{\n  \"bots\": [\n");
    for (int i = 0; i < TN_BOT_LEVELS; i++) {
        fprintf(f, "    { \"id\": \"%s\", \"name\": \"%s\", \"params\": ", tn_bot_roster[i].id, tn_bot_roster[i].name);
        params_json(f, &tn_bot_roster[i].p);
        fprintf(f, " }%s\n", i + 1 < TN_BOT_LEVELS ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
    return fclose(f) == 0 ? 0 : -1;
}

static int write_ratings_inc(const char *path, const tn_book *b, uint64_t base_seed)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "/* Written by gtetrinet-ng-selfplay train (base seed %llu, %llu matches); do not edit. */\n",
            (unsigned long long)base_seed, (unsigned long long)b->matches);
    for (int i = 0; i < TN_BOT_LEVELS; i++) {
        const char *id = tn_bot_roster[i].id;
        if (!tn_book_games(b, id)) continue;
        tn_rating r = tn_book_get(b, id);
        fprintf(f, "{\"%s\", %ld, %llu}, /* mu %.3f sigma %.3f */\n", id, tn_rating_display(r),
                (unsigned long long)tn_book_games(b, id), r.mu, r.sigma);
    }
    return fclose(f) == 0 ? 0 : -1;
}

/* ---------------------------------------------------------------- commands */

static const char *arg(int argc, char **argv, const char *name, const char *def)
{
    for (int i = 0; i + 1 < argc; i++) if (!strcmp(argv[i], name)) return argv[i + 1];
    return def;
}

static int cmd_train(int argc, char **argv)
{
    int rounds = atoi(arg(argc, argv, "--rounds", "12")), per = atoi(arg(argc, argv, "--per-round", "48"));
    int threads = atoi(arg(argc, argv, "--threads", "0"));
    uint64_t base = strtoull(arg(argc, argv, "--seed", "42"), NULL, 10);
    const char *book_path = arg(argc, argv, "--book", "bots/ratings.json");
    const char *reg_path = arg(argc, argv, "--registry", NULL);
    const char *inc_path = arg(argc, argv, "--write-ratings", NULL);
    int first = atoi(arg(argc, argv, "--first-round", "0"));
    if (threads <= 0) threads = default_threads();
    if (rounds < 1 || per < 1 || per > 4096) { fprintf(stderr, "bad --rounds/--per-round\n"); return 2; }
    tn_book book;
    if (tn_book_load(&book, book_path) != 0) { fprintf(stderr, "cannot read %s\n", book_path); return 1; }
    const char *ids[TN_BOT_LEVELS];
    for (int i = 0; i < TN_BOT_LEVELS; i++) ids[i] = tn_bot_roster[i].id;
    /* the cross-section: 1v1 and free-for-alls of four and six, classic and TetriNET 2 rules */
    static const int seats_of[3] = {2, 4, 6};
    job *j = calloc((size_t)per, sizeof *j);
    int *pick = calloc((size_t)per * 6, sizeof *pick);
    uint64_t *seeds = calloc((size_t)per, sizeof *seeds);
    if (!j || !pick || !seeds) return 1;
    double t0 = wall();
    long long sim = 0, played = 0, aborted = 0, ties = 0;
    for (int r = first; r < first + rounds; r++) {
        int seats = seats_of[r % 3];
        tn_selfplay_schedule(base, (uint64_t)r, ids, TN_BOT_LEVELS, &book, seats, per, pick, seeds);
        memset(j, 0, sizeof *j * (size_t)per);
        for (int m = 0; m < per; m++) {
            j[m].n = seats;
            j[m].seed = seeds[m];
            j[m].scenario = (int)(((uint64_t)r * (uint64_t)per + (uint64_t)m) % 2);
            for (int s = 0; s < seats; s++) j[m].seats[s] = &tn_bot_roster[pick[m * seats + s]].p;
        }
        run_jobs(j, per, threads);
        for (int m = 0; m < per; m++) {
            played++;
            if (j[m].failed) { aborted++; continue; }
            ties += j[m].res.timed_out;
            sim += j[m].res.sim_ms;
            const char *names[6];
            for (int s = 0; s < seats; s++) names[s] = ids[pick[m * seats + s]];
            tn_book_record(&book, names, j[m].res.ranks, seats);
        }
        fprintf(stderr, "round %d (%d seats): %lld matches, %.0f s, %.0fx real time\n", r, seats, played, wall() - t0,
                (double)sim / 1000.0 / (wall() - t0));
    }
    printf("%lld matches (%lld not rated, %lld ended by the time limit), %.1f h of play in %.0f s on %d threads\n",
           played, aborted, ties, (double)sim / 3.6e6, wall() - t0, threads);
    int order[TN_BOT_LEVELS];
    for (int i = 0; i < TN_BOT_LEVELS; i++) order[i] = i;
    for (int i = 1; i < TN_BOT_LEVELS; i++)
        for (int k = i; k > 0 && tn_rating_ordinal(tn_book_get(&book, ids[order[k]])) > tn_rating_ordinal(tn_book_get(&book, ids[order[k - 1]])); k--) {
            int t = order[k]; order[k] = order[k - 1]; order[k - 1] = t;
        }
    for (int i = 0; i < TN_BOT_LEVELS; i++) {
        tn_rating rt = tn_book_get(&book, ids[order[i]]);
        printf("  %-9s %5ld  (mu %6.2f sigma %5.2f, %llu games)\n", ids[order[i]], tn_rating_display(rt), rt.mu, rt.sigma,
               (unsigned long long)tn_book_games(&book, ids[order[i]]));
    }
    int rc = 0;
    if (tn_book_save(&book, book_path) != 0) { fprintf(stderr, "cannot write %s\n", book_path); rc = 1; }
    if (reg_path && write_registry(reg_path) != 0) { fprintf(stderr, "cannot write %s\n", reg_path); rc = 1; }
    if (inc_path && write_ratings_inc(inc_path, &book, base) != 0) { fprintf(stderr, "cannot write %s\n", inc_path); rc = 1; }
    free(j); free(pick); free(seeds);
    return rc;
}

/* Score of a against b: wins of a over games, both seats, both rule sets. */
static double duel(const tn_bot_params *a, const tn_bot_params *b, int games, uint64_t base, int threads, long long *sim)
{
    job *j = calloc((size_t)games, sizeof *j);
    if (!j) return 0;
    for (int m = 0; m < games; m++) {
        j[m].n = 2;
        j[m].seed = tn_seed_for(base, (uint64_t)m / 2);   /* the same seed with seats swapped */
        j[m].scenario = (m / 2) % 2;
        j[m].seats[m % 2] = a;
        j[m].seats[1 - m % 2] = b;
    }
    run_jobs(j, games, threads);
    double score = 0;
    int n = 0;
    for (int m = 0; m < games; m++) {
        if (j[m].failed) continue;
        unsigned ra = j[m].res.ranks[m % 2], rb = j[m].res.ranks[1 - m % 2];
        score += ra < rb ? 1.0 : ra == rb ? 0.5 : 0.0;
        n++;
        *sim += j[m].res.sim_ms;
    }
    free(j);
    return n ? score / n : 0;
}

static int cmd_tune(int argc, char **argv)
{
    int iters = atoi(arg(argc, argv, "--iterations", "40")), games = atoi(arg(argc, argv, "--games", "96"));
    int threads = atoi(arg(argc, argv, "--threads", "0"));
    uint64_t base = strtoull(arg(argc, argv, "--seed", "7"), NULL, 10);
    int level = tn_bot_level_of(arg(argc, argv, "--from", "expert"));
    if (threads <= 0) threads = default_threads();
    if (level < 0 || games < 2) { fprintf(stderr, "bad --from/--games\n"); return 2; }
    tn_bot_params best = tn_bot_roster[level].p;
    uint64_t rng = base;
    long long sim = 0;
    double t0 = wall();
    for (int it = 0; it < iters; it++) {
        tn_bot_params cand = best;
        int *w[7] = {&cand.w_height, &cand.w_lines, &cand.w_holes, &cand.w_bump, &cand.w_well, &cand.sp_self, &cand.sp_hoard};
        /* change one or two parameters: weights by up to a quarter (the well weight by up to
         * 150), the special thresholds by up to 3 */
        for (int k = 0, nk = 1 + (int)tn_splitmix_below(&rng, 2); k < nk; k++) {
            int i = (int)tn_splitmix_below(&rng, 7);
            int span = i == 4 ? 150 : i >= 5 ? 3 : *w[i] / 4 + 10;
            *w[i] += (int)tn_splitmix_below(&rng, (uint64_t)(2 * span + 1)) - span;
            if (*w[i] < (i == 6 ? 1 : 0)) *w[i] = i == 6 ? 1 : 0;
            if (i >= 5 && *w[i] > 18) *w[i] = 18;
        }
        double s = duel(&cand, &best, games, tn_seed_for(base, (uint64_t)it + 1000), threads, &sim);
        /* a lucky set of seeds is no improvement: a winner plays again on fresh ones */
        double s2 = s >= 0.55 ? duel(&cand, &best, games, tn_seed_for(base, (uint64_t)it + 500000), threads, &sim) : 0;
        int keep = s >= 0.55 && s2 >= 0.53;
        printf("%2d  %4d %4d %4d %4d %4d %2d %2d  scores %.3f against the best", it, cand.w_height, cand.w_lines, cand.w_holes,
               cand.w_bump, cand.w_well, cand.sp_self, cand.sp_hoard, s);
        if (s >= 0.55) printf(", %.3f on fresh seeds", s2);
        printf("%s\n", keep ? "  -> new best" : "");
        fflush(stdout);
        if (keep) best = cand;
    }
    double s = duel(&best, &tn_bot_roster[level].p, games * 2, tn_seed_for(base, 999999), threads, &sim);
    printf("best: w_height %d, w_lines %d, w_holes %d, w_bump %d, w_well %d, sp_self %d, sp_hoard %d; scores %.3f against %s's weights "
           "(%d fresh games); %.1f h of play in %.0f s\n", best.w_height, best.w_lines, best.w_holes, best.w_bump, best.w_well, best.sp_self, best.sp_hoard, s,
           tn_bot_roster[level].id, games * 2, (double)sim / 3.6e6, wall() - t0);
    return 0;
}

static int cmd_match(int argc, char **argv)
{
    int n = atoi(arg(argc, argv, "--seats", "4"));
    uint64_t seed = strtoull(arg(argc, argv, "--seed", "1"), NULL, 10);
    int level = tn_bot_level_of(arg(argc, argv, "--bot", "hard"));
    if (level < 0 || n < 2 || n > TN_MAX_SLOTS) return 2;
    const tn_bot_params *seats[TN_MAX_SLOTS];
    for (int i = 0; i < n; i++) seats[i] = &tn_bot_roster[level].p;
    tn_selfplay_result r;
    double t0 = wall();
    if (tn_selfplay_match(seats, n, seed, atoi(arg(argc, argv, "--scenario", "0")), &r) != 0) { fprintf(stderr, "match failed\n"); return 1; }
    printf("%.1f s of play in %.2f s;", r.sim_ms / 1000.0, wall() - t0);
    for (int i = 0; i < n; i++) printf(" seat %d place %u (%u lines)", i + 1, r.ranks[i] + 1, r.lines[i]);
    printf("%s\n", r.timed_out ? " [time limit]" : "");
    return 0;
}

int main(int argc, char **argv)
{
    if (tn_net_init() != 0) return 1;
    if (argc >= 2 && !strcmp(argv[1], "train")) return cmd_train(argc, argv);
    if (argc >= 2 && !strcmp(argv[1], "tune")) return cmd_tune(argc, argv);
    if (argc >= 2 && !strcmp(argv[1], "match")) return cmd_match(argc, argv);
    fprintf(stderr, "usage: gtetrinet-ng-selfplay train [--rounds N] [--per-round N] [--seed N] [--threads N]\n"
                    "                                   [--book bots/ratings.json] [--registry bots/registry.json]\n"
                    "                                   [--write-ratings src/core/tn_bot_ratings.inc]\n"
                    "       gtetrinet-ng-selfplay tune [--from expert] [--iterations N] [--games N] [--seed N]\n"
                    "       gtetrinet-ng-selfplay match [--bot hard] [--seats N] [--seed N] [--scenario 0|1]\n");
    return 2;
}
