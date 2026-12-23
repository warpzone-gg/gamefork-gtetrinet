/* SPDX-License-Identifier: GPL-2.0-or-later
 * Warpzone friends against the stand-in libwarpzone (tests/fake_warpzone.c with
 * GTN_FAKE_WZ_FRIENDS=1): presence set when signed in; the Friends screen lists requests, friends
 * (online first) and our friend code; a request is accepted, a friend asked by name and by code
 * (a wrong code says so), one removed and one blocked and unblocked only on a second press, a
 * request arriving and a friend's presence show at once; friends' rooms come first in the room
 * list and A on a friend with a room joins it; a room for friends only is hosted without a code.
 * The stand-in sends rooms and friend lists in the server's own key order (seen live on 0.3.36:
 * a room starts with its nested "audience", not with "id"; 0.1.30 and older found no rooms).
 * The keys are the real keyboard events; the server is the stand-in, not Warpzone. */
#define SDL_MAIN_HANDLED
#define main gtn_app_entry
#include "../src/app/main.c"
#undef main

static const char *pref_path;
static char *test_pref_path(const char *org, const char *app) { (void)org; (void)app; return SDL_strdup(pref_path); }
#define SDL_GetPrefPath test_pref_path
#include "../src/app/settings.c"
#undef SDL_GetPrefPath

const char *gtn_fake_presence(void);
const char *gtn_fake_host_options(void);
void gtn_fake_friend_request(const char *name, long long id);
void gtn_fake_friend_presence(const char *name, int online, const char *game);

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #c); } } while (0)

static void key(gtn_app *a, SDL_Keycode code)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = code;
    gtn_input_event(a, &e);
    e.type = SDL_KEYUP;
    gtn_input_event(a, &e);
}

static void text(gtn_app *a, const char *t)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_TEXTINPUT;
    snprintf(e.text.text, sizeof e.text.text, "%s", t);
    gtn_input_event(a, &e);
}

static void run(gtn_app *a, int ms)
{
    for (int t = 0; t < ms; t += 2) { update_session(a, 2); gtn_wz_update(a); SDL_Delay(1); }
}

static int find(const gtn_app *a, const char *name)
{
    for (int i = 0; i < a->wz.nfriends; i++) if (!strcmp(a->wz.friends[i].name, name)) return i;
    return -1;
}

static int kind_of(const gtn_app *a, const char *name)
{
    int i = find(a, name);
    return i < 0 ? -1 : a->wz.friends[i].kind;
}

/* moves the friends-screen selection onto a name with the arrow keys */
static void select_friend(gtn_app *a, const char *name)
{
    int want = find(a, name) + 2;
    for (int k = 0; k < 60 && a->wz.fsel != want; k++) key(a, SDLK_DOWN);
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    pref_path = argv[1];
    static gtn_app a;
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_EVENTS) == 0);
    CHECK(tn_net_init() == 0);
    gtn_settings_load(&a.settings);
    snprintf(a.settings.nick, sizeof a.settings.nick, "Max");
    a.screen = SCR_TITLE;
    a.link_who = -1;
    char *args[] = {"gtetrinet-ng", NULL};
    gtn_wz_init(&a, 1, args);
    CHECK(a.wz.available);
    run(&a, 100);
    CHECK(a.wz.online && !strcmp(a.wz.user, "fakeplayer"));
    CHECK(!strcmp(gtn_fake_presence(), "gtetrinet-ng"));   /* friends see that we play TetriNET */
    CHECK(a.wz.friends_listed && a.wz.nfriends == 3);
    /* requests first, then friends online before offline ones */
    CHECK(kind_of(&a, "bea") == GTN_FRIEND_INCOMING && find(&a, "bea") == 0);
    CHECK(find(&a, "cem") == 1 && a.wz.friends[1].online && !strcmp(a.wz.friends[1].game, "gtetrinet-ng"));
    CHECK(find(&a, "dana") == 2 && !a.wz.friends[2].online);

    /* the Warpzone screen: the friend's room comes first, marked as friends-only */
    open_warpzone(&a);
    run(&a, 50);
    CHECK(a.wz.nrooms == 2 && !strcmp(a.wz.rooms[0].id, "cemroom") && a.wz.rooms[0].friends && !strcmp(a.wz.rooms[0].host, "cem"));
    CHECK(!a.wz.rooms[1].friends && !strcmp(a.wz.rooms[1].host, "zed"));
    /* the server's key order (nested "audience" first, a "name" inside "metadata") is read right */
    CHECK(!strcmp(a.wz.rooms[0].name, "cem's FFA") && !strcmp(a.wz.rooms[1].name, "Fake room"));
    CHECK(a.wz.rooms[0].players == 2 && a.wz.rooms[0].max == 8 && !strcmp(a.wz.rooms[1].id, "fakeroom"));
    CHECK(gtn_wz_friend_room(&a, "cem") == 0 && gtn_wz_friend_room(&a, "dana") < 0);

    /* Down three times, Enter: Friends; our own friend code arrives from the worker */
    for (int k = 0; k < 3; k++) key(&a, SDLK_DOWN);
    CHECK(a.wz.sel == 3);
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_FRIENDS && a.wz.fsel == 0);
    run(&a, 300);
    CHECK(!strcmp(a.wz.friend_code, "MYCODE7K2PQ7"));

    /* accept bea's request: A on her row */
    select_friend(&a, "bea");
    key(&a, SDLK_RETURN);
    run(&a, 300);
    CHECK(kind_of(&a, "bea") == GTN_FRIEND);
    CHECK(strstr(a.status, "bea") != NULL);

    /* ask somebody by name: row 0, the name, Enter */
    while (a.wz.fsel != 0) key(&a, SDLK_UP);
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_ONLINE && a.wz.entering_friend == 1);
    text(&a, "eli");
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_FRIENDS && !a.wz.entering_friend);
    run(&a, 300);
    CHECK(kind_of(&a, "eli") == GTN_FRIEND_OUTGOING);
    CHECK(strstr(a.status, "eli") != NULL);

    /* by friend code: a wrong one says so, the right one asks finn */
    key(&a, SDLK_DOWN);
    CHECK(a.wz.fsel == 1);
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_ONLINE && a.wz.entering_friend == 2);
    text(&a, "WRONGCODE");
    key(&a, SDLK_RETURN);
    run(&a, 300);
    CHECK(strstr(a.status, "no such friend code") != NULL);
    key(&a, SDLK_RETURN);
    text(&a, "FINNFINNFINN");
    key(&a, SDLK_RETURN);
    run(&a, 300);
    CHECK(kind_of(&a, "finn") == GTN_FRIEND_OUTGOING);
    /* Esc on the typing screen goes back to Friends, nothing asked */
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_ONLINE);
    key(&a, SDLK_ESCAPE);
    CHECK(a.screen == SCR_FRIENDS && !a.wz.entering_friend);

    /* dana comes online: shown at once */
    gtn_fake_friend_presence("dana", 1, "some-other-game");
    run(&a, 50);
    CHECK(find(&a, "dana") >= 0 && a.wz.friends[find(&a, "dana")].online);
    CHECK(!strcmp(a.wz.friends[find(&a, "dana")].game, "some-other-game"));

    /* remove dana: the first S only asks, the second removes */
    select_friend(&a, "dana");
    key(&a, SDLK_s);
    CHECK(a.wz.fconfirm && a.wz.fconfirm_btn == 'X');
    run(&a, 200);
    CHECK(kind_of(&a, "dana") == GTN_FRIEND);
    select_friend(&a, "dana");
    key(&a, SDLK_s);
    run(&a, 300);
    CHECK(find(&a, "dana") < 0);
    /* moving away forgets a half-made choice */
    select_friend(&a, "bea");
    key(&a, SDLK_s);
    CHECK(a.wz.fconfirm);
    key(&a, SDLK_DOWN);
    CHECK(!a.wz.fconfirm);

    /* block eli (N twice), then unblock (S twice) */
    select_friend(&a, "eli");
    key(&a, SDLK_n);
    key(&a, SDLK_n);
    run(&a, 300);
    CHECK(kind_of(&a, "eli") == GTN_FRIEND_BLOCKED);
    select_friend(&a, "eli");
    key(&a, SDLK_n);   /* blocking a blocked account does nothing */
    CHECK(!a.wz.fconfirm);
    key(&a, SDLK_s);
    key(&a, SDLK_s);
    run(&a, 300);
    CHECK(find(&a, "eli") < 0);

    /* a request arriving while the screen is open */
    gtn_fake_friend_request("gus", 42);
    run(&a, 200);
    CHECK(kind_of(&a, "gus") == GTN_FRIEND_INCOMING && strstr(a.status, "gus") != NULL);
    /* declining needs no second press */
    select_friend(&a, "gus");
    key(&a, SDLK_s);
    run(&a, 300);
    CHECK(find(&a, "gus") < 0);

    /* A on a friend without a room says so; on cem it joins cem's friends-only room */
    select_friend(&a, "bea");
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_FRIENDS && strstr(a.status, "bea") != NULL && !a.wz.in_room);
    select_friend(&a, "cem");
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_WARPZONE && a.wz.in_room && !a.wz.hosting);
    CHECK(gtn_local_count(&a) == 1);   /* the keyboard player goes along */
    run(&a, 300);                      /* nobody listens in this test: the join fails */
    CHECK(!a.wz.in_room);

    /* B goes back; a room for friends only: hosted with visibility friends, and no code shown */
    key(&a, SDLK_ESCAPE);
    CHECK(a.screen == SCR_TITLE);
    open_warpzone(&a);
    run(&a, 50);
    key(&a, SDLK_DOWN);
    CHECK(a.wz.sel == 1);
    key(&a, SDLK_RETURN);
    run(&a, 200);
    CHECK(a.hosting && a.wz.hosting && a.wz.friends_only);
    CHECK(strstr(gtn_fake_host_options(), "\"visibility\": \"friends\"") != NULL);
    gtn_wz_leave(&a);
    stop_session(&a);

    gtn_wz_quit(&a);
    SDL_Quit();
    fprintf(stderr, "friends: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
