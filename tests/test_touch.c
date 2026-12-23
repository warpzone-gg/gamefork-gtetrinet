/* SPDX-License-Identifier: GPL-2.0-or-later
 * The touch keys (phones and tablets): on every screen, at phone and tablet sizes, with and
 * without a camera cutout or rounded corners, every key lies inside the safe area, says what it
 * does, overlaps no other key and (on phones) stays out of the picture; a tap on a key presses
 * its button. Menus have no d-pad: their rows and on-screen keyboard keys are tapped directly,
 * and in a game only the keys play (a finger on the field does nothing). Upright (portrait)
 * screens keep every key in a band under the picture. Moves pressed while the next piece is
 * on its way reach it. Simulated fingers prove the routing, not a real phone. */
#define SDL_MAIN_HANDLED
#define main gtn_app_entry
#include "../src/app/main.c"
#undef main

/* settings go to a scratch directory, never the real one */
static const char *pref_path;
static char *test_pref_path(const char *org, const char *app) { (void)org; (void)app; return SDL_strdup(pref_path); }
#define SDL_GetPrefPath test_pref_path
#include "../src/app/settings.c"
#undef SDL_GetPrefPath

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #c); } } while (0)

static Uint32 now_ms = 1000;
static void finger(gtn_app *a, Uint32 type, int id, int x, int y)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    e.tfinger.timestamp = now_ms;
    e.tfinger.fingerId = id;
    e.tfinger.x = (float)x / (float)a->full_w;
    e.tfinger.y = (float)y / (float)a->full_h;
    gtn_input_event(a, &e);
}

static void set_insets(const char *v)
{
#ifdef _WIN32
    _putenv_s("GTN_SAFE_INSETS", v ? v : "");
#else
    if (v) setenv("GTN_SAFE_INSETS", v, 1); else unsetenv("GTN_SAFE_INSETS");
#endif
}

static int find(const gtn_touch_key *k, int n, enum gtn_btn b)
{
    for (int i = 0; i < n; i++) if (k[i].b == b) return i;
    return -1;
}

int main(int argc, char **argv)
{
    static gtn_app a;
    if (argc < 2) return 2;
    pref_path = argv[1];
    SDL_SetMainReady();
    SDL_Init(SDL_INIT_EVENTS);
    snprintf(a.settings.nick, sizeof a.settings.nick, "Player");
    static const int size[][2] = {{2400, 1080}, {2340, 1080}, {1920, 1080}, {1600, 720}, {1280, 800}, {2560, 1600},
                                  {1080, 2400}, {720, 1600}, {1080, 1920}, {1600, 2560}, {800, 1280}};
    static const char *insets[] = {"0,0,0,0", "110,0,0,0", "0,0,110,0", "40,40,40,40", "0,80,0,0"};
    for (int lang = 0; lang < GTN_LANG_COUNT; lang++) {
        gtn_lang_apply(lang + 1);
        for (size_t si = 0; si < sizeof size / sizeof *size; si++)
            for (size_t ii = 0; ii < sizeof insets / sizeof *insets; ii++)
                for (int scr = SCR_TITLE; scr <= SCR_WARPZONE; scr++) {
                    set_insets(insets[ii]);
                    a.touch_ui = 1;
                    a.screen = (enum gtn_screen)scr;
                    int w = size[si][0], h = size[si][1];
                    gtn_touch_view(&a, w, h);
                    int l, t, r, b;
                    gtn_touch_safe_insets(&l, &t, &r, &b, w, h);
                    gtn_touch_key k[GTN_TOUCH_KEYS];
                    int n = gtn_touch_keys(&a, k);
                    CHECK(n >= 1 && n <= GTN_TOUCH_KEYS);
                    if (scr != SCR_GAME) CHECK(find(k, n, BTN_UP) < 0 && find(k, n, BTN_DOWN) < 0);
                    for (int i = 0; i < n; i++) {
                        int ok = k[i].x >= l && k[i].y >= t && k[i].x + k[i].w <= w - r && k[i].y + k[i].h <= h - b;
                        if (!ok) fprintf(stderr, "%dx%d %s screen %d key %d outside\n", w, h, insets[ii], scr, i);
                        CHECK(ok);
                        CHECK(k[i].icon != TI_NONE || (k[i].label && k[i].label[0]));
                        if (k[i].caption) CHECK(i + 1 < n && k[i].y - k[i].h / 2 >= t);
                        if (a.view_x && w > h) {
                            int out = k[i].x + k[i].w <= a.view_x || k[i].x >= a.view_x + a.w;
                            if (!out) fprintf(stderr, "%dx%d %s screen %d key %d over the picture\n", w, h, insets[ii], scr, i);
                            CHECK(out);
                        }
                        for (int j = 0; j < i; j++) {
                            int apart = k[i].x + k[i].w <= k[j].x || k[j].x + k[j].w <= k[i].x ||
                                        k[i].y + k[i].h <= k[j].y || k[j].y + k[j].h <= k[i].y;
                            if (!apart) fprintf(stderr, "%dx%d %s screen %d keys %d/%d overlap\n", w, h, insets[ii], scr, j, i);
                            CHECK(apart);
                        }
                    }
                    if (scr == SCR_GAME)
                        for (enum gtn_btn bb = BTN_UP; bb <= BTN_BACK; bb++) CHECK(find(k, n, bb) >= 0);
                    /* phones put the keys beside a picture that still gets most of the width */
                    if (w * 10 >= h * 20) CHECK(a.view_x > 0 && a.w * 2 > w);
                    if (w < h) {
                        /* upright: the picture spans the safe width on top, every key lies below it */
                        CHECK(a.view_x == l && a.view_y == t && a.w == w - l - r);
                        if (a.h * 10 < a.w * 8) fprintf(stderr, "%dx%d %s screen %d picture %dx%d\n", w, h, insets[ii], scr, a.w, a.h);
                        CHECK(a.h * 10 >= a.w * 8);
                        for (int i = 0; i < n; i++) {
                            int below = k[i].y >= a.view_y + a.h;
                            if (!below) fprintf(stderr, "%dx%d %s screen %d key %d over the picture\n", w, h, insets[ii], scr, i);
                            CHECK(below);
                        }
                    }
                }
    }
    set_insets(NULL);
    gtn_lang_apply(LANG_EN);

    /* the screens are drawn (software renderer) so that their rows register as tap targets */
    SDL_Surface *surf = SDL_CreateRGBSurfaceWithFormat(0, 2400, 1080, 32, SDL_PIXELFORMAT_RGBA32);
    a.ren = SDL_CreateSoftwareRenderer(surf);
    CHECK(a.ren && gtn_render_init(a.ren) == 0);
#define DRAW() do { gtn_touch_view(&a, 2400, 1080); SDL_Rect vp = {a.view_x, a.view_y, a.w, a.h}; SDL_RenderSetViewport(a.ren, &vp); gtn_draw(&a); } while (0)
#define TAP(X, Y) do { finger(&a, SDL_FINGERDOWN, 7, (X), (Y)); now_ms += 80; finger(&a, SDL_FINGERUP, 7, (X), (Y)); now_ms += 200; } while (0)
#define TAP_KEY(B) do { int j_ = find(k, n, (B)); CHECK(j_ >= 0); if (j_ >= 0) TAP(k[j_].x + k[j_].w / 2, k[j_].y + k[j_].h / 2); } while (0)
    gtn_touch_key k[GTN_TOUCH_KEYS];
    int n;

    /* the title: no JOIN key; tapping "Play online" joins the touch player and opens the list */
    a.screen = SCR_TITLE;
    a.menu_sel = 0;
    DRAW();
    n = gtn_touch_keys(&a, k);
    CHECK(find(k, n, BTN_A) < 0 && find(k, n, BTN_B) < 0 && find(k, n, BTN_X) >= 0);
    const gtn_tap *online = NULL;
    for (int i = 0; i < a.ntaps; i++) if (a.taps[i].sel == &a.menu_sel && a.taps[i].val == 1) online = &a.taps[i];
    CHECK(online != NULL);
    if (online) {
        int ox = online->x + online->w / 2, oy = online->y + online->h / 2;
        /* a finger that slides away does not choose */
        finger(&a, SDL_FINGERDOWN, 7, ox, oy);
        finger(&a, SDL_FINGERMOTION, 7, ox, oy + 300);
        finger(&a, SDL_FINGERUP, 7, ox, oy + 300);
        CHECK(a.screen == SCR_TITLE && gtn_local_count(&a) == 0);
        TAP(ox, oy);
    }
    CHECK(gtn_local_count(&a) == 1 && a.pl[0].dev == DEV_KEYBOARD);
    CHECK(a.screen == SCR_SERVERS);
    DRAW();
    n = gtn_touch_keys(&a, k);
    CHECK(find(k, n, BTN_B) >= 0 && !strcmp(k[find(k, n, BTN_B)].label, "BACK"));
    TAP_KEY(BTN_B);
    CHECK(a.screen == SCR_TITLE && a.touch_down == 0);
    gtn_browser_close(&a);

    /* OPTIONS; the right third of the rumble row switches it, the left third back */
    DRAW();
    n = gtn_touch_keys(&a, k);
    TAP_KEY(BTN_X);
    CHECK(a.screen == SCR_INPUT);
    DRAW();
    int rumble_off = a.settings.rumble_off, found = 0;
    for (int i = 0; i < a.ntaps; i++)
        if (a.taps[i].sel == &a.options_row && a.taps[i].val == 4 && a.taps[i].b == BTN_RIGHT) {
            TAP(a.taps[i].x + a.taps[i].w / 2, a.taps[i].y + a.taps[i].h / 2);
            found = 1;
            break;
        }
    CHECK(found && a.options_row == 4 && a.settings.rumble_off == !rumble_off);
    /* a tap far from every row and key does nothing */
    TAP(a.view_x + 5, 1075);
    CHECK(a.screen == SCR_INPUT && a.touch_down == 0 && a.settings.rumble_off == !rumble_off);
    a.settings.rumble_off = rumble_off;
    DRAW();
    n = gtn_touch_keys(&a, k);
    TAP_KEY(BTN_B);
    CHECK(a.screen == SCR_TITLE);

    /* NAME, then a tap on the keyboard's "q" types it and SAVE (the main key) keeps it */
    DRAW();
    n = gtn_touch_keys(&a, k);
    TAP_KEY(BTN_Y);
    CHECK(a.screen == SCR_NAME);
    DRAW();
    n = gtn_touch_keys(&a, k);
    CHECK(find(k, n, BTN_START) >= 0 && k[find(k, n, BTN_START)].primary);
    a.entry[0] = 0;
    for (int i = 0; i < a.ntaps; i++)
        if (a.taps[i].sel == &a.osk_row && a.taps[i].val == 1 && a.taps[i].val2 == 0) {
            TAP(a.taps[i].x + a.taps[i].w / 2, a.taps[i].y + a.taps[i].h / 2);
            TAP(a.taps[i].x + a.taps[i].w / 2, a.taps[i].y + a.taps[i].h / 2);
        }
    CHECK(!strcmp(a.entry, "qq"));
    TAP_KEY(BTN_START);
    CHECK(a.screen == SCR_TITLE && !strcmp(a.pl[0].nick, "qq"));

    /* a game on this machine: START, then the keys (the field itself takes no gestures) */
    a.menu_sel = 0;
    DRAW();
    for (int i = 0; i < a.ntaps; i++)
        if (a.taps[i].sel == &a.menu_sel && a.taps[i].val == 0) { TAP(a.taps[i].x + a.taps[i].w / 2, a.taps[i].y + a.taps[i].h / 2); break; }
    for (int t = 0; t < 3000 && a.screen != SCR_LOBBY; t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.screen == SCR_LOBBY);
    for (int t = 0; t < 3000 && local_moderator(&a) < 0; t++) { update_session(&a, 2); SDL_Delay(1); }
    DRAW();
    n = gtn_touch_keys(&a, k);
    CHECK(find(k, n, BTN_A) >= 0 && k[find(k, n, BTN_A)].primary && !strcmp(k[find(k, n, BTN_A)].label, "START"));
    TAP_KEY(BTN_A);
    tn_client *c = &a.pl[0].client;
    for (int t = 0; t < 3000 && !(a.screen == SCR_GAME && c->playing && c->game.block != TN_NO_BLOCK && !c->spawn_wait); t++) {
        update_session(&a, 2);
        SDL_Delay(1);
    }
    CHECK(a.screen == SCR_GAME && c->playing);
    DRAW();
    n = gtn_touch_keys(&a, k);
    CHECK(find(k, n, BTN_RT) < 0);   /* classic rules: no hold */
    {
        /* a finger on the field, dragged and lifted, moves, turns and drops nothing */
        int bx = c->game.bx, orient = c->game.orient, by = c->game.by;
        unsigned locks0 = (unsigned)c->ev.locks;
        int fx = a.view_x + a.w / 2, fy = a.h / 3;
        finger(&a, SDL_FINGERDOWN, 3, fx, fy);
        finger(&a, SDL_FINGERMOTION, 3, fx + 200, fy + 5);
        finger(&a, SDL_FINGERMOTION, 3, fx + 200, fy + 300);
        now_ms += 100;
        finger(&a, SDL_FINGERUP, 3, fx + 200, fy + 300);
        TAP(fx, fy);
        CHECK(c->game.bx == bx && c->game.orient == orient && c->game.by == by && (unsigned)c->ev.locks == locks0);
        CHECK(a.touch_down == 0);
    }
    {
        /* the keys: right moves; drop places the piece; right during the pause reaches the next */
        int bx = c->game.bx;
        TAP_KEY(BTN_RIGHT);
        CHECK(c->game.bx == bx + 1 || c->game.bx == bx);   /* a wall may stop it */
        unsigned locks = (unsigned)c->ev.locks;
        TAP_KEY(BTN_UP);
        CHECK((unsigned)c->ev.locks == locks + 1 && c->spawn_wait > 0);
        CHECK(c->spawn_wait <= GTN_PIECE_DELAY_MS);
        TAP_KEY(BTN_RIGHT);
        TAP_KEY(BTN_RIGHT);
        CHECK(c->npending == 2);
        int waited = 0;
        while (c->spawn_wait && waited < 2000) { tn_client_update(c, 10); waited += 10; }
        CHECK(waited <= GTN_PIECE_DELAY_MS && c->game.block != TN_NO_BLOCK);
        /* a fresh piece starts in column TN_FIELD_W / 2 - 2; both queued moves reached it */
        CHECK(c->npending == 0 && c->game.bx == TN_FIELD_W / 2 - 2 + 2);
    }
    /* TetriNET 2 rules: HOLD and SHUFFLE keys join, clear of the others, in every shape of screen */
    c->rules.hold = c->game.rules.hold = 1;
    c->rules.tn2 = 1;
    {
        static const int sz2[][2] = {{2400, 1080}, {2560, 1600}, {1080, 2400}, {1600, 2560}};
        for (int si = 0; si < 4; si++) {
            gtn_touch_view(&a, sz2[si][0], sz2[si][1]);
            n = gtn_touch_keys(&a, k);
            int hk = find(k, n, BTN_RT);
            CHECK(hk >= 0 && k[hk].label && !strcmp(k[hk].label, "HOLD"));
            int sk = find(k, n, BTN_LS);
            CHECK(sk >= 0 && k[sk].label && !strcmp(k[sk].label, "SHUFFLE"));
            for (int i = 0; i < n; i++)
                for (int j = 0; j < i; j++) {
                    int apart = k[i].x + k[i].w <= k[j].x || k[j].x + k[j].w <= k[i].x ||
                                k[i].y + k[i].h <= k[j].y || k[j].y + k[j].h <= k[i].y;
                    if (!apart) fprintf(stderr, "%dx%d: keys %d (%s) and %d (%s) overlap\n", sz2[si][0], sz2[si][1],
                                        i, k[i].label ? k[i].label : "-", j, k[j].label ? k[j].label : "-");
                    CHECK(apart);
                }
        }
        gtn_touch_view(&a, 2400, 1080);
        n = gtn_touch_keys(&a, k);
        int held = c->game.hold;
        TAP_KEY(BTN_RT);
        CHECK(c->game.hold != held || c->spawn_wait);
        /* SHUFFLE pays the first special and keeps the others */
        static const unsigned char inv[] = {6, 7, 8, 9, 10};
        memcpy(c->game.specials, inv, sizeof inv);
        c->game.nspecials = 5;
        TAP_KEY(BTN_LS);
        CHECK(c->game.nspecials == 4);
        int sum = 0;
        for (int i = 0; i < c->game.nspecials; i++) sum += c->game.specials[i];
        CHECK(sum == 7 + 8 + 9 + 10);
        c->game.nspecials = 0;
    }
    c->rules.hold = c->game.rules.hold = 0;
    c->rules.tn2 = 0;
    DRAW();
    /* paused, DISCARD reads END and ends the game */
    tn_client_pause(c, 1);
    for (int t = 0; t < 500 && !c->paused; t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(c->paused);
    n = gtn_touch_keys(&a, k);
    CHECK(!strcmp(k[find(k, n, BTN_BACK)].label, "END"));
    TAP_KEY(BTN_BACK);
    for (int t = 0; t < 2000 && a.screen == SCR_GAME; t++) { update_session(&a, 2); SDL_Delay(1); }
    CHECK(a.screen == SCR_LOBBY);
    stop_session(&a);
    gtn_render_quit();
    SDL_DestroyRenderer(a.ren);
    SDL_FreeSurface(surf);

    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
