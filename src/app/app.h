/*
 * gtetrinet-ng — the game application: shared state of the screens, the local players and
 * their devices.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GTN_APP_H
#define GTN_APP_H

#include <SDL.h>
#include "tn_client.h"
#include "tn_server.h"
#include "tn_bot.h"
#include "tn_query.h"
#include "settings.h"

#define GTN_MAX_LOCAL 12
/* the pause before the next piece in classic games (GTetrinet waited 1000 ms); moves pressed
 * during it still reach the new piece */
#define GTN_PIECE_DELAY_MS 300

/* DEV_BOT: a computer player added in the lobby; no device, it plays by itself. */
enum gtn_dev { DEV_NONE, DEV_KEYBOARD, DEV_PAD, DEV_BOT };

/* Who plays a seat during a game (the pause menu's Players page changes it): its player, the
 * computer (a player who stepped away or lost the controller), or nobody. */
enum gtn_ctl { CTL_PLAYER, CTL_AI, CTL_IDLE };

/* a Warpzone account's progress in this game (synced, baseline.c) */
typedef struct gtn_stats {
    int games, wins, best_lines;
    long long lines, tetrises, specials;   /* totals over every game (leaderboards) */
    int best_score;                        /* the best game by points (tn_events.score) */
} gtn_stats;

/* achieve.h: what one seat's game looked like when it started, and what was already counted. */
typedef struct gtn_ach_game {
    tn_events ev0;           /* the client's events at the start */
    int players;             /* players in the game at the start (every machine) */
    int teammates;           /* others in our team at the start */
    int hard_bot;            /* a Hard computer player of this machine was in it */
    int couch;               /* people (not computers) of this machine in it */
    int on;                  /* tracking a game */
    unsigned done;           /* achievements of this game already unlocked */
} gtn_ach_game;

typedef struct gtn_local {
    int active;
    enum gtn_dev dev;
    SDL_JoystickID pad;
    char nick[TN_NICK_MAX];
    tn_client client;
    int target;              /* slot the next special goes to */
    int hold;                /* -1/0/1: left/right held, for auto-repeat */
    int repeat_ms;
    int stick_x, stick_y;    /* left stick as a d-pad: -1/0/1 */
    int flash_ms;            /* red border after being hit */
    unsigned seen_hits;
    tn_events seen;          /* client events already turned into sound and rumble */
    unsigned rumbles;        /* rumble requests for this player's controller, for tests */
    int nick_tries;
    int failed;              /* could not connect; the reason is on the status line */
    tn_bot bot;              /* DEV_BOT, and CTL_AI seats */
    enum gtn_ctl ctl;
    char account[40];        /* the seat's Warpzone account on this machine, "" = none */
    char team[16];           /* stored with the account, sent once the seat is on a server */
    int team_sent;
    int late;                /* joined during a game: connects when the next one is set up */
    gtn_stats stats;         /* the account's progress */
    int counted_wins, counted_losses;  /* game results already added to the stats */
    gtn_ach_game ach;        /* achievements of the running game */
    tn_events game_ev0;      /* the client's events when the running game started (stats) */
} gtn_local;

/* the server list (browser.c) */
#define GTN_BROWSER_MAX 12
enum { GTN_PROBE_NONE, GTN_PROBE_ASKING, GTN_PROBE_DONE };

typedef struct gtn_server_entry {
    char addr[128];          /* as typed: host or host:port */
    int known;               /* a public server we ship, not one played on */
    int state;               /* GTN_PROBE_* */
    tn_query_result res;
    struct gtn_probe *probe; /* while asking */
} gtn_server_entry;

typedef struct gtn_browser {
    gtn_server_entry e[GTN_BROWSER_MAX];
    int n;
    int sel;                 /* 0..n-1 a server, n: type an address */
} gtn_browser;

/* SCR_SERVERS lists servers; SCR_ONLINE is typing an address */
enum gtn_screen { SCR_TITLE, SCR_SERVERS, SCR_ONLINE, SCR_CONNECTING, SCR_LOBBY, SCR_GAME, SCR_NEWS, SCR_INPUT, SCR_CONTROLS, SCR_NAME, SCR_RULES, SCR_WARPZONE, SCR_SEAT, SCR_FRIENDS, SCR_REPLAYS, SCR_REPLAY, SCR_RANKED, SCR_BOARDS, SCR_THEMES };

/* Warpzone (warpzone.c): rooms on the Warpzone server, guests over its peer channel */
#define GTN_WZ_ROOMS 12
typedef struct gtn_wz_room {
    char id[48], name[64], version[32], host[40];
    int players, max;
    int friends;             /* a friends-only room (only the host's friends see it) */
} gtn_wz_room;

/* The friend list of the Warpzone account (docs/api.md FriendList), in the order shown:
 * requests to answer, friends (online first), requests sent, blocked accounts. */
#define GTN_WZ_FRIENDS 48
enum gtn_friend_kind { GTN_FRIEND_INCOMING, GTN_FRIEND, GTN_FRIEND_OUTGOING, GTN_FRIEND_BLOCKED };
typedef struct gtn_wz_friend {
    char name[40], game[40];
    long long id;            /* the request's id (incoming/outgoing) */
    int kind, online;
} gtn_wz_friend;

/* A row of a ranked standing or a leaderboard (warpzone.c) */
#define GTN_WZ_RANKS 10
typedef struct gtn_wz_rank {
    int rank;
    char name[40];
    long long value;         /* rating, or the board's value */
    int games, wins;         /* standings only */
} gtn_wz_rank;

/* The ranked queues and leaderboards, as packaging/warpzone/gtetrinet-ng.toml declares them */
#define GTN_WZ_QUEUES 3
typedef struct gtn_wz_queue { const char *id, *title; int players; } gtn_wz_queue;
extern const gtn_wz_queue gtn_wz_queues[GTN_WZ_QUEUES];
#define GTN_WZ_BOARDS 5
typedef struct gtn_wz_board { const char *id, *title, *what; } gtn_wz_board;
extern const gtn_wz_board gtn_wz_boards[GTN_WZ_BOARDS];

typedef struct gtn_wz {
    int available;           /* built with Warpzone and the client started */
    int online;              /* logged in */
    char user[40];
    char state[120];         /* what is happening now, shown on the Warpzone screen */
    int in_room, hosting, guest, relayed;
    char room[48], room_name[64], code[16];
    gtn_wz_room rooms[GTN_WZ_ROOMS];
    int nrooms, listed;
    int sel;                 /* 0 host, 1 host for friends, 2 join with a code, 3 friends, 4.. a listed room */
    int friends_only;        /* the room we host is for friends only (no code) */
    gtn_wz_friend friends[GTN_WZ_FRIENDS];
    int nfriends, friends_listed;
    char friend_code[16];    /* our own friend code, once asked */
    int fsel;                /* friends screen: 0 add by name, 1 add by code, 2.. friends[] */
    int fconfirm;            /* a second press confirms: 1 + row of a pending remove/block */
    char fconfirm_btn;       /* 'X' remove/decline/withdraw/unblock, 'Y' block */
    int entering_friend;     /* SCR_ONLINE types a friend's name (1) or friend code (2) */
    int entering_code;       /* SCR_ONLINE types a room code, not an address */
    int launch;              /* started by the launcher: 1 join, 2 host, once logged in */
    long long account_id;    /* our account on the server, 0 unknown */

    /* ranked (SCR_RANKED): the queue chosen, waiting in it, the match we play */
    int rsel;
    int queued, waiting;
    int queued_ms;
    int ranked;              /* in a ranked match room */
    char match_id[40];
    int match_n;             /* players of the match */
    char match_names[TN_MAX_SLOTS][40];   /* their Warpzone names */
    int match_state;         /* GTN_MATCH_* */
    int match_wait_ms;       /* host: time in the lobby waiting for everybody */
    int match_leave_ms;      /* after the game: back to the ranked screen when it runs out */
    char season[16];
    gtn_wz_rank standings[GTN_WZ_RANKS];
    int nstandings, placing, standings_for, standings_asked;  /* standings_for: queue index + 1 */
    gtn_wz_rank me;          /* our own line in the standings (rank 0: not in them yet) */

    /* leaderboards (SCR_BOARDS) */
    int bsel;
    gtn_wz_rank board[GTN_WZ_RANKS];
    int nboard, board_for, board_asked;   /* board_for: board index + 1 */
    gtn_wz_rank board_me;    /* rank 0: no value of ours yet */

    /* watching a room (SCR_REPLAY in live mode) */
    int spectating;
    int spectators;          /* host: people watching our room */
} gtn_wz;
enum { GTN_MATCH_NONE, GTN_MATCH_PLAYING, GTN_MATCH_REPORTED, GTN_MATCH_RATED, GTN_MATCH_DISPUTED, GTN_MATCH_ABANDONED };

/* A place on the screen a finger can tap, in window pixels: the tap sets *sel (and *sel2) to
 * val (val2), then presses b (none: GTN_TAP_NONE). */
#define GTN_TAPS 64
#define GTN_TAP_NONE BTN_COUNT
typedef struct gtn_tap {
    int x, y, w, h;
    int *sel, val, *sel2, val2;
    enum gtn_btn b;
} gtn_tap;

typedef struct gtn_app {
    SDL_Window *win;
    SDL_Renderer *ren;
    int w, h;
    enum gtn_screen screen;
    int quit;
    gtn_settings settings;

    gtn_local pl[GTN_MAX_LOCAL];
    int menu_sel;
    int options_row;         /* 0 movement repeat, 1 language, 2 controller buttons, 3 sound, 4 rumble, 5 rules, 6 blocks */
    int controls_row;        /* action chosen on the controller-buttons screen */
    int controls_capture;    /* waiting for the button to give that action */
    int rules_row;           /* 0 rule set, 1 specials, 2 lines per special, 3 garbage, 4 pieces, 5 entry delay */
    int pieces_edit;         /* the rules screen shows the own piece mix's shares */
    int pieces_row;          /* piece chosen there, I O J L Z S T */

    tn_server server;
    int hosting;
    char host[128];
    int port;
    int fast;

    gtn_browser browser;

    /* online screen: text entry with an on-screen keyboard for controllers */
    char entry[128];
    int osk_row, osk_col;
    int name_who;            /* name screen: the local player whose name is being typed */
    int osk_shift;           /* name screen: letters on the on-screen keyboard are capitals */

    char news[16384];        /* changelog text shown on the news screen */
    int news_scroll;
    enum gtn_screen news_back;

    gtn_wz wz;

    /* the player setup screen (SCR_SEAT): Account, Name, Team of one seat */
    int seat_who, seat_row;
    int seat_ach;            /* the achievement shown on the seat screen */
    int seat_pick;           /* the Account row shows "link code"/"new account" (index), -1 an account */
    int name_new_account;    /* the name screen names a new account (or renames a taken one) */
    int name_back;           /* the screen the name screen returns to */
    int link_who;            /* the seat waiting for a link code's account, -1 none */
    int entering_link;       /* SCR_ONLINE types a link code */

    /* the pause menu in a game (Start/Esc): the warp menu's layout, also the screen shown when a
     * controller or a remote player drops */
    int menu_open;
    int menu_page;           /* 0 main, 1 players, 2 switch game */
    int menu_row;
    int menu_hold_ms;        /* B held: quit to the menu */
    int menu_paused_by_us;   /* the menu paused the game, so it resumes it */
    char menu_reason[120];   /* why the game paused by itself */
    int rules_back_game;     /* the rules screen was opened from the pause menu */
    int warp;                /* warp mode: straight into games, Start opens the warp menu */
    int warp_autostart;      /* start the game as soon as everybody is in the lobby */
    int warp_bots, warp_bot_level;
    unsigned remote_seen[TN_MAX_SLOTS + 1];  /* slots playing in the last frame, to see drops */

    char status[200];        /* one line of feedback at the bottom, e.g. connection errors */
    int status_ms;
    int banner_ms;           /* "X won" banner in the lobby after a game */
    int frame_ms;
    int steamdeck;

    /* touch controls (phones and tablets): shown after a touch, hidden by a controller */
    int touch_ui;
    int full_w, full_h;      /* the whole window; w/h is the part the screens draw in */
    int view_x, view_y;      /* top left corner of that part (portrait: the keys lie below it) */
    unsigned touch_down;     /* bit per button (enum gtn_btn) a finger holds */
    /* what a finger can tap on the screens themselves (menu rows, list entries, keys of the
     * on-screen keyboard), rebuilt by gtn_draw every frame while touch_ui is on */
    gtn_tap taps[GTN_TAPS];
    int ntaps;
} gtn_app;

/* one key of the touch controls, in window pixels. Keys say what they do on the current
 * screen (an icon or a word); a caption names a pair of keys (this one and the next). */
#define GTN_TOUCH_KEYS 16
enum gtn_touch_icon { TI_NONE, TI_LEFT, TI_RIGHT, TI_UP, TI_DOWN, TI_ROT_CW, TI_ROT_CCW, TI_DROP };
typedef struct gtn_touch_key {
    int x, y, w, h;
    enum gtn_btn b;
    const char *label;       /* translated; NULL with an icon */
    enum gtn_touch_icon icon;
    const char *caption;     /* translated, over this key and the next, or NULL */
    int primary;             /* the screen's main action, drawn in the accent colour */
} gtn_touch_key;
/* The window area the system covers (status bar, camera cutout, rounded corners), in window
 * pixels; Android sets it, GTN_SAFE_INSETS=l,t,r,b fakes it on the desktop. */
void gtn_touch_safe_insets(int *l, int *t, int *r, int *b, int full_w, int full_h);

/* input.c */
void gtn_input_event(gtn_app *a, const SDL_Event *e);
void gtn_input_update(gtn_app *a, int dt_ms);
int gtn_local_count(const gtn_app *a);
int gtn_touch_keys(const gtn_app *a, gtn_touch_key *out);
/* the part of the window the screens use: side margins for the touch controls on wide screens */
void gtn_touch_view(gtn_app *a, int full_w, int full_h);

/* main.c: what a button does on the current screen. who = local player index, or -1 for a
 * device nobody has joined with yet (dev/pad say which). */
void gtn_button(gtn_app *a, int who, enum gtn_dev dev, SDL_JoystickID pad, enum gtn_btn b, int down);
void gtn_text_input(gtn_app *a, const char *text);
/* the moderator here ends the running game (Back+Start; END on the touch keys while paused) */
void gtn_end_game(gtn_app *a);
/* the title menu's entries in the order shown (MENU_*); the number of them */
int gtn_title_items(const gtn_app *a, int *order);
/* the seat screen's account choices (accounts here, link code, new account), the one shown */
int gtn_seat_choices(const gtn_app *a, int who, int *cur);
/* the pause menu (the warp menu's layout) over the game; reason: why it opened by itself */
void gtn_menu_open(gtn_app *a, const char *reason);
/* a short tick from the phone's vibration motor, as Android keys give (nothing elsewhere) */
void gtn_haptic(gtn_app *a, int light);
void gtn_set_status(gtn_app *a, const char *fmt, ...);
const char *gtn_bot_level_name(int level);   /* translated: Beginner .. Expert */
const char *gtn_bot_level_label(int level, char *buf, size_t n);   /* the name and its rating */

/* browser.c: opening asks every server again; probes run on threads */
void gtn_browser_open(gtn_app *a);
void gtn_browser_refresh(gtn_app *a);
void gtn_browser_update(gtn_app *a);
int gtn_browser_pending(const gtn_app *a);
void gtn_browser_close(gtn_app *a);

/* warpzone.c */
/* Warpzone's home and (Android) the launcher's player key, before accounts are asked about */
void gtn_wz_home(void);
void gtn_wz_init(gtn_app *a, int argc, char **argv);
void gtn_wz_quit(gtn_app *a);
void gtn_wz_update(gtn_app *a);
void gtn_wz_list(gtn_app *a);
void gtn_wz_host(gtn_app *a, int friends_only);
/* Friends (blocking calls run on a worker thread; the list comes back as an event). */
#define GTN_WZ_ROWS 6        /* rows above the room list on the Warpzone screen */
/* Ranked games: the screen (asks for the standings), entering or leaving the chosen queue */
void gtn_wz_ranked_open(gtn_app *a);
void gtn_wz_ranked_queue(gtn_app *a);
void gtn_wz_standings(gtn_app *a);           /* asks again for the chosen queue */
/* main.c: the ranked game ended (placements reported from the winner list) */
void gtn_wz_ranked_over(gtn_app *a, const tn_client *c);
/* Leaderboards: the screen, another board; a seat's stats after a game go to the boards */
void gtn_wz_boards_open(gtn_app *a);
void gtn_wz_board_ask(gtn_app *a);
void gtn_wz_boards_submit(const char *account, const gtn_stats *st);
/* Watch a listed room (Y on the Warpzone screen); leave it again */
void gtn_wz_watch(gtn_app *a, const char *room);
/* placements of a ranked game: the slots best first, as account ids, from the names those slots
 * had and the Warpzone names and accounts of the match; how many groups, -1 if a player of the
 * match has no account we know (then nothing can be reported) */
int gtn_wz_placements(const tn_client *c, const char names[][40], const long long *accounts, int n,
                      char *json, size_t cap);
void gtn_wz_friends_open(gtn_app *a);    /* asks for the list, the rooms and our friend code */
void gtn_wz_friend_add(gtn_app *a, const char *name_or_code, int by_code);
/* On a friends-screen entry: 'A' accept/join, 'X' decline/remove/withdraw/unblock, 'Y' block. */
void gtn_wz_friend_act(gtn_app *a, int index, char what);
/* The listed room a friend hosts, -1 if none. */
int gtn_wz_friend_room(const gtn_app *a, const char *name);
void gtn_wz_join(gtn_app *a, const char *room);
void gtn_wz_join_code(gtn_app *a, const char *code);
void gtn_wz_leave(gtn_app *a);
/* main.c, for warpzone.c: the game's clients connect to the guest bridge on this port; a
 * launcher intent (1 join, 2 host) once Warpzone is ready */
void gtn_wz_start_guest(gtn_app *a, int port);
void gtn_wz_launch(gtn_app *a, int intent);
/* the strongest player of a ranked match hosts it: the embedded server with the stock rules */
void gtn_wz_ranked_host(gtn_app *a);
/* the ranked game is over and reported: back to the ranked screen */
void gtn_wz_ranked_done(gtn_app *a);

/* ui.c */
void gtn_draw(gtn_app *a);
void gtn_draw_touch(gtn_app *a);
void gtn_logo_at(gtn_app *a, int y, int scale);
extern const char *const gtn_osk_rows[];
int gtn_osk_nrows(void);
extern const char *const gtn_name_rows[];
int gtn_name_nrows(void);

#endif
