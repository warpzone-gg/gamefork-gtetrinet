/* SPDX-License-Identifier: GPL-2.0-or-later
 * The Warpzone baseline against the real libwarpzone (offline: a temporary WARPZONE_HOME and a
 * server nobody answers on): an account per seat with its team and progress, the player setup
 * screen, the pause (warp) menu with computer and idle seats, controllers lost and taken over,
 * late joiners, the warp state of a player set, glyph hints and the upload question on quit. */
#define SDL_MAIN_HANDLED
#define main gtn_app_entry
#include "../src/app/main.c"
#undef main

static const char *pref_path;
static char *test_pref_path(const char *org, const char *app) { (void)org; (void)app; return SDL_strdup(pref_path); }
#define SDL_GetPrefPath test_pref_path
#include "../src/app/settings.c"
#undef SDL_GetPrefPath

#include "warpzone.h"
#include <sys/stat.h>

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

static void unplug(gtn_app *a, int which)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_CONTROLLERDEVICEREMOVED;
    e.cdevice.which = which;
    gtn_input_event(a, &e);
}

static void run(gtn_app *a, int ms)
{
    for (int t = 0; t < ms; t += 2) { update_session(a, 2); gtn_sync_update(a); SDL_Delay(1); }
}

static int wait_screen(gtn_app *a, enum gtn_screen s)
{
    for (int t = 0; t < 4000 && a->screen != s; t++) { update_session(a, 2); SDL_Delay(1); }
    return a->screen == s;
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    pref_path = argv[1];
    static gtn_app a;
    char path[1200], rich[600];
    snprintf(path, sizeof path, "%ssettings.ini", pref_path);
    remove(path);
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_EVENTS) == 0);
    CHECK(tn_net_init() == 0);
    /* Save data per account: an older version's settings.ini (in the preference folder) goes to
     * the machine's current player, whose save folder holds the settings from now on. */
    FILE *legacy = fopen(path, "w");
    CHECK(legacy != NULL);
    if (legacy) { fputs("bots=hard\nnick=Max\n", legacy); fclose(legacy); }
    gtn_saves_begin(0, NULL);
    CHECK(!strcmp(gtn_saves_account(), "primary"));
    CHECK(strstr(gtn_settings_dir(), "/saves/") && strstr(gtn_settings_dir(), "/gtetrinet-ng/"));
    CHECK(strncmp(gtn_settings_dir(), pref_path, strlen(pref_path)) != 0);
    gtn_settings_load(&a.settings);
    CHECK(a.settings.bot_level == TN_BOT_HARD && !strcmp(a.settings.nick, "Max"));
    snprintf(rich, sizeof rich, "%slegacy-save", pref_path);
    struct stat sb;
    CHECK(stat(rich, &sb) != 0);                     /* the staging folder is gone again */
    snprintf(a.settings.nick, sizeof a.settings.nick, "Max");
    snprintf(a.settings.last_version, sizeof a.settings.last_version, "fixture");
    a.screen = SCR_TITLE;
    a.link_who = -1;

    /* Hints: the old texts become glyphs for pads and keycaps for keys. */
    gtn_hint_rich("A/Enter: join   Up/Down: menu   X/S: options   New pad A: join", rich, sizeof rich);
    CHECK(!strcmp(rich, "{south|key:enter}: join   {dpad-updown|key:up,key:down}: menu   {west|key:S}: options   New pad {south|key:enter}: join"));
    gtn_hint_rich("Hoch/Runter: wählen   B: zurück", rich, sizeof rich);
    CHECK(!strcmp(rich, "{dpad-updown|key:up,key:down}: wählen   {east|key:esc}: zurück"));
    gtn_hint_rich("Press a button on the controller", rich, sizeof rich);
    CHECK(!strcmp(rich, "Press a button on the controller"));
    char label[64], glyphs[64];
    gtn_menu_action(0, label, sizeof label, glyphs, sizeof glyphs);
    CHECK(!strcmp(label, "Resume") && !strcmp(glyphs, "{south|key:esc}"));
    gtn_menu_action(3, label, sizeof label, glyphs, sizeof glyphs);
    CHECK(!strcmp(label, "Players") && !strcmp(glyphs, "{rb|key:P}"));
    gtn_im_force(2);
    CHECK(gtn_im_hints() == 2);
    gtn_im_force(0);

    /* Accounts: this machine has its primary one; Warp is on the title menu, first. */
    CHECK(gtn_acc_available());
    int order[MENU_COUNT];
    CHECK(gtn_title_items(&a, order) >= 5 && order[0] == MENU_WARP);

    /* The first seat plays as the primary account, the second as a guest. */
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    CHECK(gtn_local_count(&a) == 2);
    CHECK(!strcmp(a.pl[0].account, "primary") && !strcmp(a.pl[0].nick, "Max"));
    CHECK(a.pl[1].account[0] == 0);

    /* Y opens the setup; the Account row skips the taken primary account, offers the link code
     * and a new account; A on New account names it. */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_Y);
    CHECK(a.screen == SCR_SEAT && a.seat_who == 1);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);   /* somebody else's controller does nothing */
    CHECK(a.seat_pick == -1);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    int cur, n = gtn_seat_choices(&a, 1, &cur);
    CHECK(n == 3 && cur == 1);                       /* the link code */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    gtn_seat_choices(&a, 1, &cur);
    CHECK(cur == 2);                                 /* new account */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.screen == SCR_NAME && a.name_new_account && a.entry[0] == 0);
    text(&a, "Nora");
    key(&a, SDLK_RETURN);
    CHECK(a.screen == SCR_SEAT);
    CHECK(a.pl[1].account[0] && strcmp(a.pl[1].account, "primary") && !strcmp(a.pl[1].nick, "Nora"));
    char nora[40];
    snprintf(nora, sizeof nora, "%s", a.pl[1].account);

    /* The team is stored with the account. */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    char team[16];
    gtn_acc_player_get(nora, team, sizeof team);
    CHECK(!strcmp(a.pl[1].team, "Red") && !strcmp(team, "Red"));
    /* cycling accounts applies at once: away to the link code and back */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_UP);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_UP);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    gtn_seat_choices(&a, 1, &cur);
    CHECK(cur == 3 || cur == 2);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(!strcmp(a.pl[1].account, nora));
    tap(&a, 43, SDL_CONTROLLER_BUTTON_B);
    CHECK(a.screen == SCR_TITLE);

    /* A seat that leaves and joins again gets the most recently used free account back. */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_B);
    CHECK(gtn_local_count(&a) == 1);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    CHECK(!strcmp(a.pl[1].account, nora) && !strcmp(a.pl[1].team, "Red") && !strcmp(a.pl[1].nick, "Nora"));

    /* The launcher's player (--warpzone-players without a warp, as the Android launcher passes
     * it after a player change) is seat 1: not the account used last, also for a seat already
     * here and for one that joins afterwards. */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_B);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_B);
    CHECK(gtn_local_count(&a) == 0);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    gtn_seat_account(&a, 0, nora);                   /* (last_used ties within a second) */
    CHECK(!strcmp(a.pl[0].account, nora));
    /* seat 1 is Nora now: her own (new: default) settings, she is the current player, and the
     * primary account's settings were saved to its folder; the changelog stays as seen */
    CHECK(!strcmp(gtn_saves_account(), nora) && strstr(gtn_settings_dir(), "/gtetrinet-ng/"));
    CHECK(a.settings.bot_level == TN_BOT_NORMAL && !strcmp(a.settings.last_version, "fixture"));
    {
        char *act = wz_accounts_active();
        CHECK(act && !strcmp(act, nora));
        wz_string_free(act);
    }
    a.settings.bot_level = TN_BOT_EASY;
    char anna_dir[1100];
    snprintf(anna_dir, sizeof anna_dir, "%s", gtn_settings_dir());
    {
        char *wl[] = {"gtetrinet-ng", "--warpzone-players", "primary"};
        warp_launch(&a, 3, wl);
    }
    CHECK(gtn_local_count(&a) == 1 && a.screen == SCR_TITLE);
    CHECK(!strcmp(a.pl[0].account, "primary") && !strcmp(a.pl[0].nick, "Max"));
    /* back to the primary account's folder and settings; Nora's were written to hers */
    CHECK(!strcmp(gtn_saves_account(), "primary") && a.settings.bot_level == TN_BOT_HARD);
    CHECK(strcmp(anna_dir, gtn_settings_dir()) != 0);
    {
        char ini[1200], line[128];
        int easy = 0;
        snprintf(ini, sizeof ini, "%ssettings.ini", anna_dir);
        FILE *f = fopen(ini, "r");
        while (f && fgets(line, sizeof line, f)) easy |= !strcmp(line, "bots=easy\n");
        if (f) fclose(f);
        CHECK(easy);
    }
    tap(&a, 43, SDL_CONTROLLER_BUTTON_B);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    CHECK(!strcmp(a.pl[0].account, "primary"));
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    CHECK(!strcmp(a.pl[1].account, nora));
    /* back to the seats of before: pad 42 primary, pad 43 Nora */
    nlaunch_seat = 0;
    tap(&a, 43, SDL_CONTROLLER_BUTTON_B);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_B);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    gtn_seat_account(&a, 0, "primary");
    gtn_seat_account(&a, 1, nora);
    CHECK(gtn_local_count(&a) == 2 && !strcmp(a.pl[1].team, "Red"));

    /* A game here: the team goes to the server, the warp state is saved at the start. */
    a.settings.rules_tn2 = 1;
    host_local(&a);
    CHECK(wait_screen(&a, SCR_LOBBY));
    run(&a, 200);
    CHECK(!strcmp(a.pl[1].client.team, "Red"));
    tap(&a, 42, SDL_CONTROLLER_BUTTON_START);
    CHECK(wait_screen(&a, SCR_GAME));
    char *warp = wz_sync_get(nora, "gtetrinet-ng", "_wz.warp");
    CHECK(warp && strstr(warp, "\"tetrinet2\""));
    wz_string_free(warp);

    /* Start opens the pause menu and pauses; the Players page hands seat 1 to the computer. */
    tap(&a, 42, SDL_CONTROLLER_BUTTON_START);
    run(&a, 100);
    CHECK(a.menu_open && a.menu_page == 0 && a.pl[0].client.paused);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    CHECK(a.menu_page == 1);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.pl[1].ctl == CTL_AI);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.pl[1].ctl == CTL_IDLE);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.pl[1].ctl == CTL_PLAYER);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_DPAD_LEFT);    /* backwards: idle */
    CHECK(a.pl[1].ctl == CTL_IDLE);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    CHECK(a.pl[1].ctl == CTL_AI);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_B);
    CHECK(a.menu_page == 0);
    tap(&a, 42, SDL_CONTROLLER_BUTTON_B);            /* a short B closes it */
    run(&a, 100);
    CHECK(!a.menu_open && !a.pl[0].client.paused);
    /* the computer plays seat 1 now: its pieces move without anybody pressing a thing */
    unsigned locks = a.pl[1].client.ev.locks;
    run(&a, 3000);
    CHECK(a.pl[1].client.ev.locks > locks);
    /* its own controller's A takes it back */
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.pl[1].ctl == CTL_PLAYER);

    /* A controller drops: the game pauses and the menu says why; a new one takes the seat. */
    unplug(&a, 43);
    run(&a, 100);
    CHECK(a.menu_open && strstr(a.menu_reason, "Nora") && a.pl[0].client.paused && a.pl[1].pad == -1);
    tap(&a, 44, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.pl[1].pad == 44);
    key(&a, SDLK_ESCAPE);                            /* the keyboard's Esc resumes */
    run(&a, 100);
    CHECK(!a.menu_open && !a.pl[0].client.paused);
    /* a controller for a computer-played seat, then one that waits for the next game */
    a.pl[0].ctl = CTL_IDLE;
    tap(&a, 45, SDL_CONTROLLER_BUTTON_A);
    CHECK(a.pl[0].pad == 45 && a.pl[0].ctl == CTL_PLAYER);
    tap(&a, 46, SDL_CONTROLLER_BUTTON_A);
    CHECK(gtn_local_count(&a) == 3 && a.pl[2].late && a.pl[2].client.state == TN_OFFLINE);

    /* The game ends: progress counts for both accounts, the late seat comes in. */
    gtn_stats before;
    gtn_stats_get(nora, &before);
    gtn_end_game(&a);
    CHECK(wait_screen(&a, SCR_LOBBY));
    run(&a, 300);
    gtn_stats after;
    gtn_stats_get(nora, &after);
    CHECK(after.games == before.games + 1 && a.pl[1].stats.games == after.games);
    CHECK(!a.pl[2].late && a.pl[2].client.state == TN_CONNECTED);

    /* Warp: the same set of players gets the rules of last time back. */
    stop_session(&a);
    leave_local(&a, 2);
    a.settings.rules_tn2 = 0;
    int bots = -1, level = -1;
    CHECK(gtn_warp_load(&a, &bots, &level) == 1);
    CHECK(a.settings.rules_tn2 == 1 && bots == 0);
    /* another set of players has none */
    leave_local(&a, 1);
    a.settings.rules_tn2 = 0;
    CHECK(gtn_warp_load(&a, &bots, &level) == 0 && a.settings.rules_tn2 == 0);

    /* Quit: the progress that is not on Warpzone yet is offered for upload; B: not now. */
    CHECK(wz_sync_has_local_changes(nora, "gtetrinet-ng") == 1);
    tap(&a, 43, SDL_CONTROLLER_BUTTON_A);
    gtn_seat_account(&a, 1, nora);
    int ready = gtn_sync_quit(&a);
    const gtn_prompt *q = gtn_prompt_current();
    CHECK(!ready && q && q->kind == 2);
    while ((q = gtn_prompt_current())) tap(&a, 42, SDL_CONTROLLER_BUTTON_B);
    for (int t = 0; t < 8000 && !ready; t += 10) { ready = gtn_sync_quit(&a); gtn_sync_update(&a); SDL_Delay(10); }
    CHECK(ready);
    gtn_sync_shutdown();

    /* Achievements go into the account's Warpzone journal (offline here): new once, then known;
     * Nora's are hers, a guest's go nowhere, and the seat screen reads them back. */
    gtn_ach_toasts_clear();
    unsigned had = gtn_ach_earned("primary"), anna_had = gtn_ach_earned(nora);
    fprintf(stderr, "achievements before: %#x %#x\n", had, anna_had);
    CHECK(!(had & (1u << ACH_TETRIS)) && !(anna_had & (1u << ACH_COUCH)));
    CHECK(gtn_ach_unlock("primary", "Max", ACH_TETRIS) == 1);
    CHECK(gtn_ach_toast_current() && gtn_ach_toast_current()->ach == ACH_TETRIS);
    CHECK(gtn_ach_unlock("primary", "Max", ACH_TETRIS) == 0);
    CHECK(gtn_ach_unlock(nora, "Nora", ACH_COUCH) == 1);
    CHECK(gtn_ach_unlock("", "Guest", ACH_COUCH) == 0);
    CHECK(gtn_ach_earned("primary") == (had | 1u << ACH_TETRIS));
    CHECK(gtn_ach_earned(nora) == (anna_had | 1u << ACH_COUCH));
    char *jl = wz_achievements_list("gtetrinet-ng", "primary");
    CHECK(jl && strstr(jl, "\"tetris\"") && !strstr(jl, "couch-party"));
    wz_string_free(jl);
    gtn_ach_toasts_clear();

    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
