/*
 * gtetrinet-ng — online games through Warpzone (rooms on the Warpzone server, guests reached
 * over its peer channel: direct or relayed, so nobody forwards ports).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The TetriNET wire protocol is not replaced. The host runs the usual embedded server; every
 * TCP connection of a guest's local players is carried as a byte stream over the Warpzone peer
 * channel: on the guest a loopback listener takes the game's own client connections, on the
 * host each stream becomes a loopback connection to the embedded server. Channel 0 carries
 * "O<n>" (stream n opened) and "C<n>" (closed); channels 1..249 carry the bytes of stream n,
 * reliable and in order.
 */
#include "app.h"
#include "baseline.h"
#include "i18n.h"
#include "replay.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* without the kit (no Warpzone, or the stand-in library of the tests): no ranked games,
 * leaderboards or spectators */
#define GTN_NO_KIT_STUBS \
void gtn_wz_standings(gtn_app *a) { (void)a; } \
void gtn_wz_ranked_open(gtn_app *a) { a->screen = SCR_RANKED; } \
void gtn_wz_ranked_queue(gtn_app *a) { (void)a; } \
void gtn_wz_ranked_over(gtn_app *a, const tn_client *c) { (void)a; (void)c; } \
void gtn_wz_board_ask(gtn_app *a) { (void)a; } \
void gtn_wz_boards_open(gtn_app *a) { a->screen = SCR_BOARDS; } \
void gtn_wz_boards_submit(const char *account, const gtn_stats *st) { (void)account; (void)st; } \
void gtn_wz_watch(gtn_app *a, const char *room) { (void)a; (void)room; } \
void *gtn_wz_handle(void) { return NULL; }

#ifdef GTN_WARPZONE
#include "warpzone.h"
#ifdef _WIN32
#include <winsock2.h>
#else
#include <errno.h>
#include <sys/socket.h>
#endif

#define CTL 0
#define MAX_STREAMS 64
#define CHUNK WZ_MAX_DATAGRAM

typedef struct stream {
    int used;
    wz_peer peer;            /* host side: whose stream it is */
    int ch;                  /* 1..249 */
    tn_socket s;
    tn_connector *con;       /* host side, while connecting to the embedded server */
    char *pend;              /* bytes from the peer not yet written to the socket */
    size_t plen, pcap;
    char unsent[CHUNK];      /* read from the socket, not yet taken by wz_send */
    size_t ulen;
} stream;

static wz_client *wz;
static stream st[MAX_STREAMS];
static tn_socket listener = TN_BAD_SOCKET;   /* guest side */
static int next_ch = 1;
static int reg_tries;
static void friends_shutdown(void);
#ifndef GTN_BASELINE_OFF
static void boards_shutdown(void);
static void specs_clear(gtn_app *a);
static void stop_watching(gtn_app *a, const char *why);
static void ranked_reset(gtn_wz *w);
static int boards_online;
static void member_add(long long id, const char *name);
static void ask_standings(gtn_app *a);
#endif
static int need_register;   /* signed in without a name; registered when it is needed */
/* A launch that joins a room (--warpzone-join/--warpzone-code, an invite link, WARPZONE_JOIN)
 * starts before a new player's name is registered; the server then refuses the join, and it is
 * asked again once the name is there. */
static char join_room[160], join_code[32], join_secret[96];
static int join_retry;

static void remember_join(int argc, char **argv)
{
    const char *env = SDL_getenv("WARPZONE_JOIN");
    if (env) snprintf(join_room, sizeof join_room, "%s", env);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--warpzone-join") && i + 1 < argc) snprintf(join_room, sizeof join_room, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--warpzone-code") && i + 1 < argc) snprintf(join_code, sizeof join_code, "%s", argv[++i]);
        else if (!strncmp(argv[i], "warpzone://join/", 16)) snprintf(join_room, sizeof join_room, "%s", argv[i] + 16);
    }
    char *hash = strchr(join_room, '#');
    if (hash) { snprintf(join_secret, sizeof join_secret, "%s", hash + 1); *hash = 0; }
}

static void retry_join(void)
{
    if (!join_retry) return;
    join_retry = 0;
#ifndef GTN_BASELINE_OFF
    /* the launcher's Watch: WARPZONE_SPECTATE=1 next to the join */
    const char *spec = SDL_getenv("WARPZONE_SPECTATE");
    if (spec && !strcmp(spec, "1")) {
        if (join_room[0]) wz_join_spectator(wz, join_room, join_code[0] ? join_code : NULL, join_secret[0] ? join_secret : NULL);
        else if (join_code[0]) wz_join_code_spectator(wz, join_code);
        return;
    }
#endif
    if (join_room[0]) wz_join(wz, join_room, join_code[0] ? join_code : NULL, join_secret[0] ? join_secret : NULL);
    else if (join_code[0]) wz_join_code(wz, join_code);
}

static int would_block(void)
{
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}

static int ctl_send(wz_peer peer, int host_side, char kind, int ch)
{
    char m[8];
    int n = snprintf(m, sizeof m, "%c%d", kind, ch);
    return host_side ? wz_send(wz, peer, CTL, m, (size_t)n, 1) : wz_broadcast(wz, CTL, m, (size_t)n, 1);
}

static void stream_free(stream *x)
{
    if (x->con) tn_connector_free(x->con);
    if (x->s != TN_BAD_SOCKET) tn_tcp_close(x->s);
    free(x->pend);
    memset(x, 0, sizeof *x);
    x->s = TN_BAD_SOCKET;
}

static void stream_close(stream *x, int tell)
{
    if (!x->used) return;
    if (tell) ctl_send(x->peer, wz_is_host(wz), 'C', x->ch);
    stream_free(x);
}

static stream *stream_find(wz_peer peer, int ch, int host_side)
{
    for (int i = 0; i < MAX_STREAMS; i++)
        if (st[i].used && st[i].ch == ch && (!host_side || st[i].peer == peer)) return &st[i];
    return NULL;
}

static stream *stream_new(void)
{
    for (int i = 0; i < MAX_STREAMS; i++)
        if (!st[i].used) {
            memset(&st[i], 0, sizeof st[i]);
            st[i].used = 1;
            st[i].s = TN_BAD_SOCKET;
            return &st[i];
        }
    return NULL;
}

static void close_all(void)
{
    for (int i = 0; i < MAX_STREAMS; i++) if (st[i].used) stream_free(&st[i]);
    if (listener != TN_BAD_SOCKET) tn_tcp_close(listener);
    listener = TN_BAD_SOCKET;
}

static void pend_add(stream *x, const uint8_t *d, size_t n)
{
    if (x->plen + n > x->pcap) {
        size_t cap = x->pcap ? x->pcap : 4096;
        while (cap < x->plen + n) cap *= 2;
        char *p = realloc(x->pend, cap);
        if (!p) { stream_close(x, 1); return; }
        x->pend = p;
        x->pcap = cap;
    }
    memcpy(x->pend + x->plen, d, n);
    x->plen += n;
}

/* Moves bytes both ways; 0 when the stream ended. */
static int stream_pump(gtn_app *a, stream *x, int host_side)
{
    if (x->con) {
        char err[128];
        int r = tn_connector_poll(x->con, &x->s, err, sizeof err);
        if (r == 0) return 1;
        tn_connector_free(x->con);
        x->con = NULL;
        if (r < 0) return 0;
    }
    if (x->s == TN_BAD_SOCKET) return 1;
    while (x->plen) {
        int n = send(x->s, x->pend, (int)(x->plen > 65536 ? 65536 : x->plen), 0
#ifdef MSG_NOSIGNAL
                     | MSG_NOSIGNAL
#endif
        );
        if (n < 0) { if (would_block()) break; return 0; }
        memmove(x->pend, x->pend + n, x->plen - (size_t)n);
        x->plen -= (size_t)n;
    }
    for (int k = 0; k < 64; k++) {
        if (!x->ulen) {
            int n = recv(x->s, x->unsent, CHUNK, 0);
            if (n == 0) return 0;
            if (n < 0) { if (would_block()) break; return 0; }
            x->ulen = (size_t)n;
        }
        int ok = host_side ? wz_send(wz, x->peer, (uint8_t)x->ch, x->unsent, x->ulen, 1)
                           : wz_broadcast(wz, (uint8_t)x->ch, x->unsent, x->ulen, 1);
        if (!ok) break;   /* the library's queue is full: try again next frame */
        x->ulen = 0;
    }
    (void)a;
    return 1;
}

/* ---------------------------------------------------------------- small JSON readers */

/* The string or number value of "key" (first occurrence after from), "" if missing. */
static const char *json_val(const char *from, const char *key, char *out, size_t n)
{
    char pat[48];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    out[0] = 0;
    const char *p = from ? strstr(from, pat) : NULL;
    if (!p) return NULL;
    p += strlen(pat);
    while (*p == ' ') p++;
    size_t k = 0;
    if (*p == '"') {
        for (p++; *p && *p != '"' && k + 1 < n; p++) {
            if (*p == '\\' && p[1]) p++;
            out[k++] = *p;
        }
    } else {
        for (; *p && *p != ',' && *p != '}' && *p != ']' && k + 1 < n; p++) out[k++] = *p;
    }
    out[k] = 0;
    return p;
}

static void clean_name(char *out, size_t n, const char *nick, int suffix)
{
    size_t k = 0;
    for (const char *p = nick; *p && k + 1 < n && k < 12; p++)
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-')
            out[k++] = *p;
    out[k] = 0;
    if (k < 3) snprintf(out, n, "tetrinet");
    if (suffix) { size_t l = strlen(out); snprintf(out + l, n - l, "%d", suffix); }
}

/* Past the end of the JSON object or array starting at p (strings skipped). */
static const char *json_skip(const char *p)
{
    int depth = 0;
    for (; *p; p++) {
        if (*p == '"') {
            for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
            if (!*p) return p;
        } else if (*p == '{' || *p == '[') depth++;
        else if ((*p == '}' || *p == ']') && --depth == 0) return p + 1;
    }
    return p;
}

/* "key" of the object starting at obj, at its own level only (not inside nested objects such as
 * "audience" or "metadata"): string or number, "" if missing. Servers send keys in any order. */
static void json_top(const char *obj, const char *key, char *out, size_t n)
{
    out[0] = 0;
    if (*obj != '{') return;
    size_t kl = strlen(key);
    for (const char *p = obj + 1; *p && *p != '}';) {
        while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\t' || *p == '\r') p++;
        if (*p != '"') return;
        const char *k = p + 1;
        p = k;
        while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
        if (!*p) return;
        int match = (size_t)(p - k) == kl && !strncmp(k, key, kl);
        p++;
        while (*p == ' ') p++;
        if (*p != ':') return;
        p++;
        while (*p == ' ') p++;
        if (match) {
            size_t o = 0;
            if (*p == '"') {
                for (p++; *p && *p != '"' && o + 1 < n; p++) {
                    if (*p == '\\' && p[1]) p++;
                    out[o++] = *p;
                }
            } else if (*p != '{' && *p != '[') {
                for (; *p && *p != ',' && *p != '}' && o + 1 < n; p++) out[o++] = *p;
            }
            out[o] = 0;
            return;
        }
        if (*p == '{' || *p == '[') p = json_skip(p);
        else if (*p == '"') {
            for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
            if (*p) p++;
        }
        else while (*p && *p != ',' && *p != '}') p++;
    }
}

static void parse_rooms(gtn_app *a, const char *json)
{
    gtn_wz *w = &a->wz;
    w->nrooms = 0;
    const char *p = json ? strchr(json, '[') : NULL;
    if (!p) return;
    for (p++; *p && *p != ']' && w->nrooms < GTN_WZ_ROOMS;) {
        if (*p != '{') { p++; continue; }
        gtn_wz_room *r = &w->rooms[w->nrooms];
        char num[16];
        memset(r, 0, sizeof *r);
        json_top(p, "id", r->id, sizeof r->id);
        json_top(p, "name", r->name, sizeof r->name);
        json_top(p, "players", num, sizeof num); r->players = atoi(num);
        json_top(p, "max_players", num, sizeof num); r->max = atoi(num);
        json_top(p, "game_version", r->version, sizeof r->version);
        json_top(p, "host", r->host, sizeof r->host);
        json_top(p, "visibility", num, sizeof num); r->friends = !strcmp(num, "friends");
        p = json_skip(p);
        if (r->id[0]) w->nrooms++;
    }
    /* friends' rooms first: they are why somebody opened this screen */
    for (int i = 1; i < w->nrooms; i++)
        for (int j = i; j > 0 && w->rooms[j].friends && !w->rooms[j - 1].friends; j--) {
            gtn_wz_room t = w->rooms[j]; w->rooms[j] = w->rooms[j - 1]; w->rooms[j - 1] = t;
        }
    if (w->sel > w->nrooms + GTN_WZ_ROWS - 1) w->sel = w->nrooms + GTN_WZ_ROWS - 1;
}

/* ---------------------------------------------------------------- friends */

/* The objects of the array "key" in a FriendList, added as kind (online: only those whose
 * "online" is that; -1 all). */
static void parse_friend_section(gtn_wz *w, const char *json, const char *key, int kind, int online)
{
    char pat[24], v[48];
    snprintf(pat, sizeof pat, "\"%s\":", key);
    const char *p = strstr(json, pat);
    if (!p) return;
    p = strchr(p + strlen(pat), '[');
    if (!p) return;
    for (p++; *p && *p != ']' && w->nfriends < GTN_WZ_FRIENDS;) {
        if (*p != '{') { p++; continue; }
        const char *o = p;
        p = json_skip(p);
        json_top(o, "online", v, sizeof v);
        int on = !strcmp(v, "true");
        if (online >= 0 && on != online) continue;
        gtn_wz_friend *f = &w->friends[w->nfriends];
        memset(f, 0, sizeof *f);
        json_top(o, "username", f->name, sizeof f->name);
        if (!f->name[0]) continue;
        json_top(o, "game", f->game, sizeof f->game);
        if (!strcmp(f->game, "null")) f->game[0] = 0;
        json_top(o, "id", v, sizeof v);
        f->id = atoll(v);
        f->kind = kind;
        f->online = on;
        w->nfriends++;
    }
}

static void parse_friends(gtn_wz *w, const char *json)
{
    w->nfriends = 0;
    parse_friend_section(w, json, "incoming", GTN_FRIEND_INCOMING, -1);
    parse_friend_section(w, json, "friends", GTN_FRIEND, 1);
    parse_friend_section(w, json, "friends", GTN_FRIEND, 0);
    parse_friend_section(w, json, "outgoing", GTN_FRIEND_OUTGOING, -1);
    parse_friend_section(w, json, "blocks", GTN_FRIEND_BLOCKED, -1);
    w->friends_listed = 1;
    if (w->fsel > w->nfriends + 1) w->fsel = w->nfriends + 1;
    w->fconfirm = 0;
}

/* ---------------------------------------------------------------- the client */

#if defined(__ANDROID__) && __ANDROID_API__ < 24
/* libwarpzone >= 0.3.17 calls getifaddrs/freeifaddrs, which bionic has from Android 7 (API 24)
 * on; the APK runs from Android 5. Take libc's own where it has them, else "no interfaces". */
#include <dlfcn.h>
#include <errno.h>
#include <ifaddrs.h>
static void *libc_sym(const char *name)
{
    void *h = dlopen("libc.so", RTLD_NOW | RTLD_NOLOAD);
    void *f = h ? dlsym(h, name) : NULL;
    if (h) dlclose(h);
    return f;
}
int getifaddrs(struct ifaddrs **out)
{
    int (*f)(struct ifaddrs **) = (int (*)(struct ifaddrs **))libc_sym("getifaddrs");
    if (f) return f(out);
    *out = NULL;
    errno = ENOSYS;
    return -1;
}
void freeifaddrs(struct ifaddrs *ifa)
{
    void (*f)(struct ifaddrs *) = (void (*)(struct ifaddrs *))libc_sym("freeifaddrs");
    if (f && ifa) f(ifa);
}
#endif

#ifdef __ANDROID__
#include <jni.h>
static volatile int home_ready;
/* GameActivity.onNewIntent: the launcher's player key for a game that is already running.
 * 1 = the key changed (the client runs with the old one: the activity restarts the game),
 * 0 = the same player, -1 = not known yet (no Warpzone data directory before gtn_wz_init). */
JNIEXPORT jint JNICALL Java_gg_warpzone_gtetrinetng_GameActivity_nativeAdoptIdentity(JNIEnv *env, jclass cls, jstring hex)
{
    (void)cls;
    if (!home_ready || !hex) return -1;
    const char *id = (*env)->GetStringUTFChars(env, hex, NULL);
    if (!id) return -1;
    int r = wz_adopt_identity(id);
    (*env)->ReleaseStringUTFChars(env, hex, id);
    return r == 1 ? 1 : r == 0 ? 0 : -1;
}
/* The same for launcher 0.3.26+: `warpzone.players`, all its players (current first) as JSON;
 * they become the game's accounts with their names, the first the primary. */
JNIEXPORT jint JNICALL Java_gg_warpzone_gtetrinetng_GameActivity_nativeAdoptPlayers(JNIEnv *env, jclass cls, jstring json)
{
    (void)cls;
    if (!home_ready || !json) return -1;
    const char *j = (*env)->GetStringUTFChars(env, json, NULL);
    if (!j) return -1;
    int r = wz_adopt_players(j);
    if (r < 0) SDL_Log("warpzone: adopt players: %s", wz_last_error());
    (*env)->ReleaseStringUTFChars(env, json, j);
    return r == 1 ? 1 : r == 0 ? 0 : -1;
}
#endif

void gtn_wz_home(void)
{
#ifdef __ANDROID__
    /* the Android launcher hands over its player key; the data directory is the app's own */
    if (home_ready) return;
    char *pref = SDL_GetPrefPath("gtetrinet-ng", "warpzone");
    if (pref) { SDL_setenv("WARPZONE_HOME", pref, 1); SDL_free(pref); }
    /* launcher 0.3.26+ passes all its players; older ones only the current player's key */
    const char *players = SDL_getenv("GTN_WARPZONE_PLAYERS");
    const char *id = SDL_getenv("GTN_WARPZONE_IDENTITY");
    if (players && *players && wz_adopt_players(players) >= 0) id = NULL;
    else if (players && *players) SDL_Log("warpzone: adopt players: %s", wz_last_error());
    if (id && *id) wz_adopt_identity(id);
    home_ready = 1;
#endif
}

void gtn_wz_init(gtn_app *a, int argc, char **argv)
{
    gtn_wz *w = &a->wz;
    w->available = 1;
    snprintf(w->state, sizeof w->state, "%s", gtn_tr("Connecting to Warpzone..."));
    for (int i = 0; i < MAX_STREAMS; i++) st[i].s = TN_BAD_SOCKET;
    gtn_wz_home();
    wz_config cfg = {.abi = WZ_ABI_VERSION, .server = NULL, .game = "gtetrinet-ng",
                     .game_version = TN_VERSION, .home = NULL, .auto_join_matches = 1};
    wz = wz_create(&cfg);
    if (!wz) {
        w->available = 0;
        SDL_Log("warpzone: %s", wz_last_error());
        return;
    }
    int intent = wz_handle_launch(wz, argc, (const char *const *)argv);
    if (intent == 1) remember_join(argc, argv);
    if (intent == 1) w->launch = 1;
    else if (intent == 2) w->launch = 2;
}

void gtn_wz_quit(gtn_app *a)
{
    if (!wz) return;
    close_all();
    friends_shutdown();
#ifndef GTN_BASELINE_OFF
    boards_shutdown();
    gtn_live_end();
    gtn_spectate_end();
#endif
    wz_destroy(wz);
    wz = NULL;
    a->wz.available = 0;
}

void gtn_wz_list(gtn_app *a)
{
    if (wz) wz_list_rooms(wz, 0);
    (void)a;
}

/* every account playing on this screen goes into the room with us (one seat each) */
static void set_local_players(gtn_app *a)
{
#ifndef GTN_BASELINE_OFF
    char ids[1024];
    gtn_acc_local_players(a, ids, sizeof ids);
    wz_set_local_players(wz, ids);
#else
    (void)a;
#endif
}

void gtn_wz_host(gtn_app *a, int friends_only)
{
    if (!wz) return;
    gtn_wz *w = &a->wz;
    w->code[0] = 0;
    w->in_room = 1;
    w->hosting = 1;
    w->friends_only = friends_only;
    snprintf(w->state, sizeof w->state, "%s", gtn_tr("Opening a Warpzone room..."));
    set_local_players(a);
    /* a friends-only room has no code: only the host's friends see it in their list */
    /* who may watch: everybody who may join (friends in a friends-only room), a little behind */
    char opts[220];
    snprintf(opts, sizeof opts, "{\"max_players\": 8, \"visibility\": \"%s\", \"entry\": \"open\", \"preset\": \"ffa\", "
             "\"spectators\": \"%s\", \"spectator_delay_s\": 2}",
             friends_only ? "friends" : "public", friends_only ? "friends" : "everyone");
    wz_host(wz, opts);
}

/* ---- the friends worker: wz_friends_* block (they talk to the server), the screen must not */

enum { FJ_CODE, FJ_REQUEST_NAME, FJ_REQUEST_CODE, FJ_ACCEPT, FJ_DECLINE, FJ_REMOVE, FJ_BLOCK, FJ_UNBLOCK };
typedef struct fjob { int kind; char arg[48]; long long id; int ok; char result[200]; } fjob;
#define FJOBS 16
static fjob ftodo[FJOBS], fdone[FJOBS];
static int nftodo, nfdone, fstopping;
static SDL_mutex *fmu;
static SDL_cond *fcv;
static SDL_Thread *fworker;

static int friends_main(void *arg)
{
    (void)arg;
    SDL_LockMutex(fmu);
    for (;;) {
        while (!nftodo && !fstopping) SDL_CondWait(fcv, fmu);
        if (fstopping) break;
        fjob j = ftodo[0];
        memmove(ftodo, ftodo + 1, (size_t)(--nftodo) * sizeof *ftodo);
        SDL_UnlockMutex(fmu);
        char *r = NULL;
        int rc = 0;
        switch (j.kind) {
        case FJ_CODE: r = wz_friends_code(NULL, 0, NULL); break;
        case FJ_REQUEST_NAME: r = wz_friends_request(NULL, j.arg, NULL, NULL); break;
        case FJ_REQUEST_CODE: r = wz_friends_request(NULL, NULL, j.arg, NULL); break;
        case FJ_ACCEPT: rc = wz_friends_answer(NULL, j.id, 1, NULL); break;
        case FJ_DECLINE: rc = wz_friends_answer(NULL, j.id, 0, NULL); break;
        case FJ_REMOVE: rc = wz_friends_remove(NULL, j.arg, NULL); break;
        case FJ_BLOCK: rc = wz_friends_block(NULL, j.arg, NULL); break;
        case FJ_UNBLOCK: rc = wz_friends_unblock(NULL, j.arg, NULL); break;
        }
        if (j.kind == FJ_CODE || j.kind == FJ_REQUEST_NAME || j.kind == FJ_REQUEST_CODE) {
            j.ok = r != NULL;
            snprintf(j.result, sizeof j.result, "%s", r ? r : wz_last_error());
            wz_string_free(r);
        } else {
            j.ok = rc >= 0;
            if (!j.ok) snprintf(j.result, sizeof j.result, "%s", wz_last_error());
        }
        SDL_LockMutex(fmu);
        if (nfdone < FJOBS) fdone[nfdone++] = j;
    }
    SDL_UnlockMutex(fmu);
    return 0;
}

static void fsubmit(int kind, const char *arg, long long id)
{
    if (!fmu) { fmu = SDL_CreateMutex(); fcv = SDL_CreateCond(); }
    if (!fworker) fworker = SDL_CreateThread(friends_main, "gtn-friends", NULL);
    SDL_LockMutex(fmu);
    if (nftodo < FJOBS) {
        fjob *j = &ftodo[nftodo++];
        memset(j, 0, sizeof *j);
        j->kind = kind;
        snprintf(j->arg, sizeof j->arg, "%s", arg ? arg : "");
        j->id = id;
    }
    SDL_CondSignal(fcv);
    SDL_UnlockMutex(fmu);
}

static void friends_shutdown(void)
{
    if (!fworker) return;
    SDL_LockMutex(fmu);
    fstopping = 1;
    SDL_CondSignal(fcv);
    SDL_UnlockMutex(fmu);
    SDL_WaitThread(fworker, NULL);
    fworker = NULL;
    fstopping = nftodo = nfdone = 0;
}

/* What came back from the worker: shown, then the list asked again. */
static void friends_results(gtn_app *a)
{
    if (!fmu) return;
    fjob got[FJOBS];
    SDL_LockMutex(fmu);
    int n = nfdone;
    memcpy(got, fdone, (size_t)n * sizeof *got);
    nfdone = 0;
    SDL_UnlockMutex(fmu);
    for (int i = 0; i < n; i++) {
        fjob *j = &got[i];
        char v[48];
        if (j->kind == FJ_CODE) {
            if (j->ok) json_val(j->result, "code", a->wz.friend_code, sizeof a->wz.friend_code);
            else SDL_Log("warpzone friends: code: %s", j->result);
            continue;
        }
        if (!j->ok) {
            SDL_Log("warpzone friends: %s", j->result);
            gtn_set_status(a, gtn_tr("Warpzone: %s"), j->result);
        } else if (j->kind == FJ_REQUEST_NAME || j->kind == FJ_REQUEST_CODE) {
            json_val(j->result, "status", v, sizeof v);
            /* the name is the one typed; a code shows as the code (its owner is in the list next) */
            if (!strcmp(v, "friends")) gtn_set_status(a, gtn_tr("%s is now your friend"), j->arg);
            else gtn_set_status(a, gtn_tr("Friend request sent to %s"), j->arg);
        } else if (j->kind == FJ_ACCEPT) gtn_set_status(a, gtn_tr("%s is now your friend"), j->arg);
        else if (j->kind == FJ_BLOCK) gtn_set_status(a, gtn_tr("%s is blocked"), j->arg);
        wz_request_friends(wz);
    }
}

void gtn_wz_friends_open(gtn_app *a)
{
    a->wz.fsel = 0;
    a->wz.fconfirm = 0;
    a->screen = SCR_FRIENDS;
    if (!wz) return;
    if (a->wz.online) {
        wz_request_friends(wz);
        wz_list_rooms(wz, 0);
        if (!a->wz.friend_code[0]) fsubmit(FJ_CODE, NULL, 0);
    }
}

void gtn_wz_friend_add(gtn_app *a, const char *what, int by_code)
{
    if (!wz || !what) return;
    char clean[48];
    size_t k = 0;
    for (const char *p = what; *p && k + 1 < sizeof clean; p++)
        if ((unsigned char)*p > ' ' && (unsigned char)*p < 127) clean[k++] = *p;
    clean[k] = 0;
    if (!clean[0]) return;
    if (!a->wz.online) { gtn_set_status(a, "%s", gtn_tr("Warpzone cannot be reached right now")); return; }
    if (!strcmp(clean, a->wz.user)) return;
    fsubmit(by_code ? FJ_REQUEST_CODE : FJ_REQUEST_NAME, clean, 0);
}

void gtn_wz_friend_act(gtn_app *a, int i, char what)
{
    gtn_wz *w = &a->wz;
    if (!wz || i < 0 || i >= w->nfriends) return;
    gtn_wz_friend *f = &w->friends[i];
    if (what == 'A') {
        if (f->kind == GTN_FRIEND_INCOMING) { fsubmit(FJ_ACCEPT, f->name, f->id); return; }
        if (f->kind != GTN_FRIEND) return;
        int r = gtn_wz_friend_room(a, f->name);
        if (r < 0) { gtn_set_status(a, gtn_tr("%s has no open room right now"), f->name); return; }
        if (w->in_room) return;
        a->screen = SCR_WARPZONE;
        gtn_wz_join(a, w->rooms[r].id);
        return;
    }
    /* remove, block and declining ask for a second press */
    int row = i + 2;
    if (f->kind != GTN_FRIEND_INCOMING && (w->fconfirm != row + 1 || w->fconfirm_btn != what)) {
        if (what == 'Y' && f->kind == GTN_FRIEND_BLOCKED) return;
        w->fconfirm = row + 1;
        w->fconfirm_btn = what;
        return;
    }
    w->fconfirm = 0;
    if (what == 'Y') { if (f->kind != GTN_FRIEND_BLOCKED) fsubmit(FJ_BLOCK, f->name, 0); return; }
    switch (f->kind) {
    case GTN_FRIEND_INCOMING:
    case GTN_FRIEND_OUTGOING: fsubmit(FJ_DECLINE, f->name, f->id); break;
    case GTN_FRIEND: fsubmit(FJ_REMOVE, f->name, 0); break;
    case GTN_FRIEND_BLOCKED: fsubmit(FJ_UNBLOCK, f->name, 0); break;
    }
}


#ifndef GTN_BASELINE_OFF
/* ---------------------------------------------------------------- ranked matches */

/* Who is who in the room: Warpzone names and accounts (ours, the peers', and on a guest what the
 * host told it). Ranked reports need every player's account. */
#define MEMBERS 16
static struct { long long id; char name[40]; } mem[MEMBERS];
static int nmem;

static void member_add(long long id, const char *name)
{
    if (id <= 0 || !name || !name[0]) return;
    for (int i = 0; i < nmem; i++)
        if (mem[i].id == id) { snprintf(mem[i].name, sizeof mem[i].name, "%s", name); return; }
    if (nmem < MEMBERS) { mem[nmem].id = id; snprintf(mem[nmem].name, sizeof mem[nmem].name, "%s", name); nmem++; }
}

static long long member_id(const char *name)
{
    for (int i = 0; i < nmem; i++) if (!strcmp(mem[i].name, name)) return mem[i].id;
    return 0;
}

/* host: everybody's account to every guest ("A<id> <name>" on the control channel) */
static void members_broadcast(void)
{
    for (int i = 0; i < nmem; i++) {
        char m[80];
        int n = snprintf(m, sizeof m, "A%lld %s", mem[i].id, mem[i].name);
        wz_broadcast(wz, CTL, m, (size_t)n, 1);
    }
}

/* the nick a ranked player plays under: the Warpzone name, so the reports can find it */
static void ranked_nick(const char *user, char *out, size_t n) { snprintf(out, n, "%.*s", TN_NICK_MAX - 1, user); }

/* only the one person on this machine plays a ranked game, as the Warpzone name */
static int ranked_seat(gtn_app *a)
{
    int who = -1, people = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev != DEV_BOT) { people++; if (who < 0) who = i; }
    return people == 1 ? who : -1;
}

static void ask_standings(gtn_app *a)
{
    gtn_wz *w = &a->wz;
    if (!wz || !w->online) return;
    w->standings_asked = w->rsel + 1;
    wz_request_standings(wz, gtn_wz_queues[w->rsel].id, NULL);
}

void gtn_wz_standings(gtn_app *a) { ask_standings(a); }

void gtn_wz_ranked_open(gtn_app *a)
{
    a->screen = SCR_RANKED;
    if (!a->wz.queued) ask_standings(a);
}

void gtn_wz_ranked_queue(gtn_app *a)
{
    gtn_wz *w = &a->wz;
    if (!wz) return;
    if (w->queued) {
        wz_leave_queue(wz);
        w->queued = 0;
        gtn_set_status(a, "%s", gtn_tr("Left the queue"));
        return;
    }
    if (!w->online) { gtn_set_status(a, "%s", gtn_tr("Warpzone cannot be reached right now")); return; }
    if (w->in_room) return;
    int who = ranked_seat(a);
    if (who < 0) { gtn_set_status(a, "%s", gtn_tr("Ranked games are for one player on this machine")); return; }
    /* the room the match makes has a seat for us alone */
    /* the match is played by this machine's own account (it queued), in the one seat */
    wz_set_local_players(wz, "[\"primary\"]");
    wz_queue(wz, gtn_wz_queues[w->rsel].id, NULL);
    w->queued = 1;
    w->waiting = 0;
    w->queued_ms = 0;
}

void gtn_wz_ranked_over(gtn_app *a, const tn_client *c)
{
    gtn_wz *w = &a->wz;
    if (!wz || !w->ranked || w->match_state != GTN_MATCH_PLAYING) return;
    long long ids[TN_MAX_SLOTS];
    for (int i = 0; i < w->match_n; i++) ids[i] = member_id(w->match_names[i]);
    char json[600];
    int g = gtn_wz_placements(c, (const char (*)[40])w->match_names, ids, w->match_n, json, sizeof json);
    if (g < 0) {
        SDL_Log("ranked: no report, a player's account is unknown");
        gtn_set_status(a, "%s", gtn_tr("This match could not be reported"));
        w->match_state = GTN_MATCH_ABANDONED;
    } else {
        SDL_Log("ranked: report %s %s", w->match_id, json);
        wz_report_match(wz, w->match_id, json);
        w->match_state = GTN_MATCH_REPORTED;
    }
    w->match_leave_ms = 8000;
}

static void ranked_reset(gtn_wz *w)
{
    w->ranked = 0;
    w->match_id[0] = 0;
    w->match_n = 0;
    w->match_wait_ms = w->match_leave_ms = 0;
}

/* MATCH_FOUND {"match_id","queue","room","host","teams":[["Ann"],["Bob"]]} */
static void match_found(gtn_app *a, const char *json)
{
    gtn_wz *w = &a->wz;
    char v[48];
    ranked_reset(w);
    json_val(json, "match_id", w->match_id, sizeof w->match_id);
    json_val(json, "queue", v, sizeof v);
    for (int i = 0; i < GTN_WZ_QUEUES; i++) if (!strcmp(v, gtn_wz_queues[i].id)) w->rsel = i;
    const char *t = strstr(json, "\"teams\"");
    t = t ? strchr(t, '[') : NULL;
    if (t) {
        const char *end = json_skip(t);
        for (const char *p = t + 1; p < end && w->match_n < TN_MAX_SLOTS; p++) {
            if (*p != '"') continue;
            size_t k = 0;
            char *dst = w->match_names[w->match_n];
            for (p++; *p && *p != '"' && k + 1 < 40; p++) { if (*p == '\\' && p[1]) p++; dst[k++] = *p; }
            dst[k] = 0;
            if (k) w->match_n++;
        }
    }
    w->ranked = 1;
    w->queued = 0;
    w->match_state = GTN_MATCH_PLAYING;
    w->in_room = 1;
    nmem = 0;
    member_add(w->account_id, w->user);
    int who = ranked_seat(a);
    if (who >= 0) {
        ranked_nick(w->user, a->pl[who].nick, sizeof a->pl[who].nick);
        a->pl[who].team_sent = 1;   /* nobody plays in a team in a ranked game */
    }
    snprintf(w->state, sizeof w->state, "%s", gtn_tr("Match found: joining..."));
    a->screen = SCR_WARPZONE;
    SDL_Log("ranked: match %s with %d players", w->match_id, w->match_n);
}

/* MATCH_FINISHED {"match_id","state"} */
static void match_finished(gtn_app *a, const char *json)
{
    gtn_wz *w = &a->wz;
    char id[40], st[24];
    json_val(json, "match_id", id, sizeof id);
    json_val(json, "state", st, sizeof st);
    if (strcmp(id, w->match_id) != 0 && w->match_id[0]) return;
    w->match_state = !strcmp(st, "rated") ? GTN_MATCH_RATED : !strcmp(st, "disputed") ? GTN_MATCH_DISPUTED : GTN_MATCH_ABANDONED;
    if (w->match_state == GTN_MATCH_RATED) gtn_set_status(a, "%s", gtn_tr("The match is rated"));
    else if (w->match_state == GTN_MATCH_DISPUTED) gtn_set_status(a, "%s", gtn_tr("The players' results differ: the match is not rated"));
    ask_standings(a);
}

/* STANDINGS {"queue","season","current_season","standings":[{"rank","username","rating","games","wins"}],"placing"} */
static void parse_standings(gtn_app *a, const char *json)
{
    gtn_wz *w = &a->wz;
    char v[48];
    json_val(json, "queue", v, sizeof v);
    int q = -1;
    for (int i = 0; i < GTN_WZ_QUEUES; i++) if (!strcmp(v, gtn_wz_queues[i].id)) q = i;
    if (q < 0) return;
    w->standings_for = q + 1;
    w->nstandings = 0;
    memset(&w->me, 0, sizeof w->me);
    json_val(json, "season", w->season, sizeof w->season);
    json_val(json, "placing", v, sizeof v);
    w->placing = atoi(v);
    const char *p = strstr(json, "\"standings\"");
    p = p ? strchr(p, '[') : NULL;
    if (!p) return;
    const char *end = json_skip(p);
    for (p++; p < end && *p;) {
        if (*p != '{') { p++; continue; }
        gtn_wz_rank r;
        memset(&r, 0, sizeof r);
        json_top(p, "rank", v, sizeof v); r.rank = atoi(v);
        json_top(p, "username", r.name, sizeof r.name);
        json_top(p, "rating", v, sizeof v); r.value = atoll(v);
        json_top(p, "games", v, sizeof v); r.games = atoi(v);
        json_top(p, "wins", v, sizeof v); r.wins = atoi(v);
        p = json_skip(p);
        if (w->user[0] && !strcmp(r.name, w->user)) w->me = r;
        if (w->nstandings < GTN_WZ_RANKS) w->standings[w->nstandings++] = r;
    }
}

/* ---------------------------------------------------------------- leaderboards */

void gtn_wz_board_ask(gtn_app *a)
{
    gtn_wz *w = &a->wz;
    if (!wz || !w->online) return;
    w->board_asked = w->bsel + 1;
    wz_request_board(wz, gtn_wz_boards[w->bsel].id, "stock", "all");
}

void gtn_wz_boards_open(gtn_app *a)
{
    a->screen = SCR_BOARDS;
    gtn_wz_board_ask(a);
}

/* BOARD {"board","entries":[{"rank","username","value"}],"me":{...}} */
static void parse_board(gtn_app *a, const char *json)
{
    gtn_wz *w = &a->wz;
    char v[48];
    json_top(json, "board", v, sizeof v);
    int b = -1;
    for (int i = 0; i < GTN_WZ_BOARDS; i++) if (!strcmp(v, gtn_wz_boards[i].id)) b = i;
    if (b < 0) return;
    w->board_for = b + 1;
    w->nboard = 0;
    memset(&w->board_me, 0, sizeof w->board_me);
    const char *me = strstr(json, "\"me\"");
    me = me ? strchr(me, '{') : NULL;
    if (me) {
        json_top(me, "rank", v, sizeof v); w->board_me.rank = atoi(v);
        json_top(me, "username", w->board_me.name, sizeof w->board_me.name);
        json_top(me, "value", v, sizeof v); w->board_me.value = atoll(v);
    }
    const char *p = strstr(json, "\"entries\"");
    p = p ? strchr(p, '[') : NULL;
    if (!p) return;
    const char *end = json_skip(p);
    for (p++; p < end && *p && w->nboard < GTN_WZ_RANKS;) {
        if (*p != '{') { p++; continue; }
        gtn_wz_rank *r = &w->board[w->nboard];
        memset(r, 0, sizeof *r);
        json_top(p, "rank", v, sizeof v); r->rank = atoi(v);
        json_top(p, "username", r->name, sizeof r->name);
        json_top(p, "value", v, sizeof v); r->value = atoll(v);
        p = json_skip(p);
        w->nboard++;
    }
}

/* A seat's stats go onto the boards after every game: its totals and its best game, so a game
 * played offline gets there with the next one. The machine's own account through our client;
 * any other account of this machine through a short client of its own on the worker below. */
static long long board_values(const gtn_stats *st, int i)
{
    switch (i) {
    case 0: return st->wins;
    case 1: return st->lines;
    case 2: return st->tetrises;
    case 3: return st->specials;
    default: return st->best_score;
    }
}

typedef struct bjob { char account[40]; long long v[GTN_WZ_BOARDS]; } bjob;
#define BJOBS 16
static bjob btodo[BJOBS];
static int nbtodo, bstopping;
static SDL_mutex *bmu;
static SDL_cond *bcv;
static SDL_Thread *bworker;

static void submit_all(wz_client *c, const long long *v)
{
    for (int i = 0; i < GTN_WZ_BOARDS; i++)
        if (v[i] > 0) wz_submit_score(c, gtn_wz_boards[i].id, v[i], NULL, NULL);
}

static int boards_main(void *arg)
{
    (void)arg;
    SDL_LockMutex(bmu);
    for (;;) {
        while (!nbtodo && !bstopping) SDL_CondWait(bcv, bmu);
        if (bstopping) break;
        bjob j = btodo[0];
        memmove(btodo, btodo + 1, (size_t)(--nbtodo) * sizeof *btodo);
        SDL_UnlockMutex(bmu);
        wz_config cfg = {.abi = WZ_ABI_VERSION, .server = NULL, .game = "gtetrinet-ng",
                         .game_version = TN_VERSION, .home = NULL, .auto_join_matches = 0};
        wz_client *c = wz_create_as(&cfg, j.account);
        if (c) {
            int sent = 0, answers = 0, want = 0;
            for (int i = 0; i < GTN_WZ_BOARDS; i++) want += j.v[i] > 0;
            for (int t = 0; t < 400 && !bstopping && (!sent || answers < want); t++) {
                wz_poll(c);
                wz_event e;
                while (wz_next_event(c, &e)) {
                    if (e.type == WZ_EVENT_LOGGED_IN) {
                        if (strstr(e.json, "\"account\":null") || strstr(e.json, "\"account\": null")) t = 400;
                        else { submit_all(c, j.v); sent = 1; }
                    } else if (e.type == WZ_EVENT_SCORE) answers++;
                    else if (e.type == WZ_EVENT_ERROR) {
                        char op[32];
                        json_val(e.json, "op", op, sizeof op);
                        if (!strcmp(op, "login")) t = 400;
                        else answers++;
                        SDL_Log("boards: %s", e.json);
                    }
                }
                SDL_Delay(25);
            }
            wz_destroy(c);
        } else SDL_Log("boards: %s", wz_last_error());
        SDL_LockMutex(bmu);
    }
    SDL_UnlockMutex(bmu);
    return 0;
}

static void boards_shutdown(void)
{
    if (!bworker) return;
    SDL_LockMutex(bmu);
    bstopping = 1;
    SDL_CondSignal(bcv);
    SDL_UnlockMutex(bmu);
    SDL_WaitThread(bworker, NULL);
    bworker = NULL;
    bstopping = nbtodo = 0;
}


void gtn_wz_boards_submit(const char *account, const gtn_stats *st)
{
    if (!wz || !account || !account[0] || !st) return;
    long long v[GTN_WZ_BOARDS];
    for (int i = 0; i < GTN_WZ_BOARDS; i++) v[i] = board_values(st, i);
    if (!strcmp(account, "primary")) {
        if (boards_online) submit_all(wz, v);
        return;
    }
    if (!bmu) { bmu = SDL_CreateMutex(); bcv = SDL_CreateCond(); }
    if (!bworker) bworker = SDL_CreateThread(boards_main, "gtn-boards", NULL);
    SDL_LockMutex(bmu);
    int k = 0;
    while (k < nbtodo && strcmp(btodo[k].account, account)) k++;   /* the newest totals replace older ones */
    if (k < BJOBS) {
        snprintf(btodo[k].account, sizeof btodo[k].account, "%s", account);
        memcpy(btodo[k].v, v, sizeof v);
        if (k == nbtodo) nbtodo++;
    }
    SDL_CondSignal(bcv);
    SDL_UnlockMutex(bmu);
}

/* ---------------------------------------------------------------- spectators */

#define SPECS 16
static wz_peer specs[SPECS];
static int nspecs;
static char names_sent[TN_MAX_SLOTS * (TN_NICK_MAX + 4) + 8];
static Uint32 names_at;

void gtn_wz_watch(gtn_app *a, const char *room)
{
    if (!wz || !room || !room[0] || a->wz.in_room) return;
    if (!a->wz.online) { gtn_set_status(a, "%s", gtn_tr("Warpzone cannot be reached right now")); return; }
    a->wz.in_room = 1;
    a->wz.hosting = 0;
    snprintf(a->wz.state, sizeof a->wz.state, "%s", gtn_tr("Joining..."));
    wz_join_spectator(wz, room, NULL, NULL);
}

/* host: the names of the slots, to whoever watches ("N<slot>=<name>\t..."): the stream itself
 * carries none */
static void send_names(gtn_app *a, int force)
{
    if (!nspecs) return;
    const tn_client *c = NULL;
    for (int i = 0; i < GTN_MAX_LOCAL && !c; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && !a->pl[i].late) c = &a->pl[i].client;
    if (!c) return;
    char m[sizeof names_sent];
    size_t o = (size_t)snprintf(m, sizeof m, "N");
    for (int s = 1; s <= TN_MAX_SLOTS; s++)
        if (c->slot[s].present && o < sizeof m)
            o += (size_t)snprintf(m + o, sizeof m - o, "%d=%s\t", s, c->slot[s].nick);
    if (o >= WZ_MAX_DATAGRAM) o = WZ_MAX_DATAGRAM - 1;
    m[o] = 0;
    if (!force && !strcmp(m, names_sent)) return;
    snprintf(names_sent, sizeof names_sent, "%s", m);
    for (int i = 0; i < nspecs; i++) wz_send(wz, specs[i], CTL, m, o, 1);
}

static void spectator_joined(gtn_app *a, wz_peer p)
{
    for (int i = 0; i < nspecs; i++) if (specs[i] == p) return;
    if (nspecs < SPECS) specs[nspecs++] = p;
    a->wz.spectators = nspecs;
    gtn_live_spectator(p, 1);
    send_names(a, 1);
}

static void spectator_left(gtn_app *a, wz_peer p)
{
    for (int i = 0; i < nspecs; i++)
        if (specs[i] == p) { specs[i] = specs[--nspecs]; break; }
    a->wz.spectators = nspecs;
    gtn_live_spectator(p, 0);
}

static void specs_clear(gtn_app *a)
{
    nspecs = 0;
    names_sent[0] = 0;
    a->wz.spectators = 0;
}

/* a spectator: "N1=Max\t2=Nora\t" from the host */
static void got_names(const uint8_t *d, size_t n)
{
    char m[sizeof names_sent];
    if (n >= sizeof m) n = sizeof m - 1;
    memcpy(m, d, n);
    m[n] = 0;
    char names[TN_MAX_SLOTS + 1][TN_NICK_MAX];
    memset(names, 0, sizeof names);
    for (char *p = m + 1; *p;) {
        char *tab = strchr(p, '\t');
        if (tab) *tab = 0;
        char *eq = strchr(p, '=');
        int s = atoi(p);
        if (eq && s >= 1 && s <= TN_MAX_SLOTS) snprintf(names[s], sizeof names[s], "%s", eq + 1);
        if (!tab) break;
        p = tab + 1;
    }
    gtn_spectate_names((const char (*)[TN_NICK_MAX])names);
}

static void stop_watching(gtn_app *a, const char *why)
{
    if (!a->wz.spectating) return;
    a->wz.spectating = 0;
    gtn_spectate_end();
    if (a->screen == SCR_REPLAY) a->screen = SCR_WARPZONE;
    if (why) gtn_set_status(a, "%s", why);
}

void *gtn_wz_handle(void) { return wz; }

#else
GTN_NO_KIT_STUBS
#endif

static void start_guest(gtn_app *a)
{
    char err[128];
    close_all();
    listener = tn_tcp_listen(0, 1, err, sizeof err);
    if (listener == TN_BAD_SOCKET) {
        gtn_set_status(a, gtn_tr("Could not join: %s"), err);
        wz_leave(wz);
        a->wz.in_room = 0;
        return;
    }
    a->wz.guest = 1;
    gtn_wz_start_guest(a, tn_tcp_port(listener));
}

void gtn_wz_join(gtn_app *a, const char *room)
{
    if (!wz || !room || !room[0]) return;
    a->wz.in_room = 1;
    a->wz.hosting = 0;
    snprintf(a->wz.state, sizeof a->wz.state, "%s", gtn_tr("Joining..."));
    set_local_players(a);
    wz_join(wz, room, NULL, NULL);
}

void gtn_wz_join_code(gtn_app *a, const char *code)
{
    if (!wz || !code || !code[0]) return;
    a->wz.in_room = 1;
    a->wz.hosting = 0;
    snprintf(a->wz.state, sizeof a->wz.state, "%s", gtn_tr("Joining..."));
    set_local_players(a);
    wz_join_code(wz, code);
}

void gtn_wz_leave(gtn_app *a)
{
    if (!wz) return;
    if (a->wz.in_room) wz_leave(wz);
    close_all();
#ifndef GTN_BASELINE_OFF
    gtn_live_end();
    specs_clear(a);
    stop_watching(a, NULL);
    ranked_reset(&a->wz);
#endif
    a->wz.in_room = a->wz.hosting = a->wz.guest = 0;
    a->wz.code[0] = 0;
}

/* Signed in: friends see that we play TetriNET; a launch join waiting for the name goes on. */
static void went_online(gtn_app *a)
{
#ifndef GTN_BASELINE_OFF
    boards_online = 1;
    member_add(a->wz.account_id, a->wz.user);
    if (a->screen == SCR_RANKED) ask_standings(a);
    if (a->screen == SCR_BOARDS) gtn_wz_board_ask(a);
#endif
    wz_set_presence(wz, "gtetrinet-ng");
    if (a->screen == SCR_FRIENDS) gtn_wz_friends_open(a);
    else wz_request_friends(wz);   /* a waiting request shows on the Warpzone screen */
    retry_join();
}

static void on_event(gtn_app *a, const wz_event *e)
{
    gtn_wz *w = &a->wz;
    char buf[256];
    switch (e->type) {
    case WZ_EVENT_LOGGED_IN:
        if (strstr(e->json, "\"account\":null") || strstr(e->json, "\"account\": null")) {
            /* No Warpzone name yet: claimed only once the player goes online here (Play over
             * Warpzone, or a launcher host/join), never at start with whatever nick is set. */
            need_register = 1;
            snprintf(w->state, sizeof w->state, "%s", gtn_tr("Connecting to Warpzone..."));
        } else {
            wz_username(wz, w->user, sizeof w->user);
            json_val(strstr(e->json, "\"account\""), "id", buf, 32);
            w->account_id = atoll(buf);
            w->online = 1;
            w->state[0] = 0;
            went_online(a);
        }
        break;
    case WZ_EVENT_REGISTERED:
        json_val(e->json, "username", w->user, sizeof w->user);
        json_val(e->json, "id", buf, 32);
        w->account_id = atoll(buf);
        w->online = 1;
        w->state[0] = 0;
        went_online(a);
        break;
    case WZ_EVENT_FRIENDS:
        parse_friends(w, e->json);
        break;
    case WZ_EVENT_FRIEND_REQUEST:
        json_val(e->json, "username", buf, 64);
        gtn_set_status(a, gtn_tr("%s wants to be your friend (Warpzone: Friends)"), buf);
        wz_request_friends(wz);
        break;
    case WZ_EVENT_FRIEND_ACCEPTED:
        json_val(e->json, "username", buf, 64);
        gtn_set_status(a, gtn_tr("%s is now your friend"), buf);
        wz_request_friends(wz);
        break;
    case WZ_EVENT_FRIEND_PRESENCE: {
        char on[8];
        json_val(e->json, "username", buf, 64);
        json_val(e->json, "online", on, sizeof on);
        for (int i = 0; i < w->nfriends; i++)
            if (w->friends[i].kind == GTN_FRIEND && !strcmp(w->friends[i].name, buf)) {
                w->friends[i].online = !strcmp(on, "true");
                json_val(e->json, "game", w->friends[i].game, sizeof w->friends[i].game);
                if (!strcmp(w->friends[i].game, "null")) w->friends[i].game[0] = 0;
            }
        /* a friend who starts playing may have opened a room */
        if (a->screen == SCR_FRIENDS || a->screen == SCR_WARPZONE) wz_list_rooms(wz, 0);
        break;
    }
    case WZ_EVENT_ROOM_HOSTED:
        json_val(e->json, "code", w->code, sizeof w->code);
        if (!strcmp(w->code, "null")) w->code[0] = 0;
        json_val(strstr(e->json, "\"room\""), "id", w->room, sizeof w->room);
        snprintf(w->state, sizeof w->state, "%s", "");
        SDL_Log("warpzone: room %s hosted", w->room);
        break;
    case WZ_EVENT_ROOM_JOINED: {
        int host = strstr(e->json, "\"host\":true") || strstr(e->json, "\"host\": true");
#ifndef GTN_BASELINE_OFF
        if (wz_is_spectating(wz)) {
            json_val(strstr(e->json, "\"room\""), "id", w->room, sizeof w->room);
            w->state[0] = 0;
            w->spectating = 1;
            w->guest = 0;
            gtn_spectate_begin();
            a->screen = SCR_REPLAY;
            break;
        }
        if (host && w->ranked) {
            /* the strongest player of a match hosts it: the room is the server's */
            json_val(strstr(e->json, "\"room\""), "id", w->room, sizeof w->room);
            w->state[0] = 0;
            w->hosting = 1;
            w->match_wait_ms = 0;
            gtn_wz_ranked_host(a);
            /* people may watch a ranked game, two minutes behind */
            wz_set_spectators(wz, "everyone", 120, -1);
            break;
        }
#endif
        if (host) break;
        json_val(strstr(e->json, "\"room\""), "id", w->room, sizeof w->room);
        json_val(strstr(e->json, "\"room\""), "name", w->room_name, sizeof w->room_name);
        snprintf(w->state, sizeof w->state, "%s", "");
        start_guest(a);
        break;
    }
    case WZ_EVENT_KNOCKING:
        snprintf(w->state, sizeof w->state, "%s", gtn_tr("Waiting for the host to let you in..."));
        break;
    case WZ_EVENT_KNOCK_DENIED:
        w->in_room = 0;
        gtn_set_status(a, "%s", gtn_tr("The host did not let you in"));
        break;
    case WZ_EVENT_PEER_JOINED:
#ifndef GTN_BASELINE_OFF
        {
            char acc[32];
            json_val(e->json, "username", buf, 64);
            json_val(e->json, "account", acc, sizeof acc);
            member_add(atoll(acc), buf);
            if (w->hosting && w->ranked) members_broadcast();
        }
#endif
        if (w->hosting) {
            json_val(e->json, "username", buf, 64);
            gtn_set_status(a, gtn_tr("%s joined over Warpzone"), buf);
        }
        break;
#ifndef GTN_BASELINE_OFF
    case WZ_EVENT_SPECTATOR_JOINED:
        if (w->hosting) spectator_joined(a, e->peer);
        break;
    case WZ_EVENT_SPECTATOR_LEFT:
        spectator_left(a, e->peer);
        break;
    case WZ_EVENT_QUEUED: {
        char v[16];
        json_val(e->json, "queued", v, sizeof v);
        w->queued = !strcmp(v, "true");
        json_val(e->json, "waiting", v, sizeof v);
        w->waiting = atoi(v);
        break;
    }
    case WZ_EVENT_MATCH_FOUND:
        if (!w->in_room) match_found(a, e->json);
        break;
    case WZ_EVENT_MATCH_FINISHED:
        match_finished(a, e->json);
        break;
    case WZ_EVENT_MATCH_REPORTED:
        SDL_Log("ranked: reported %s", e->json);
        break;
    case WZ_EVENT_STANDINGS:
        parse_standings(a, e->json);
        break;
    case WZ_EVENT_BOARD:
        parse_board(a, e->json);
        break;
    case WZ_EVENT_SCORE:
        break;
#endif
    case WZ_EVENT_PEER_CONNECTED:
        w->relayed = strstr(e->json, "true") != NULL;
        break;
    case WZ_EVENT_PEER_DATA: {
        int host_side = w->hosting;
#ifndef GTN_BASELINE_OFF
        if (e->channel == WZ_SPECTATOR_CHANNEL) {
            if (w->spectating && gtn_spectate_data(e->data, e->len) != 0) stop_watching(a, gtn_tr("This game cannot be watched"));
            break;
        }
        if (e->channel == CTL && e->len > 1 && e->data[0] == 'N') {
            if (w->spectating) got_names(e->data, e->len);
            break;
        }
        if (e->channel == CTL && e->len > 2 && e->len < 80 && e->data[0] == 'A') {
            char m[80];
            memcpy(m, e->data, e->len);
            m[e->len] = 0;
            char *sp = strchr(m, ' ');
            if (sp && !host_side) member_add(atoll(m + 1), sp + 1);
            break;
        }
#endif
        if (e->channel == CTL) {
            if (e->len < 2 || e->len > 6) break;
            char m[8];
            memcpy(m, e->data, e->len);
            m[e->len] = 0;
            int ch = atoi(m + 1);
            if (ch < 1 || ch >= WZ_RESERVED_CHANNELS) break;
            stream *x = stream_find(e->peer, ch, host_side);
            if (m[0] == 'C' && x) stream_close(x, 0);
            else if (m[0] == 'O' && host_side && !x && a->hosting) {
                x = stream_new();
                if (!x) { ctl_send(e->peer, 1, 'C', ch); break; }
                x->peer = e->peer;
                x->ch = ch;
                x->con = tn_connector_start("127.0.0.1", a->server.port);
                if (!x->con) stream_close(x, 1);
            }
            break;
        }
        stream *x = stream_find(e->peer, e->channel, host_side);
        if (x) pend_add(x, e->data, e->len);
        break;
    }
    case WZ_EVENT_PEER_LEFT:
        for (int i = 0; i < MAX_STREAMS; i++)
            if (st[i].used && st[i].peer == e->peer) stream_free(&st[i]);
#ifndef GTN_BASELINE_OFF
        spectator_left(a, e->peer);
        if (w->spectating) {
            wz_leave(wz);
            w->in_room = 0;
            stop_watching(a, gtn_tr("The host left the Warpzone room"));
            break;
        }
#endif
        if (w->guest) {
            close_all();
            w->in_room = w->guest = 0;
            gtn_set_status(a, "%s", gtn_tr("The host left the Warpzone room"));
        }
        break;
    case WZ_EVENT_ROOM_CLOSED:
    case WZ_EVENT_KICKED:
        close_all();
#ifndef GTN_BASELINE_OFF
        gtn_live_end();
        specs_clear(a);
        if (w->spectating) { w->in_room = 0; stop_watching(a, gtn_tr("The host closed the Warpzone room")); break; }
#endif
        if (w->in_room && !w->hosting) gtn_set_status(a, "%s", gtn_tr("The host closed the Warpzone room"));
        w->in_room = w->guest = w->hosting = 0;
        w->code[0] = 0;
        break;
    case WZ_EVENT_ROOM_LIST:
        parse_rooms(a, e->json);
        w->listed = 1;
        break;
    case WZ_EVENT_ERROR: {
        char op[32], msg[160];
        json_val(e->json, "op", op, sizeof op);
        json_val(e->json, "message", msg, sizeof msg);
        if (!strcmp(op, "register")) SDL_Log("warpzone register: %s", msg);
        /* only a taken name is worth another try; everything else waits for the next start */
        if (!strcmp(op, "register") && reg_tries < 3 && strstr(msg, "taken")) {
            clean_name(buf, sizeof buf, a->settings.nick, 10 + rand() % 90);
            reg_tries++;
            wz_register(wz, buf);
            break;
        }
        if (!strcmp(op, "register")) {
            snprintf(w->state, sizeof w->state, gtn_tr("Warpzone: %s"), msg);
            break;
        }
        if (!strcmp(op, "login")) {
            w->online = 0;
            snprintf(w->state, sizeof w->state, "%s", gtn_tr("Warpzone cannot be reached right now"));
            break;
        }
        if ((!strcmp(op, "join") || !strcmp(op, "join_code")) && !w->online && !join_retry &&
            (join_room[0] || join_code[0]) && strstr(msg, "register")) {
            join_retry = 1;   /* asked again once the name is registered */
            break;
        }
        if (!strcmp(op, "queue")) {
            w->queued = 0;
            gtn_set_status(a, gtn_tr("Warpzone: %s"), msg);
            break;
        }
        if (!strcmp(op, "host") || !strcmp(op, "join") || !strcmp(op, "join_code") || !strcmp(op, "join_spectator")) {
            w->in_room = w->hosting = 0;
            gtn_set_status(a, gtn_tr("Warpzone: %s"), msg);
            w->state[0] = 0;
            break;
        }
        SDL_Log("warpzone %s: %s", op, msg);
        break;
    }
    default: break;
    }
}

void gtn_wz_update(gtn_app *a)
{
    if (!wz) return;
    wz_poll(wz);
    wz_event e;
    while (wz_next_event(wz, &e)) on_event(a, &e);
    friends_results(a);
    int host_side = a->wz.hosting;
    if (listener != TN_BAD_SOCKET) {
        tn_socket s;
        while ((s = tn_tcp_accept(listener)) != TN_BAD_SOCKET) {
            stream *x = stream_new();
            if (!x) { tn_tcp_close(s); continue; }
            x->s = s;
            x->ch = next_ch;
            next_ch = next_ch % (WZ_RESERVED_CHANNELS - 1) + 1;
            ctl_send(0, 0, 'O', x->ch);
        }
    }
    for (int i = 0; i < MAX_STREAMS; i++)
        if (st[i].used && !stream_pump(a, &st[i], host_side)) stream_close(&st[i], 1);
    /* the room list, once signed in, whenever the Warpzone screen shows none yet */
    if (need_register && (a->screen == SCR_WARPZONE || a->screen == SCR_FRIENDS || a->screen == SCR_RANKED ||
                          a->screen == SCR_BOARDS || a->wz.launch || a->wz.in_room)) {
        char buf[64];
        need_register = 0;
        clean_name(buf, sizeof buf, a->settings.nick, 0);
        reg_tries = 0;
        wz_register(wz, buf);
        snprintf(a->wz.state, sizeof a->wz.state, gtn_tr("Signing up on Warpzone as %s..."), buf);
    }
    static int asked;
    if (a->screen == SCR_WARPZONE && a->wz.online && !a->wz.listed && !asked) { asked = 1; wz_list_rooms(wz, 0); }
#ifndef GTN_BASELINE_OFF
    static Uint32 last;
    Uint32 now = SDL_GetTicks();
    int dt = last ? (int)(now - last) : 0;
    last = now;
    if (dt > 1000) dt = 1000;
    gtn_wz *w = &a->wz;
    /* the room we host goes to whoever watches, from the first player on the server on */
    if (w->hosting && w->in_room && a->hosting) {
        gtn_live_frame(a, wz, dt, w->ranked ? w->match_id : NULL);
        if (now - names_at > 1000) { names_at = now; send_names(a, 0); }
    }
    if (w->queued) w->queued_ms += dt;
    if (w->ranked && w->match_leave_ms > 0 && (w->match_leave_ms -= dt) <= 0) {
        w->match_leave_ms = 0;
        gtn_wz_ranked_done(a);
    }
#endif
    if (a->wz.launch && a->wz.online) {
        int intent = a->wz.launch;
        a->wz.launch = 0;
        gtn_wz_launch(a, intent);
    }
}

#else /* no Warpzone in this build */

GTN_NO_KIT_STUBS

void gtn_wz_home(void) {}
void gtn_wz_init(gtn_app *a, int argc, char **argv) { a->wz.available = 0; (void)argc; (void)argv; }
void gtn_wz_quit(gtn_app *a) { (void)a; }
void gtn_wz_update(gtn_app *a) { (void)a; }
void gtn_wz_list(gtn_app *a) { (void)a; }
void gtn_wz_host(gtn_app *a, int friends_only) { (void)a; (void)friends_only; }
void gtn_wz_friends_open(gtn_app *a) { a->wz.fsel = 0; a->wz.fconfirm = 0; a->screen = SCR_FRIENDS; }
void gtn_wz_friend_add(gtn_app *a, const char *name_or_code, int by_code) { (void)a; (void)name_or_code; (void)by_code; }
void gtn_wz_friend_act(gtn_app *a, int index, char what) { (void)a; (void)index; (void)what; }
void gtn_wz_join(gtn_app *a, const char *room) { (void)a; (void)room; }
void gtn_wz_join_code(gtn_app *a, const char *code) { (void)a; (void)code; }
void gtn_wz_leave(gtn_app *a) { (void)a; }

#endif

/* ---------------------------------------------------------------- ranked and leaderboards */

/* packaging/warpzone/gtetrinet-ng.toml declares the same ids */
const gtn_wz_queue gtn_wz_queues[GTN_WZ_QUEUES] = {
    {"1v1", N_("1 vs 1"), 2},
    {"ffa4", N_("Free for all, 4 players"), 4},
    {"ffa6", N_("Free for all, 6 players"), 6},
};
const gtn_wz_board gtn_wz_boards[GTN_WZ_BOARDS] = {
    {"wins", N_("Wins"), N_("games won")},
    {"lines", N_("Lines"), N_("lines cleared")},
    {"tetrises", N_("Tetrises"), N_("four lines at once")},
    {"specials", N_("Specials"), N_("specials used")},
    {"score", N_("Best game"), N_("points in one game")},
};

/* a TetriNET name and a Warpzone name are the same player (the ranked nick is the name, cut) */
static int same_player(const char *wz_name, const char *nick)
{
    size_t n = strlen(nick);
    if (!n || n >= TN_NICK_MAX) return 0;
    if (strlen(wz_name) < n || (strlen(wz_name) > n && n < TN_NICK_MAX - 1)) return 0;
    for (size_t i = 0; i < n; i++) {
        char x = wz_name[i], y = nick[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return 0;
    }
    return 1;
}

int gtn_wz_placements(const tn_client *c, const char names[][40], const long long *accounts, int n,
                      char *json, size_t cap)
{
    int slots[TN_MAX_SLOTS], k = tn_client_ranking(c, slots, TN_MAX_SLOTS);
    int used[TN_MAX_SLOTS] = {0}, groups = 0;
    if (n > TN_MAX_SLOTS) n = TN_MAX_SLOTS;
    size_t o = (size_t)snprintf(json, cap, "{\"placements\":[");
    for (int i = 0; i < k && o < cap; i++) {
        int m = -1;
        for (int j = 0; j < n && m < 0; j++)
            if (!used[j] && same_player(names[j], c->start_nick[slots[i]])) m = j;
        if (m < 0) continue;   /* not a player of the match */
        if (accounts[m] <= 0) return -1;
        used[m] = 1;
        o += (size_t)snprintf(json + o, cap - o, "%s[%lld]", groups++ ? "," : "", accounts[m]);
    }
    /* who never got into the game comes last, all together */
    int first = 1;
    for (int j = 0; j < n && o < cap; j++) {
        if (used[j]) continue;
        if (accounts[j] <= 0) return -1;
        o += (size_t)snprintf(json + o, cap - o, "%s%lld", first ? (groups++ ? ",[" : "[") : ",", accounts[j]);
        first = 0;
    }
    if (!first && o < cap) o += (size_t)snprintf(json + o, cap - o, "]");
    if (o < cap) o += (size_t)snprintf(json + o, cap - o, "]}");
    return o < cap ? groups : -1;
}

int gtn_wz_friend_room(const gtn_app *a, const char *name)
{
    for (int i = 0; i < a->wz.nrooms; i++)
        if (a->wz.rooms[i].host[0] && !strcmp(a->wz.rooms[i].host, name)) return i;
    return -1;
}
