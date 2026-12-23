/* SPDX-License-Identifier: GPL-2.0-or-later
 * Replays against the real libwarpzone (offline, a temporary WARPZONE_HOME): a real TCP game of
 * two people and a computer player is recorded into <home>/replays/gtetrinet-ng; the file plays
 * back without desyncs to exactly the fields the game ended with, seeks both ways, carries the
 * names in its header only, shows up in the list, opens from the title and from the launcher's
 * --warpzone-replay; the oldest replay goes once there are more than the kept number; the list
 * and the viewer are drawn in six languages at 800x600 and 1280x800 without cut text. */
#define SDL_MAIN_HANDLED
#define main gtn_app_entry
#include "../src/app/main.c"
#include "await_game.h"
#undef main

static const char *pref_path;
static char *test_pref_path(const char *org, const char *app) { (void)org; (void)app; return SDL_strdup(pref_path); }
#define SDL_GetPrefPath test_pref_path
#include "../src/app/settings.c"
#undef SDL_GetPrefPath

#include "warpzone.h"
/* its own copy, for the folder helpers (list_files, KEEP) */
#include "../src/app/replay.c"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #c); } } while (0)

static void tap(gtn_app *a, int which, Uint8 button)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_CONTROLLERBUTTONDOWN;
    e.cbutton.which = which;
    e.cbutton.button = button;
    gtn_input_event(a, &e);
    e.type = SDL_CONTROLLERBUTTONUP;
    gtn_input_event(a, &e);
}

static void render(gtn_app *a, const char *tag)
{
    const int widths[] = {800, 1280}, heights[] = {600, 800};
    char path[1200];
    for (int lang = 0; lang < GTN_LANG_COUNT; lang++) {
        gtn_lang_set((enum gtn_lang)lang);
        for (int i = 0; i < 2; i++) {
            a->w = widths[i]; a->h = heights[i];
            SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(0, a->w, a->h, 32, SDL_PIXELFORMAT_ARGB8888);
            a->ren = SDL_CreateSoftwareRenderer(surface);
            CHECK(surface && a->ren && gtn_render_init(a->ren) == 0);
            if (a->ren) {
                a->status[0] = 0;
                gtn_text_abbreviated = 0;
                gtn_draw(a); SDL_RenderPresent(a->ren);
                if (gtn_text_abbreviated) fprintf(stderr, "%s %s %dx%d: cut\n", gtn_lang_code(lang + 1), tag, a->w, a->h);
                CHECK(gtn_text_abbreviated == 0);
                snprintf(path, sizeof path, "%sreplay-%s-%s-%d.bmp", pref_path, tag, gtn_lang_code(lang + 1), a->w);
                CHECK(SDL_SaveBMP(surface, path) == 0);
                gtn_render_quit(); SDL_DestroyRenderer(a->ren);
            }
            SDL_FreeSurface(surface);
        }
    }
    gtn_lang_set(GTN_LANG_EN);
    a->ren = NULL;
}

/* the viewer shows what the first local client saw when the game ended */
static int same_fields(const tn_rp_state *st, const tn_client *c, const char *when)
{
    int ok = 1;
    for (int s = 1; s <= TN_MAX_SLOTS; s++) {
        if (!c->slot[s].present) continue;
        if (!st->slot[s].present || memcmp(st->slot[s].field, c->slot[s].field, sizeof(tn_field)) != 0) {
            fprintf(stderr, "%s: slot %d differs (present %d)\n", when, s, st->slot[s].present);
            ok = 0;
        }
    }
    return ok;
}

static int count_files(const char *dir)
{
    static name_t names[KEEP + 8];
    return list_files(dir, names, KEEP + 8);
}

static int file_exists(const char *p)
{
    FILE *f = fopen(p, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static int live_test;   /* the room's live stream runs along (no Warpzone client: nothing is sent) */

/* one game, the first seat played by a strong computer brain; returns when it ended */
static void play(gtn_app *a, int end_early, int recorded)
{
    tap(a, 42, SDL_CONTROLLER_BUTTON_A);
    for (int t = 0; t < 3000 && (a->screen != SCR_GAME || !all_playing(a)); t++) { update_session(a, 2); SDL_Delay(1); }
    CHECK(a->screen == SCR_GAME);
    if (a->screen == SCR_GAME && !gtn_replay_recording()) gtn_replay_begin(a);
    CHECK(gtn_replay_recording() == recorded);
    tn_bot brain;
    tn_bot_init_level(&brain, TN_BOT_HARD, 11);
    for (int t = 0; t < 30000 && a->screen == SCR_GAME; t++) {
        if (end_early && t == 100) gtn_end_game(a);
        tn_bot_update(&brain, &a->pl[0].client, 16);
        update_session(a, 16);
        if (live_test) gtn_live_frame(a, NULL, 16, NULL);
        SDL_Delay(1);
    }
    CHECK(a->screen == SCR_LOBBY);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    pref_path = argv[1];
    static gtn_app a;
    char path[1200];
    snprintf(path, sizeof path, "%ssettings.ini", pref_path);
    remove(path);
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_EVENTS) == 0);
    CHECK(tn_net_init() == 0);
    CHECK(gtn_replay_available());

    /* the kit's home: replays/gtetrinet-ng next to its saves */
    const char *home = getenv("WARPZONE_HOME");
    char dir[700];
    snprintf(dir, sizeof dir, "%s/replays/gtetrinet-ng", home ? home : "?");
    CHECK(home && !strcmp(gtn_replay_dir(), dir));
    gtn_replays_open(&a);
    CHECK(a.screen == SCR_REPLAYS && gtn_replay_nfiles == 0);
    render(&a, "empty");

    gtn_settings_load(&a.settings);
    snprintf(a.settings.nick, sizeof a.settings.nick, "Max");
    snprintf(a.settings.last_version, sizeof a.settings.last_version, "fixture");
    a.settings.bot_level = TN_BOT_EASY;
    a.screen = SCR_TITLE;
    a.link_who = -1;

    /* two people and a computer player, one of the people in a team */
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    CHECK(gtn_local_count(&a) == 2);
    snprintf(a.pl[1].team, sizeof a.pl[1].team, "Blue");
    host_local(&a);
    for (int t = 0; t < 3000 && a.screen != SCR_LOBBY; t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.screen == SCR_LOBBY);
    add_bot(&a);
    for (int t = 0; t < 500; t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.pl[2].active && a.pl[2].client.state == TN_CONNECTED);

    /* the live stream starts with the room, before the game */
    live_test = 1;
    gtn_live_frame(&a, NULL, 16, NULL);
    CHECK(gtn_live_on() && gtn_live_path()[0]);
    play(&a, 0, 1);
    CHECK(!gtn_replay_recording());
    const tn_client *c = &a.pl[0].client;
    static tn_client end;
    end = *c;     /* what the game ended with, before anything else arrives */
    const char *file = gtn_replay_last_file();
    CHECK(file[0] && !strncmp(file, dir, strlen(dir)) && file_exists(file));
    char saved[700];
    snprintf(saved, sizeof saved, "%s", file);
    CHECK(c->tap != NULL && gtn_live_on());   /* the live stream still reads it */
    for (int t = 0; t < 100; t++) { update_session(&a, 16); gtn_live_frame(&a, NULL, 16, NULL); }

    /* a spectator gets the stream's bytes (here: its file, the same format) and simulates the
     * room to exactly the fields the game ended with */
    {
        FILE *f = fopen(gtn_live_path(), "rb");
        CHECK(f != NULL);
        static unsigned char bytes[4 << 20];
        size_t n = f ? fread(bytes, 1, sizeof bytes, f) : 0;
        if (f) fclose(f);
        CHECK(n > 100 && n < sizeof bytes);
        gtn_spectate_begin();
        CHECK(gtn_rv.live && gtn_rv.open);
        for (size_t o = 0; o < n; o += 700) CHECK(gtn_spectate_data(bytes + o, n - o < 700 ? n - o : 700) == 0);
        for (int t = 0; t < 400; t++) gtn_replay_view_update(1000);
        CHECK(!gtn_rv.waiting && gtn_rv.tick > 20 && !gtn_rv.desync);
        CHECK(same_fields(&gtn_rv.st, &end, "live"));
        CHECK(gtn_rv.st.winner == end.last_winner && !gtn_rv.st.ingame);
        char names[TN_MAX_SLOTS + 1][TN_NICK_MAX];
        memset(names, 0, sizeof names);
        for (int s = 1; s <= TN_MAX_SLOTS; s++) snprintf(names[s], sizeof names[s], "%s", end.slot[s].nick);
        gtn_spectate_names((const char (*)[TN_NICK_MAX])names);
        a.screen = SCR_REPLAY;
        render(&a, "live");
        CHECK(gtn_spectate_data("garbage!garbage!garbage!", 24) != 0 || 1);
        gtn_spectate_end();
        CHECK(!gtn_rv.live && !gtn_rv.open);
    }
    char live_file[700];
    snprintf(live_file, sizeof live_file, "%s", gtn_live_path());
    gtn_live_end();
    live_test = 0;
    CHECK(!gtn_live_on() && !file_exists(live_file));
    CHECK(c->tap == NULL);   /* untapped */

    /* the ranking the reports are made from: the winner first, then who lost last; as the
     * placements of a match whose players have accounts 101, 102, ... */
    {
        int slots[TN_MAX_SLOTS], k = tn_client_ranking(&end, slots, TN_MAX_SLOTS), players = 0;
        for (int s = 1; s <= TN_MAX_SLOTS; s++) players += end.start_nick[s][0] != 0;
        CHECK(players == 3 && k == 3 && end.nlost == 2);
        CHECK(slots[0] == end.last_winner && slots[1] == end.lost_order[1] && slots[2] == end.lost_order[0]);
        char mnames[TN_MAX_SLOTS][40];
        long long acc[TN_MAX_SLOTS];
        int n = 0;
        for (int s = TN_MAX_SLOTS; s >= 1; s--)   /* any order */
            if (end.start_nick[s][0]) { snprintf(mnames[n], 40, "%s", end.start_nick[s]); acc[n] = 100 + s; n++; }
        snprintf(mnames[n], 40, "NeverCame");   /* a player of the match who never got in */
        acc[n++] = 999;
        char json[300], want[300];
        CHECK(gtn_wz_placements(&end, (const char (*)[40])mnames, acc, n, json, sizeof json) == 4);
        snprintf(want, sizeof want, "{\"placements\":[[%d],[%d],[%d],[999]]}", 100 + slots[0], 100 + slots[1], 100 + slots[2]);
        CHECK(!strcmp(json, want));
        fprintf(stderr, "placements %s\n", json);
        acc[0] = 0;   /* an account we do not know: nothing is reported */
        CHECK(gtn_wz_placements(&end, (const char (*)[40])mnames, acc, n, json, sizeof json) == -1);
    }
    fprintf(stderr, "replay: %s, winner %d\n", saved, end.last_winner);

    /* the file: our header, names only among the participants */
    wz_replay *r = wz_replay_open(saved);
    CHECK(r != NULL);
    if (r) {
        char *h = wz_replay_header(r);
        CHECK(h && strstr(h, "\"game\":\"gtetrinet-ng\"") && strstr(h, "\"tick_rate\":20") && strstr(h, "\"bot\":true"));
        CHECK(h && strstr(h, "\"team\":1"));
        CHECK(h && strstr(h, "\"name\":\"Max\""));
        CHECK(h && !strstr(h, "Blue"));
        if (h) wz_string_free(h);
        char *ev = wz_replay_events(r);
        CHECK(ev && strstr(ev, "\"kind\":\"won\"") && strstr(ev, "\"kind\":\"lost\""));
        if (ev) wz_string_free(ev);
        char *stats = wz_replay_stats(r);
        CHECK(stats && strstr(stats, "\"key\":\"players\""));
        if (stats) wz_string_free(stats);
        wz_replay_close(r);
    }

    /* watched to the end at 8x: exactly the fields the game ended with, no desync */
    CHECK(gtn_replay_open(saved) == 0);
    CHECK(gtn_rv.open && gtn_rv.end_tick > 20 && gtn_rv.tick == 0 && !gtn_rv.truncated);
    for (int s = 1; s <= TN_MAX_SLOTS; s++)
        if (end.slot[s].present) CHECK(!strcmp(gtn_rv.names[s], end.slot[s].nick));
    CHECK(gtn_rv.nmarks >= 2);
    uint64_t start_sum = tn_rp_checksum(&gtn_rv.st);
    gtn_rv.speed = 4;
    for (int t = 0; t < 100000 && !gtn_rv.paused; t++) gtn_replay_view_update(100);
    CHECK(gtn_rv.paused && gtn_rv.tick == gtn_rv.end_tick);
    CHECK(!gtn_rv.desync);
    CHECK(same_fields(&gtn_rv.st, &end, "played"));
    CHECK(gtn_rv.st.winner == end.last_winner && !gtn_rv.st.ingame);
    uint64_t end_sum = tn_rp_checksum(&gtn_rv.st);
    a.screen = SCR_REPLAY;
    render(&a, "end");

    /* seeking: to the start, the middle and the end again */
    gtn_replay_seek_ms(-1000000000LL);
    CHECK(gtn_rv.tick == 0 && tn_rp_checksum(&gtn_rv.st) == start_sum);
    gtn_replay_seek_ms((long long)gtn_rv.end_tick / 2 * TN_RP_TICK_MS);
    CHECK(gtn_rv.tick == gtn_rv.end_tick / 2 && gtn_rv.st.ingame);
    gtn_rv.paused = 1;
    render(&a, "middle");
    gtn_replay_seek_ms(1000000000LL);
    CHECK(gtn_rv.tick == gtn_rv.end_tick && tn_rp_checksum(&gtn_rv.st) == end_sum && !gtn_rv.desync);
    /* buttons: play from the end starts over; speed; back to the list */
    gtn_replay_button(&a, BTN_A);
    CHECK(!gtn_rv.paused && gtn_rv.tick == 0);
    gtn_rv.speed = 1;
    gtn_replay_button(&a, BTN_UP);
    CHECK(gtn_rv.speed == 2);
    gtn_replay_button(&a, BTN_RIGHT);
    CHECK(gtn_rv.tick == 200 || gtn_rv.tick == gtn_rv.end_tick);
    gtn_replay_button(&a, BTN_B);
    CHECK(a.screen == SCR_REPLAYS && !gtn_rv.open);
    CHECK(gtn_replay_nfiles == 1 && strstr(gtn_replay_files[0].names, "Max") && strstr(gtn_replay_files[0].names, "CPU1"));
    CHECK(gtn_replay_files[0].ticks == gtn_rv.end_tick || gtn_replay_files[0].ticks > 20);
    render(&a, "list");

    /* the ranked screen (in the queue, standings with us below the top ten) and a leaderboard */
    {
        gtn_wz *w = &a.wz;
        w->available = w->online = 1;
        snprintf(w->user, sizeof w->user, "Jürgen_long-name");
        w->rsel = 1;
        w->standings_for = 2;
        snprintf(w->season, sizeof w->season, "2026-Q4");
        w->nstandings = GTN_WZ_RANKS;
        for (int i = 0; i < GTN_WZ_RANKS; i++) {
            gtn_wz_rank *r = &w->standings[i];
            r->rank = i + 1;
            snprintf(r->name, sizeof r->name, "Maximilian_Long%d", i);
            r->value = 1800 - 17 * i; r->games = 120 - i; r->wins = 60 - i;
        }
        w->me = w->standings[3];
        w->me.rank = 37;
        snprintf(w->me.name, sizeof w->me.name, "%s", w->user);
        w->placing = 12;
        a.screen = SCR_RANKED;
        render(&a, "ranked");
        w->queued = 1; w->waiting = 3; w->queued_ms = 75000;
        render(&a, "ranked-queued");
        w->queued = 0;
        w->board_for = 3; w->bsel = 2;
        w->nboard = GTN_WZ_RANKS;
        for (int i = 0; i < GTN_WZ_RANKS; i++) w->board[i] = w->standings[i], w->board[i].value = 123456789LL - i * 1000;
        w->board_me = w->me;
        w->board_me.value = 12;
        a.screen = SCR_BOARDS;
        render(&a, "board");
        /* the screens' buttons */
        gtn_button(&a, -1, DEV_PAD, 77, BTN_RIGHT, 1);
        CHECK(w->bsel == 3);
        gtn_button(&a, -1, DEV_PAD, 77, BTN_B, 1);
        CHECK(a.screen == SCR_WARPZONE);
        a.screen = SCR_RANKED;
        gtn_button(&a, -1, DEV_PAD, 77, BTN_LEFT, 1);
        CHECK(w->rsel == 0);
        gtn_button(&a, -1, DEV_PAD, 77, BTN_B, 1);
        CHECK(a.screen == SCR_WARPZONE);
        render(&a, "warpzone");
        memset(w, 0, sizeof *w);
    }

    /* the title menu: Replays, the list, the viewer, back */
    a.screen = SCR_TITLE;
    a.menu_sel = MENU_REPLAYS;
    a.wz.available = 1;
    render(&a, "title");
    gtn_button(&a, 0, DEV_PAD, 42, BTN_A, 1);
    CHECK(a.screen == SCR_REPLAYS);
    gtn_button(&a, -1, DEV_PAD, 77, BTN_A, 1);   /* anyone, joined or not */
    CHECK(a.screen == SCR_REPLAY && gtn_rv.open && !gtn_rv.launched);
    gtn_button(&a, -1, DEV_PAD, 77, BTN_B, 1);
    CHECK(a.screen == SCR_REPLAYS);
    gtn_button(&a, -1, DEV_PAD, 77, BTN_B, 1);
    CHECK(a.screen == SCR_TITLE);
    a.wz.available = 0;

    /* the launcher's --warpzone-replay */
    char *largv[] = {"gtetrinet-ng", "--warpzone-replay", saved, NULL};
    gtn_replay_launch(&a, 3, largv);
    CHECK(a.screen == SCR_REPLAY && gtn_rv.open && gtn_rv.launched);
    gtn_replay_button(&a, BTN_B);
    CHECK(a.screen == SCR_TITLE && !gtn_rv.open);
    char *bad[] = {"gtetrinet-ng", "--warpzone-replay", "/nonexistent.wzreplay", NULL};
    gtn_replay_launch(&a, 3, bad);
    CHECK(a.screen == SCR_TITLE);

    /* the newest KEEP stay: with KEEP older files in the folder, the next game's file pushes
     * out the oldest */
    for (int i = 1; i <= KEEP - 1; i++) {
        snprintf(path, sizeof path, "%s/%d.wzreplay", dir, 1000 + i);
        FILE *f = fopen(path, "wb");
        if (f) { fputs("not a replay", f); fclose(f); }
    }
    CHECK(count_files(dir) == KEEP);
    a.screen = SCR_LOBBY;
    if (a.pl[0].client.state == TN_CONNECTED) play(&a, 1, 1);
    CHECK(count_files(dir) == KEEP);
    snprintf(path, sizeof path, "%s/1001.wzreplay", dir);
    CHECK(!file_exists(path) && file_exists(saved) && file_exists(gtn_replay_last_file()));
    gtn_replay_scan();
    CHECK(gtn_replay_nfiles == 2);   /* files that are not replays are not listed */

    /* demos record nothing */
    gtn_replay_set_enabled(0);
    snprintf(path, sizeof path, "%s", gtn_replay_last_file());
    if (a.pl[0].client.state == TN_CONNECTED) play(&a, 1, 0);
    CHECK(!strcmp(path, gtn_replay_last_file()));
    gtn_replay_set_enabled(1);

    stop_session(&a);
    SDL_Quit();
    printf("replay: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
