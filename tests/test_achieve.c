/* SPDX-License-Identifier: GPL-2.0-or-later
 * Achievements: the rules (gtn_ach_check), the descriptor's [[achievements]] against the game's
 * table and translations, a real TCP game in which the winner, the loser and a guest earn what
 * they should, the toast and the seat screen drawn in six languages without cut text. */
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

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #c); } } while (0)

/* what the game unlocked, as Warpzone would get it */
static char got[64][2][40];
static int ngot;
static int hook(const char *acc, const char *id)
{
    for (int i = 0; i < ngot; i++) if (!strcmp(got[i][0], acc) && !strcmp(got[i][1], id)) return 0;
    if (ngot < 64) { snprintf(got[ngot][0], 40, "%s", acc); snprintf(got[ngot][1], 40, "%s", id); ngot++; }
    return 1;
}
static int has(const char *acc, const char *id)
{
    for (int i = 0; i < ngot; i++) if (!strcmp(got[i][0], acc) && !strcmp(got[i][1], id)) return 1;
    return 0;
}
static int count(const char *acc)
{
    int n = 0;
    for (int i = 0; i < ngot; i++) n += !strcmp(got[i][0], acc);
    return n;
}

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

#define BIT(x) (1u << (x))

static void rules(void)
{
    gtn_ach_game g;
    memset(&g, 0, sizeof g);
    tn_events ev;
    memset(&ev, 0, sizeof ev);
    g.players = 2;
    CHECK(gtn_ach_check(&g, &ev, 0, 0, 0, 0) == 0);
    /* during the game: a four-line clear, a special, Immunity, 50 lines */
    ev.clears = 1; ev.last_clear = 3;
    CHECK(gtn_ach_check(&g, &ev, 3, 0, 0, 0) == 0);
    ev.clears = 2; ev.last_clear = 4;
    CHECK(gtn_ach_check(&g, &ev, 7, 0, 0, 0) == BIT(ACH_TETRIS));
    g.ev0 = ev;   /* clears before the game started do not count */
    CHECK(gtn_ach_check(&g, &ev, 0, 0, 0, 0) == 0);
    ev.specials = 1; ev.blocked = 1;
    CHECK(gtn_ach_check(&g, &ev, 49, 0, 0, 0) == (BIT(ACH_SPECIAL) | BIT(ACH_IMMUNE)));
    CHECK(gtn_ach_check(&g, &g.ev0, 50, 0, 0, 0) == BIT(ACH_LINES_50));
    /* the end: lost, won, alone */
    memset(&g, 0, sizeof g); memset(&ev, 0, sizeof ev);
    g.players = 2;
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 0, 0) == BIT(ACH_FIRST_GAME));
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 1, 1) == (BIT(ACH_FIRST_GAME) | BIT(ACH_FIRST_WIN)));
    g.players = 1;   /* a solo game has no winner to be */
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 1, 1) == BIT(ACH_FIRST_GAME));
    /* won under fire (five hits in this game), with six players, a Hard bot, a teammate */
    g.players = 6; g.hard_bot = 1; g.teammates = 1; g.ev0.hits = 3; ev.hits = 7;
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 1, 2) == (BIT(ACH_FIRST_GAME) | BIT(ACH_FIRST_WIN) | BIT(ACH_FULL_HOUSE) | BIT(ACH_MACHINE) | BIT(ACH_TEAM_WIN)));
    ev.hits = 8;
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 1, 2) & BIT(ACH_UNDER_FIRE));
    CHECK(!(gtn_ach_check(&g, &ev, 0, 1, 0, 2) & (BIT(ACH_UNDER_FIRE) | BIT(ACH_FULL_HOUSE) | BIT(ACH_MACHINE) | BIT(ACH_TEAM_WIN))));
    /* ten wins counted, four people here */
    memset(&g, 0, sizeof g); memset(&ev, 0, sizeof ev);
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 0, 9) == BIT(ACH_FIRST_GAME));
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 0, 10) & BIT(ACH_TEN_WINS));
    g.couch = 3;
    CHECK(!(gtn_ach_check(&g, &ev, 0, 1, 0, 0) & BIT(ACH_COUCH)));
    g.couch = 4;
    CHECK(gtn_ach_check(&g, &ev, 0, 1, 0, 0) & BIT(ACH_COUCH));
    CHECK(!(gtn_ach_check(&g, &ev, 0, 0, 0, 0) & BIT(ACH_COUCH)));
}

/* the descriptor lists the same ids, points, scopes, names and descriptions in six languages */
static void descriptor(const char *path)
{
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) return;
    static char t[65536];
    size_t n = fread(t, 1, sizeof t - 1, f);
    t[n] = 0;
    fclose(f);
    CHECK(strstr(t, "achievements = true") != NULL);
    int blocks = 0;
    for (const char *p = t; (p = strstr(p, "[[achievements]]")); p++) blocks++;
    CHECK(blocks == ACH_COUNT);
    for (int k = 0; k < ACH_COUNT; k++) {
        const gtn_ach_def *d = &gtn_ach_defs[k];
        char want[600];
        CHECK(strlen(d->id) <= 32 && strlen(d->icon) == 16);
        snprintf(want, sizeof want, "[[achievements]]\nid = \"%s\"\npoints = %d\n", d->id, d->points);
        const char *b = strstr(t, want);
        CHECK(b != NULL);
        if (!b) { fprintf(stderr, "descriptor: %s\n", d->id); continue; }
        const char *e = strstr(b + 1, "[[achievements]]");
        size_t len = e ? (size_t)(e - b) : strlen(b);
        char blk[4096];
        snprintf(blk, sizeof blk, "%.*s", (int)(len < sizeof blk - 1 ? len : sizeof blk - 1), b);
        int grouped = strstr(blk, "scope = \"group\"") != NULL;
        CHECK(grouped == !strcmp(d->scope, "group"));
        for (int l = 0; l < GTN_LANG_COUNT; l++) {
            gtn_lang_set((enum gtn_lang)l);
            const char *code = gtn_lang_code(l + 1);
            const char *q = l == GTN_LANG_ZH ? "\"" : "";
            const char *name = gtn_tr(d->name), *desc = gtn_tr(d->desc);
            CHECK(l == GTN_LANG_EN || strcmp(name, d->name) || l == GTN_LANG_DE);   /* translated */
            CHECK(l == GTN_LANG_EN || strcmp(desc, d->desc));
            snprintf(want, sizeof want, "%s%s%s = \"%s\"", q, code, q, name);
            const char *nl = strstr(blk, "\nname = {"), *dl = strstr(blk, "\ndescription = {");
            CHECK(nl && dl);
            if (!nl || !dl) continue;
            char line[1500];
            snprintf(line, sizeof line, "%.*s", (int)(strchr(nl + 1, '\n') - nl), nl);
            if (!strstr(line, want)) fprintf(stderr, "descriptor %s name: %s\n", d->id, want);
            CHECK(strstr(line, want) != NULL);
            snprintf(want, sizeof want, "%s%s%s = \"%s\"", q, code, q, desc);
            snprintf(line, sizeof line, "%.*s", (int)(strchr(dl + 1, '\n') - dl), dl);
            if (!strstr(line, want)) fprintf(stderr, "descriptor %s description: %s\n", d->id, want);
            CHECK(strstr(line, want) != NULL);
        }
        gtn_lang_set(GTN_LANG_EN);
    }
}

/* the seat screen (Achievements row and icons) and a toast over the game, without cut text */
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
                snprintf(path, sizeof path, "%sachieve-%s-%s-%d.bmp", pref_path, tag, gtn_lang_code(lang + 1), a->w);
                CHECK(SDL_SaveBMP(surface, path) == 0);
                gtn_render_quit(); SDL_DestroyRenderer(a->ren);
            }
            SDL_FreeSurface(surface);
        }
    }
    gtn_lang_set(GTN_LANG_EN);
    a->ren = NULL;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    pref_path = argv[1];
    static gtn_app a;
    char path[1200];
    snprintf(path, sizeof path, "%ssettings.ini", pref_path);
    remove(path);
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_EVENTS) == 0);
    CHECK(tn_net_init() == 0);
    gtn_ach_hook = hook;

    rules();
    descriptor(argv[2]);

    /* scripted runs (--demo, --art) earn nothing */
    gtn_ach_set_enabled(0);
    CHECK(gtn_ach_unlock("acc-a", "Max", ACH_TETRIS) == 0 && ngot == 0);
    gtn_ach_set_enabled(1);
    CHECK(gtn_ach_unlock("", "Guest", ACH_TETRIS) == 0 && ngot == 0);

    gtn_settings_load(&a.settings);
    snprintf(a.settings.nick, sizeof a.settings.nick, "Max");
    snprintf(a.settings.last_version, sizeof a.settings.last_version, "fixture");
    a.settings.bot_level = TN_BOT_EASY;
    a.screen = SCR_TITLE;

    /* three people: two on accounts, one guest */
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    tap(&a, 44, SDL_CONTROLLER_BUTTON_A);
    CHECK(gtn_local_count(&a) == 3);
    snprintf(a.pl[0].account, sizeof a.pl[0].account, "acc-a");
    snprintf(a.pl[1].account, sizeof a.pl[1].account, "acc-b");

    /* the seat screen with the Achievements row, before anything is earned and for a guest */
    open_seat(&a, 0);
    CHECK(a.screen == SCR_SEAT);
    for (int i = 0; i < 3; i++) gtn_button(&a, 0, DEV_PAD, 42, BTN_DOWN, 1);
    CHECK(a.seat_row == SEAT_ACH);
    gtn_button(&a, 0, DEV_PAD, 42, BTN_LEFT, 1);
    CHECK(a.seat_ach == ACH_COUNT - 1);
    gtn_button(&a, 0, DEV_PAD, 42, BTN_RIGHT, 1);
    gtn_button(&a, 0, DEV_PAD, 42, BTN_RIGHT, 1);
    CHECK(a.seat_ach == 1);
    render(&a, "seat-none");
    a.seat_who = 2;
    render(&a, "seat-guest");
    a.seat_who = 0;
    gtn_button(&a, 0, DEV_PAD, 42, BTN_B, 1);
    CHECK(a.screen == SCR_TITLE);

    /* a local game: seat 1 plays well (a computer brain on its client), seats 2 and 3 idle */
    host_local(&a);
    for (int t = 0; t < 3000 && a.screen != SCR_LOBBY; t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.screen == SCR_LOBBY);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    for (int t = 0; t < 3000 && (a.screen != SCR_GAME || !all_playing(&a)); t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.screen == SCR_GAME);
    if (a.screen == SCR_GAME && !a.pl[0].ach.on) gtn_ach_game_start(&a);   /* seats that came in after the screen changed */
    CHECK(a.pl[0].ach.on && a.pl[1].ach.on && !a.pl[2].ach.on);
    CHECK(a.pl[0].ach.players == 3 && a.pl[0].ach.couch == 3 && !a.pl[0].ach.hard_bot);
    tn_bot brain;
    tn_bot_init_level(&brain, TN_BOT_HARD, 7);
    for (int t = 0; t < 20000 && a.screen == SCR_GAME; t++) {
        tn_bot_update(&brain, &a.pl[0].client, 16);
        update_session(&a, 16);
        gtn_ach_tick(16);
        SDL_Delay(1);
    }
    CHECK(a.screen == SCR_LOBBY);
    CHECK(a.pl[0].client.ev.wins == 1);
    fprintf(stderr, "achieve: %d unlocks, seat 1 %u clears %u specials\n", ngot, a.pl[0].client.ev.clears, a.pl[0].client.ev.specials);
    CHECK(has("acc-a", "first-game") && has("acc-a", "first-win"));
    CHECK(has("acc-b", "first-game") && !has("acc-b", "first-win"));
    CHECK(!has("acc-a", "couch-party") && !has("acc-a", "machine-breaker") && !has("acc-a", "full-house"));
    CHECK(count("acc-a") + count("acc-b") == ngot);   /* the guest earned nothing */
    CHECK(!a.pl[0].ach.on && !a.pl[1].ach.on);
    /* what this run unlocked shows on the seat screen; the toasts were queued and shown */
    unsigned m = gtn_ach_earned("acc-a");
    CHECK((m & BIT(ACH_FIRST_GAME)) && (m & BIT(ACH_FIRST_WIN)) && !(m & BIT(ACH_TEN_WINS)));

    /* a second game: nothing is shown twice, a seat the computer took over earns nothing */
    int before = ngot;
    gtn_ach_toasts_clear();
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    for (int t = 0; t < 3000 && (a.screen != SCR_GAME || !all_playing(&a)); t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.screen == SCR_GAME);
    if (a.screen == SCR_GAME && !a.pl[0].ach.on) gtn_ach_game_start(&a);
    snprintf(a.pl[1].account, sizeof a.pl[1].account, "acc-c");   /* a fresh account: nothing earned yet */
    a.pl[1].ctl = CTL_AI;
    tn_bot_init_level(&a.pl[1].bot, TN_BOT_EASY, 3);
    for (int t = 0; t < 30000 && a.screen == SCR_GAME; t++) {
        tn_bot_update(&brain, &a.pl[0].client, 16);
        update_session(&a, 16);
        SDL_Delay(1);
    }
    CHECK(a.screen == SCR_LOBBY);
    CHECK(count("acc-c") == 0);
    for (int i = before; i < ngot; i++) CHECK(!strcmp(got[i][0], "acc-a"));
    CHECK(gtn_ach_toasts_pending() == ngot - before);

    /* the toast over the lobby and the seat screen with achievements, six languages */
    gtn_ach_toasts_clear();
    gtn_ach_unlock("acc-a", "Max", ACH_UNDER_FIRE);
    CHECK(gtn_ach_toast_current() && gtn_ach_toast_current()->ach == ACH_UNDER_FIRE);
    a.screen = SCR_LOBBY;
    render(&a, "toast");
    a.screen = SCR_SEAT;
    a.seat_who = 0;
    a.seat_ach = ACH_FIRST_WIN;
    render(&a, "seat-some");
    for (int t = 0; t < 5000; t += 16) gtn_ach_tick(16);
    CHECK(gtn_ach_toast_current() == NULL);

    stop_session(&a);
    SDL_Quit();
    printf("achieve: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
