/*
 * gtetrinet-ng — a stand-in for libwarpzone, for tests of the Warpzone bridge without a Warpzone
 * server: the "room" is one loopback TCP connection between the host process and one guest
 * process (port in GTN_FAKE_WZ_PORT). Frames are [channel][len hi][len lo][data]. Only what
 * src/app/warpzone.c uses is here, with the event shapes of warpzone.h.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "warpzone.h"
#include "tn_net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#ifndef _WIN32
#include <errno.h>
#include <sys/socket.h>
#endif

struct wz_client {
    int host, joined, logged;
    tn_socket ls, s;
    tn_connector *con;
    unsigned char in[1 << 16];
    size_t inlen;
    unsigned char *out;
    size_t outlen, outcap;
    wz_event q[64];
    int nq;
    char json[64][1024];
    unsigned char data[64][WZ_MAX_DATAGRAM];
};

static int port(void) { return getenv("GTN_FAKE_WZ_PORT") ? atoi(getenv("GTN_FAKE_WZ_PORT")) : 47111; }

static void push(wz_client *c, wz_event_type t, const char *json, const void *d, size_t n, int ch)
{
    if (c->nq >= 64) return;
    wz_event *e = &c->q[c->nq];
    memset(e, 0, sizeof *e);
    e->type = t;
    e->peer = 1;
    snprintf(c->json[c->nq], sizeof c->json[0], "%s", json ? json : "{}");
    e->json = c->json[c->nq];
    if (d) { memcpy(c->data[c->nq], d, n); e->data = c->data[c->nq]; e->len = n; e->channel = (uint8_t)ch; e->reliable = 1; }
    c->nq++;
}

const char *wz_version(void) { return "fake"; }
static char last_error[96] = "fake";
const char *wz_last_error(void) { return last_error; }

static wz_client *the_client;
static char host_options[200];
const char *gtn_fake_host_options(void) { return host_options; }

wz_client *wz_create(const wz_config *config)
{
    (void)config;
    wz_client *c = calloc(1, sizeof *c);
    the_client = c;
    c->ls = c->s = TN_BAD_SOCKET;
    return c;
}

void wz_destroy(wz_client *c)
{
    if (!c) return;
    if (c == the_client) the_client = NULL;
    if (c->s != TN_BAD_SOCKET) tn_tcp_close(c->s);
    if (c->ls != TN_BAD_SOCKET) tn_tcp_close(c->ls);
    free(c->out);
    free(c);
}

int wz_handle_launch(wz_client *c, int argc, const char *const *argv)
{
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--warpzone-host")) return 2;
        if (!strcmp(argv[i], "--warpzone-join") && i + 1 < argc) { wz_join(c, argv[i + 1], NULL, NULL); return 1; }
    }
    return 0;
}

int wz_adopt_identity(const char *seed_hex) { (void)seed_hex; return 0; }
int wz_adopt_players(const char *players_json) { (void)players_json; return 0; }
size_t wz_username(wz_client *c, char *buf, size_t cap) { (void)c; return (size_t)snprintf(buf, cap, "fakeplayer"); }
/* GTN_FAKE_WZ_NOACCOUNT=1: a device key without a name; register prints what it was asked for
 * and succeeds */
void wz_register(wz_client *c, const char *username)
{
    fprintf(stderr, "fake: register %s\n", username);
    char j[128];
    snprintf(j, sizeof j, "{\"username\":\"%s\"}", username);
    push(c, WZ_EVENT_REGISTERED, j, NULL, 0, 0);
}
int wz_is_host(wz_client *c) { return c->host; }

void wz_host(wz_client *c, const char *options_json)
{
    snprintf(host_options, sizeof host_options, "%s", options_json ? options_json : "");
    char err[128];
    c->host = 1;
    c->ls = tn_tcp_listen(port(), 1, err, sizeof err);
    if (c->ls == TN_BAD_SOCKET) { push(c, WZ_EVENT_ERROR, "{\"op\":\"host\",\"code\":\"x\",\"message\":\"fake listen failed\"}", NULL, 0, 0); return; }
    push(c, WZ_EVENT_ROOM_HOSTED, "{\"room\":{\"id\":\"fakeroom\",\"name\":\"Fake room\"},\"code\":\"FAKE42\",\"invite\":\"x\"}", NULL, 0, 0);
}

void wz_join(wz_client *c, const char *room, const char *code, const char *secret)
{
    (void)room; (void)code; (void)secret;
    c->con = tn_connector_start("127.0.0.1", port());
}

void wz_join_code(wz_client *c, const char *code) { wz_join(c, NULL, code, NULL); }
void wz_leave(wz_client *c)
{
    if (c->s != TN_BAD_SOCKET) tn_tcp_close(c->s);
    if (c->ls != TN_BAD_SOCKET) tn_tcp_close(c->ls);
    c->s = c->ls = TN_BAD_SOCKET;
    c->host = c->joined = 0;
}

/* RoomInfo as the server (0.3.36) sends it: keys in alphabetical order, nested objects first */
#define FAKE_ROOM(id, name, host, players, vis) \
    "{\"audience\":{\"languages\":[],\"skill\":\"mixed\",\"style\":\"casual\"},\"created\":1794664594,\"entry\":\"open\"," \
    "\"game\":\"gtetrinet-ng\",\"game_version\":\"0\",\"host\":\"" host "\",\"id\":\"" id "\",\"max_players\":8," \
    "\"members\":[\"" host "\"],\"metadata\":{\"name\":\"not the room's name\"},\"name\":\"" name "\",\"players\":" players "," \
    "\"preset\":\"ffa\",\"ranked\":false,\"spectators\":\"nobody\",\"staged\":false,\"visibility\":\"" vis "\"}"

void wz_list_rooms(wz_client *c, int only_with_space)
{
    (void)only_with_space;
    if (getenv("GTN_FAKE_WZ_FRIENDS"))   /* a public room, then a friend's friends-only one */
        push(c, WZ_EVENT_ROOM_LIST, "[" FAKE_ROOM("fakeroom", "Fake room", "zed", "1", "public") ","
             FAKE_ROOM("cemroom", "cem's FFA", "cem", "2", "friends") "]", NULL, 0, 0);
    else
        push(c, WZ_EVENT_ROOM_LIST, "[" FAKE_ROOM("fakeroom", "Fake room", "fakeplayer", "1", "public") "]", NULL, 0, 0);
}

/* ---- friends: one account's FriendList in memory (GTN_FAKE_WZ_FRIENDS=1 seeds it: bea asks
 * us (request 7), cem is online in TetriNET with a friends-only room, dana is offline). The
 * blocking calls run on the game's friends thread, so the list sits behind a mutex. Codes:
 * FINNFINNFINN is finn's; anything else is unknown. */
typedef struct ffriend { char name[32], game[32]; int kind, online; long long id; } ffriend;  /* kind 0 friend 1 in 2 out 3 blocked */
static ffriend fl[32];
static int nfl, seeded;
static long long next_id = 100;
static SDL_mutex *fmx;
static char presence[40];

static void flock(void)
{
    if (!fmx) fmx = SDL_CreateMutex();
    SDL_LockMutex(fmx);
    if (!seeded && getenv("GTN_FAKE_WZ_FRIENDS")) {
        fl[0] = (ffriend){"bea", "", 1, 0, 7};
        fl[1] = (ffriend){"cem", "gtetrinet-ng", 0, 1, 0};
        fl[2] = (ffriend){"dana", "", 0, 0, 0};
        nfl = 3;
    }
    seeded = 1;
}
static void funlock(void) { SDL_UnlockMutex(fmx); }
static ffriend *ffind(const char *name)
{
    for (int i = 0; i < nfl; i++) if (!strcmp(fl[i].name, name)) return &fl[i];
    return NULL;
}
static void fdel(ffriend *f) { int i = (int)(f - fl); memmove(fl + i, fl + i + 1, (size_t)(nfl - i - 1) * sizeof *fl); nfl--; }

void wz_request_friends(wz_client *c)
{
    static const char *const keys[4] = {"friends", "incoming", "outgoing", "blocks"};
    static const int order[4] = {3, 0, 1, 2};   /* the server's: blocks, friends, incoming, outgoing */
    char j[1024];
    size_t k = 0;
    flock();
    k += (size_t)snprintf(j + k, sizeof j - k, "{\"appear_offline\":false,");
    for (int o = 0; o < 4; o++) {
        int kind = order[o];
        k += (size_t)snprintf(j + k, sizeof j - k, "%s\"%s\":[", o ? "," : "", keys[kind]);
        int first = 1;
        for (int i = 0; i < nfl; i++) {
            if (fl[i].kind != kind) continue;
            if (kind == 0)
                k += (size_t)snprintf(j + k, sizeof j - k, "%s{%s%s%s\"online\":%s,\"since\":1,\"username\":\"%s\"}", first ? "" : ",",
                                      fl[i].game[0] ? "\"game\":\"" : "", fl[i].game, fl[i].game[0] ? "\"," : "",
                                      fl[i].online ? "true" : "false", fl[i].name);
            else
                k += (size_t)snprintf(j + k, sizeof j - k, "%s{\"created\":1,\"id\":%lld,\"server\":null,\"username\":\"%s\"}", first ? "" : ",", fl[i].id, fl[i].name);
            first = 0;
        }
        k += (size_t)snprintf(j + k, sizeof j - k, "]");
    }
    snprintf(j + k, sizeof j - k, "}");
    funlock();
    push(c, WZ_EVENT_FRIENDS, j, NULL, 0, 0);
}

void wz_set_presence(wz_client *c, const char *game)
{
    (void)c;
    snprintf(presence, sizeof presence, "%s", game ? game : "");
    fprintf(stderr, "fake: presence %s\n", presence);
}
const char *gtn_fake_presence(void) { return presence; }

/* For tests: somebody asks to be our friend / a friend comes online or goes. */
void gtn_fake_friend_request(const char *name, long long id)
{
    flock();
    if (nfl < 32) { fl[nfl] = (ffriend){"", "", 1, 0, id}; snprintf(fl[nfl].name, sizeof fl[nfl].name, "%s", name); nfl++; }
    funlock();
    char j[96];
    snprintf(j, sizeof j, "{\"id\":%lld,\"username\":\"%s\",\"server\":null}", id, name);
    if (the_client) push(the_client, WZ_EVENT_FRIEND_REQUEST, j, NULL, 0, 0);
}
void gtn_fake_friend_presence(const char *name, int online, const char *game)
{
    flock();
    ffriend *f = ffind(name);
    if (f) { f->online = online; snprintf(f->game, sizeof f->game, "%s", game ? game : ""); }
    funlock();
    char j[160];
    snprintf(j, sizeof j, "{\"username\":\"%s\",\"server\":null,\"online\":%s,\"game\":%s%s%s}", name, online ? "true" : "false",
             game ? "\"" : "", game ? game : "null", game ? "\"" : "");
    if (the_client) push(the_client, WZ_EVENT_FRIEND_PRESENCE, j, NULL, 0, 0);
}

void wz_string_free(char *s) { free(s); }

/* fmt takes a string, then (optionally) a number */
static char *fstr(const char *fmt, const char *a, long long n)
{
    char *r = malloc(96);
    if (r) snprintf(r, 96, fmt, a, n);
    return r;
}

char *wz_friends_code(const char *account, int rotate, const char *server)
{
    (void)account; (void)rotate; (void)server;
    return fstr("{\"code\":\"%s\"}", "MYCODE7K2PQ7", 0);
}

char *wz_friends_request(const char *account, const char *username, const char *code, const char *server)
{
    (void)account; (void)server;
    char *r = NULL;
    flock();
    if (code) {
        if (strcmp(code, "FINNFINNFINN")) { snprintf(last_error, sizeof last_error, "no such friend code"); funlock(); return NULL; }
        username = "finn";
    }
    ffriend *f = ffind(username);
    if (f && f->kind == 1) { f->kind = 0; f->online = 1; r = fstr("{\"status\":\"friends\"}", "", 0); }
    else if (f && f->kind == 0) r = fstr("{\"status\":\"friends\"}", "", 0);
    else if (!f && nfl < 32) {
        fl[nfl] = (ffriend){"", "", 2, 0, next_id};
        snprintf(fl[nfl].name, sizeof fl[nfl].name, "%s", username);
        nfl++;
        r = fstr("{\"status\":\"sent\",\"id\":%s%lld}", "", next_id++);
    } else r = fstr("{\"status\":\"sent\",\"id\":%s%lld}", "", 1);
    funlock();
    return r;
}

int wz_friends_answer(const char *account, int64_t id, int accept, const char *server)
{
    (void)account; (void)server;
    int r = -1;
    flock();
    for (int i = 0; i < nfl; i++)
        if ((fl[i].kind == 1 || fl[i].kind == 2) && fl[i].id == id) {
            if (accept && fl[i].kind == 1) { fl[i].kind = 0; fl[i].online = 1; }
            else fdel(&fl[i]);
            r = 0;
            break;
        }
    if (r) snprintf(last_error, sizeof last_error, "no such request");
    funlock();
    return r;
}

static int fset(const char *username, int kind)
{
    flock();
    ffriend *f = ffind(username);
    int r = 0;
    if (kind < 0) { if (f) fdel(f); else r = -1; }
    else if (f) { f->kind = kind; f->online = 0; f->game[0] = 0; }
    else if (nfl < 32) { fl[nfl] = (ffriend){"", "", kind, 0, 0}; snprintf(fl[nfl].name, sizeof fl[nfl].name, "%s", username); nfl++; }
    if (r) snprintf(last_error, sizeof last_error, "not on the list");
    funlock();
    return r;
}
int wz_friends_remove(const char *account, const char *username, const char *server) { (void)account; (void)server; return fset(username, -1); }
int wz_friends_block(const char *account, const char *username, const char *server) { (void)account; (void)server; return fset(username, 3); }
int wz_friends_unblock(const char *account, const char *username, const char *server) { (void)account; (void)server; return fset(username, -1); }

static int queue(wz_client *c, uint8_t channel, const void *data, size_t len)
{
    if (c->s == TN_BAD_SOCKET || len > WZ_MAX_DATAGRAM) return 0;
    if (c->outlen + len + 3 > c->outcap) {
        c->outcap = (c->outlen + len + 3) * 2;
        c->out = realloc(c->out, c->outcap);
    }
    c->out[c->outlen++] = channel;
    c->out[c->outlen++] = (unsigned char)(len >> 8);
    c->out[c->outlen++] = (unsigned char)len;
    memcpy(c->out + c->outlen, data, len);
    c->outlen += len;
    return 1;
}

int wz_send(wz_client *c, wz_peer peer, uint8_t channel, const void *data, size_t len, int reliable)
{
    (void)peer; (void)reliable;
    return queue(c, channel, data, len);
}

int wz_broadcast(wz_client *c, uint8_t channel, const void *data, size_t len, int reliable)
{
    (void)reliable;
    return queue(c, channel, data, len);
}

void wz_poll(wz_client *c)
{
    if (!c->logged) {
        c->logged = 1;
        if (getenv("GTN_FAKE_WZ_NOACCOUNT")) push(c, WZ_EVENT_LOGGED_IN, "{\"account\":null,\"roles\":[]}", NULL, 0, 0);
        else push(c, WZ_EVENT_LOGGED_IN, "{\"account\":{\"id\":1,\"username\":\"fakeplayer\"},\"roles\":[]}", NULL, 0, 0);
    }
    if (c->con) {
        char err[128];
        int r = tn_connector_poll(c->con, &c->s, err, sizeof err);
        if (r != 0) {
            tn_connector_free(c->con);
            c->con = NULL;
            if (r > 0) push(c, WZ_EVENT_ROOM_JOINED, "{\"room\":{\"id\":\"fakeroom\",\"name\":\"Fake room\"},\"host\":false}", NULL, 0, 0);
            else push(c, WZ_EVENT_ERROR, "{\"op\":\"join\",\"code\":\"x\",\"message\":\"fake join failed\"}", NULL, 0, 0);
        }
    }
    if (c->ls != TN_BAD_SOCKET && c->s == TN_BAD_SOCKET) {
        tn_socket s = tn_tcp_accept(c->ls);
        if (s != TN_BAD_SOCKET) {
            c->s = s;
            push(c, WZ_EVENT_PEER_JOINED, "{\"account\":2,\"username\":\"fakeguest\"}", NULL, 0, 0);
            push(c, WZ_EVENT_PEER_CONNECTED, "{\"relayed\":false}", NULL, 0, 0);
        }
    }
    if (c->s == TN_BAD_SOCKET) return;
    while (c->outlen) {
        int n = send(c->s, (const char *)c->out, (int)c->outlen, 0);
        if (n <= 0) break;
        memmove(c->out, c->out + n, c->outlen - (size_t)n);
        c->outlen -= (size_t)n;
    }
    for (;;) {
        int n = recv(c->s, (char *)c->in + c->inlen, (int)(sizeof c->in - c->inlen), 0);
        if (n == 0) {
            tn_tcp_close(c->s);
            c->s = TN_BAD_SOCKET;
            push(c, c->host ? WZ_EVENT_PEER_LEFT : WZ_EVENT_ROOM_CLOSED, "{}", NULL, 0, 0);
            return;
        }
        if (n < 0) break;
        c->inlen += (size_t)n;
    }
    size_t p = 0;
    while (c->nq < 60 && c->inlen - p >= 3) {
        size_t len = (size_t)c->in[p + 1] << 8 | c->in[p + 2];
        if (c->inlen - p < 3 + len) break;
        push(c, WZ_EVENT_PEER_DATA, NULL, c->in + p + 3, len, c->in[p]);
        p += 3 + len;
    }
    memmove(c->in, c->in + p, c->inlen - p);
    c->inlen -= p;
}

int wz_next_event(wz_client *c, wz_event *out)
{
    static int k;
    if (k >= c->nq) { k = 0; c->nq = 0; return 0; }
    *out = c->q[k++];
    return 1;
}

/* feedback: one line per report in $GTN_FAKE_WZ_REPORTS; GTN_FAKE_WZ_FAIL=1 refuses it */
int wz_report_problem(const char *server, const char *game, const char *game_version, const char *kind,
                      const char *title, const char *detail)
{
    (void)server;
    const char *path = getenv("GTN_FAKE_WZ_REPORTS");
    if (getenv("GTN_FAKE_WZ_FAIL") && !strcmp(getenv("GTN_FAKE_WZ_FAIL"), "1")) return -1;
    FILE *f = path ? fopen(path, "a") : NULL;
    if (!f) return -1;
    fprintf(f, "game=%s version=%s kind=%s title=%s detail=", game, game_version, kind, title);
    for (const char *p = detail; *p; p++) fputc(*p == '\n' ? '|' : *p, f);
    fputc('\n', f);
    fclose(f);
    return 0;
}
