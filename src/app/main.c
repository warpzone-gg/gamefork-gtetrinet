/*
 * gtetrinet-ng — TetriNET for up to twelve players on one screen, and online.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Copyright (C) 1999-2003 Ka-shu Wong and the GTetrinet contributors
 * Copyright (C) 2026 gtetrinet-ng contributors
 */
#include "app.h"
#include "achieve.h"
#include "baseline.h"
#include "fault.h"
#include "i18n.h"
#include "render.h"
#include "replay.h"
#include "sound.h"
#include "themes.h"
#include "version.h"
#include "tn_bot.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { MENU_LOCAL, MENU_ONLINE, MENU_WARPZONE, MENU_NEWS, MENU_QUIT, MENU_WARP, MENU_REPLAYS, MENU_COUNT };

/* the title menu's entries in the order shown: Warp first where there are accounts, Warpzone
 * only when it could start, no Quit on Android */
int gtn_title_items(const gtn_app *a, int *order)
{
    int n = 0;
    if (gtn_acc_available()) order[n++] = MENU_WARP;
    order[n++] = MENU_LOCAL;
    order[n++] = MENU_ONLINE;
    if (a->wz.available) order[n++] = MENU_WARPZONE;
    if (gtn_replay_available()) order[n++] = MENU_REPLAYS;
    order[n++] = MENU_NEWS;
#ifndef __ANDROID__
    order[n++] = MENU_QUIT;
#endif
    return n;
}

void gtn_set_status(gtn_app *a, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->status, sizeof a->status, fmt, ap);
    va_end(ap);
    a->status_ms = 6000;
    SDL_Log("%s", a->status);
}

/* ---------------------------------------------------------------- changelog */

static int read_file(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t k = fread(buf, 1, n - 1, f);
    buf[k] = 0;
    fclose(f);
    return 0;
}

static int load_changelog(char *buf, size_t n)
{
    char *base = SDL_GetBasePath();
    const char *rel[] = {"CHANGELOG.md", "../CHANGELOG.md", "../share/gtetrinet-ng/CHANGELOG.md", "../../CHANGELOG.md"};
    int ok = -1;
    for (size_t i = 0; i < sizeof rel / sizeof *rel && ok != 0; i++) {
        char path[1200];
        snprintf(path, sizeof path, "%s%s", base ? base : "", rel[i]);
        ok = read_file(path, buf, n);
    }
    SDL_free(base);
    if (ok != 0) {
        /* Android: the changelog is an asset inside the APK, which SDL_RWFromFile reads */
        SDL_RWops *rw = SDL_RWFromFile("CHANGELOG.md", "rb");
        if (rw) {
            size_t k = SDL_RWread(rw, buf, 1, n - 1);
            buf[k] = 0;
            SDL_RWclose(rw);
            ok = k ? 0 : -1;
        }
    }
    return ok;
}

/* Keeps the sections newer than `since` (all of them if since is empty or unknown). */
static void changelog_since(char *text, const char *since)
{
    if (!since[0]) return;
    char marker[48];
    snprintf(marker, sizeof marker, "\n## %s", since);
    char *p = strstr(text, marker);
    if (p) *p = 0;
}

/* The changelog is hard-wrapped for a text editor; joining a paragraph's lines lets the news
 * screen wrap it at its own width instead of breaking every source line twice. */
static void reflow(char *text)
{
    for (char *p = strchr(text, '\n'); p; p = strchr(p + 1, '\n')) {
        const char *next = p + 1;
        int prev_blank = p == text || p[-1] == '\n';
        if (prev_blank || *next == '\n' || !*next || *next == '#' || *next == '-' || *next == '*' || *next == ' ')
            continue;
        /* a heading line keeps its own line */
        const char *start = p;
        while (start > text && start[-1] != '\n') start--;
        if (*start == '#') continue;
        *p = ' ';
    }
}

static void open_news(gtn_app *a, int only_new)
{
    if (load_changelog(a->news, sizeof a->news) != 0) {
        snprintf(a->news, sizeof a->news, "%s", gtn_tr("The changelog could not be found next to the game."));
    } else {
        if (only_new) changelog_since(a->news, a->settings.last_version);
        reflow(a->news);
        /* The entries themselves are written once, in English; say so instead of mixing. */
        const char *note = gtn_tr("(The changelog is only available in English.)");
        size_t k = strlen(note);
        if (gtn_lang_get() != GTN_LANG_EN && strlen(a->news) + k + 2 < sizeof a->news) {
            memmove(a->news + k + 2, a->news, strlen(a->news) + 1);
            memcpy(a->news, note, k);
            a->news[k] = a->news[k + 1] = '\n';
        }
    }
    a->news_scroll = 0;
    a->news_back = a->screen;
    a->screen = SCR_NEWS;
}

/* ---------------------------------------------------------------- local players and sessions */

static int back_held[GTN_MAX_LOCAL];

static void local_nick(gtn_app *a, int idx, char *out, size_t n)
{
    const char *acc = a->pl[idx].account;
    gtn_account x;
    if (acc[0] && strcmp(acc, "primary") && gtn_acc_find(acc, &x) && x.name[0]) {
        snprintf(out, n, "%s", x.name);
        return;
    }
    if (!strcmp(acc, "primary")) {
        if (gtn_acc_find(acc, &x) && x.name[0]) snprintf(out, n, "%s", x.name);
        else snprintf(out, n, "%s", a->settings.nick);
        return;
    }
    if (idx > 0 && idx < GTN_SEATS && a->settings.seat_nick[idx][0]) {
        snprintf(out, n, "%s", a->settings.seat_nick[idx]);
        return;
    }
    int k = 0;
    for (int i = 0; i < idx; i++) k += a->pl[i].active;
    if (k == 0) snprintf(out, n, "%s", a->settings.nick);
    else snprintf(out, n, "%.24s%d", a->settings.nick, k + 1);
}

static int connected_any(gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].client.state != TN_OFFLINE && a->pl[i].client.state != TN_FAILED) return 1;
    return 0;
}

static void connect_player(gtn_app *a, int i)
{
    gtn_local *p = &a->pl[i];
    tn_connector_free(p->client.connector); /* NULL unless a lookup is still running */
    tn_client_init(&p->client, p->nick, "", (uint32_t)time(NULL) * 2654435761u + (uint32_t)i * 7919u);
    tn_client_connect(&p->client, a->host, a->port, a->fast);
    p->client.piece_delay_ms = GTN_PIECE_DELAY_MS;
    p->target = 0;
    p->failed = 0;
    p->team_sent = 0;
    p->late = 0;
}

/* ---------------------------------------------------------------- accounts per seat */

static int account_taken(const gtn_app *a, int who, const char *id)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (i != who && a->pl[i].active && a->pl[i].dev != DEV_BOT && !strcmp(a->pl[i].account, id)) return 1;
    return 0;
}

/* this run's command line over the saved settings: --lang, --nick, --fast */
static int run_lang;                 /* the language choice + 1, 0 = the saved one */
static char run_nick[64];
static int run_fast;
static char common_lang[16] = "auto";

/* the settings that take effect outside a->settings: language, effects volume, blocks */
static void apply_settings(gtn_app *a)
{
    gtn_lang_apply(run_lang ? run_lang - 1 : a->settings.lang);
    /* the launcher's language for every game, unless this game has its own choice */
    if (!run_lang && a->settings.lang == LANG_AUTO && strcmp(common_lang, "auto")) {
        int tag = gtn_lang_from_tag(common_lang);   /* "fr", "zh-Hans", also "pt_BR" (not ours) */
        if (tag >= 0) gtn_lang_set((enum gtn_lang)tag);
    }
    gtn_sound_volume(a->settings.volume);
    gtn_theme_apply(&a->settings);
}

/* seat 1's account changed the save folder: its settings (the changelog stays as seen) */
static void reload_settings(gtn_app *a)
{
    char seen[sizeof a->settings.last_version];
    snprintf(seen, sizeof seen, "%s", a->settings.last_version);
    gtn_settings_load(&a->settings);
    snprintf(a->settings.last_version, sizeof a->settings.last_version, "%s", seen);
    if (run_nick[0]) snprintf(a->settings.nick, sizeof a->settings.nick, "%s", run_nick);
    a->settings.fast |= run_fast;
    apply_settings(a);
}

void gtn_seat_account(gtn_app *a, int who, const char *id)
{
    gtn_local *p = &a->pl[who];
    snprintf(p->account, sizeof p->account, "%s", id ? id : "");
    p->team[0] = 0;
    memset(&p->stats, 0, sizeof p->stats);
    /* seat 1 decides whose save folder holds the game's settings */
    if (who == 0 && p->dev != DEV_BOT && p->account[0] && gtn_saves_follow(a, p->account)) reload_settings(a);
    if (p->account[0]) {
        gtn_acc_touch(p->account);
        gtn_acc_player_get(p->account, p->team, sizeof p->team);
        gtn_stats_get(p->account, &p->stats);
        gtn_sync_fetch(p->account);
    }
    char nick[TN_NICK_MAX];
    local_nick(a, who, nick, sizeof nick);
    if (strcmp(nick, p->nick)) {
        snprintf(p->nick, sizeof p->nick, "%s", nick);
        /* a seat on a server keeps its name until the next session */
        if (p->client.state == TN_OFFLINE || p->client.state == TN_FAILED) tn_client_init(&p->client, p->nick, "", 1);
    }
    p->team_sent = 0;
}

/* the accounts the launcher named for the seats (--warpzone-players) when it did not start a
 * warp: seat 1 is the launcher's player, not the account this game used last */
static char launch_seat[GTN_MAX_LOCAL][40];
static int nlaunch_seat;

/* a seat that joins plays as the most recently used account nobody here plays as yet */
static void default_account(gtn_app *a, int who)
{
    if (who < nlaunch_seat && launch_seat[who][0] && !account_taken(a, who, launch_seat[who])) {
        gtn_seat_account(a, who, launch_seat[who]);
        return;
    }
    const gtn_account *l;
    int n = gtn_acc_cached(&l);
    for (int i = 0; i < n; i++)
        if (!account_taken(a, who, l[i].id)) { gtn_seat_account(a, who, l[i].id); return; }
    gtn_seat_account(a, who, "");
}

static void join(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad)
{
    /* a controller that lost its player gets that player back first */
    if (dev == DEV_PAD)
        for (int i = 0; i < GTN_MAX_LOCAL; i++)
            if (a->pl[i].active && a->pl[i].dev == DEV_PAD && a->pl[i].pad == -1) {
                a->pl[i].pad = pad;
                gtn_set_status(a, gtn_tr("%s has a controller again"), a->pl[i].nick);
                return;
            }
    /* a ranked match is one player per machine; nobody plays while watching */
    if ((a->wz.ranked || a->wz.queued || a->wz.spectating) && gtn_local_count(a)) return;
    if (a->screen == SCR_GAME && dev == DEV_PAD) {
        /* a seat the computer plays or nobody plays: the new controller takes it over */
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < GTN_MAX_LOCAL; i++) {
                gtn_local *p = &a->pl[i];
                if (!p->active || p->late || p->client.state != TN_CONNECTED) continue;
                if (pass == 0 ? p->dev == DEV_BOT || p->ctl == CTL_PLAYER : p->dev != DEV_BOT) continue;
                p->dev = DEV_PAD;
                p->pad = pad;
                p->ctl = CTL_PLAYER;
                gtn_set_status(a, gtn_tr("A new controller plays %s"), p->nick);
                return;
            }
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        if (a->pl[i].active) continue;
        gtn_local *p = &a->pl[i];
        memset(p, 0, sizeof *p);
        back_held[i] = 0;
        p->active = 1;
        p->dev = dev;
        p->pad = pad;
        if (gtn_acc_available()) default_account(a, i);
        local_nick(a, i, p->nick, sizeof p->nick);
        tn_client_init(&p->client, p->nick, "", 1);
        if (a->screen == SCR_LOBBY || a->screen == SCR_CONNECTING) connect_player(a, i);
        if (a->screen == SCR_GAME) {
            /* TetriNET lets nobody into a running game: this seat is in from the next one */
            p->late = 1;
            gtn_set_status(a, gtn_tr("%s plays from the next game on"), p->nick);
        }
        return;
    }
    gtn_set_status(a, "%s", gtn_tr("Twelve players is the most that fit"));
}

static void leave_local(gtn_app *a, int i)
{
    tn_client_disconnect(&a->pl[i].client);
    a->pl[i].active = 0;
}

/* ---------------------------------------------------------------- computer players */

const char *gtn_bot_level_name(int level)
{
    static const char *const names[TN_BOT_LEVELS] = {N_("Easy"), N_("Normal"), N_("Hard"), N_("Beginner"), N_("Skilled"), N_("Expert")};
    return gtn_tr(names[level >= 0 && level < TN_BOT_LEVELS ? level : TN_BOT_NORMAL]);
}

/* "Hard (1620)": the name with its self-play rating, when it has one */
const char *gtn_bot_level_label(int level, char *buf, size_t n)
{
    int games, r = tn_bot_rating(level, &games);
    if (games > 0) snprintf(buf, n, "%s (%d)", gtn_bot_level_name(level), r);
    else snprintf(buf, n, "%s", gtn_bot_level_name(level));
    return buf;
}

/* Computer players take a free seat in a game on this machine only: on someone else's server
 * they would be uninvited guests. They leave again when the session ends. */
static void add_bot(gtn_app *a)
{
    if (a->wz.ranked) return;   /* a ranked match is its players' alone */
    if (!a->hosting) { gtn_set_status(a, "%s", gtn_tr("Computer players can only join a game on this machine")); return; }
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        if (a->pl[i].active) continue;
        gtn_local *p = &a->pl[i];
        memset(p, 0, sizeof *p);
        back_held[i] = 0;
        for (int n = 1; n <= GTN_MAX_LOCAL && !p->nick[0]; n++) {
            char nick[TN_NICK_MAX];
            snprintf(nick, sizeof nick, "CPU%d", n);
            int taken = 0;
            for (int k = 0; k < GTN_MAX_LOCAL; k++) taken |= a->pl[k].active && !strcmp(a->pl[k].nick, nick);
            if (!taken) snprintf(p->nick, sizeof p->nick, "%s", nick);
        }
        p->active = 1;
        p->dev = DEV_BOT;
        p->pad = -1;
        tn_bot_init_level(&p->bot, a->settings.bot_level, (unsigned)time(NULL) + 977u * (unsigned)i);
        if (a->screen == SCR_GAME) p->late = 1;   /* in from the next game, like any new player */
        else connect_player(a, i);
        return;
    }
    gtn_set_status(a, "%s", gtn_tr("Twelve players is the most that fit"));
}

static void remove_bot(gtn_app *a)
{
    for (int i = GTN_MAX_LOCAL - 1; i >= 0; i--)
        if (a->pl[i].active && a->pl[i].dev == DEV_BOT) { leave_local(a, i); return; }
    gtn_set_status(a, "%s", gtn_tr("No computer players to remove"));
}

static void cycle_bot_level(gtn_app *a)
{
    a->settings.bot_level = tn_bot_next_level(a->settings.bot_level);
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev == DEV_BOT)
            tn_bot_init_level(&a->pl[i].bot, a->settings.bot_level, (unsigned)time(NULL) + 977u * (unsigned)i);
    if (gtn_settings_save(&a->settings) != 0)
        gtn_set_status(a, "%s", gtn_tr("The strength works for this run, but could not be saved"));
}

static void stop_session(gtn_app *a)
{
    gtn_replay_end(a);
    int left = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        tn_client *c = &a->pl[i].client;
        /* tetrinet-server dies of SIGPIPE if it relays one player's leave to another who hung
         * up in the same instant, so local players leave someone else's server one by one */
        if (a->pl[i].active && c->state == TN_CONNECTED && !a->hosting && left++) SDL_Delay(60);
        if (a->pl[i].active) tn_client_disconnect(c);
        if (a->pl[i].dev == DEV_BOT) a->pl[i].active = 0;
    }
    if (a->hosting) tn_server_stop(&a->server);
    if (a->wz.in_room) {
        gtn_wz_leave(a);
        a->hosting = 0;
        a->screen = SCR_WARPZONE;
        return;
    }
    a->hosting = 0;
    a->screen = SCR_TITLE;
}

static void start_session(gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        if (!a->pl[i].active) continue;
        a->pl[i].nick_tries = 0;
        connect_player(a, i);
    }
    a->screen = SCR_CONNECTING;
}

static void host_local(gtn_app *a)
{
    char err[160] = "";
    /* the usual port lets friends on the same network join; any free one will do otherwise */
    if (tn_server_start(&a->server, TN_PORT, 0, TN_MAX_SLOTS, err, sizeof err) != 0 &&
        tn_server_start(&a->server, 0, 0, TN_MAX_SLOTS, err, sizeof err) != 0) {
        gtn_fault("starting the local server failed", err);
        gtn_set_status(a, gtn_tr("Could not start a game here: %s"), err);
        return;
    }
    /* a ranked game is played with the stock rules, whatever this machine set up */
    if (a->wz.ranked) tn_rules_default(&a->server.rules);
    else gtn_host_rules(&a->settings, &a->server.rules);
    a->hosting = 1;
    snprintf(a->host, sizeof a->host, "127.0.0.1");
    a->port = a->server.port;
    a->fast = 0;
    start_session(a);
}

static void connect_online(gtn_app *a)
{
    char host[128];
    int port;
    if (tn_query_split(a->entry, host, sizeof host, &port) != 0) {
        gtn_set_status(a, "%s", gtn_tr("Enter a server address first"));
        return;
    }
    snprintf(a->host, sizeof a->host, "%s", host);
    a->port = port;
    a->fast = a->settings.fast;
    snprintf(a->settings.host, sizeof a->settings.host, "%s", a->entry);
    gtn_settings_save(&a->settings);
    gtn_browser_close(a);
    start_session(a);
}

/* ---------------------------------------------------------------- Warpzone */

/* Somebody has to play: the device that chose the menu entry joins if nobody has yet. */
static void ensure_player(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad)
{
    if (gtn_local_count(a)) return;
    join(a, dev == DEV_NONE || dev == DEV_BOT ? DEV_KEYBOARD : dev, pad);
}

void gtn_wz_start_guest(gtn_app *a, int port)
{
    ensure_player(a, DEV_KEYBOARD, 0);
    snprintf(a->host, sizeof a->host, "127.0.0.1");
    a->port = port;
    a->fast = 0;
    a->hosting = 0;
    start_session(a);
}

static void wz_host_game(gtn_app *a)
{
    host_local(a);
    if (a->hosting) gtn_wz_host(a, a->wz.sel == 1);
}

void gtn_wz_ranked_host(gtn_app *a)
{
    host_local(a);
    if (!a->hosting) { gtn_wz_leave(a); a->screen = SCR_RANKED; }
}

void gtn_wz_ranked_done(gtn_app *a)
{
    if (a->screen == SCR_CONNECTING || a->screen == SCR_LOBBY || a->screen == SCR_GAME) stop_session(a);
    else gtn_wz_leave(a);
    /* back under the player's own name */
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev != DEV_BOT) { local_nick(a, i, a->pl[i].nick, sizeof a->pl[i].nick); a->pl[i].team_sent = 0; }
    a->screen = SCR_RANKED;
    gtn_wz_standings(a);
}

void gtn_wz_launch(gtn_app *a, int intent)
{
    if (a->screen != SCR_TITLE && a->screen != SCR_WARPZONE) return;
    ensure_player(a, DEV_KEYBOARD, 0);
    if (intent == 2) wz_host_game(a);
    else a->screen = SCR_WARPZONE;
}

static void open_warpzone(gtn_app *a)
{
    a->wz.sel = 0;
    a->wz.entering_code = 0;
    a->screen = SCR_WARPZONE;
    gtn_wz_list(a);
}

static void open_code(gtn_app *a)
{
    a->entry[0] = 0;
    a->osk_row = a->osk_col = 0;
    a->wz.entering_friend = 0;
    a->wz.entering_code = 1;
    a->screen = SCR_ONLINE;
    SDL_StartTextInput();
}

/* Types a friend's Warpzone name (1) or friend code (2). */
static void open_friend_entry(gtn_app *a, int kind)
{
    a->entry[0] = 0;
    a->osk_row = a->osk_col = 0;
    a->wz.entering_code = 0;
    a->wz.entering_friend = kind;
    a->screen = SCR_ONLINE;
    SDL_StartTextInput();
}

static void friends_button(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad, enum gtn_btn b)
{
    gtn_wz *w = &a->wz;
    int rows = 2 + w->nfriends;
    switch (b) {
    case BTN_UP: w->fsel = (w->fsel + rows - 1) % rows; w->fconfirm = 0; break;
    case BTN_DOWN: w->fsel = (w->fsel + 1) % rows; w->fconfirm = 0; break;
    case BTN_B: a->screen = SCR_WARPZONE; w->fconfirm = 0; break;
    case BTN_A:
    case BTN_START:
        if (w->fsel < 2) { open_friend_entry(a, w->fsel + 1); break; }
        /* joining a friend's room takes whoever pressed A along, as joining from the list does */
        if (w->friends[w->fsel - 2].kind == GTN_FRIEND && !w->in_room && w->online &&
            gtn_wz_friend_room(a, w->friends[w->fsel - 2].name) >= 0)
            ensure_player(a, dev, pad);
        gtn_wz_friend_act(a, w->fsel - 2, 'A');
        break;
    case BTN_X: if (w->fsel >= 2) gtn_wz_friend_act(a, w->fsel - 2, 'X'); break;
    case BTN_Y: if (w->fsel >= 2) gtn_wz_friend_act(a, w->fsel - 2, 'Y'); break;
    default: break;
    }
}

static void ranked_button(gtn_app *a, enum gtn_btn b)
{
    gtn_wz *w = &a->wz;
    switch (b) {
    case BTN_UP:
    case BTN_DOWN:
    case BTN_LEFT:
    case BTN_RIGHT:
        if (w->queued || w->in_room) break;
        w->rsel = (w->rsel + (b == BTN_UP || b == BTN_LEFT ? GTN_WZ_QUEUES - 1 : 1)) % GTN_WZ_QUEUES;
        gtn_wz_standings(a);
        break;
    case BTN_A:
    case BTN_START: gtn_wz_ranked_queue(a); break;
    case BTN_X: gtn_wz_standings(a); break;
    case BTN_B:
        if (w->queued) gtn_wz_ranked_queue(a);   /* leaves the queue */
        if (!w->in_room) a->screen = SCR_WARPZONE;
        break;
    default: break;
    }
}

static void boards_button(gtn_app *a, enum gtn_btn b)
{
    gtn_wz *w = &a->wz;
    switch (b) {
    case BTN_UP:
    case BTN_LEFT:
    case BTN_LB: w->bsel = (w->bsel + GTN_WZ_BOARDS - 1) % GTN_WZ_BOARDS; gtn_wz_board_ask(a); break;
    case BTN_DOWN:
    case BTN_RIGHT:
    case BTN_RB: w->bsel = (w->bsel + 1) % GTN_WZ_BOARDS; gtn_wz_board_ask(a); break;
    case BTN_X: gtn_wz_board_ask(a); break;
    case BTN_A:
    case BTN_B:
    case BTN_START: a->screen = SCR_WARPZONE; break;
    default: break;
    }
}

static void warpzone_button(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad, enum gtn_btn b)
{
    gtn_wz *w = &a->wz;
    int rows = GTN_WZ_ROWS + w->nrooms;
    switch (b) {
    case BTN_UP: w->sel = (w->sel + rows - 1) % rows; break;
    case BTN_DOWN: w->sel = (w->sel + 1) % rows; break;
    case BTN_X: gtn_wz_list(a); break;
    case BTN_Y:
        /* watch a listed room instead of playing in it */
        if (w->sel >= GTN_WZ_ROWS && w->sel - GTN_WZ_ROWS < w->nrooms && !w->in_room)
            gtn_wz_watch(a, w->rooms[w->sel - GTN_WZ_ROWS].id);
        break;
    case BTN_B:
        if (w->in_room) gtn_wz_leave(a);
        a->screen = SCR_TITLE;
        break;
    case BTN_A:
    case BTN_START:
        if (w->sel == 3) { gtn_wz_friends_open(a); break; }
        if (w->sel == 4) { if (!w->in_room) { ensure_player(a, dev, pad); gtn_wz_ranked_open(a); } break; }
        if (w->sel == 5) { gtn_wz_boards_open(a); break; }
        if (w->in_room) break;   /* already joining */
        if (!w->online) { gtn_set_status(a, "%s", gtn_tr("Warpzone cannot be reached right now")); break; }
        ensure_player(a, dev, pad);
        if (w->sel <= 1) wz_host_game(a);
        else if (w->sel == 2) open_code(a);
        else if (w->sel - GTN_WZ_ROWS < w->nrooms) gtn_wz_join(a, w->rooms[w->sel - GTN_WZ_ROWS].id);
        break;
    default: break;
    }
}

/* the local player whose client is the moderator, -1 if none */
static int local_moderator(gtn_app *a)
{
    /* A client's own view can lag: one in slot 2 that has not yet seen slot 1 join
     * believes it moderates, and the server silently ignores its start. Combine
     * what every local client knows before choosing. */
    int lowest = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        const tn_client *c = &a->pl[i].client;
        /* Until every local seat has its slot number, the lowest one is unknown. */
        if (a->pl[i].active && (c->state == TN_CONNECTING || c->state == TN_LOGGING_IN)) return -1;
        if (!a->pl[i].active || c->state != TN_CONNECTED) continue;
        for (int s = 1; s <= TN_MAX_SLOTS && (!lowest || s < lowest); s++)
            if (c->slot[s].present) { lowest = s; break; }
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (lowest && a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && a->pl[i].client.me == lowest
            && tn_client_moderator(&a->pl[i].client)) return i;
    return -1;
}

static void cycle_target(gtn_local *p, int dir)
{
    tn_client *c = &p->client;
    int t = p->target >= 1 ? p->target : c->me;
    for (int k = 0; k < TN_MAX_SLOTS; k++) {
        t = ((t - 1 + dir + TN_MAX_SLOTS) % TN_MAX_SLOTS) + 1;
        if (c->slot[t].playing) { p->target = t; return; }
    }
}

/* ---------------------------------------------------------------- buttons per screen */

static void online_key(gtn_app *a, const char *key)
{
    if (!strcmp(key, "DEL")) gtn_text_input(a, "\b");
    else if (!strcmp(key, "GO")) gtn_text_input(a, "\n");
    else gtn_text_input(a, key);
}

/* ---------------------------------------------------------------- names */

static void open_name(gtn_app *a, int who)
{
    a->name_who = who;
    a->name_back = a->screen == SCR_SEAT ? SCR_SEAT : SCR_TITLE;
    if (a->name_new_account) a->entry[0] = 0;
    else gtn_nick_clean(a->entry, sizeof a->entry, a->pl[who].nick);
    a->osk_row = a->osk_col = 0;
    a->osk_shift = 0;
    a->screen = SCR_NAME;
    SDL_StartTextInput();
}

static void save_name(gtn_app *a)
{
    char name[GTN_NAME_MAX];
    int who = a->name_who;
    if (!gtn_nick_clean(name, sizeof name, a->entry)) {
        gtn_set_status(a, "%s", gtn_tr("A name needs at least one letter or digit"));
        return;
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (i != who && a->pl[i].active && !strcmp(a->pl[i].nick, name)) {
            gtn_set_status(a, gtn_tr("%s is already playing here"), name);
            return;
        }
    const char *acc = a->pl[who].account;
    if (a->name_new_account || (acc[0] && strcmp(acc, "primary"))) {
        /* a Warpzone account: a new one, or the name of one not claimed yet */
        gtn_account x;
        int ok;
        if (a->name_new_account) {
            ok = gtn_acc_create(name, &x) == 0;
            if (ok) gtn_seat_account(a, who, x.id);
        } else {
            ok = gtn_acc_rename(acc, name) == 0;
            if (ok) gtn_seat_account(a, who, acc);
        }
        if (!ok) { gtn_set_status(a, gtn_tr("Warpzone did not take the name: %s"), name); return; }
        a->name_new_account = 0;
        SDL_StopTextInput();
        a->screen = a->name_back;
        return;
    }
    if (who == 0) snprintf(a->settings.nick, sizeof a->settings.nick, "%s", name);
    else snprintf(a->settings.seat_nick[who], sizeof a->settings.seat_nick[who], "%s", name);
    /* Seats still on their default name follow P1's new one. */
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->active) continue;
        if (i == who) snprintf(p->nick, sizeof p->nick, "%s", name);
        else if (!a->settings.seat_nick[i][0]) local_nick(a, i, p->nick, sizeof p->nick);
        tn_client_init(&p->client, p->nick, "", 1);
    }
    if (gtn_settings_save(&a->settings) != 0)
        gtn_set_status(a, "%s", gtn_tr("The name works for this run, but could not be saved"));
    SDL_StopTextInput();
    a->screen = a->name_back;
}

void gtn_text_input(gtn_app *a, const char *t)
{
    if (a->screen == SCR_NAME) {
        size_t n = strlen(a->entry);
        if (!strcmp(t, "\b")) { if (n) a->entry[n - 1] = 0; return; }
        if (!strcmp(t, "\n")) { save_name(a); return; }
        for (; *t && n + 1 < GTN_NAME_MAX; t++)
            if ((unsigned char)*t > ' ' && (unsigned char)*t < 127) a->entry[n++] = *t;
        a->entry[n] = 0;
        return;
    }
    if (a->screen != SCR_ONLINE) return;
    size_t n = strlen(a->entry);
    if (!strcmp(t, "\b")) { if (n) a->entry[n - 1] = 0; return; }
    if (!strcmp(t, "\n") && a->entering_link) {
        SDL_StopTextInput();
        a->entering_link = 0;
        a->screen = SCR_SEAT;
        if (a->entry[0]) gtn_acc_link(a, a->seat_who, a->entry);
        return;
    }
    if (!strcmp(t, "\n") && a->wz.entering_friend) {
        SDL_StopTextInput();
        int kind = a->wz.entering_friend;
        a->wz.entering_friend = 0;
        a->screen = SCR_FRIENDS;
        gtn_wz_friend_add(a, a->entry, kind == 2);
        return;
    }
    if (!strcmp(t, "\n") && a->wz.entering_code) {
        SDL_StopTextInput();
        a->wz.entering_code = 0;
        a->screen = SCR_WARPZONE;
        gtn_wz_join_code(a, a->entry);
        return;
    }
    if (!strcmp(t, "\n")) { connect_online(a); return; }
    for (; *t && n + 1 < sizeof a->entry; t++)
        if ((unsigned char)*t > ' ' && (unsigned char)*t < 127) a->entry[n++] = *t;
    a->entry[n] = 0;
}

/* ---------------------------------------------------------------- warp mode */

/* Straight into a game on this machine with the settings this set of players had last time:
 * the rules and the computer players. (TetriNET has no saved games to resume.) */
static void warp_start(gtn_app *a)
{
    ensure_player(a, DEV_KEYBOARD, 0);
    int bots = 0, level = a->settings.bot_level;
    int found = gtn_warp_load(a, &bots, &level);   /* the rules go into a->settings */
    a->warp = 1;
    host_local(a);
    if (!a->hosting) { a->warp = 0; return; }
    if (found) {
        a->settings.bot_level = level;
        for (int i = 0; i < GTN_MAX_LOCAL; i++) if (a->pl[i].active && a->pl[i].dev == DEV_BOT) bots--;
        while (bots-- > 0) add_bot(a);
    }
    a->warp_autostart = 1;
}

static void open_seat(gtn_app *a, int who);

static void title_button(gtn_app *a, int who, enum gtn_btn b)
{
    switch (b) {
    case BTN_UP:
    case BTN_DOWN: {
        /* in the order shown; entries this build does not offer are not in it */
        int order[MENU_COUNT], n = gtn_title_items(a, order), k = 0;
        for (int i = 0; i < n; i++) if (order[i] == a->menu_sel) k = i;
        a->menu_sel = order[(k + (b == BTN_UP ? n - 1 : 1)) % n];
        break;
    }
    case BTN_B: leave_local(a, who); break;
    case BTN_Y:
        if (gtn_acc_available()) open_seat(a, who);
        else open_name(a, who);
        break;
    case BTN_A:
    case BTN_START:
        switch (a->menu_sel) {
        case MENU_LOCAL: host_local(a); break;
        case MENU_WARP: warp_start(a); break;
        case MENU_ONLINE:
            gtn_browser_open(a);
            a->screen = SCR_SERVERS;
            break;
        case MENU_WARPZONE: open_warpzone(a); break;
        case MENU_NEWS: open_news(a, 0); break;
        case MENU_REPLAYS: gtn_replays_open(a); break;
        case MENU_QUIT: a->quit = 1; break;
        }
        break;
    default: break;
    }
}

static int osk_cols(const char *row)
{
    char key[8];
    int n = 0;
    for (const char *q = row; *q; ) { q = tn_word(q, key, sizeof key); n++; }
    return n;
}

/* Moves over an on-screen keyboard given as space-separated rows; on A copies the chosen
 * key to key and returns 1. */
static int osk_button(gtn_app *a, const char *const *rows, int nrows, enum gtn_btn b, char *key, size_t n)
{
    int pressed = 0;
    switch (b) {
    case BTN_UP: a->osk_row = (a->osk_row + nrows - 1) % nrows; break;
    case BTN_DOWN: a->osk_row = (a->osk_row + 1) % nrows; break;
    case BTN_LEFT: a->osk_col--; break;
    case BTN_RIGHT: a->osk_col++; break;
    case BTN_A: pressed = 1; break;
    default: break;
    }
    /* keep the column inside the row after moving */
    int ncols = osk_cols(rows[a->osk_row]);
    if (a->osk_col < 0) a->osk_col = ncols - 1;
    if (a->osk_col >= ncols) a->osk_col = 0;
    if (!pressed) return 0;
    const char *q = rows[a->osk_row];
    for (int col = 0; col <= a->osk_col; col++) q = tn_word(q, key, n);
    return 1;
}

static void open_address(gtn_app *a)
{
    snprintf(a->entry, sizeof a->entry, "%s", a->settings.host);
    a->osk_row = a->osk_col = 0;
    a->screen = SCR_ONLINE;
    SDL_StartTextInput();
}

static void servers_button(gtn_app *a, enum gtn_btn b)
{
    gtn_browser *br = &a->browser;
    int rows = br->n + 1;
    switch (b) {
    case BTN_UP: br->sel = (br->sel + rows - 1) % rows; break;
    case BTN_DOWN: br->sel = (br->sel + 1) % rows; break;
    case BTN_A:
    case BTN_START:
        if (br->sel >= br->n) { open_address(a); break; }
        snprintf(a->entry, sizeof a->entry, "%s", br->e[br->sel].addr);
        connect_online(a);
        break;
    case BTN_X: gtn_browser_refresh(a); break;
    case BTN_Y: if (!a->wz.entering_code && !a->wz.entering_friend) a->settings.fast = !a->settings.fast; break;
    case BTN_B: gtn_browser_close(a); a->screen = SCR_TITLE; break;
    default: break;
    }
}

static void online_button(gtn_app *a, enum gtn_btn b)
{
    char key[8];
    if (osk_button(a, gtn_osk_rows, gtn_osk_nrows(), b, key, sizeof key)) { online_key(a, key); return; }
    switch (b) {
    case BTN_X: gtn_text_input(a, "\b"); break;
    case BTN_Y: if (!a->wz.entering_code && !a->wz.entering_friend) a->settings.fast = !a->settings.fast; break;
    case BTN_START: gtn_text_input(a, "\n"); break;
    case BTN_B:
        SDL_StopTextInput();
        if (a->entering_link) { a->entering_link = 0; a->screen = SCR_SEAT; break; }
        if (a->wz.entering_friend) { a->wz.entering_friend = 0; a->screen = SCR_FRIENDS; break; }
        if (a->wz.entering_code) { a->wz.entering_code = 0; a->screen = SCR_WARPZONE; break; }
        if (!a->browser.n) gtn_browser_open(a);
        a->browser.sel = a->browser.n;
        a->screen = SCR_SERVERS;
        break;
    default: break;
    }
}

static void name_button(gtn_app *a, enum gtn_btn b)
{
    char key[8];
    if (osk_button(a, gtn_name_rows, gtn_name_nrows(), b, key, sizeof key)) {
        if (!strcmp(key, "DEL")) gtn_text_input(a, "\b");
        else if (!strcmp(key, "OK")) gtn_text_input(a, "\n");
        else if (!strcmp(key, "Aa")) a->osk_shift = !a->osk_shift;
        else {
            if (a->osk_shift && key[0] >= 'a' && key[0] <= 'z') key[0] = (char)(key[0] - 'a' + 'A');
            gtn_text_input(a, key);
        }
        return;
    }
    switch (b) {
    case BTN_X: gtn_text_input(a, "\b"); break;
    case BTN_Y: a->osk_shift = !a->osk_shift; break;
    case BTN_START: gtn_text_input(a, "\n"); break;
    case BTN_B: SDL_StopTextInput(); a->name_new_account = 0; a->screen = a->name_back; break;
    default: break;
    }
}

/* ---------------------------------------------------------------- the player setup (SCR_SEAT) */

enum { SEAT_ACCOUNT, SEAT_NAME, SEAT_TEAM, SEAT_ACH, SEAT_ROWS };
static const char *const seat_teams[] = {"", "Red", "Blue", "Green", "Yellow"};

static void open_seat(gtn_app *a, int who)
{
    a->seat_who = who;
    a->seat_row = 0;
    a->seat_pick = -1;
    gtn_acc_invalidate();
    a->screen = SCR_SEAT;
}

/* the Account row's choices: every account here, then "enter a link code", "new account";
 * returns the one shown now (-1 none) through *cur */
int gtn_seat_choices(const gtn_app *a, int who, int *cur)
{
    const gtn_account *l;
    int n = gtn_acc_cached(&l);
    *cur = -1;
    for (int i = 0; i < n; i++) if (!strcmp(l[i].id, a->pl[who].account)) *cur = i;
    if (a->seat_row == SEAT_ACCOUNT && a->seat_pick >= 0) *cur = a->seat_pick;
    return n + 2;
}

static void seat_button(gtn_app *a, enum gtn_btn b)
{
    int who = a->seat_who;
    gtn_local *p = &a->pl[who];
    if (!p->active) { a->screen = SCR_TITLE; return; }
    switch (b) {
    case BTN_UP: a->seat_row = (a->seat_row + SEAT_ROWS - 1) % SEAT_ROWS; a->seat_pick = -1; return;
    case BTN_DOWN: a->seat_row = (a->seat_row + 1) % SEAT_ROWS; a->seat_pick = -1; return;
    case BTN_B: case BTN_START: a->seat_pick = -1; a->screen = SCR_TITLE; return;
    default: break;
    }
    if (a->seat_row == SEAT_ACCOUNT) {
        const gtn_account *l;
        int cur, n = gtn_seat_choices(a, who, &cur), accs = n - 2;
        if (b == BTN_LEFT || b == BTN_RIGHT) {
            /* cycling applies at once; accounts other seats play are skipped */
            int d = b == BTN_LEFT ? -1 : 1, k = cur < 0 ? (d > 0 ? -1 : 0) : cur;
            gtn_acc_cached(&l);
            for (int t = 0; t < n; t++) {
                k = (k + d + n) % n;
                if (k >= accs || !account_taken(a, who, l[k].id)) break;
            }
            if (k < accs) { gtn_seat_account(a, who, l[k].id); a->seat_pick = -1; }
            else a->seat_pick = k;
            return;
        }
        if (b == BTN_A && cur >= accs) {
            if (cur == accs) {
                /* a link code from another machine's launcher or game */
                a->entry[0] = 0;
                a->osk_row = a->osk_col = 0;
                a->entering_link = 1;
                a->screen = SCR_ONLINE;
                SDL_StartTextInput();
            } else {
                a->name_new_account = 1;
                open_name(a, who);
            }
            a->seat_pick = -1;
        }
        return;
    }
    if (a->seat_row == SEAT_NAME) {
        if (b != BTN_A) return;
        gtn_account x;
        if (p->account[0] && strcmp(p->account, "primary") && gtn_acc_find(p->account, &x) && x.registered && !x.conflict) {
            gtn_set_status(a, gtn_tr("%s is a Warpzone name already; pick New account for another"), x.name);
            return;
        }
        a->name_new_account = 0;
        open_name(a, who);
        return;
    }
    if (a->seat_row == SEAT_ACH) {
        if (b == BTN_LEFT || b == BTN_RIGHT) a->seat_ach = (a->seat_ach + (b == BTN_LEFT ? ACH_COUNT - 1 : 1)) % ACH_COUNT;
        return;
    }
    /* team */
    if (b != BTN_A && b != BTN_LEFT && b != BTN_RIGHT) return;
    int k = 0;
    for (int i = 0; i < 5; i++) if (!strcmp(p->team, seat_teams[i])) k = i;
    k = (k + (b == BTN_LEFT ? 4 : 1)) % 5;
    snprintf(p->team, sizeof p->team, "%s", seat_teams[k]);
    p->team_sent = 0;
    if (p->account[0]) gtn_acc_player_set(p->account, p->team);
}

static void lobby_button(gtn_app *a, int who, enum gtn_btn b)
{
    gtn_local *p = &a->pl[who];
    switch (b) {
    case BTN_START:
    case BTN_A: {
        int m = local_moderator(a);
        if (m < 0) { gtn_set_status(a, "%s", gtn_tr("Only the moderator (the first player on the server) can start")); break; }
        tn_client_start_game(&a->pl[m].client);
        break;
    }
    case BTN_B:
        if (gtn_local_count(a) > 1 && b == BTN_B && p->client.state == TN_CONNECTED && who != local_moderator(a)) {
            leave_local(a, who);
        } else {
            stop_session(a);
        }
        break;
    case BTN_Y: {
        /* teams: cycle no team / Red / Blue / Green / Yellow */
        static const char *teams[] = {"", "Red", "Blue", "Green", "Yellow"};
        int k = 0;
        for (int i = 0; i < 5; i++) if (!strcmp(p->client.team, teams[i])) k = i;
        tn_client_set_team(&p->client, teams[(k + 1) % 5]);
        snprintf(p->team, sizeof p->team, "%s", teams[(k + 1) % 5]);
        p->team_sent = 1;
        if (p->account[0]) gtn_acc_player_set(p->account, p->team);
        break;
    }
    case BTN_BACK: open_news(a, 0); break;
    case BTN_X: add_bot(a); break;
    case BTN_LB: remove_bot(a); break;
    case BTN_RB: cycle_bot_level(a); break;
    default: break;
    }
}

/* ---- the safe area for the touch keys (input.c lays them out) */

#ifdef __ANDROID__
#include <jni.h>
/* GameActivity passes the window's cutout and rounded-corner insets (and the window size they
 * were measured in) whenever its layout changes. */
static volatile int safe_in[6];
JNIEXPORT void JNICALL Java_gg_warpzone_gtetrinetng_GameActivity_nativeSetInsets(JNIEnv *env, jclass cls,
    jint l, jint t, jint r, jint b, jint w, jint h)
{
    (void)env; (void)cls;
    safe_in[0] = l; safe_in[1] = t; safe_in[2] = r; safe_in[3] = b; safe_in[4] = w; safe_in[5] = h;
}
#endif

void gtn_touch_safe_insets(int *l, int *t, int *r, int *b, int full_w, int full_h)
{
    int in[4] = {0, 0, 0, 0};
#ifdef __ANDROID__
    int ww = safe_in[4], wh = safe_in[5];
    if (ww > 0 && wh > 0) {
        /* the renderer's pixels may differ from the window's */
        in[0] = safe_in[0] * full_w / ww; in[2] = safe_in[2] * full_w / ww;
        in[1] = safe_in[1] * full_h / wh; in[3] = safe_in[3] * full_h / wh;
    }
#else
    (void)full_w; (void)full_h;
#endif
    const char *e = getenv("GTN_SAFE_INSETS");
    if (e) sscanf(e, "%d,%d,%d,%d", &in[0], &in[1], &in[2], &in[3]);
    for (int i = 0; i < 4; i++) if (in[i] < 0 || in[i] > 400) in[i] = 0;
    *l = in[0]; *t = in[1]; *r = in[2]; *b = in[3];
}

void gtn_end_game(gtn_app *a)
{
    int m = local_moderator(a);
    if (m >= 0) tn_client_stop_game(&a->pl[m].client);
}

void gtn_haptic(gtn_app *a, int light)
{
    if (a->settings.rumble_off) return;
#ifdef __ANDROID__
    /* GameActivity.haptic: the view's own haptic feedback, which follows the system's
     * touch-vibration setting and needs no permission */
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    if (!env) return;
    jclass c = (*env)->FindClass(env, "gg/warpzone/gtetrinetng/GameActivity");
    if (!c) { (*env)->ExceptionClear(env); return; }
    jmethodID m = (*env)->GetStaticMethodID(env, c, "haptic", "(Z)V");
    if (m) (*env)->CallStaticVoidMethod(env, c, m, (jboolean)(light != 0));
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, c);
#else
    (void)light;
#endif
}

static void game_button(gtn_app *a, int who, enum gtn_btn b, int down)
{
    gtn_local *p = &a->pl[who];
    tn_client *c = &p->client;
    /* A controller's own layout; the keyboard keeps classic TetriNET keys. */
    if (p->dev == DEV_PAD) b = (enum gtn_btn)gtn_pad_translate(a->settings.pad_map, b);
    if (p->ctl != CTL_PLAYER) {
        /* the computer plays this seat, or nobody: A takes it back */
        if (down && b == BTN_A) {
            p->ctl = CTL_PLAYER;
            gtn_set_status(a, gtn_tr("%s plays again"), p->nick);
        } else if (down && b == BTN_START) gtn_menu_open(a, NULL);
        return;
    }
    if (b == BTN_DOWN) { tn_client_action(c, down ? TN_ACT_SOFT_PRESS : TN_ACT_SOFT_RELEASE); return; }
    if (!down) return;
    switch (b) {
    case BTN_LEFT: tn_client_action(c, TN_ACT_LEFT); break;
    case BTN_RIGHT: tn_client_action(c, TN_ACT_RIGHT); break;
    case BTN_UP: tn_client_action(c, TN_ACT_DROP); break;
    case BTN_A: tn_client_action(c, TN_ACT_ROT_CW); break;
    case BTN_B: tn_client_action(c, TN_ACT_ROT_CCW); break;
    case BTN_X:
        if (p->target < 1 || !c->slot[p->target].playing) cycle_target(p, 1);
        tn_client_special(c, p->target >= 1 ? p->target : c->me);
        break;
    case BTN_Y: tn_client_special(c, c->me); break;
    case BTN_LB: cycle_target(p, -1); break;
    case BTN_RB: cycle_target(p, 1); break;
    case BTN_BACK: tn_client_action(c, TN_ACT_DISCARD); break;
    case BTN_RT: tn_client_action(c, TN_ACT_HOLD); break;
    case BTN_LS: tn_client_action(c, TN_ACT_SHUFFLE); break;
    case BTN_START: gtn_menu_open(a, NULL); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- the pause menu (warp menu) */

/* main page rows, in the warp menu's order */
enum { MROW_RESUME, MROW_MODE, MROW_SWITCH, MROW_PLAYERS, MROW_QUIT, MROWS };
#define MENU_HOLD_MS 800

void gtn_menu_open(gtn_app *a, const char *reason)
{
    if (a->screen != SCR_GAME) return;
    if (reason) snprintf(a->menu_reason, sizeof a->menu_reason, "%s", reason);
    if (a->menu_open) return;
    if (!reason) a->menu_reason[0] = 0;
    a->menu_open = 1;
    a->menu_page = 0;
    a->menu_row = 0;
    a->menu_hold_ms = 0;
    a->menu_paused_by_us = 0;
    int m = local_moderator(a);
    if (m >= 0 && !a->pl[m].client.paused) {
        tn_client_pause(&a->pl[m].client, 1);
        a->menu_paused_by_us = 1;
    }
}

static void menu_close(gtn_app *a)
{
    if (a->menu_paused_by_us) {
        int m = local_moderator(a);
        if (m >= 0) tn_client_pause(&a->pl[m].client, 0);
    }
    a->menu_open = 0;
    a->menu_paused_by_us = 0;
    a->menu_reason[0] = 0;
    a->menu_hold_ms = 0;
}

static void set_ctl(gtn_app *a, int i, enum gtn_ctl ctl)
{
    gtn_local *p = &a->pl[i];
    if (p->dev == DEV_BOT) return;
    if (ctl == CTL_AI && p->ctl != CTL_AI) tn_bot_init_level(&p->bot, a->settings.bot_level, (unsigned)time(NULL) + 131u * (unsigned)i);
    if (ctl != CTL_PLAYER) tn_client_action(&p->client, TN_ACT_SOFT_RELEASE);
    p->ctl = ctl;
    p->hold = 0;
}

/* the seats the Players page lists: everybody on this machine */
static int menu_seats(gtn_app *a, int *idx)
{
    int n = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active) idx[n++] = i;
    return n;
}

static void menu_quit(gtn_app *a)
{
    menu_close(a);
    stop_session(a);
}

/* the rules from the pause menu are for the next game on this machine's server */
static void rules_button(gtn_app *a, enum gtn_btn b);

static void menu_button(gtn_app *a, int who, enum gtn_btn b, int down)
{
    if (b == BTN_B && a->menu_page == 0) {
        /* B held: quit to the menu; let go early: just close */
        if (down) a->menu_hold_ms = 1;
        else if (a->menu_hold_ms) { a->menu_hold_ms = 0; menu_close(a); }
        return;
    }
    if (!down) return;
    if (a->menu_page == 3) {
        rules_button(a, b);
        return;
    }
    if (a->menu_page == 0) {
        int row = -1;
        switch (b) {
        case BTN_UP: a->menu_row = (a->menu_row + MROWS - 1) % MROWS; return;
        case BTN_DOWN: a->menu_row = (a->menu_row + 1) % MROWS; return;
        case BTN_A: row = a->menu_row; break;
        case BTN_START: row = MROW_RESUME; break;
        case BTN_Y: row = MROW_MODE; break;
        case BTN_X: row = MROW_SWITCH; break;
        case BTN_RB: row = MROW_PLAYERS; break;
        default: return;
        }
        switch (row) {
        case MROW_RESUME: menu_close(a); break;
        case MROW_MODE:
            if (!a->hosting) { gtn_set_status(a, "%s", gtn_tr("The server decides the rules of this game")); break; }
            a->menu_page = 3;
            a->pieces_edit = 0;
            a->rules_row = 0;
            break;
        case MROW_SWITCH:
            if (!gtn_acc_available()) { gtn_set_status(a, "%s", gtn_tr("Switching games needs Warpzone")); break; }
            gtn_switch_request();
            a->menu_page = 2;
            a->menu_row = 0;
            break;
        case MROW_PLAYERS: a->menu_page = 1; a->menu_row = 0; break;
        case MROW_QUIT: menu_quit(a); break;
        }
        return;
    }
    if (b == BTN_B || b == BTN_START) { a->menu_page = 0; a->menu_row = 0; return; }
    if (a->menu_page == 1) {
        int idx[GTN_MAX_LOCAL], n = menu_seats(a, idx);
        int rows = n + (a->hosting ? 1 : 0);   /* last row: add a computer player */
        if (!rows) return;
        if (a->menu_row >= rows) a->menu_row = rows - 1;
        switch (b) {
        case BTN_UP: a->menu_row = (a->menu_row + rows - 1) % rows; return;
        case BTN_DOWN: a->menu_row = (a->menu_row + 1) % rows; return;
        default: break;
        }
        if (a->menu_row == n) {
            if (b == BTN_A) {
                add_bot(a);
                gtn_set_status(a, "%s", gtn_tr("The computer player joins from the next game on"));
            }
            return;
        }
        int i = idx[a->menu_row];
        gtn_local *p = &a->pl[i];
        if (b == BTN_X) {
            /* remove the seat (and leave the server) */
            leave_local(a, i);
            if (a->menu_row > 0 && a->menu_row >= menu_seats(a, idx)) a->menu_row--;
            return;
        }
        if (b == BTN_A || b == BTN_RIGHT || b == BTN_LEFT) {
            if (p->dev == DEV_BOT) return;
            int d = b == BTN_LEFT ? 2 : 1;
            set_ctl(a, i, (enum gtn_ctl)((p->ctl + d) % 3));
        }
        (void)who;
        return;
    }
    if (a->menu_page == 2) {
        char ids[16][48], names[16][64];
        int n = gtn_switch_list(ids, names, 16);
        if (n <= 0) return;
        switch (b) {
        case BTN_UP: a->menu_row = (a->menu_row + n - 1) % n; return;
        case BTN_DOWN: a->menu_row = (a->menu_row + 1) % n; return;
        case BTN_A:
            if (a->menu_row < n && gtn_switch_to(a, ids[a->menu_row]) == 0) a->quit = 1;
            return;
        default: return;
        }
    }
}

#define OPTION_ROWS 7
#define RULES_ROWS 6

static void save_controls(gtn_app *a)
{
    if (gtn_settings_save(&a->settings) != 0)
        gtn_set_status(a, "%s", gtn_tr("The controller buttons work for this run, but could not be saved"));
}

/* Choose an action, press A, then press the button it should have. The keyboard cannot
 * stand in for a controller here, so any key cancels the wait. */
static void controls_button(gtn_app *a, enum gtn_dev dev, enum gtn_btn b)
{
    if (a->controls_capture) {
        a->controls_capture = 0;
        if (dev != DEV_PAD || !gtn_pad_bindable(b)) return;
        gtn_pad_bind(a->settings.pad_map, a->controls_row, b);
        save_controls(a);
        return;
    }
    switch (b) {
    case BTN_UP: a->controls_row = (a->controls_row + PAD_ACTIONS - 1) % PAD_ACTIONS; break;
    case BTN_DOWN: a->controls_row = (a->controls_row + 1) % PAD_ACTIONS; break;
    case BTN_A: a->controls_capture = 1; break;
    case BTN_Y:
        gtn_pad_defaults(a->settings.pad_map);
        save_controls(a);
        break;
    case BTN_B: case BTN_START: a->screen = SCR_INPUT; break;
    default: break;
    }
}

static void save_rules(gtn_app *a)
{
    if (gtn_settings_save(&a->settings) != 0)
        gtn_set_status(a, "%s", gtn_tr("The rules work for this run, but could not be saved"));
}

/* Rules for games hosted here: the rule set and the host settings. A game already running
 * keeps the rules it started with; the next local game uses the new ones. */
/* The own piece mix's shares: Left/Right change the chosen piece's, never all to 0. */
static void pieces_button(gtn_app *a, enum gtn_btn b)
{
    int *w = a->settings.piece_shares, *v = &w[a->pieces_row], dir = 0;
    switch (b) {
    case BTN_UP: a->pieces_row = (a->pieces_row + 6) % 7; return;
    case BTN_DOWN: a->pieces_row = (a->pieces_row + 1) % 7; return;
    case BTN_LEFT: dir = -1; break;
    case BTN_RIGHT: case BTN_A: dir = 1; break;
    case BTN_Y: gtn_piece_shares_default(w); save_rules(a); return;
    case BTN_B: case BTN_START: a->pieces_edit = 0; return;
    default: return;
    }
    int old = *v;
    *v = (*v + dir + TN_PIECE_SHARE_MAX + 1) % (TN_PIECE_SHARE_MAX + 1);
    if (!gtn_piece_shares_valid(w)) *v = old ? old : 1;
    save_rules(a);
}

static void rules_button(gtn_app *a, enum gtn_btn b)
{
    int dir = 0;
    if (a->pieces_edit) { pieces_button(a, b); return; }
    /* A on the own piece mix opens its shares */
    if (b == BTN_A && a->rules_row == 4 && a->settings.pieces == GTN_PIECES_CUSTOM) {
        if (!gtn_piece_shares_valid(a->settings.piece_shares)) gtn_piece_shares_default(a->settings.piece_shares);
        a->pieces_edit = 1;
        a->pieces_row = 0;
        return;
    }
    switch (b) {
    case BTN_UP: a->rules_row = (a->rules_row + RULES_ROWS - 1) % RULES_ROWS; return;
    case BTN_DOWN: a->rules_row = (a->rules_row + 1) % RULES_ROWS; return;
    case BTN_LEFT: dir = -1; break;
    case BTN_RIGHT: case BTN_A: dir = 1; break;
    case BTN_Y: break;
    case BTN_B: case BTN_START:
        if (a->menu_open) {
            /* from the pause menu: the server here plays the next game with them */
            if (a->hosting) gtn_host_rules(&a->settings, &a->server.rules);
            a->menu_page = 0;
            a->menu_row = MROW_MODE;
            return;
        }
        a->screen = SCR_INPUT;
        a->options_row = 5;
        return;
    default: return;
    }
    gtn_settings *s = &a->settings;
    switch (a->rules_row) {
    case 0: s->rules_tn2 = dir ? !s->rules_tn2 : 0; break;
    case 1: s->specials_off = dir ? !s->specials_off : 0; break;
    case 2: s->special_lines = dir ? (s->special_lines - 1 + GTN_SPECIAL_LINES_MAX + dir) % GTN_SPECIAL_LINES_MAX + 1 : 1; break;
    case 3: {
        int steps = GTN_GARBAGE_MAX / 2 + 1;
        s->garbage = dir ? (s->garbage / 2 + steps + dir) % steps * 2 : 0;
        break;
    }
    case 4: s->pieces = dir ? (s->pieces + GTN_PIECE_CHOICES + dir) % GTN_PIECE_CHOICES : TN_PIECES_CLASSIC; break;
    default: {
        int i = gtn_entry_delay_index(s->entry_delay);
        s->entry_delay = gtn_entry_delays[dir ? (i + GTN_ENTRY_DELAYS + dir) % GTN_ENTRY_DELAYS : 0];
        break;
    }
    }
    save_rules(a);
}

/* A short rumble on one controller; nothing for the keyboard or a controller that is gone. */
static void rumble_pad(gtn_app *a, SDL_JoystickID pad, float low, float high, int ms)
{
    if (a->settings.rumble_off || pad < 0) return;
    SDL_GameController *gc = SDL_GameControllerFromInstanceID(pad);
    if (gc) SDL_GameControllerRumble(gc, (Uint16)(low * 65535), (Uint16)(high * 65535), (Uint32)ms);
}

static void rumble(gtn_app *a, int i, float low, float high, int ms)
{
    gtn_local *p = &a->pl[i];
    if (a->settings.rumble_off || p->dev != DEV_PAD) return;
    p->rumbles++;
    rumble_pad(a, p->pad, low, high, ms);
}

/* Turns what happened to a local player since the last frame into sound and rumble. The screen
 * is shared, so sounds are for everyone (and the same sound plays once per frame); the rumble
 * is the personal channel that tells a player it was them. */
static void feedback(gtn_app *a, int i)
{
    gtn_local *p = &a->pl[i];
    const tn_events *e = &p->client.ev, *o = &p->seen;
    if (e->locks < o->locks || e->clears < o->clears || e->specials < o->specials || e->hits < o->hits ||
        e->losses < o->losses || e->wins < o->wins) {
        p->seen = *e;                /* a new client session: its counters started again */
        return;
    }
    if (e->losses != o->losses) {
        gtn_sound_play(SFX_LOSE);
        rumble(a, i, 0.9f, 0.9f, 450);
    }
    if (e->wins != o->wins) {
        gtn_sound_play(SFX_WIN);
        rumble(a, i, 0.3f, 0.6f, 300);
    }
    if (e->hits != o->hits) {
        switch (gtn_special_effect(e->last_hit)) {
        case GTN_EFFECT_HURT: gtn_sound_play(SFX_HIT_HURT); rumble(a, i, 0.75f, 0.35f, 220); break;
        case GTN_EFFECT_HELP: gtn_sound_play(SFX_HIT_HELP); rumble(a, i, 0.0f, 0.35f, 90); break;
        default: gtn_sound_play(SFX_HIT_MIXED); rumble(a, i, 0.45f, 0.45f, 160); break;
        }
    }
    if (e->specials != o->specials) gtn_sound_play(SFX_SPECIAL);
    if (e->clears != o->clears) {
        int n = e->last_clear < 1 ? 1 : e->last_clear > 4 ? 4 : e->last_clear;
        gtn_sound_play((enum gtn_sfx)(SFX_CLEAR1 + n - 1));
        if (n == 4) rumble(a, i, 0.2f, 0.5f, 150);
    } else if (e->locks != o->locks) gtn_sound_play(SFX_LOCK);
    p->seen = *e;
}

static void themes_button(gtn_app *a, enum gtn_btn b)
{
    switch (b) {
    case BTN_UP: if (gtn_cat.n) gtn_cat.sel = (gtn_cat.sel + gtn_cat.n - 1) % gtn_cat.n; break;
    case BTN_DOWN: if (gtn_cat.n) gtn_cat.sel = (gtn_cat.sel + 1) % gtn_cat.n; break;
    case BTN_A:
        if (gtn_cat.failed && !gtn_cat.busy) gtn_catalog_open();   /* try again */
        else if (!gtn_cat.busy) gtn_catalog_toggle(gtn_cat.sel);
        break;
    case BTN_B: case BTN_BACK: case BTN_START: a->screen = SCR_INPUT; break;   /* a running request still finishes */
    default: break;
    }
}

/* The catalog's finished request: themes changed, or what went wrong. */
static void themes_update(gtn_app *a)
{
    switch (gtn_catalog_poll(&a->settings)) {
    case GTN_CAT_ADDED:
        if (gtn_settings_save(&a->settings) != 0)
            gtn_set_status(a, "%s", gtn_tr("The block style works for this run, but could not be saved"));
        break;
    case GTN_CAT_LIST_FAILED: gtn_set_status(a, "%s", gtn_tr("The theme catalog could not be loaded")); break;
    case GTN_CAT_CHANGE_FAILED: gtn_set_status(a, "%s", gtn_tr("The theme could not be installed or removed")); break;
    default: break;
    }
}

static void input_options_button(gtn_app *a, enum gtn_btn b, enum gtn_dev dev, SDL_JoystickID pad)
{
    int dir = 0;
    switch (b) {
    case BTN_UP: a->options_row = (a->options_row + OPTION_ROWS - 1) % OPTION_ROWS; return;
    case BTN_DOWN: a->options_row = (a->options_row + 1) % OPTION_ROWS; return;
    case BTN_LEFT: dir = -1; break;
    case BTN_RIGHT: case BTN_A: dir = 1; break;
    case BTN_Y: break;
    case BTN_B: case BTN_START: a->screen = SCR_TITLE; return;
    default: return;
    }
    if (a->options_row == 3) {
        a->settings.volume = dir ? (a->settings.volume + VOLUME_COUNT + dir) % VOLUME_COUNT : VOLUME_NORMAL;
        gtn_sound_volume(a->settings.volume);
        gtn_sound_play(SFX_CLEAR2);  /* so the new level can be heard */
        if (gtn_settings_save(&a->settings) != 0)
            gtn_set_status(a, "%s", gtn_tr("Sound works for this run, but could not be saved"));
        return;
    }
    if (a->options_row == 6) {
        if (b == BTN_A && gtn_catalog_available()) {
            /* the catalog: block themes from the Warpzone mod archive */
            a->screen = SCR_THEMES;
            gtn_cat.loaded = 0;
            gtn_catalog_open();
            return;
        }
        gtn_theme_cycle(&a->settings, dir);
        gtn_theme_apply(&a->settings);
        if (gtn_settings_save(&a->settings) != 0)
            gtn_set_status(a, "%s", gtn_tr("The block style works for this run, but could not be saved"));
        return;
    }
    if (a->options_row == 5) {
        if (b == BTN_A) {
            a->screen = SCR_RULES;
            a->pieces_edit = 0;
            a->rules_row = 0;
            return;
        }
        if (dir) a->settings.rules_tn2 = !a->settings.rules_tn2;
        else {
            a->settings.rules_tn2 = 0;
            gtn_host_defaults(&a->settings);
        }
        save_rules(a);
        return;
    }
    if (a->options_row == 4) {
        a->settings.rumble_off = dir ? !a->settings.rumble_off : 0;
        if (dev == DEV_PAD) rumble_pad(a, pad, 0.5f, 0.5f, 200);  /* feel it switch on */
        if (gtn_settings_save(&a->settings) != 0)
            gtn_set_status(a, "%s", gtn_tr("Rumble works for this run, but could not be saved"));
        return;
    }
    if (a->options_row == 2) {
        if (b == BTN_Y) {
            gtn_pad_defaults(a->settings.pad_map);
            save_controls(a);
        } else {
            a->screen = SCR_CONTROLS;
            a->controls_row = 0;
            a->controls_capture = 0;
        }
        return;
    }
    if (a->options_row == 1) {
        a->settings.lang = dir ? (a->settings.lang + LANG_CHOICES + dir) % LANG_CHOICES : LANG_AUTO;
        gtn_lang_apply(a->settings.lang);
        if (gtn_settings_save(&a->settings) != 0)
            gtn_set_status(a, "%s", gtn_tr("The language works for this run, but could not be saved"));
        return;
    }
    int profile = a->settings.repeat_profile;
    a->settings.repeat_profile = dir ? (profile + REPEAT_COUNT + dir) % REPEAT_COUNT : REPEAT_NORMAL;
    if (gtn_settings_save(&a->settings) != 0)
        gtn_set_status(a, "%s", gtn_tr("Movement repeat works for this run, but could not be saved"));
}

void gtn_button(gtn_app *a, int who, enum gtn_dev dev, SDL_JoystickID pad, enum gtn_btn b, int down)
{
    /* a sync question over every screen: anyone answers (A yes, B no, Y always) */
    if (gtn_prompt_current()) {
        if (down && (b == BTN_A || b == BTN_B || b == BTN_Y || b == BTN_START)) gtn_prompt_answer(a, b);
        if (down || who < 0) return;
    }
    if (a->screen == SCR_SEAT) {
        const gtn_local *p = &a->pl[a->seat_who];
        int lost = !p->active || (p->dev == DEV_PAD && p->pad < 0);
        if (down && (who == a->seat_who || dev == DEV_KEYBOARD || (lost && b == BTN_B))) seat_button(a, b);
        return;
    }
    /* Options work before joining too; their A button must not claim a player seat. */
    if (a->screen == SCR_INPUT) {
        if (down) input_options_button(a, b, dev, pad);
        return;
    }
    if (a->screen == SCR_CONTROLS) {
        if (down) controls_button(a, dev, b);
        return;
    }
    if (a->screen == SCR_RULES) {
        if (down) rules_button(a, b);
        return;
    }
    if (a->screen == SCR_THEMES) {
        if (down) themes_button(a, b);
        return;
    }
    /* replays: anyone works them, joined or not */
    if (a->screen == SCR_REPLAYS || a->screen == SCR_REPLAY) {
        if (down && a->screen == SCR_REPLAYS) gtn_replays_button(a, b);
        else if (down && gtn_rv.live) {
            /* watching a room: B leaves it */
            if (b == BTN_B || b == BTN_BACK) { gtn_wz_leave(a); a->screen = SCR_WARPZONE; }
        } else if (down) gtn_replay_button(a, b);
        return;
    }
    /* the standings and the leaderboards: anyone works them, joined or not */
    if (a->screen == SCR_RANKED || a->screen == SCR_BOARDS) {
        if (down && a->screen == SCR_RANKED) ranked_button(a, b);
        else if (down) boards_button(a, b);
        return;
    }
    /* Only the player being named types; the keyboard can always help, and anyone may
     * close the screen when that player's controller is gone. */
    if (a->screen == SCR_NAME) {
        const gtn_local *p = &a->pl[a->name_who];
        int lost = !p->active || (p->dev == DEV_PAD && p->pad < 0);
        if (down && (who == a->name_who || dev == DEV_KEYBOARD || (lost && b == BTN_B))) name_button(a, b);
        return;
    }
    if (a->screen == SCR_TITLE && down && b == BTN_X) {
        a->screen = SCR_INPUT;
        a->options_row = 0;
        /* the launcher may have added or removed block themes meanwhile */
        gtn_themes_scan();
        gtn_theme_apply(&a->settings);
        return;
    }
    /* the keyboard can always work the pause menu, joined or not */
    if (who < 0 && a->screen == SCR_GAME && a->menu_open && dev == DEV_KEYBOARD) {
        menu_button(a, who, b, down);
        return;
    }
    if (who < 0) {
        if (down && (b == BTN_A || b == BTN_START) && a->screen != SCR_NEWS && a->screen != SCR_ONLINE && a->screen != SCR_WARPZONE &&
            a->screen != SCR_FRIENDS) join(a, dev, pad);
        else if (down && a->screen == SCR_ONLINE) online_button(a, b);
        else if (down && a->screen == SCR_SERVERS) servers_button(a, b);
        else if (down && a->screen == SCR_WARPZONE) warpzone_button(a, dev, pad, b);
        else if (down && a->screen == SCR_FRIENDS) friends_button(a, dev, pad, b);
        else if (down && a->screen == SCR_NEWS && (b == BTN_A || b == BTN_B)) a->screen = a->news_back;
        else if (down && a->screen == SCR_TITLE && (b == BTN_UP || b == BTN_DOWN)) title_button(a, -1, b);
        return;
    }
    if (b == BTN_BACK) back_held[who] = down;
    if (a->screen == SCR_GAME) {
        /* Back + Start: the moderator ends the game for everybody */
        if (down && b == BTN_START && back_held[who]) {
            gtn_end_game(a);
            return;
        }
        if (a->menu_open) {
            if (!down) game_button(a, who, b, 0);   /* a soft drop held when it opened ends */
            menu_button(a, who, b, down);
            return;
        }
        game_button(a, who, b, down);
        return;
    }
    if (!down) return;
    switch (a->screen) {
    case SCR_TITLE: title_button(a, who, b); break;
    case SCR_SERVERS: servers_button(a, b); break;
    case SCR_ONLINE: online_button(a, b); break;
    case SCR_WARPZONE: warpzone_button(a, dev, pad, b); break;
    case SCR_FRIENDS: friends_button(a, dev, pad, b); break;
    case SCR_CONNECTING: if (b == BTN_B) stop_session(a); break;
    case SCR_LOBBY: lobby_button(a, who, b); break;
    case SCR_NEWS:
        if (b == BTN_UP) a->news_scroll = a->news_scroll > 0 ? a->news_scroll - 1 : 0;
        else if (b == BTN_DOWN) a->news_scroll++;
        else if (b == BTN_LB) a->news_scroll = a->news_scroll > 10 ? a->news_scroll - 10 : 0;
        else if (b == BTN_RB) a->news_scroll += 10;
        else if (b == BTN_A || b == BTN_B || b == BTN_START) a->screen = a->news_back;
        break;
    default: break;
    }
}

/* ---------------------------------------------------------------- per frame */

/* a game ended: every person here with an account counts it (computer-played seats do not) */
static void game_over_stats(gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->active || p->dev == DEV_BOT || !p->account[0] || p->late || p->client.state != TN_CONNECTED) continue;
        int won = p->client.ev.wins != (unsigned)p->counted_wins;
        p->counted_wins = (int)p->client.ev.wins;
        if (p->ctl != CTL_PLAYER) continue;
        const tn_events *ev = &p->client.ev, *ev0 = &p->game_ev0;
        gtn_game_result g = {won, p->client.game.lines, (int)(ev->tetrises - ev0->tetrises),
                             (int)(ev->specials - ev0->specials), (int)(ev->score - ev0->score)};
        gtn_stats_add(p->account, &g);
        gtn_stats_get(p->account, &p->stats);
        gtn_wz_boards_submit(p->account, &p->stats);
    }
}

/* a remote player dropped out of a game on this machine's server: pause, and the menu says who */
static void remote_drops(gtn_app *a)
{
    static char names[TN_MAX_SLOTS + 1][TN_NICK_MAX];
    const tn_client *c = NULL;
    for (int i = 0; i < GTN_MAX_LOCAL && !c; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && !a->pl[i].late) c = &a->pl[i].client;
    if (!c) return;
    for (int sl = 1; sl <= TN_MAX_SLOTS; sl++) {
        int local = 0;
        for (int i = 0; i < GTN_MAX_LOCAL; i++)
            local |= a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && a->pl[i].client.me == sl;
        int here = c->slot[sl].present && c->slot[sl].playing && !local;
        if (here) { a->remote_seen[sl] = 1; snprintf(names[sl], sizeof names[sl], "%s", c->slot[sl].nick); continue; }
        if (a->remote_seen[sl] && !c->slot[sl].present && a->hosting) {
            char why[120];
            snprintf(why, sizeof why, gtn_tr("%s left the game"), names[sl]);
            gtn_menu_open(a, why);
        }
        a->remote_seen[sl] = 0;
    }
}

static void update_session(gtn_app *a, int dt)
{
    gtn_sound_frame();
    if (a->hosting) tn_server_update(&a->server, dt);
    if (a->screen != SCR_CONNECTING && a->screen != SCR_LOBBY && a->screen != SCR_GAME) return;
    int any_ingame = 0, connected = 0, pending = 0, active = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->active) continue;
        if (p->late) {
            /* joined during a game: onto the server once it is back in the lobby */
            if (a->screen != SCR_GAME) connect_player(a, i), pending++;
            else continue;
        }
        active++;
        tn_client_update(&p->client, dt);
        tn_client *c = &p->client;
        if ((p->dev == DEV_BOT || p->ctl == CTL_AI) && c->ingame) tn_bot_update(&p->bot, c, dt);
        if (c->state == TN_CONNECTED && !p->team_sent) {
            if (p->team[0] && !a->wz.ranked) tn_client_set_team(c, p->team);
            p->team_sent = 1;
        }
        if (c->state == TN_FAILED && strstr(c->err, "Nickname") && p->nick_tries < 5) {
            /* somebody online already has this name: try the next number */
            p->nick_tries++;
            snprintf(p->nick, sizeof p->nick, "%.18s_%d", p->dev == DEV_BOT ? "CPU" : a->settings.nick, i + 1 + p->nick_tries * GTN_MAX_LOCAL);
            connect_player(a, i);
            pending++;
            continue;
        }
        if (c->state == TN_FAILED) {
            if (!p->failed) {
                char why[sizeof c->err + 64];
                gtn_tr_log(gtn_tr(c->err), why, sizeof why);
                gtn_set_status(a, gtn_tr("%s could not connect: %s"), p->nick, why);
                p->failed = 1;
            }
            /* While nobody is in yet the seat stays: if every seat fails (a typo, a server
             * without TetriFast) the whole couch is back on the title screen still joined. */
            if (a->screen != SCR_CONNECTING) p->active = 0;
            continue;
        }
        if (c->state == TN_CONNECTED) connected++;
        else if (c->state == TN_CONNECTING || c->state == TN_LOGGING_IN) pending++;
        if (c->ingame) any_ingame = 1;
        if (c->hits != p->seen_hits) { p->seen_hits = c->hits; p->flash_ms = 350; }
        if (p->flash_ms > 0) p->flash_ms -= dt;
        feedback(a, i);
    }
    if (active == 0 || (connected == 0 && pending == 0)) {
        if (a->screen != SCR_TITLE) {
            if (!a->status_ms) gtn_set_status(a, "%s", gtn_tr("Disconnected"));
            stop_session(a);
        }
        return;
    }
    if (a->screen == SCR_CONNECTING && pending == 0) {
        a->screen = SCR_LOBBY;
        /* only a server somebody got onto goes into the list, not a typo */
        if (!a->hosting && connected) {
            gtn_settings_remember(&a->settings, a->settings.host);
            gtn_settings_save(&a->settings);
        }
        for (int i = 0; i < GTN_MAX_LOCAL; i++)
            if (a->pl[i].active && a->pl[i].failed) a->pl[i].active = 0;
    }
    if (a->screen == SCR_LOBBY && a->wz.ranked && a->hosting && a->wz.match_state == GTN_MATCH_PLAYING && pending == 0) {
        /* a ranked match starts once all its players are here (after a minute: whoever is) */
        int m = local_moderator(a), here = 0;
        if (m >= 0)
            for (int s = 1; s <= TN_MAX_SLOTS; s++) here += a->pl[m].client.slot[s].present;
        a->wz.match_wait_ms += dt;
        if (m >= 0 && here >= 2 && (here >= a->wz.match_n || a->wz.match_wait_ms > 60000) && a->wz.match_wait_ms > 1500) {
            tn_client_start_game(&a->pl[m].client);
            a->wz.match_wait_ms = -1000000;
        }
    }
    if (a->screen == SCR_LOBBY && a->warp_autostart && pending == 0) {
        /* warp mode: nobody has to press Start */
        int m = local_moderator(a);
        if (m >= 0) { tn_client_start_game(&a->pl[m].client); a->warp_autostart = 0; }
    }
    if (a->screen == SCR_LOBBY && any_ingame) {
        a->screen = SCR_GAME;
        a->warp_autostart = 0;
        for (int i = 0; i < GTN_MAX_LOCAL; i++) {
            a->pl[i].target = 0;
            a->pl[i].counted_wins = a->pl[i].client.ev.wins;
            a->pl[i].game_ev0 = a->pl[i].client.ev;
        }
        memset(a->remote_seen, 0, sizeof a->remote_seen);
        gtn_ach_game_start(a);
        gtn_replay_begin(a);
        gtn_warp_save(a);   /* "the same settings as last time" for this set of players */
    }
    if (a->screen == SCR_GAME && !any_ingame) {
        a->screen = SCR_LOBBY;
        a->banner_ms = 5000;
        a->menu_open = 0;
        game_over_stats(a);
        gtn_ach_game_end(a);
        gtn_replay_end(a);
        if (a->wz.ranked)
            for (int i = 0; i < GTN_MAX_LOCAL; i++)
                if (a->pl[i].active && a->pl[i].dev != DEV_BOT && a->pl[i].client.state == TN_CONNECTED) { gtn_wz_ranked_over(a, &a->pl[i].client); break; }
    }
    if (a->screen == SCR_GAME) gtn_replay_frame(a, dt);
    if (a->screen == SCR_GAME) gtn_ach_frame(a);
    if (a->screen == SCR_GAME) remote_drops(a);
    if (a->screen == SCR_GAME && a->menu_open && a->menu_hold_ms > 0 && (a->menu_hold_ms += dt) >= MENU_HOLD_MS) menu_quit(a);
    (void)connected_any;
}

static void open_initial_controllers(void)
{
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
}

static int screenshot(gtn_app *a, const char *path)
{
    int w = a->w, h = a->h;
    /* the whole window (or render target), touch-control margins included */
    if (SDL_GetRendererOutputSize(a->ren, &w, &h) != 0) w = a->w, h = a->h;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s) return -1;
    SDL_SetSurfaceBlendMode(s, SDL_BLENDMODE_NONE);
    SDL_RenderReadPixels(a->ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    int r = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    return r;
}

/* --art DIR: Steam library artwork made from a running demo game: the game in the background,
 * the logo on top. Written as BMP; the release workflow converts them to PNG. */
static void render_art(gtn_app *a, const char *dir)
{
    static const struct { const char *name; int w, h, logo; } art[] = {
        {"p", 600, 900, 1},        /* portrait capsule */
        {"", 920, 430, 1},         /* wide capsule */
        {"_hero", 1920, 620, 0},   /* hero, Steam puts the logo on top */
        {"_icon", 256, 256, 2},
        {"_logo", 1280, 320, 3},   /* logo only, transparent */
    };
    for (size_t i = 0; i < sizeof art / sizeof *art; i++) {
        /* drawn into an offscreen texture of exactly the right size */
        SDL_Texture *t = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, art[i].w, art[i].h);
        if (!t || SDL_SetRenderTarget(a->ren, t) != 0) { fprintf(stderr, "art: %s\n", SDL_GetError()); return; }
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        a->w = art[i].w;
        a->h = art[i].h;
        if (art[i].logo == 3) {
            SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 0);
            SDL_RenderClear(a->ren);
        } else {
            gtn_draw(a);
            gtn_fill(0, 0, a->w, a->h, (gtn_color){0x0b, 0x0d, 0x14, (Uint8)(art[i].logo ? 150 : 60)});
        }
        if (art[i].logo == 1 || art[i].logo == 3) {
            const char *t = "GTetrinet NG";
            int sc = a->w / (int)(strlen(t) * 8 + 4);
            gtn_logo_at(a, (a->h - 8 * sc) / 2, sc);
        } else if (art[i].logo == 2) {
            gtn_fill(0, 0, a->w, a->h, (gtn_color){0x0b, 0x0d, 0x14, 255});
            static const int shape[3][3] = {{1, 1, 1}, {0, 1, 0}, {0, 0, 0}};
            int cs = a->w / 5;
            for (int y = 0; y < 3; y++)
                for (int x = 0; x < 3; x++)
                    if (shape[y][x]) gtn_cell(cs + x * cs, cs + cs / 2 + y * cs, cs, 4);
            gtn_cell(2 * cs, cs * 5 / 2 + cs, cs, 6);
        }
        char path[1024];
        snprintf(path, sizeof path, "%s/steam%s.bmp", dir, art[i].name);
        if (screenshot(a, path) != 0) fprintf(stderr, "art %s failed: %s\n", path, SDL_GetError());
        SDL_SetRenderTarget(a->ren, NULL);
        SDL_DestroyTexture(t);
    }
}

/* --demo: a scripted session for screenshots and smoke tests: n local players on a local
 * server, the game started, everybody dropping pieces at random. */
static int demo_nostart;
static void demo_tick(gtn_app *a, int t_ms, int nplayers)
{
    static int started;
    if (demo_nostart) started = 1;
    if (t_ms < 50) return;
    if (a->screen == SCR_TITLE && gtn_local_count(a) < nplayers) {
        join(a, DEV_PAD, 1000 + gtn_local_count(a));
        return;
    }
    /* GTN_DEMO_SCREEN=seat|menu: screenshots of the player setup and the pause menu */
    const char *show = getenv("GTN_DEMO_SCREEN");
    if (show && !strcmp(show, "seat")) { if (a->screen == SCR_TITLE) open_seat(a, 0); return; }
    /* GTN_DEMO_SCREEN=boards|ranked (with a --warpzone-* argument): the live Warpzone screens */
    if (show && (!strcmp(show, "boards") || !strcmp(show, "ranked"))) {
        if (a->screen == SCR_TITLE && a->wz.online) {
            if (show[0] == 'b') gtn_wz_boards_open(a); else gtn_wz_ranked_open(a);
        }
        return;
    }
    if (show && !strcmp(show, "menu") && a->screen == SCR_GAME && t_ms > 2000 && !a->menu_open) {
        gtn_menu_open(a, NULL);
        a->menu_row = 3;
    }
    /* GTN_DEMO_RANKED=<queue>: the one demo player plays a ranked match of that queue */
    const char *ranked = getenv("GTN_DEMO_RANKED");
    if (ranked && a->wz.available && !a->wz.ranked && !a->wz.in_room && (a->screen == SCR_TITLE || a->screen == SCR_RANKED)) {
        static int queued_once;
        for (int q = 0; q < GTN_WZ_QUEUES; q++) if (!strcmp(ranked, gtn_wz_queues[q].id)) a->wz.rsel = q;
        if (a->screen == SCR_TITLE && !queued_once) gtn_wz_ranked_open(a);
        if (a->wz.online && !a->wz.queued && !queued_once) { gtn_wz_ranked_queue(a); queued_once = a->wz.queued; }
        return;
    }
    if (a->screen == SCR_TITLE && (a->wz.launch || a->wz.in_room)) return;   /* Warpzone sets it up */
    if (a->screen == SCR_TITLE) { host_local(a); return; }
    if (a->screen == SCR_LOBBY && !started) {
        /* GTN_DEMO_WAIT=n: wait for n players in the lobby (guests over Warpzone) */
        const char *wait = getenv("GTN_DEMO_WAIT");
        int present = 0;
        for (int s = 1; s <= TN_MAX_SLOTS; s++) present += a->pl[0].client.slot[s].present;
        if (wait && present < atoi(wait)) return;
        int m = local_moderator(a);
        if (m >= 0) { tn_client_start_game(&a->pl[m].client); started = 1; printf("demo: game started with %d players\n", present); }
        return;
    }
    if (a->screen != SCR_GAME) return;
    static tn_bot bots[GTN_MAX_LOCAL];
    static int bots_ready;
    if (!bots_ready) {
        for (int i = 0; i < GTN_MAX_LOCAL; i++) tn_bot_init(&bots[i], 60 + 25 * i);
        bots_ready = 1;
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->active) continue;
        tn_bot_update(&bots[i], &p->client, 16);
        p->target = 0;
    }
}

/* Started in warp mode by the launcher (or handed over by another game): the players named
 * there take the seats, with their controllers where the hand-off names them, and the game
 * starts. */
static void warp_launch(gtn_app *a, int argc, char **argv)
{
    char players[GTN_MAX_LOCAL][40], devices[GTN_MAX_LOCAL][64];
    int n = 0;
    int warp = gtn_warp_launch(argc, argv, players, GTN_MAX_LOCAL, &n, devices);
    if (!gtn_acc_available()) return;
    if (!warp) {
        /* players without a warp: they take the seats as they join (and the ones already here) */
        nlaunch_seat = 0;
        for (int k = 0; k < n && k < GTN_MAX_LOCAL; k++)
            snprintf(launch_seat[nlaunch_seat++], sizeof launch_seat[0], "%s", players[k]);
        for (int i = 0; i < nlaunch_seat; i++)
            if (a->pl[i].active && a->pl[i].dev != DEV_BOT && launch_seat[i][0] &&
                strcmp(a->pl[i].account, launch_seat[i]) && !account_taken(a, i, launch_seat[i]))
                gtn_seat_account(a, i, launch_seat[i]);
        return;
    }
    SDL_JoystickID pads[GTN_MAX_LOCAL];
    char guids[GTN_MAX_LOCAL][64];
    int npads = 0, used[GTN_MAX_LOCAL] = {0}, keyboard = 0;
    for (int i = 0; i < SDL_NumJoysticks() && npads < GTN_MAX_LOCAL; i++) {
        if (!SDL_IsGameController(i)) continue;
        pads[npads] = SDL_JoystickGetDeviceInstanceID(i);
        SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i), guids[npads], sizeof guids[npads]);
        npads++;
    }
    if (n == 0) { snprintf(players[0], sizeof players[0], "primary"); devices[0][0] = 0; n = 1; }
    for (int k = 0; k < n && k < GTN_MAX_LOCAL; k++) {
        enum gtn_dev dev = DEV_PAD;
        SDL_JoystickID pad = -1;
        int pick = -1;
        if (!strcmp(devices[k], "keyboard") && !keyboard) dev = DEV_KEYBOARD;
        else {
            /* the same kind of controller (instance numbers differ between programs) */
            for (int j = 0; j < npads && pick < 0; j++)
                if (!used[j] && !strncmp(devices[k], "pad:", 4) && !strncmp(devices[k] + 4, guids[j], strlen(guids[j]))) pick = j;
            for (int j = 0; j < npads && pick < 0; j++) if (!used[j]) pick = j;
            if (pick >= 0) { used[pick] = 1; pad = pads[pick]; }
            else if (!keyboard) dev = DEV_KEYBOARD;
        }
        if (dev == DEV_KEYBOARD) keyboard = 1;
        int before = gtn_local_count(a);
        /* a player without a controller yet holds a placeholder until every seat is made */
        join(a, dev, dev == DEV_KEYBOARD ? 0 : pad >= 0 ? pad : -2 - k);
        if (gtn_local_count(a) == before) break;
        int seat = -1;
        for (int i = 0; i < GTN_MAX_LOCAL; i++) if (a->pl[i].active) seat = i;
        if (seat >= 0 && !account_taken(a, seat, players[k])) gtn_seat_account(a, seat, players[k]);
    }
    /* then the next controller to press A takes such a seat */
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev == DEV_PAD && a->pl[i].pad < -1) a->pl[i].pad = -1;
    if (gtn_local_count(a)) warp_start(a);
}

static void usage(void)
{
    printf("%s %s\n"
           "usage: gtetrinet-ng [--connect host[:port]] [--nick name] [--fast] [--lang auto|en|de|fr|es|zh-Hans|ru]\n"
           "                    [--window|--fullscreen]\n"
           "                    [--demo N --frames F --screenshot out.bmp] [--version]\n",
           TN_APP_NAME, TN_VERSION);
}

int main(int argc, char **argv)
{
    static gtn_app app;
    gtn_app *a = &app;
    const char *connect_to = NULL, *shot = NULL, *artdir = NULL;
    int demo = 0, frames = 0, fullscreen = -1, cli_lang = 0;
    gtn_fault_install();
#if !TN_FAULT_REPORTS || defined(GTN_WZ_REPORT_TEST)
    /* tests of the fault reports (tests/fault_reports.sh); not in the released game */
    if (getenv("GTN_TEST_CRASH")) gtn_fault_test_crash();
    if (getenv("GTN_TEST_FAULT")) { gtn_fault("test fault", "C:/Users/someone/detail stays here"); return 1; }
#endif
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--connect") && i + 1 < argc) connect_to = argv[++i];
        else if (!strcmp(argv[i], "--nick") && i + 1 < argc) snprintf(a->settings.nick, sizeof a->settings.nick, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--fast")) a->fast = 1;
        else if (!strcmp(argv[i], "--lang") && i + 1 < argc) cli_lang = gtn_lang_parse(argv[++i]) + 1;
        else if (!strcmp(argv[i], "--demo") && i + 1 < argc) demo = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--demo-lobby")) demo_nostart = 1;
        else if (!strcmp(argv[i], "--screenshot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--art") && i + 1 < argc) artdir = argv[++i];
        else if (!strcmp(argv[i], "--window")) fullscreen = 0;
        else if (!strcmp(argv[i], "--fullscreen")) fullscreen = 1;
        else if (!strcmp(argv[i], "--version")) { printf("%s %s\n", TN_APP_NAME, TN_VERSION); return 0; }
        /* the Warpzone launcher's arguments, read by gtn_wz_init */
        else if ((!strcmp(argv[i], "--warpzone-join") || !strcmp(argv[i], "--warpzone-code") ||
                  !strcmp(argv[i], "--warpzone-players") || !strcmp(argv[i], "--warpzone-handoff") ||
                  !strcmp(argv[i], "--warpzone-replay") || !strcmp(argv[i], "--warpzone-resume") ||
                  !strcmp(argv[i], "--warpzone-tick")) && i + 1 < argc) i++;
        else if (!strncmp(argv[i], "--warpzone-", 11) || !strncmp(argv[i], "warpzone://", 11)) continue;
        else { usage(); return strcmp(argv[i], "--help") ? 2 : 0; }
    }
    snprintf(run_nick, sizeof run_nick, "%s", a->settings.nick);
    run_fast = a->fast;
    run_lang = cli_lang;
    int wz_args = 0;
    for (int i = 1; i < argc; i++) wz_args |= !strncmp(argv[i], "--warpzone-", 11);
    /* scripted games earn nobody anything */
    if (demo || artdir) gtn_ach_set_enabled(0), gtn_replay_set_enabled(0);

    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0"); /* A is the bottom button everywhere */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");          /* Back is B, not "close the app" */
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        gtn_fault("SDL_Init failed", SDL_GetError());
        return 1;
    }
    if (tn_net_init() != 0) gtn_fault("network init failed", "");
    /* the settings are the save data of seat 1's Warpzone account (demos keep the preference
     * folder's) */
    if ((!demo || wz_args) && !artdir) {
        gtn_wz_home();
        gtn_saves_begin(argc, argv);
    }
    gtn_settings_load(&a->settings);
    if (run_nick[0]) snprintf(a->settings.nick, sizeof a->settings.nick, "%s", run_nick);
    a->settings.fast |= run_fast;
    /* the launcher's settings for every game: display, effects volume, language; --lang is for
     * this run (screenshots, tests), the saved choice stays as it was */
    gtn_common common;
    gtn_common_read(&common);
    if (common.have) snprintf(common_lang, sizeof common_lang, "%s", common.lang);
    if (common.have) gtn_sound_common_gain(common.effects);
    apply_settings(a);
    gtn_sound_init();
    a->link_who = -1;

    /* SteamOS sets SteamDeck=1; Steam sets SteamGameId when it launched us (Game Mode) */
    a->steamdeck = getenv("SteamDeck") && !strcmp(getenv("SteamDeck"), "1");
    /* tests, screenshots and demos keep their window */
    int fixed_window = demo || artdir || getenv("GTN_WINDOW_SIZE") != NULL;
    if (fullscreen < 0 && common.have && !fixed_window) fullscreen = common.display != 0;
    if (fullscreen < 0) fullscreen = a->steamdeck || getenv("SteamGameId") != NULL;
#ifdef __ANDROID__
    fullscreen = 1;   /* immersive: no status or navigation bar over the touch keys */
#endif
    Uint32 wflags = SDL_WINDOW_RESIZABLE | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (fullscreen && common.have && common.display == 2 && !fixed_window && common.w > 0) wflags ^= SDL_WINDOW_FULLSCREEN_DESKTOP ^ SDL_WINDOW_FULLSCREEN;
#ifndef __APPLE__
    /* On a Retina Mac this doubles the drawable while the layout and the 8x8 font keep their
     * pixel sizes, so everything would be drawn at half size; there macOS scales the window. */
    wflags |= SDL_WINDOW_ALLOW_HIGHDPI;
#endif
    int ww = 1280, wh = 800;
    /* GTN_WINDOW_SIZE=WxH: another window size, for phone-shaped screenshots and tests */
    if (getenv("GTN_WINDOW_SIZE") && sscanf(getenv("GTN_WINDOW_SIZE"), "%dx%d", &ww, &wh) != 2) ww = 1280, wh = 800;
    else if (!fixed_window && common.have && common.w > 0 && common.h > 0) ww = common.w, wh = common.h;
    /* A window must fit the desktop's usable area with its title bar: 1280x800 on a 1280x800
     * screen (the Steam Deck's desktop) opened at y=-40 with the title bar off screen. */
    SDL_Rect ub;
    int wx = SDL_WINDOWPOS_CENTERED, wy = SDL_WINDOWPOS_CENTERED;
    if (!fullscreen && !fixed_window && SDL_GetDisplayUsableBounds(0, &ub) == 0 && ub.w > 0 && ub.h > 0) {
        int top = 40, maxw = ub.w, maxh = ub.h - top;
        if (ww > maxw || wh > maxh) {
            if (ww * maxh > wh * maxw) { wh = wh * maxw / ww; ww = maxw; }
            else { ww = ww * maxh / wh; wh = maxh; }
        }
        /* SDL places the client area: centre it in the usable area below a title bar */
        wx = ub.x + (ub.w - ww) / 2;
        wy = ub.y + top + (maxh - wh) / 2;
    }
    a->win = SDL_CreateWindow("gtetrinet-ng", wx, wy, ww, wh, wflags);
    if (!a->win) { gtn_fault("no window", SDL_GetError()); return 1; }
    a->ren = SDL_CreateRenderer(a->win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!a->ren) a->ren = SDL_CreateRenderer(a->win, -1, SDL_RENDERER_SOFTWARE);
    if (!a->ren) { gtn_fault("no renderer", SDL_GetError()); return 1; }
    if (gtn_render_init(a->ren) != 0) { gtn_fault("font init", SDL_GetError()); return 1; }
    open_initial_controllers();
    SDL_StopTextInput();
#ifdef __ANDROID__
    gtn_im_init(1);
#else
    gtn_im_init(0);
#endif
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i)) gtn_im_pad_connected(SDL_JoystickGetDeviceInstanceID(i));
    /* GTN_HINTS=1|2: keycaps or controller glyphs whatever is used (screenshots) */
    if (getenv("GTN_HINTS")) gtn_im_force(atoi(getenv("GTN_HINTS")));

    a->screen = SCR_TITLE;
#ifdef __ANDROID__
    a->touch_ui = 1;
#endif
    if (getenv("GTN_TOUCH") && !strcmp(getenv("GTN_TOUCH"), "1")) a->touch_ui = 1;
    if (!demo && strcmp(a->settings.last_version, TN_VERSION) != 0 && strstr(TN_VERSION, "dev") == NULL) {
        if (a->settings.last_version[0]) open_news(a, 1);
        snprintf(a->settings.last_version, sizeof a->settings.last_version, "%s", TN_VERSION);
        gtn_settings_save(&a->settings);
    }
    /* a demo through Warpzone: its players are here before the room is */
    if (demo && wz_args) while (gtn_local_count(a) < demo) join(a, DEV_PAD, 1000 + gtn_local_count(a));
    if ((!demo || wz_args) && !artdir) gtn_wz_init(a, argc, argv);
    /* block themes from the mods the launcher installed: the kit's home is known from here on */
    if (!artdir) {
        gtn_themes_scan();
        gtn_theme_apply(&a->settings);
    }
    if (a->wz.launch == 1) { ensure_player(a, DEV_KEYBOARD, 0); a->wz.in_room = 1; a->wz.launch = 0; a->screen = SCR_WARPZONE; }
    if (!demo && !artdir) {
        gtn_sync_start(a);
        warp_launch(a, argc, argv);
        gtn_replay_launch(a, argc, argv);
    }
    if (connect_to) {
        join(a, DEV_KEYBOARD, 0);
        snprintf(a->entry, sizeof a->entry, "%s", connect_to);
        a->screen = SCR_ONLINE;
        connect_online(a);
    }

    Uint64 last = SDL_GetTicks64(), t0 = last;
    int frame = 0;
    srand((unsigned)time(NULL));
    for (;;) {
        /* quitting: progress waits for the players' answer and the upload first */
        if (a->quit && (demo || artdir || gtn_sync_quit(a))) break;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) { if (a->quit) goto out; a->quit = 1; }
            else gtn_input_event(a, &e);
        }
        Uint64 now = SDL_GetTicks64();
        int dt = (int)(now - last);
        if (demo) dt = 16;               /* deterministic pace for screenshots */
        if (dt > 250) dt = 250;          /* after a stall, do not fast-forward the game */
        last = now;
        a->frame_ms = dt;
        if (a->status_ms > 0 && (a->status_ms -= dt) <= 0) { a->status_ms = 0; a->status[0] = 0; }
        if (a->banner_ms > 0) a->banner_ms -= dt;
        gtn_ach_tick(dt);
        if (demo) demo_tick(a, frame * 16, demo);
        gtn_input_update(a, dt);
        update_session(a, dt);
        if (a->screen == SCR_REPLAY) gtn_replay_view_update(dt);
        gtn_wz_update(a);
        gtn_browser_update(a);
        gtn_sync_update(a);
        themes_update(a);
        int fw, fh;
        SDL_GetRendererOutputSize(a->ren, &fw, &fh);
        gtn_touch_view(a, fw, fh);
        if (a->view_x || a->view_y || a->w != fw || a->h != fh) {
            SDL_Rect vp = {a->view_x, a->view_y, a->w, a->h};
            SDL_RenderSetViewport(a->ren, &vp);
        } else {
            SDL_RenderSetViewport(a->ren, NULL);
        }
        gtn_draw(a);
        SDL_RenderSetViewport(a->ren, NULL);
        if (a->touch_ui) gtn_draw_touch(a);
        frame++;
        if (frames && frame >= frames) {
            if (shot && screenshot(a, shot) != 0) fprintf(stderr, "screenshot failed: %s\n", SDL_GetError());
            if (artdir) render_art(a, artdir);
            if (demo) {
                int present = 0;
                for (int s = 1; s <= TN_MAX_SLOTS; s++) present += a->pl[0].client.slot[s].present;
                printf("demo end: %s, %d players present\n", a->screen == SCR_GAME ? "in game" : "not in game", present);
            }
            a->quit = 1;
            break;
        }
        SDL_RenderPresent(a->ren);
        if (demo) SDL_Delay(1);
        (void)t0;
    }
out:
    stop_session(a);
    gtn_sync_shutdown();
    gtn_glyphs_quit();
    gtn_catalog_quit();
    gtn_wz_quit(a);
    gtn_ach_quit();
    gtn_browser_close(a);
    gtn_sound_quit();
    gtn_render_quit();
    SDL_DestroyRenderer(a->ren);
    SDL_DestroyWindow(a->win);
    SDL_Quit();
    return 0;
}
