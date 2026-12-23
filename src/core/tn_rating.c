/*
 * gtetrinet-ng — OpenSkill ratings and self-play scheduling (see tn_rating.h).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "tn_rating.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

tn_rating tn_rating_default(void) { tn_rating r = {TN_RATING_MU, TN_RATING_SIGMA}; return r; }
double tn_rating_ordinal(tn_rating r) { return r.mu - 3.0 * r.sigma; }
long tn_rating_display(tn_rating r) { return lround(1500.0 + tn_rating_ordinal(r) * 40.0); }

void tn_rating_rate(tn_rating *r, const unsigned *ranks, int n, double tau)
{
    if (n > 64) return;
    for (int i = 0; i < n; i++) r[i].sigma = sqrt(r[i].sigma * r[i].sigma + tau * tau);
    if (n < 2) return;
    double c = 0, e[64], sum_q[64], a[64], s2[64];
    for (int i = 0; i < n; i++) { s2[i] = r[i].sigma * r[i].sigma; c += s2[i] + TN_RATING_BETA * TN_RATING_BETA; }
    c = sqrt(c);
    for (int i = 0; i < n; i++) e[i] = exp(r[i].mu / c);
    for (int q = 0; q < n; q++) {
        sum_q[q] = 0; a[q] = 0;
        for (int i = 0; i < n; i++) {
            if (ranks[i] >= ranks[q]) sum_q[q] += e[i];
            if (ranks[i] == ranks[q]) a[q] += 1;
        }
    }
    tn_rating out[64];
    for (int i = 0; i < n; i++) {
        double omega = 0, delta = 0;
        for (int q = 0; q < n; q++) {
            if (ranks[q] > ranks[i]) continue;
            double quotient = e[i] / sum_q[q];
            omega += (q == i ? 1.0 - quotient : -quotient) / a[q];
            delta += quotient * (1.0 - quotient) / a[q];
        }
        double gamma = sqrt(s2[i]) / c;
        omega *= s2[i] / c;
        delta *= gamma * s2[i] / (c * c);
        double shrink = 1.0 - delta;
        if (shrink < TN_RATING_KAPPA) shrink = TN_RATING_KAPPA;
        out[i].mu = r[i].mu + omega;
        out[i].sigma = sqrt(s2[i] * shrink);
    }
    memcpy(r, out, sizeof out[0] * (size_t)n);
}

uint64_t tn_splitmix(uint64_t *s)
{
    *s += 0x9e3779b97f4a7c15ull;
    uint64_t z = *s;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

uint64_t tn_splitmix_below(uint64_t *s, uint64_t n)
{
    /* the high 64 bits of a 128-bit product, without __int128 (MSVC, 32-bit targets) */
    uint64_t x = tn_splitmix(s);
    uint64_t xl = x & 0xffffffffu, xh = x >> 32, nl = n & 0xffffffffu, nh = n >> 32;
    uint64_t ll = xl * nl, lh = xl * nh, hl = xh * nl, hh = xh * nh;
    uint64_t mid = (ll >> 32) + (lh & 0xffffffffu) + (hl & 0xffffffffu);
    return hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
}

uint64_t tn_seed_for(uint64_t base, uint64_t index)
{
    uint64_t s = base ^ (index * 0xd1b54a32d192ed03ull);
    return tn_splitmix(&s);
}

static tn_book_entry *book_find(const tn_book *b, const char *id)
{
    for (int i = 0; i < b->n; i++)
        if (!strcmp(b->e[i].id, id)) return (tn_book_entry *)&b->e[i];
    return NULL;
}

tn_rating tn_book_get(const tn_book *b, const char *id)
{
    const tn_book_entry *e = book_find(b, id);
    return e ? e->r : tn_rating_default();
}

uint64_t tn_book_games(const tn_book *b, const char *id)
{
    const tn_book_entry *e = book_find(b, id);
    return e ? e->games : 0;
}

void tn_book_record(tn_book *b, const char *const *ids, const unsigned *ranks, int n)
{
    tn_rating r[64];
    if (n < 1 || n > 64) return;
    for (int i = 0; i < n; i++) r[i] = tn_book_get(b, ids[i]);
    tn_rating_rate(r, ranks, n, TN_RATING_TAU);
    for (int i = 0; i < n; i++) {
        tn_book_entry *e = book_find(b, ids[i]);
        if (!e) {
            if (b->n >= TN_BOOK_MAX) continue;
            e = &b->e[b->n++];
            memset(e, 0, sizeof *e);
            snprintf(e->id, sizeof e->id, "%s", ids[i]);
        }
        e->r = r[i];
        e->games++;
    }
    b->matches++;
}

/* Sorted by id, as the kit's BTreeMap writes it. */
static int by_id(const void *x, const void *y) { return strcmp(((const tn_book_entry *)x)->id, ((const tn_book_entry *)y)->id); }

int tn_book_save(const tn_book *b, const char *path)
{
    tn_book s = *b;
    qsort(s.e, (size_t)s.n, sizeof s.e[0], by_id);
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    fprintf(f, "{\n  \"ratings\": {");
    for (int i = 0; i < s.n; i++)
        fprintf(f, "%s\n    \"%s\": {\n      \"mu\": %.17g,\n      \"sigma\": %.17g,\n      \"games\": %llu\n    }", i ? "," : "",
                s.e[i].id, s.e[i].r.mu, s.e[i].r.sigma, (unsigned long long)s.e[i].games);
    fprintf(f, "%s},\n  \"matches\": %llu\n}\n", s.n ? "\n  " : "", (unsigned long long)s.matches);
    if (fclose(f) != 0) { remove(tmp); return -1; }
    remove(path);
    return rename(tmp, path) == 0 ? 0 : -1;
}

/* A small reader for the book's own shape: {"ratings":{"id":{"mu":..,"sigma":..,"games":..},..},"matches":N} */
static const char *skip_ws(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; return p; }

static const char *read_string(const char *p, char *out, size_t n)
{
    if (*p != '"') return NULL;
    size_t k = 0;
    for (p++; *p && *p != '"'; p++) {
        if (*p == '\\' || k + 1 >= n) return NULL;
        out[k++] = *p;
    }
    if (*p != '"') return NULL;
    out[k] = 0;
    return p + 1;
}

int tn_book_load(tn_book *b, const char *path)
{
    memset(b, 0, sizeof *b);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static char buf[1 << 16];
    size_t len = fread(buf, 1, sizeof buf - 1, f);
    int big = !feof(f);
    fclose(f);
    if (big) return -1;
    buf[len] = 0;
    const char *m = strstr(buf, "\"matches\"");
    if (m && (m = strchr(m, ':'))) b->matches = strtoull(m + 1, NULL, 10);
    const char *p = strstr(buf, "\"ratings\"");
    if (!p || !(p = strchr(p, '{'))) return -1;
    p = skip_ws(p + 1);
    while (*p == '"') {
        if (b->n >= TN_BOOK_MAX) return -1;
        tn_book_entry *e = &b->e[b->n];
        memset(e, 0, sizeof *e);
        e->r = tn_rating_default();
        if (!(p = read_string(p, e->id, sizeof e->id))) return -1;
        p = skip_ws(p);
        if (*p++ != ':') return -1;
        p = skip_ws(p);
        if (*p++ != '{') return -1;
        for (;;) {
            char key[16];
            p = skip_ws(p);
            if (*p == '}') { p++; break; }
            if (!(p = read_string(p, key, sizeof key))) return -1;
            p = skip_ws(p);
            if (*p++ != ':') return -1;
            char *end;
            double v = strtod(p, &end);
            if (end == p) return -1;
            p = skip_ws(end);
            if (!strcmp(key, "mu")) e->r.mu = v;
            else if (!strcmp(key, "sigma")) e->r.sigma = v;
            else if (!strcmp(key, "games")) e->games = (uint64_t)v;
            if (*p == ',') p++;
        }
        b->n++;
        p = skip_ws(p);
        if (*p == ',') p = skip_ws(p + 1);
    }
    return *p == '}' ? 0 : -1;
}

void tn_selfplay_schedule(uint64_t base_seed, uint64_t round, const char *const *bots, int nbots,
                          const tn_book *book, int seats, int count, int *out, uint64_t *seeds)
{
    if (nbots <= 0 || seats <= 0 || nbots > 64) return;
    uint64_t rng = tn_seed_for(base_seed, round * 0x10000001ull);
    uint64_t games[64];
    for (int i = 0; i < nbots; i++) games[i] = tn_book_games(book, bots[i]);
    for (int m = 0; m < count; m++) {
        uint64_t index = round * (uint64_t)count + (uint64_t)m;
        uint64_t min = games[0];
        for (int i = 1; i < nbots; i++) if (games[i] < min) min = games[i];
        int fresh[64], nf = 0;
        for (int i = 0; i < nbots; i++) if (games[i] == min) fresh[nf++] = i;
        int *seat = out + (size_t)m * (size_t)seats;
        seat[0] = fresh[tn_splitmix_below(&rng, (uint64_t)nf)];
        double anchor = tn_rating_ordinal(tn_book_get(book, bots[seat[0]]));
        for (int s = 1; s < seats; s++) {
            int pool[64], np = 0;
            for (int i = 0; i < nbots; i++) {
                int used = 0;
                for (int k = 0; k < s; k++) used |= seat[k] == i;
                if (nbots < seats || !used) pool[np++] = i;
            }
            int best = -1;
            for (int t = 0; t < 3; t++) {
                int c = pool[tn_splitmix_below(&rng, (uint64_t)np)];
                if (best < 0 || fabs(tn_rating_ordinal(tn_book_get(book, bots[c])) - anchor) <
                                    fabs(tn_rating_ordinal(tn_book_get(book, bots[best])) - anchor))
                    best = c;
            }
            seat[s] = best;
        }
        for (int i = seats - 1; i >= 1; i--) {
            int j = (int)tn_splitmix_below(&rng, (uint64_t)i + 1);
            int t = seat[i]; seat[i] = seat[j]; seat[j] = t;
        }
        for (int s = 0; s < seats; s++) games[seat[s]]++;
        seeds[m] = tn_seed_for(base_seed, index);
    }
}
