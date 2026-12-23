/*
 * gtetrinet-ng — replays through the Warpzone kit (see replay.h).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "replay.h"
#include "i18n.h"
#include "version.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#if defined(GTN_WARPZONE) && !defined(GTN_BASELINE_OFF)
#include "warpzone.h"
#define GTN_REPLAY_WZ 1
#else
#define GTN_REPLAY_WZ 0
#endif

#define GAME "gtetrinet-ng"
#define KEEP GTN_REPLAY_FILES   /* the newest replays kept on this machine */

gtn_replay_view gtn_rv;
gtn_replay_file gtn_replay_files[GTN_REPLAY_FILES];
int gtn_replay_nfiles, gtn_replay_sel;

static int enabled = 1;
static char dir_override[600];
static char dir_cache[600];
static char last_file[700];

int gtn_replay_available(void) { return GTN_REPLAY_WZ; }
void gtn_replay_set_enabled(int on) { enabled = on; }
void gtn_replay_set_dir(const char *dir) { snprintf(dir_override, sizeof dir_override, "%s", dir ? dir : ""); }
const char *gtn_replay_last_file(void) { return last_file; }

/* ---------------------------------------------------------------- files */

#ifdef _WIN32
static int to_wide(const char *s, wchar_t *w, int n) { return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) > 0; }
static int make_dir(const char *p)
{
    wchar_t w[700];
    if (!to_wide(p, w, 700)) return -1;
    return CreateDirectoryW(w, NULL) || GetLastError() == ERROR_ALREADY_EXISTS ? 0 : -1;
}
#if GTN_REPLAY_WZ
static int remove_file(const char *p)
{
    wchar_t w[700];
    return to_wide(p, w, 700) && DeleteFileW(w) ? 0 : -1;
}
#endif
#else
static int make_dir(const char *p) { return mkdir(p, 0700) == 0 || access(p, F_OK) == 0 ? 0 : -1; }
#if GTN_REPLAY_WZ
static int remove_file(const char *p) { return remove(p); }
#endif
#endif

static int make_dirs(const char *path)
{
    char p[600];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/' || *s == '\\') {
            char c = *s;
            *s = 0;
            if (!(s > p && s[-1] == ':')) make_dir(p);   /* not "C:" */
            *s = c;
        }
    return make_dir(p);
}

int gtn_kit_home(char *out, size_t n)
{
    if (n) out[0] = 0;
#if GTN_REPLAY_WZ
    /* the kit's home: the save folder is <home>/saves/<account>/<game> */
    char *save = wz_accounts_save_dir(NULL, GAME);
    if (!save) return -1;
    char home[500];
    snprintf(home, sizeof home, "%s", save);
    wz_string_free(save);
    int cut = -1;
    for (int i = 0; home[i]; i++)
        if ((home[i] == '/' || home[i] == '\\') && !strncmp(home + i + 1, "saves", 5) &&
            (home[i + 6] == '/' || home[i + 6] == '\\'))
            cut = i;
    if (cut <= 0 || (size_t)cut >= n) return -1;
    home[cut] = 0;
    snprintf(out, n, "%s", home);
    return 0;
#else
    return -1;
#endif
}

const char *gtn_replay_dir(void)
{
    if (dir_override[0]) { make_dirs(dir_override); return dir_override; }
    if (dir_cache[0]) return dir_cache;
    char home[500];
    if (gtn_kit_home(home, sizeof home) == 0) {
        char sep = strchr(home, '\\') ? '\\' : '/';
        snprintf(dir_cache, sizeof dir_cache, "%s%creplays%c%s", home, sep, sep, GAME);
        if (make_dirs(dir_cache) != 0) dir_cache[0] = 0;
    }
    return dir_cache;
}

typedef struct name_t { char s[300]; long long key; } name_t;

/* *.wzreplay in the folder: up to max, newest first (by the number in the name) */
static int list_files(const char *dir, name_t *out, int max)
{
    int n = 0;
#ifdef _WIN32
    wchar_t pat[700];
    char p[700];
    snprintf(p, sizeof p, "%s\\*.wzreplay", dir);
    if (!to_wide(p, pat, 700)) return 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char name[300];
        if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof name, NULL, NULL) <= 0) continue;
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *name = e->d_name;
        size_t l = strlen(name);
        if (l < 10 || strcmp(name + l - 9, ".wzreplay")) continue;
#endif
        name_t t;
        snprintf(t.s, sizeof t.s, "%s", name);
        t.key = atoll(name) * 100 + (strchr(name, '-') ? atoi(strchr(name, '-') + 1) % 100 : 0);
        /* insertion, newest first; the oldest falls out when full */
        int k = n < max ? n++ : max;
        while (k > 0 && out[k - 1].key < t.key) { if (k < max) out[k] = out[k - 1]; k--; }
        if (k < max) out[k] = t;
#ifdef _WIN32
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
    return n;
}

#if GTN_REPLAY_WZ
/* ---------------------------------------------------------------- JSON, just what we need */

static const char *skip_ws(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; return p; }

/* the string at p ('"'), into out as UTF-8; returns the character after it */
static const char *jstring(const char *p, char *out, size_t n)
{
    size_t o = 0;
    if (*p != '"') { if (n) out[0] = 0; return p; }
    p++;
    while (*p && *p != '"') {
        unsigned c = (unsigned char)*p++;
        if (c == '\\' && *p) {
            char e = *p++;
            if (e == 'u') {
                unsigned v = 0;
                for (int i = 0; i < 4 && *p; i++, p++) {
                    char h = *p;
                    v = v * 16 + (unsigned)(h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : 0);
                }
                if (v >= 0xd800 && v < 0xe000) v = '?';
                char u[4];
                size_t k = 0;
                if (v < 0x80) u[k++] = (char)v;
                else if (v < 0x800) { u[k++] = (char)(0xc0 | v >> 6); u[k++] = (char)(0x80 | (v & 63)); }
                else { u[k++] = (char)(0xe0 | v >> 12); u[k++] = (char)(0x80 | (v >> 6 & 63)); u[k++] = (char)(0x80 | (v & 63)); }
                for (size_t i = 0; i < k; i++) if (o + 1 < n) out[o++] = u[i];
                continue;
            }
            c = (unsigned char)(e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e == 'b' ? '\b' : e == 'f' ? '\f' : e);
        }
        if (o + 1 < n) out[o++] = (char)c;
    }
    if (n) out[o] = 0;
    return *p == '"' ? p + 1 : p;
}

/* the end of the value at p (after it) */
static const char *jskip(const char *p)
{
    p = skip_ws(p);
    if (*p == '"') return jstring(p, NULL, 0);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (*p) {
            if (*p == '"') { p = jstring(p, NULL, 0); continue; }
            if (*p == '{' || *p == '[') depth++;
            else if (*p == '}' || *p == ']') { if (--depth == 0) return p + 1; }
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}

/* the value of key in the object at p ('{'), NULL if missing */
static const char *jget(const char *p, const char *key)
{
    p = skip_ws(p);
    if (*p != '{') return NULL;
    p++;
    for (;;) {
        p = skip_ws(p);
        if (*p != '"') return NULL;
        char k[64];
        p = skip_ws(jstring(p, k, sizeof k));
        if (*p != ':') return NULL;
        p = skip_ws(p + 1);
        if (!strcmp(k, key)) return p;
        p = skip_ws(jskip(p));
        if (*p != ',') return NULL;
        p++;
    }
}

static long long jnum(const char *p, const char *key, long long def)
{
    const char *v = p ? jget(p, key) : NULL;
    return v && (*v == '-' || (*v >= '0' && *v <= '9')) ? atoll(v) : def;
}

/* calls f for every element of the array at p */
static void jeach(const char *p, void (*f)(const char *el, void *u), void *u)
{
    p = p ? skip_ws(p) : NULL;
    if (!p || *p != '[') return;
    p++;
    for (;;) {
        p = skip_ws(p);
        if (!*p || *p == ']') return;
        f(p, u);
        p = skip_ws(jskip(p));
        if (*p != ',') return;
        p++;
    }
}

static void jescape(const char *s, char *out, size_t n)
{
    size_t o = 0;
    for (; *s && o + 7 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) o += (size_t)snprintf(out + o, n - o, "\\u%04x", c);
        else out[o++] = (char)c;
    }
    out[o] = 0;
}

/* ---------------------------------------------------------------- the kit's game callbacks */

static size_t cb_snapshot(void *u, uint8_t *buf, size_t cap) { return buf ? tn_rp_snapshot(u, buf, cap) : tn_rp_snapshot(u, NULL, 0); }
static int cb_restore(void *u, const uint8_t *s, size_t n) { return tn_rp_restore(u, s, n); }
static void cb_step(void *u, uint64_t tick, const wz_replay_input *in, size_t n)
{
    (void)tick;
    for (size_t i = 0; i < n; i++) tn_rp_apply(u, in[i].seat, in[i].data, in[i].len);
}
static uint64_t cb_checksum(void *u) { return tn_rp_checksum(u); }

/* ---------------------------------------------------------------- recording */

typedef struct rec_t {
    int on;
    wz_replay_writer *w;
    wz_replay_game game;
    tn_rp_recorder rec;
    tn_rp_state sim;
    tn_client *src;
    int acc, players;
    char path[700];
} rec_t;
static rec_t R;
static void tap_attach(tn_client *c);
static void both_tap(void *user, const char *msg, int out);
static void tap_detach(tn_client *c);
static void spectate_update(int dt_ms);

int gtn_replay_recording(void) { return R.on; }

static void prune(void)
{
    const char *dir = gtn_replay_dir();
    static name_t names[KEEP + 1];
    if (!dir[0] || list_files(dir, names, KEEP + 1) <= KEEP) return;
    /* one over the limit at a time is enough: every game adds one */
    char p[700];
    snprintf(p, sizeof p, "%s/%s", dir, names[KEEP].s);
    remove_file(p);
}

static void write_tick(void)
{
    const tn_rp_queued *q;
    const uint8_t *buf;
    size_t n = tn_rp_recorder_take(&R.rec, &q, &buf);
    for (size_t i = 0; i < n; i++) {
        const uint8_t *d = buf + q[i].off;
        wz_replay_writer_input(R.w, q[i].seat, d, q[i].len);
        int to = 0, sb = 0;
        char ev[96];
        switch (tn_rp_kind(d, q[i].len, &to, &sb)) {
        case TN_RP_LOST: snprintf(ev, sizeof ev, "{\"seat\":%u}", q[i].seat); wz_replay_writer_event(R.w, "lost", ev); break;
        case TN_RP_WON: snprintf(ev, sizeof ev, "{\"seat\":%u}", q[i].seat); wz_replay_writer_event(R.w, "won", ev); break;
        case TN_RP_SPECIAL:
            snprintf(ev, sizeof ev, "{\"seat\":%u,\"to\":%d,\"special\":%d}", q[i].seat, to - 1, sb);
            wz_replay_writer_event(R.w, "special", ev);
            break;
        default: break;
        }
        tn_rp_apply(&R.sim, q[i].seat, d, q[i].len);
    }
    int pl = tn_rp_players(&R.sim);
    if (pl != R.players) { R.players = pl; wz_replay_writer_stat(R.w, "players", pl); }
    if (wz_replay_writer_end_tick(R.w, &R.game, NULL) != 0)
        SDL_Log("replay: end_tick: %s", wz_last_error() ? wz_last_error() : "?");
}

void gtn_replay_begin(gtn_app *a)
{
    if (R.on) gtn_replay_end(a);
    if (!enabled) return;
    tn_client *c = NULL;
    const gtn_local *src = NULL;
    for (int i = 0; i < GTN_MAX_LOCAL && !c; i++) {
        gtn_local *p = &a->pl[i];
        if (p->active && !p->late && p->client.state == TN_CONNECTED && p->client.ingame) { c = &p->client; src = p; }
    }
    if (!c) return;
    const char *dir = gtn_replay_dir();
    if (!dir[0]) return;
    long long started = (long long)time(NULL);
    snprintf(R.path, sizeof R.path, "%s/%lld.wzreplay", dir, started);
    for (int k = 1; k < 100; k++) {
        FILE *f = fopen(R.path, "rb");
        if (!f) break;
        fclose(f);
        snprintf(R.path, sizeof R.path, "%s/%lld-%d.wzreplay", dir, started, k);
    }
    tn_rp_recorder_init(&R.rec, c);
    R.sim = R.rec.state;
    /* the header: seats with their team and whether a computer of this machine plays them,
     * the names in participants and nowhere else */
    static char header[8192];
    size_t o = (size_t)snprintf(header, sizeof header,
        "{\"game\":\"" GAME "\",\"game_version\":\"%s\",\"build\":\"%s\",\"seed\":%u,\"tick_rate\":%d,\"started\":%lld,\"seats\":[",
        TN_VERSION, TN_VERSION, (unsigned)c->seed, TN_RP_TICK_RATE, started);
    int first = 1;
    for (int s = 1; s <= TN_MAX_SLOTS; s++) {
        if (!R.sim.slot[s].present) continue;
        int bot = 0;
        for (int i = 0; i < GTN_MAX_LOCAL; i++)
            if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && a->pl[i].client.me == s) bot = a->pl[i].dev == DEV_BOT;
        o += (size_t)snprintf(header + o, sizeof header - o, "%s{\"seat\":%d,", first ? "" : ",", s - 1);
        if (R.sim.slot[s].team) o += (size_t)snprintf(header + o, sizeof header - o, "\"team\":%d,", R.sim.slot[s].team);
        o += (size_t)snprintf(header + o, sizeof header - o, "\"bot\":%s}", bot ? "true" : "false");
        first = 0;
    }
    o += (size_t)snprintf(header + o, sizeof header - o, "],\"participants\":[");
    first = 1;
    for (int s = 1; s <= TN_MAX_SLOTS; s++) {
        if (!R.sim.slot[s].present) continue;
        char name[TN_NICK_MAX * 6 + 8];
        jescape(c->slot[s].nick, name, sizeof name);
        o += (size_t)snprintf(header + o, sizeof header - o, "%s{\"seat\":%d,\"name\":\"%s\"}", first ? "" : ",", s - 1, name);
        first = 0;
    }
    snprintf(header + o, sizeof header - o, "],\"ranked\":false,\"stats\":[{\"key\":\"players\"}]}");
    R.game = (wz_replay_game){&R.sim, cb_snapshot, cb_restore, cb_step, cb_checksum, NULL};
    R.w = wz_replay_writer_create(R.path, header, NULL, &R.game, NULL);
    if (!R.w) {
        SDL_Log("replay: cannot record: %s", wz_last_error() ? wz_last_error() : "?");
        tn_rp_recorder_free(&R.rec);
        return;
    }
    R.src = c;
    tap_attach(c);
    R.acc = 0;
    R.players = tn_rp_players(&R.sim);
    wz_replay_writer_stat(R.w, "players", R.players);
    R.on = 1;
    (void)src;
}

void gtn_replay_frame(gtn_app *a, int dt_ms)
{
    if (!R.on) return;
    int ok = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        ok |= a->pl[i].active && &a->pl[i].client == R.src && R.src->tap == both_tap && R.src->state == TN_CONNECTED;
    if (!ok) { gtn_replay_end(a); return; }
    R.acc += dt_ms;
    while (R.acc >= TN_RP_TICK_MS) {
        R.acc -= TN_RP_TICK_MS;
        write_tick();
    }
}

void gtn_replay_end(gtn_app *a)
{
    (void)a;
    if (!R.on) return;
    write_tick();   /* the end of the game, said in this frame */
    R.on = 0;
    tap_detach(R.src);
    char *done = wz_replay_writer_finish(R.w);
    if (done) wz_string_free(done);
    tn_rp_recorder_free(&R.rec);
    R.w = NULL;
    R.src = NULL;
    R.on = 0;
    snprintf(last_file, sizeof last_file, "%s", R.path);
    prune();
}

/* ---------------------------------------------------------------- watching */

static wz_replay *V;
static wz_replay_game VG;

/* ---------------------------------------------------------------- the live stream (host) */

/* One recorder per client whose messages it reads: the file of the game (R) and the live
 * stream of the room (L) share the first local client's tap. */
static rec_t L;
static wz_spectator_feed *feed;
static wz_peer watchers[16];
static int nwatchers;

static void both_tap(void *user, const char *msg, int out)
{
    tn_client *c = user;
    if (R.on && R.src == c) tn_rp_recorder_message(&R.rec, msg, out);
    if (L.on && L.src == c) tn_rp_recorder_message(&L.rec, msg, out);
}

static void tap_attach(tn_client *c)
{
    c->tap = both_tap;
    c->tap_user = c;
}

static void tap_detach(tn_client *c)
{
    if (!c || c->tap != both_tap) return;
    if ((R.on && R.src == c) || (L.on && L.src == c)) return;
    c->tap = NULL;
    c->tap_user = NULL;
}

static void live_tick(void)
{
    const tn_rp_queued *q;
    const uint8_t *buf;
    size_t n = tn_rp_recorder_take(&L.rec, &q, &buf);
    for (size_t i = 0; i < n; i++) {
        wz_replay_writer_input(L.w, q[i].seat, buf + q[i].off, q[i].len);
        tn_rp_apply(&L.sim, q[i].seat, buf + q[i].off, q[i].len);
    }
    if (wz_replay_writer_end_tick(L.w, &L.game, NULL) != 0)
        SDL_Log("live: end_tick: %s", wz_last_error() ? wz_last_error() : "?");
}

void gtn_live_spectator(uint32_t peer, int joined)
{
    for (int i = 0; i < nwatchers; i++)
        if (watchers[i] == peer) {
            if (!joined) { watchers[i] = watchers[--nwatchers]; if (feed) wz_spectator_feed_remove(feed, peer); }
            return;
        }
    if (!joined || nwatchers >= 16) return;
    watchers[nwatchers++] = peer;
    if (feed) wz_spectator_feed_add(feed, peer);
}

int gtn_live_on(void) { return L.on; }
const char *gtn_live_path(void) { return L.on ? L.path : ""; }

void gtn_live_end(void)
{
    if (feed) wz_spectator_feed_free(feed);
    feed = NULL;
    nwatchers = 0;
    if (!L.on) return;
    L.on = 0;
    char *done = wz_replay_writer_finish(L.w);
    if (done) wz_string_free(done);
    L.w = NULL;
    tap_detach(L.src);
    tn_rp_recorder_free(&L.rec);
    L.src = NULL;
    remove_file(L.path);
}

static void live_begin(gtn_app *a, const char *match_id)
{
    tn_client *c = NULL;
    for (int i = 0; i < GTN_MAX_LOCAL && !c; i++) {
        gtn_local *p = &a->pl[i];
        if (p->active && !p->late && p->client.state == TN_CONNECTED && p->client.me) c = &p->client;
    }
    if (!c) return;
    const char *dir = gtn_replay_dir();
    if (!dir[0]) return;
    snprintf(L.path, sizeof L.path, "%s/live-%u.wzstream", dir, (unsigned)SDL_GetTicks());
    tn_rp_recorder_init(&L.rec, c);
    L.sim = L.rec.state;
    char header[512];
    snprintf(header, sizeof header,
             "{\"game\":\"" GAME "\",\"game_version\":\"%s\",\"build\":\"%s\",\"seed\":0,\"tick_rate\":%d,\"started\":%lld,"
             "\"seats\":[],\"participants\":[],\"ranked\":%s%s%s%s,\"stats\":[]}",
             TN_VERSION, TN_VERSION, TN_RP_TICK_RATE, (long long)time(NULL), match_id ? "true" : "false",
             match_id ? ",\"match_id\":\"" : "", match_id ? match_id : "", match_id ? "\"" : "");
    L.game = (wz_replay_game){&L.sim, cb_snapshot, cb_restore, cb_step, cb_checksum, NULL};
    L.w = wz_replay_writer_create(L.path, header, "{\"stream\":true}", &L.game, NULL);
    if (!L.w) {
        SDL_Log("live: cannot stream: %s", wz_last_error() ? wz_last_error() : "?");
        tn_rp_recorder_free(&L.rec);
        return;
    }
    L.src = c;
    tap_attach(c);
    L.acc = 0;
    L.on = 1;
    feed = wz_spectator_feed_new(L.w, match_id ? 120 : 2);
    for (int i = 0; i < nwatchers; i++) wz_spectator_feed_add(feed, watchers[i]);
}

void gtn_live_frame(gtn_app *a, void *client, int dt_ms, const char *match_id)
{
    if (L.on) {
        int ok = 0;
        for (int i = 0; i < GTN_MAX_LOCAL; i++)
            ok |= a->pl[i].active && &a->pl[i].client == L.src && L.src->tap == both_tap && L.src->state == TN_CONNECTED;
        if (!ok) gtn_live_end();
    }
    if (!L.on) {
        live_begin(a, match_id);
        if (!L.on) return;
    }
    L.acc += dt_ms;
    while (L.acc >= TN_RP_TICK_MS) {
        L.acc -= TN_RP_TICK_MS;
        live_tick();
    }
    if (feed && client) wz_spectator_feed_pump(feed, L.w, (wz_client *)client);
}

/* ---------------------------------------------------------------- watching a room */

static wz_spectator_receiver *RX;

void gtn_spectate_begin(void)
{
    gtn_spectate_end();
    gtn_replay_close();
    RX = wz_spectator_receiver_new();
    tn_rp_state_clear(&gtn_rv.st);
    VG = (wz_replay_game){&gtn_rv.st, cb_snapshot, cb_restore, cb_step, cb_checksum, NULL};
    gtn_rv.open = 1;
    gtn_rv.live = 1;
    gtn_rv.speed = 1;
    wz_achievements_mute(GAME, 1);
}

int gtn_spectate_data(const void *d, size_t n)
{
    if (!RX) return 0;
    return wz_spectator_receive(RX, d, n) < 0 ? -1 : 0;
}

void gtn_spectate_names(const char names[][TN_NICK_MAX])
{
    for (int s = 1; s <= TN_MAX_SLOTS; s++) snprintf(gtn_rv.names[s], sizeof gtn_rv.names[s], "%s", names[s]);
}

void gtn_spectate_end(void)
{
    if (!RX) return;
    wz_spectator_receiver_free(RX);
    RX = NULL;
    wz_achievements_mute(GAME, 0);
    memset(&gtn_rv, 0, sizeof gtn_rv);
}

/* the game goes on as it arrives; a spectator who is behind catches up at up to 1.5x */
static void spectate_update(int dt_ms)
{
    if (!RX) return;
    gtn_rv.acc_ms += dt_ms;
    uint64_t due = (uint64_t)(gtn_rv.acc_ms / TN_RP_TICK_MS);
    gtn_rv.acc_ms -= (int)due * TN_RP_TICK_MS;
    int64_t k = wz_spectator_advance(RX, &VG, due + due / 2 + (gtn_rv.tick ? 0 : 100000));
    if (k < 0) { SDL_Log("spectate: %s", wz_last_error() ? wz_last_error() : "?"); return; }
    int64_t t = wz_spectator_tick(RX);
    gtn_rv.waiting = t < 0;
    if (t >= 0) gtn_rv.tick = gtn_rv.end_tick = (unsigned long long)t;
    char *d = wz_spectator_desyncs(RX);
    if (d) { gtn_rv.desync = strcmp(d, "[]") != 0; wz_string_free(d); }
}

static void participant(const char *el, void *u)
{
    (void)u;
    long long seat = jnum(el, "seat", -1);
    const char *nm = jget(el, "name");
    if (seat < 0 || seat >= TN_MAX_SLOTS || !nm) return;
    jstring(nm, gtn_rv.names[seat + 1], sizeof gtn_rv.names[0]);
}

static void event(const char *el, void *u)
{
    (void)u;
    const char *k = jget(el, "kind");
    char kind[16];
    if (!k) return;
    jstring(k, kind, sizeof kind);
    int won = !strcmp(kind, "won");
    if ((!won && strcmp(kind, "lost")) || gtn_rv.nmarks >= (int)(sizeof gtn_rv.mark / sizeof gtn_rv.mark[0])) return;
    const char *d = jget(el, "data");
    gtn_rv.mark[gtn_rv.nmarks].tick = (unsigned long long)jnum(el, "tick", 0);
    gtn_rv.mark[gtn_rv.nmarks].seat = (int)jnum(d, "seat", 0);
    gtn_rv.mark[gtn_rv.nmarks].won = won;
    gtn_rv.nmarks++;
}

void gtn_replay_close(void)
{
    if (V) wz_replay_close(V);
    V = NULL;
    int launched = gtn_rv.launched;
    memset(&gtn_rv, 0, sizeof gtn_rv);
    gtn_rv.launched = launched;
}

int gtn_replay_open(const char *path)
{
    gtn_replay_close();
    wz_replay *r = wz_replay_open(path);
    if (!r) return -1;
    char *h = wz_replay_header(r);
    char game[40] = "";
    const char *g = h ? jget(h, "game") : NULL;
    if (g) jstring(g, game, sizeof game);
    if (strcmp(game, GAME) != 0) { if (h) wz_string_free(h); wz_replay_close(r); return -1; }
    gtn_rv.started = jnum(h, "started", 0);
    jeach(jget(h, "participants"), participant, NULL);
    wz_string_free(h);
    char *info = wz_replay_info(r);
    if (info) {
        gtn_rv.end_tick = (unsigned long long)jnum(info, "end_tick", 0);
        const char *t = jget(info, "truncated");
        gtn_rv.truncated = t && !strncmp(t, "true", 4);
        wz_string_free(info);
    }
    char *ev = wz_replay_events(r);
    if (ev) { jeach(ev, event, NULL); wz_string_free(ev); }
    VG = (wz_replay_game){&gtn_rv.st, cb_snapshot, cb_restore, cb_step, cb_checksum, NULL};
    if (wz_replay_start(r, &VG) != 0) { wz_replay_close(r); return -1; }
    V = r;
    gtn_rv.open = 1;
    gtn_rv.speed = 1;
    gtn_rv.tick = wz_replay_tick(r);
    return 0;
}

static void check_desync(void)
{
    char *d = wz_replay_desyncs(V);
    if (d) { gtn_rv.desync = strcmp(d, "[]") != 0; wz_string_free(d); }
}

void gtn_replay_view_update(int dt_ms)
{
    if (gtn_rv.live) { spectate_update(dt_ms); return; }
    if (!V || gtn_rv.paused) return;
    gtn_rv.acc_ms += dt_ms * gtn_replay_speed_permille() / 1000;
    int stepped = 0;
    while (gtn_rv.acc_ms >= TN_RP_TICK_MS) {
        gtn_rv.acc_ms -= TN_RP_TICK_MS;
        int k = wz_replay_step(V, &VG);
        stepped = 1;
        if (k <= 0) { gtn_rv.paused = 1; gtn_rv.acc_ms = 0; break; }
    }
    gtn_rv.tick = wz_replay_tick(V);
    if (stepped) check_desync();
}

void gtn_replay_seek_ms(long long delta_ms)
{
    if (!V) return;
    long long t = (long long)gtn_rv.tick + delta_ms / TN_RP_TICK_MS;
    if (t < 0) t = 0;
    if ((unsigned long long)t > gtn_rv.end_tick) t = (long long)gtn_rv.end_tick;
    wz_replay_seek(V, &VG, (uint64_t)t);
    gtn_rv.tick = wz_replay_tick(V);
    gtn_rv.acc_ms = 0;
    check_desync();
}

static void list_one(const char *path, gtn_replay_file *f)
{
    memset(f, 0, sizeof *f);
    snprintf(f->path, sizeof f->path, "%s", path);
    wz_replay *r = wz_replay_open(path);
    if (!r) return;
    char *h = wz_replay_header(r);
    if (h) {
        f->started = jnum(h, "started", 0);
        memset(gtn_rv.names, 0, sizeof gtn_rv.names);
        jeach(jget(h, "participants"), participant, NULL);
        size_t o = 0;
        for (int s = 1; s <= TN_MAX_SLOTS; s++) {
            if (!gtn_rv.names[s][0]) continue;
            f->players++;
            if (o < sizeof f->names - 1)
                o += (size_t)snprintf(f->names + o, sizeof f->names - o, "%s%s", o ? ", " : "", gtn_rv.names[s]);
        }
        if (o >= sizeof f->names) o = sizeof f->names - 1;
        memset(gtn_rv.names, 0, sizeof gtn_rv.names);
        wz_string_free(h);
    }
    char *info = wz_replay_info(r);
    if (info) { f->ticks = (unsigned long long)jnum(info, "duration_ticks", 0); wz_string_free(info); }
    wz_replay_close(r);
}

void gtn_replay_launch(gtn_app *a, int argc, char **argv)
{
    char buf[1200];
    size_t n = wz_replay_launch_json(argc, (const char *const *)argv, buf, sizeof buf);
    if (n == 0 || n >= sizeof buf) return;
    const char *w = jget(buf, "watch");
    const char *f = w ? jget(w, "file") : NULL;
    if (!f) return;
    char path[1000];
    jstring(f, path, sizeof path);
    if (gtn_replay_open(path) != 0) {
        gtn_set_status(a, "%s", gtn_tr("This replay cannot be played"));
        return;
    }
    gtn_rv.launched = 1;
    a->screen = SCR_REPLAY;
}

#else  /* without the kit: nothing is recorded or listed */

int gtn_replay_recording(void) { return 0; }
void gtn_replay_begin(gtn_app *a) { (void)a; }
void gtn_replay_frame(gtn_app *a, int dt_ms) { (void)a; (void)dt_ms; }
void gtn_replay_end(gtn_app *a) { (void)a; }
void gtn_replay_close(void) { int l = gtn_rv.launched; memset(&gtn_rv, 0, sizeof gtn_rv); gtn_rv.launched = l; }
int gtn_replay_open(const char *path) { (void)path; return -1; }
void gtn_replay_view_update(int dt_ms) { (void)dt_ms; }
void gtn_replay_seek_ms(long long delta_ms) { (void)delta_ms; }
static void list_one(const char *path, gtn_replay_file *f) { memset(f, 0, sizeof *f); snprintf(f->path, sizeof f->path, "%s", path); }
void gtn_replay_launch(gtn_app *a, int argc, char **argv) { (void)a; (void)argc; (void)argv; }
void gtn_live_spectator(uint32_t peer, int joined) { (void)peer; (void)joined; }
int gtn_live_on(void) { return 0; }
const char *gtn_live_path(void) { return ""; }
void gtn_live_end(void) {}
void gtn_live_frame(gtn_app *a, void *client, int dt_ms, const char *match_id) { (void)a; (void)client; (void)dt_ms; (void)match_id; }
void gtn_spectate_begin(void) {}
int gtn_spectate_data(const void *d, size_t n) { (void)d; (void)n; return 0; }
void gtn_spectate_names(const char names[][TN_NICK_MAX]) { (void)names; }
void gtn_spectate_end(void) {}

#endif

static const int speeds[] = {500, 1000, 2000, 4000, 8000};
int gtn_replay_speed_permille(void)
{
    int s = gtn_rv.speed;
    if (s < 0) s = 0;
    if (s > 4) s = 4;
    return speeds[s];
}

void gtn_replay_scan(void)
{
    gtn_replay_nfiles = 0;
    const char *dir = GTN_REPLAY_WZ ? gtn_replay_dir() : "";
    if (!dir[0]) return;
    static name_t names[GTN_REPLAY_FILES];
    int n = list_files(dir, names, GTN_REPLAY_FILES);
    for (int i = 0; i < n; i++) {
        char p[700];
        snprintf(p, sizeof p, "%s/%s", dir, names[i].s);
        list_one(p, &gtn_replay_files[gtn_replay_nfiles]);
        if (gtn_replay_files[gtn_replay_nfiles].ticks || gtn_replay_files[gtn_replay_nfiles].players) gtn_replay_nfiles++;
    }
    if (gtn_replay_sel >= gtn_replay_nfiles) gtn_replay_sel = gtn_replay_nfiles ? gtn_replay_nfiles - 1 : 0;
}

/* ---------------------------------------------------------------- screens */

void gtn_replays_open(gtn_app *a)
{
    gtn_replay_scan();
    gtn_replay_sel = 0;
    a->screen = SCR_REPLAYS;
}

void gtn_replays_button(gtn_app *a, enum gtn_btn b)
{
    switch (b) {
    case BTN_UP: if (gtn_replay_nfiles) gtn_replay_sel = (gtn_replay_sel + gtn_replay_nfiles - 1) % gtn_replay_nfiles; break;
    case BTN_DOWN: if (gtn_replay_nfiles) gtn_replay_sel = (gtn_replay_sel + 1) % gtn_replay_nfiles; break;
    case BTN_A:
    case BTN_START:
        if (gtn_replay_sel < gtn_replay_nfiles) {
            if (gtn_replay_open(gtn_replay_files[gtn_replay_sel].path) == 0) { gtn_rv.launched = 0; a->screen = SCR_REPLAY; }
            else gtn_set_status(a, "%s", gtn_tr("This replay cannot be played"));
        }
        break;
    case BTN_B:
    case BTN_BACK: a->screen = SCR_TITLE; break;
    default: break;
    }
}

void gtn_replay_button(gtn_app *a, enum gtn_btn b)
{
    switch (b) {
    case BTN_A:
    case BTN_START:
        if (gtn_rv.paused && gtn_rv.tick >= gtn_rv.end_tick) gtn_replay_seek_ms(-(long long)gtn_rv.end_tick * TN_RP_TICK_MS);
        gtn_rv.paused = !gtn_rv.paused;
        break;
    case BTN_LEFT: case BTN_X: gtn_replay_seek_ms(-10000); break;
    case BTN_RIGHT: case BTN_Y: gtn_replay_seek_ms(10000); break;
    case BTN_RB: gtn_rv.speed = (gtn_rv.speed + 1) % 5; break;
    case BTN_UP: if (gtn_rv.speed < 4) gtn_rv.speed++; break;
    case BTN_DOWN: if (gtn_rv.speed > 0) gtn_rv.speed--; break;
    case BTN_LB: gtn_replay_seek_ms(-(long long)gtn_rv.end_tick * TN_RP_TICK_MS); break;
    case BTN_B:
    case BTN_BACK: {
        int launched = gtn_rv.launched;
        gtn_replay_close();
        gtn_rv.launched = 0;
        if (launched) a->screen = SCR_TITLE;
        else gtn_replays_open(a);
        break;
    }
    default: break;
    }
}
