/*
 * gtetrinet-ng — devices to buttons. Keyboard and every game controller become the same
 * twelve buttons; a device belongs to the local player who joined with it.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "app.h"
#include "replay.h"
#include "baseline.h"
#include "i18n.h"

#include <stdio.h>
#include <string.h>

#define STICK_ON 16000
#define STICK_OFF 9000

int gtn_local_count(const gtn_app *a)
{
    int n = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) n += a->pl[i].active;
    return n;
}

static int owner(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev == dev && (dev == DEV_KEYBOARD || a->pl[i].pad == pad)) return i;
    return -1;
}

static void press(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad, enum gtn_btn b, int down)
{
    int who = owner(a, dev, pad);
    /* horizontal auto-repeat in game */
    if (who >= 0 && (b == BTN_LEFT || b == BTN_RIGHT)) {
        gtn_local *p = &a->pl[who];
        int dir = b == BTN_LEFT ? -1 : 1;
        if (down) { p->hold = dir; p->repeat_ms = gtn_repeat_delay(a->settings.repeat_profile); }
        else if (p->hold == dir) p->hold = 0;
    }
    gtn_button(a, who, dev, pad, b, down);
}

static int key_button(SDL_Keycode k, int in_game)
{
    switch (k) {
    case SDLK_LEFT: return BTN_LEFT;
    case SDLK_RIGHT: return BTN_RIGHT;
    case SDLK_DOWN: return BTN_DOWN;
    case SDLK_UP: return in_game ? BTN_A : BTN_UP;   /* classic TetriNET: up rotates */
    case SDLK_SPACE: return in_game ? BTN_UP : BTN_A; /* space drops */
    case SDLK_x: return BTN_A;
    case SDLK_z: case SDLK_LCTRL: return BTN_B;
    case SDLK_s: return BTN_X;
    case SDLK_TAB: case SDLK_e: return BTN_RB;
    case SDLK_q: return BTN_LB;
    case SDLK_d: return BTN_BACK;
    case SDLK_c: case SDLK_LSHIFT: case SDLK_RSHIFT: return BTN_RT;
    case SDLK_v: return BTN_LS;
    case SDLK_n: return in_game ? -1 : BTN_Y; /* in a game the number keys pick specials */
    case SDLK_RETURN: case SDLK_KP_ENTER: return in_game ? BTN_START : BTN_A;
    case SDLK_p: return BTN_START;
    case SDLK_ESCAPE: case SDLK_AC_BACK: return BTN_B;
    case SDLK_BACKSPACE: return in_game ? -1 : BTN_B;
    default: return -1;
    }
}

static int pad_button(Uint8 b)
{
    switch (b) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return BTN_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return BTN_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return BTN_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return BTN_RIGHT;
    case SDL_CONTROLLER_BUTTON_A: return BTN_A;
    case SDL_CONTROLLER_BUTTON_B: return BTN_B;
    case SDL_CONTROLLER_BUTTON_X: return BTN_X;
    case SDL_CONTROLLER_BUTTON_Y: return BTN_Y;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return BTN_LB;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return BTN_RB;
    case SDL_CONTROLLER_BUTTON_START: return BTN_START;
    case SDL_CONTROLLER_BUTTON_BACK: return BTN_BACK;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return BTN_RT;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return BTN_LS;
    default: return -1;
    }
}

/* The left stick works as a d-pad, with hysteresis so it does not flicker. */
static void stick(gtn_app *a, SDL_JoystickID pad, int axis, int v)
{
    int who = owner(a, DEV_PAD, pad);
    static int free_x[64], free_y[64]; /* sticks of devices nobody joined with yet */
    int *cur;
    if (who >= 0) cur = axis == SDL_CONTROLLER_AXIS_LEFTX ? &a->pl[who].stick_x : &a->pl[who].stick_y;
    else cur = axis == SDL_CONTROLLER_AXIS_LEFTX ? &free_x[pad & 63] : &free_y[pad & 63];
    int nv = *cur;
    if (v > STICK_ON) nv = 1;
    else if (v < -STICK_ON) nv = -1;
    else if (v > -STICK_OFF && v < STICK_OFF) nv = 0;
    if (nv == *cur) return;
    int neg = axis == SDL_CONTROLLER_AXIS_LEFTX ? BTN_LEFT : BTN_UP;
    int pos = axis == SDL_CONTROLLER_AXIS_LEFTX ? BTN_RIGHT : BTN_DOWN;
    if (*cur < 0) press(a, DEV_PAD, pad, (enum gtn_btn)neg, 0);
    if (*cur > 0) press(a, DEV_PAD, pad, (enum gtn_btn)pos, 0);
    *cur = nv;
    if (nv < 0) press(a, DEV_PAD, pad, (enum gtn_btn)neg, 1);
    if (nv > 0) press(a, DEV_PAD, pad, (enum gtn_btn)pos, 1);
}

/* ---------------------------------------------------------------- touch controls */

/* The key size, and the margin left and right of the picture that holds the keys (0 on tablets,
 * where the keys lie over the picture). Phones keep the keys beside the picture: a narrow phone
 * gets slightly smaller keys and a picture narrower than 5:4 rather than keys over the game. */
static int touch_unit(int w, int h, int l, int r, int menu, int *margin)
{
    int base = (w < h ? w : h) / 7, in = l > r ? l : r;
    int avail = (w - h * 5 / 4) / 2 - in;
    *margin = 0;
    if (w * 100 < h * 170) {
        /* 16:10 and squarer, a tablet: the game keys lie over the picture; the menus' keys are
         * smaller and get columns of their own, so they never cover a list */
        if (!menu) return base;
        int u = (w < h ? w : h) / 11;
        *margin = u * 33 / 10 + in;
        return u;
    }
    int u = avail * 10 / 33;
    if (u > base) u = base;
    if (u < base * 3 / 4) u = base * 3 / 4;
    *margin = u * 33 / 10 + in;
    return u;
}

static const char *menu_label(const gtn_app *a, enum gtn_btn b);

/* Portrait (a phone held upright): the picture fills the width at the top and every key lies in
 * a band below it, never over a field. The key unit, and the height of that band. */
static int portrait_unit(int w, int h)
{
    int l, t, r, b;
    gtn_touch_safe_insets(&l, &t, &r, &b, w, h);
    int u = (w - l - r) / 7;
    if (u > h / 15) u = h / 15;   /* an upright tablet: keys of a hand's size, not a seventh */
    return u;
}

/* the screen's keys besides the main action, and the main action, in the order they are laid out */
static int menu_keys(const gtn_app *a, enum gtn_btn *out, int *main_at)
{
    static const enum gtn_btn order[] = {BTN_B, BTN_LB, BTN_BACK, BTN_X, BTN_Y, BTN_RB};
    int n = 0;
    for (int i = 0; i < 6; i++) if (menu_label(a, order[i])) out[n++] = order[i];
    enum gtn_btn mainb = menu_label(a, BTN_START) ? BTN_START : BTN_A;
    *main_at = -1;
    if (menu_label(a, mainb)) { *main_at = n; out[n++] = mainb; }
    return n;
}

static int portrait_band(const gtn_app *a, int w, int h, int sb)
{
    int u = portrait_unit(w, h);
    if (a->screen == SCR_GAME) return sb + u * 6;
    enum gtn_btn b[8];
    int main_at, n = menu_keys(a, b, &main_at);
    if (!n) return sb;
    int rows = (n + 2) / 3;
    return sb + u / 3 + rows * (u * 4 / 5 + u / 4);
}

void gtn_touch_view(gtn_app *a, int full_w, int full_h)
{
    a->full_w = full_w;
    a->full_h = full_h;
    a->view_x = a->view_y = 0;
    a->w = full_w;
    a->h = full_h;
    if (!a->touch_ui) return;
    /* the camera cutout lies on one side, so both margins make room for it */
    int l, t, r, b, m;
    gtn_touch_safe_insets(&l, &t, &r, &b, full_w, full_h);
    if (full_w < full_h) {
        a->view_x = l;
        a->view_y = t;
        a->w = full_w - l - r;
        a->h = full_h - t - portrait_band(a, full_w, full_h, b);
        return;
    }
    touch_unit(full_w, full_h, l, r, a->screen != SCR_GAME, &m);
    if (!m) return;
    a->view_x = m;
    a->w = full_w - 2 * m;
}

/* What the face, shoulder and Start/Back keys do on each menu screen (NULL: nothing, so the
 * key is not shown). The d-pad is always there. */
static const char *menu_label(const gtn_app *a, enum gtn_btn b)
{
    int joined = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) joined |= a->pl[i].active && a->pl[i].dev == DEV_KEYBOARD;
    /* A on a list or keyboard means "this row": a finger taps the row itself */
    if (b == BTN_A && a->screen != SCR_LOBBY) return NULL;
    switch (a->screen) {
    case SCR_TITLE:
        if (b == BTN_B) return joined ? gtn_tr("LEAVE") : NULL;
        if (b == BTN_X) return gtn_tr("OPTIONS");
        if (b == BTN_Y) return joined ? gtn_tr("NAME") : NULL;
        return NULL;
    case SCR_SERVERS:
        if (b == BTN_A) return gtn_tr("CONNECT");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_X) return gtn_tr("REFRESH");
        if (b == BTN_Y) return gtn_tr("MODE");
        return NULL;
    case SCR_ONLINE:
        if (b == BTN_A) return gtn_tr("TYPE");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_X) return gtn_tr("DELETE");
        if (b == BTN_Y) return a->wz.entering_code || a->wz.entering_friend ? NULL : gtn_tr("MODE");
        if (b == BTN_START) return a->wz.entering_friend ? gtn_tr("ASK") : a->wz.entering_code ? gtn_tr("JOIN") : gtn_tr("CONNECT");
        return NULL;
    case SCR_NAME:
        if (b == BTN_A) return gtn_tr("TYPE");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_X) return gtn_tr("DELETE");
        if (b == BTN_Y) return gtn_tr("Aa");
        if (b == BTN_START) return gtn_tr("SAVE");
        return NULL;
    case SCR_WARPZONE:
        if (b == BTN_A) return a->wz.in_room ? NULL : gtn_tr("OK");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_X) return gtn_tr("REFRESH");
        return NULL;
    case SCR_FRIENDS:
        if (b == BTN_A) return gtn_tr("OK");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_X) return a->wz.fsel >= 2 ? gtn_tr("REMOVE") : NULL;
        if (b == BTN_Y) return a->wz.fsel >= 2 ? gtn_tr("BLOCK") : NULL;
        return NULL;
    case SCR_CONNECTING:
        return b == BTN_B ? gtn_tr("CANCEL") : NULL;
    case SCR_LOBBY:
        if (b == BTN_A) return gtn_tr("START");
        if (b == BTN_B) return gtn_tr("LEAVE");
        if (b == BTN_Y) return gtn_tr("TEAM");
        if (b == BTN_LB) return a->hosting ? gtn_tr("-BOT") : NULL;
        if (b == BTN_X) return a->hosting ? gtn_tr("+BOT") : NULL;
        if (b == BTN_RB) return a->hosting ? gtn_tr("BOT LEVEL") : NULL;
        if (b == BTN_BACK) return gtn_tr("NEWS");
        return NULL;
    case SCR_NEWS:
        if (b == BTN_B) return gtn_tr("CLOSE");
        if (b == BTN_LB) return gtn_tr("PAGE UP");
        if (b == BTN_RB) return gtn_tr("PAGE DOWN");
        return NULL;
    case SCR_INPUT:
    case SCR_RULES:
        if (b == BTN_A) return gtn_tr("CHANGE");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_Y) return gtn_tr("DEFAULT");
        return NULL;
    case SCR_CONTROLS:
        if (b == BTN_A) return gtn_tr("SET");
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_Y) return gtn_tr("RESET");
        return NULL;
    case SCR_REPLAYS:
        return b == BTN_B ? gtn_tr("BACK") : NULL;
    case SCR_REPLAY:
        if (b == BTN_B) return gtn_tr("BACK");
        if (b == BTN_X) return gtn_tr("-10 S");
        if (b == BTN_Y) return gtn_tr("+10 S");
        if (b == BTN_RB) return gtn_tr("SPEED");
        if (b == BTN_START) return gtn_rv.paused ? gtn_tr("PLAY") : gtn_tr("PAUSE");
        return NULL;
    default:
        return NULL;
    }
}

static int game_paused(const gtn_app *a);

/* TetriNET 2 rules: the touch player may hold a piece */
static int touch_hold(const gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev == DEV_KEYBOARD) return a->pl[i].client.ingame && a->pl[i].client.rules.hold;
    return 0;
}

static int touch_tn2(const gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].dev == DEV_KEYBOARD) return a->pl[i].client.ingame && a->pl[i].client.rules.tn2;
    return 0;
}

int gtn_touch_keys(const gtn_app *a, gtn_touch_key *k)
{
    int w = a->full_w, h = a->full_h;
    int sl, st, sr, sb;
    gtn_touch_safe_insets(&sl, &st, &sr, &sb, w, h);
    int m;
    int portrait = w < h;
    int u = portrait ? portrait_unit(w, h) : touch_unit(w, h, sl, sr, a->screen != SCR_GAME, &m);
    int sz = u * 19 / 20;
    /* never in the very corners, which rounded screens cut off */
    int top = st + u / 3;
    int cx = sl + u * 7 / 4, cy = h - sb - u * 2;        /* left cluster */
    int rx = w - sr - u * 7 / 4, ry = cy;                 /* right cluster */
    int n = 0;
#define KEY(X, Y, W, H, B, L, I, C) (k[n++] = (gtn_touch_key){(X) - (W) / 2, (Y) - (H) / 2, (W), (H), (B), (L), (I), (C), 0})
    int sw = u * 3 / 2, sh = u * 3 / 5;                   /* small keys along the top */
    if (portrait) {
        /* the band under the picture: PAUSE/DISCARD, then the specials, then the thumbs' keys */
        int band = h - portrait_band(a, w, h, sb);
        if (a->screen == SCR_GAME) {
            cx = sl + (w - sl - sr) / 4 + u / 8;
            rx = w - sr - (w - sl - sr) / 4 - u / 8;
            if (cx < sl + u * 3 / 2) cx = sl + u * 3 / 2;
            if (rx > w - sr - u * 3 / 2) rx = w - sr - u * 3 / 2;
            ry = cy;
            top = band + u / 4;
        }
    }
    if (a->screen == SCR_GAME) {
        /* left thumb moves, right thumb turns and drops */
        KEY(cx - u, cy, sz, sz, BTN_LEFT, NULL, TI_LEFT, NULL);
        KEY(cx + u, cy, sz, sz, BTN_RIGHT, NULL, TI_RIGHT, NULL);
        KEY(cx, cy + u, sz, sz, BTN_DOWN, NULL, TI_DOWN, NULL);
        KEY(rx - u, ry, sz, sz, BTN_B, NULL, TI_ROT_CCW, NULL);
        KEY(rx + u, ry, sz, sz, BTN_A, NULL, TI_ROT_CW, NULL);
        KEY(rx, ry + u, sz, sz, BTN_UP, NULL, TI_DROP, NULL);
        /* specials: choose the target on the left, use them on the right */
        int py = cy - u * 23 / 10, pw = u, ph = u * 4 / 5;
        KEY(cx - u * 11 / 20, py, pw, ph, BTN_LB, NULL, TI_LEFT, gtn_tr("TARGET"));
        KEY(cx + u * 11 / 20, py, pw, ph, BTN_RB, NULL, TI_RIGHT, NULL);
        KEY(rx - u * 11 / 20, py, pw, ph, BTN_X, gtn_tr("USE"), TI_NONE, gtn_tr("SPECIAL"));
        KEY(rx + u * 11 / 20, py, pw, ph, BTN_Y, gtn_tr("SELF"), TI_NONE, NULL);
        KEY(cx, top + sh / 2, sw, sh, BTN_START, gtn_tr("PAUSE"), TI_NONE, NULL);
        KEY(rx, top + sh / 2, sw, sh, BTN_BACK, game_paused(a) ? gtn_tr("END") : gtn_tr("DISCARD"), TI_NONE, NULL);
        /* hold (TetriNET 2) above the turns, where a thumb reaches it from rotate */
        if (touch_hold(a)) KEY(rx, ry - u, sz, sz * 3 / 4, BTN_RT, gtn_tr("HOLD"), TI_NONE, NULL);
        /* the inventory shuffle (TetriNET 2) near DISCARD, the other key that spends specials:
         * under it beside the picture, between PAUSE and DISCARD in the band of an upright screen */
        if (touch_tn2(a)) {
            if (portrait) KEY((cx + rx) / 2, top + sh / 2, sw, sh, BTN_LS, gtn_tr("SHUFFLE"), TI_NONE, NULL);
            else KEY(rx, top + sh * 3 / 2 + u / 8, sw, sh, BTN_LS, gtn_tr("SHUFFLE"), TI_NONE, NULL);
        }
        return n;
    }
    if (portrait) {
        /* rows of three wide keys under the picture, the main action last, bottom right */
        enum gtn_btn b[8];
        int main_at, nk = menu_keys(a, b, &main_at);
        int gap = u / 4, kw = (w - sl - sr - u / 2 - 2 * gap) / 3, kh = u * 4 / 5;
        int rows = (nk + 2) / 3, skip = rows * 3 - nk;
        int y0 = h - portrait_band(a, w, h, sb) + gap;
        for (int i = 0; i < nk; i++) {
            int c = (i + skip) % 3, r = (i + skip) / 3;
            int x = sl + u / 4 + c * (kw + gap) + kw / 2, y = y0 + r * (kh + gap) + kh / 2;
            KEY(x, y, kw, kh, b[i], menu_label(a, b[i]), TI_NONE, NULL);
            if (i == main_at) k[n - 1].primary = 1;
        }
        return n;
    }
    /* Menus: the screens' own rows and keys are tapped directly, so there is no d-pad; the
     * keys left are the screen's actions as wide buttons beside the picture. Back (or leave)
     * sits top left like an app bar's, the main action bottom right under the thumb, the
     * others down the right side. */
    int kw = u * 27 / 10, kh = u * 7 / 10, step = kh + u / 4;
    int ly = top + kh / 2, ry2 = top + kh / 2;
    static const enum gtn_btn left[] = {BTN_B, BTN_LB, BTN_BACK};
    static const enum gtn_btn right[] = {BTN_X, BTN_Y, BTN_RB};
    for (int i = 0; i < 3; i++) {
        const char *l = menu_label(a, left[i]);
        if (l) { KEY(cx, ly, kw, kh, left[i], l, TI_NONE, NULL); ly += step; }
    }
    for (int i = 0; i < 3; i++) {
        const char *l = menu_label(a, right[i]);
        if (l) { KEY(rx, ry2, kw, kh, right[i], l, TI_NONE, NULL); ry2 += step; }
    }
    /* the main action: Start, or A where that is the screen's own action (the lobby's START) */
    enum gtn_btn mainb = menu_label(a, BTN_START) ? BTN_START : BTN_A;
    const char *ml = menu_label(a, mainb);
    if (ml) {
        int my = h - sb - u / 3 - u * 9 / 20;
        KEY(rx, my, kw, u * 9 / 10, mainb, ml, TI_NONE, NULL);
        k[n - 1].primary = 1;
    }
#undef KEY
    return n;
}

static void press(gtn_app *a, enum gtn_dev dev, SDL_JoystickID pad, enum gtn_btn b, int down);

#define MAX_FINGERS 10
/* A finger holds a touch key (key >= 0), or touched the screen itself: a tap target (tap >= 0),
 * a drag on the news text (scroll), or nothing (in a game only the keys play). */
static struct {
    SDL_FingerID id;
    int key;
    enum gtn_btn b;
    int used;
    int tap;
    int scroll;
    int x0, y0, ax, ay;
    Uint32 t0;
} fingers[MAX_FINGERS];

static int touch_hit(const gtn_app *a, int x, int y)
{
    gtn_touch_key k[GTN_TOUCH_KEYS];
    int n = gtn_touch_keys(a, k), best = -1;
    long bestd = 0;
    for (int i = 0; i < n; i++) {
        /* a little slack around each key; the nearest centre wins */
        int sl = k[i].w / 6;
        if (x < k[i].x - sl || x > k[i].x + k[i].w + sl || y < k[i].y - sl || y > k[i].y + k[i].h + sl) continue;
        long dx = x - (k[i].x + k[i].w / 2), dy = y - (k[i].y + k[i].h / 2), d = dx * dx + dy * dy;
        if (best < 0 || d < bestd) { best = i; bestd = d; }
    }
    return best;
}

static int tap_hit(const gtn_app *a, int x, int y)
{
    for (int i = a->ntaps - 1; i >= 0; i--) {
        const gtn_tap *t = &a->taps[i];
        if (x >= t->x && x < t->x + t->w && y >= t->y && y < t->y + t->h) return i;
    }
    return -1;
}

static int game_paused(const gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED) return a->pl[i].client.paused;
    return 0;
}

static void touch_set(gtn_app *a, int slot, int key)
{
    if (fingers[slot].key == key) return;
    gtn_touch_key k[GTN_TOUCH_KEYS];
    int n = gtn_touch_keys(a, k);
    if (key >= n) key = -1;
    if (fingers[slot].key >= 0) {
        a->touch_down &= ~(1u << fingers[slot].b);
        press(a, DEV_KEYBOARD, 0, fingers[slot].b, 0);
    }
    fingers[slot].key = key;
    if (key >= 0) {
        fingers[slot].b = k[key].b;
        a->touch_down |= 1u << k[key].b;
        gtn_haptic(a, 0);
        /* END while paused: the moderator ends the game (Back+Start on a controller) */
        if (a->screen == SCR_GAME && k[key].b == BTN_BACK && game_paused(a)) { gtn_end_game(a); return; }
        press(a, DEV_KEYBOARD, 0, k[key].b, 1);
    }
}

/* A tap on the screen itself: choose the row (as the d-pad would) and press its button. On the
 * title a tap is also how a touch player joins, so the first tap joins and chooses at once. */
static void tap_fire(gtn_app *a, int i)
{
    gtn_tap t = a->taps[i];
    if (t.sel) *t.sel = t.val;
    if (t.sel2) *t.sel2 = t.val2;
    gtn_haptic(a, 0);
    if (t.b == GTN_TAP_NONE) return;
    if (a->screen == SCR_TITLE && t.b == BTN_A && owner(a, DEV_KEYBOARD, 0) < 0 && t.val != 4) {
        press(a, DEV_KEYBOARD, 0, BTN_A, 1);
        press(a, DEV_KEYBOARD, 0, BTN_A, 0);
        if (owner(a, DEV_KEYBOARD, 0) < 0) return;   /* no seat left */
    }
    if (a->screen == SCR_TITLE && t.b == BTN_A && t.val == 4 && owner(a, DEV_KEYBOARD, 0) < 0) {
        a->quit = 1;   /* Quit needs no seat */
        return;
    }
    press(a, DEV_KEYBOARD, 0, t.b, 1);
    press(a, DEV_KEYBOARD, 0, t.b, 0);
}

static void touch_event(gtn_app *a, const SDL_TouchFingerEvent *f)
{
    int x = (int)(f->x * (float)a->full_w), y = (int)(f->y * (float)a->full_h);
    int slot = -1;
    for (int i = 0; i < MAX_FINGERS; i++) if (fingers[i].used && fingers[i].id == f->fingerId) slot = i;
    if (f->type == SDL_FINGERDOWN && !a->touch_ui) { a->touch_ui = 1; return; }   /* first touch shows them */
    a->touch_ui = 1;
    if (f->type == SDL_FINGERDOWN && slot < 0) {
        for (int i = 0; i < MAX_FINGERS && slot < 0; i++)
            if (!fingers[i].used) {
                slot = i;
                memset(&fingers[i], 0, sizeof fingers[i]);
                fingers[i].used = 1; fingers[i].id = f->fingerId; fingers[i].key = -1; fingers[i].tap = -1;
            }
        if (slot < 0) return;
        int key = touch_hit(a, x, y);
        if (key < 0) {
            fingers[slot].x0 = fingers[slot].ax = x;
            fingers[slot].y0 = fingers[slot].ay = y;
            fingers[slot].t0 = f->timestamp;
            /* in a game only the keys play: a finger beside them presses one once it slides onto it */
            if (a->screen == SCR_GAME) return;
            if (a->screen == SCR_NEWS) { fingers[slot].scroll = 1; return; }
            fingers[slot].tap = tap_hit(a, x, y);
            /* the row lights up under the finger; it acts when the finger lifts there */
            if (fingers[slot].tap >= 0) {
                const gtn_tap *t = &a->taps[fingers[slot].tap];
                if (t->sel) *t->sel = t->val;
                if (t->sel2) *t->sel2 = t->val2;
            }
            return;
        }
    }
    if (slot < 0) return;
    if (fingers[slot].scroll) {
        /* the text follows the finger, a line at a time */
        int lh = 12 * (a->h >= 700 && a->w >= 1000 ? 2 : 1);
        while (fingers[slot].ay - y >= lh) { a->news_scroll++; fingers[slot].ay -= lh; }
        while (y - fingers[slot].ay >= lh) { if (a->news_scroll > 0) a->news_scroll--; fingers[slot].ay += lh; }
        if (f->type == SDL_FINGERUP) fingers[slot].used = 0;
        return;
    }
    if (fingers[slot].key < 0 && fingers[slot].tap != -1) {
        /* a tap on a row: fires on release over the same row; a drag away cancels it */
        if (f->type != SDL_FINGERUP) {
            int dx = x - fingers[slot].x0, dy = y - fingers[slot].y0;
            int lim = a->full_h / 20;
            if (dx * dx + dy * dy > lim * lim) fingers[slot].tap = -2;
            return;
        }
        int t = tap_hit(a, x, y), was = fingers[slot].tap;
        fingers[slot].used = 0;
        if (was >= 0 && t >= 0 && t < a->ntaps && was < a->ntaps && a->taps[t].sel == a->taps[was].sel &&
            a->taps[t].val == a->taps[was].val && a->taps[t].val2 == a->taps[was].val2 && a->taps[t].b == a->taps[was].b)
            tap_fire(a, t);
        return;
    }
    if (f->type == SDL_FINGERUP) {
        touch_set(a, slot, -1);
        fingers[slot].used = 0;
        return;
    }
    /* sliding from one key to the next presses the next (the d-pad, mostly) */
    int key = touch_hit(a, x, y);
    if (f->type == SDL_FINGERMOTION && key < 0) return;
    touch_set(a, slot, key);
}

void gtn_input_event(gtn_app *a, const SDL_Event *e)
{
    int in_game = a->screen == SCR_GAME;
    int typing = a->screen == SCR_ONLINE || a->screen == SCR_NAME;
    switch (e->type) {
    case SDL_FINGERDOWN:
    case SDL_FINGERUP:
    case SDL_FINGERMOTION:
        if (e->type == SDL_FINGERDOWN) gtn_im_touch();
        touch_event(a, &e->tfinger);
        break;
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        if (e->key.repeat) {
            /* text entry wants repeats for backspace; the game does its own repeat */
            if (typing && e->key.keysym.sym == SDLK_BACKSPACE) gtn_text_input(a, "\b");
            return;
        }
        SDL_Keycode k = e->key.keysym.sym;
        int down = e->type == SDL_KEYDOWN;
        if (down) gtn_im_key();
        if (in_game && a->menu_open) {
            /* the warp menu's keys, the same in every game: Esc resume, M mode, G switch game,
             * P players, Q held: quit to the menu */
            int mb = k == SDLK_ESCAPE ? (a->menu_page ? BTN_B : BTN_START) : k == SDLK_m ? BTN_Y : k == SDLK_g ? BTN_X
                   : k == SDLK_p ? BTN_RB : k == SDLK_q ? BTN_B : k == SDLK_UP ? BTN_UP : k == SDLK_DOWN ? BTN_DOWN
                   : k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE ? BTN_A : -1;
            if (mb >= 0) { press(a, DEV_KEYBOARD, 0, (enum gtn_btn)mb, down); return; }
        }
        if (in_game && k == SDLK_ESCAPE) { press(a, DEV_KEYBOARD, 0, BTN_START, down); return; }
        if (typing && down) {
            if (k == SDLK_BACKSPACE) { gtn_text_input(a, "\b"); return; }
            if (k == SDLK_RETURN || k == SDLK_KP_ENTER) { gtn_text_input(a, "\n"); return; }
        }
        if (in_game && down && k >= SDLK_1 && k <= SDLK_8) {
            int who = owner(a, DEV_KEYBOARD, 0);
            if (who >= 0) tn_client_special(&a->pl[who].client, (int)(k - SDLK_0));
            return;
        }
        if (typing && k != SDLK_ESCAPE && k != SDLK_UP && k != SDLK_DOWN &&
            k != SDLK_LEFT && k != SDLK_RIGHT && k != SDLK_TAB)
            return; /* typed characters arrive as text input */
        int b = key_button(k, in_game);
        if (b >= 0) press(a, DEV_KEYBOARD, 0, (enum gtn_btn)b, down);
        break;
    }
    case SDL_TEXTINPUT:
        if (typing) gtn_text_input(a, e->text.text);
        break;
    case SDL_CONTROLLERDEVICEADDED: {
        SDL_GameController *gc = SDL_GameControllerOpen(e->cdevice.which);
        if (gc) gtn_im_pad_connected(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(gc)));
        break;
    }
    case SDL_MOUSEMOTION:
        gtn_im_mouse((float)e->motion.xrel, (float)e->motion.yrel);
        break;
    case SDL_CONTROLLERDEVICEREMOVED: {
        int who = owner(a, DEV_PAD, e->cdevice.which);
        if (who >= 0) gtn_set_status(a, gtn_tr("Controller of %s disconnected - press A on any controller to take over"), a->pl[who].nick);
        SDL_GameController *gc = SDL_GameControllerFromInstanceID(e->cdevice.which);
        if (gc) SDL_GameControllerClose(gc);
        if (who >= 0) {
            /* the player stays in the game; the next unclaimed controller to press A takes over */
            gtn_button(a, who, DEV_PAD, e->cdevice.which, BTN_DOWN, 0);
            gtn_button(a, who, DEV_PAD, e->cdevice.which, BTN_BACK, 0);
            a->pl[who].stick_x = a->pl[who].stick_y = 0;
            a->pl[who].pad = -1;
            a->pl[who].hold = 0;
            /* the game waits for them: the pause menu says who, and hands the seat on */
            char why[120];
            snprintf(why, sizeof why, gtn_tr("Controller of %s disconnected"), a->pl[who].nick);
            gtn_menu_open(a, why);
        }
        gtn_im_pad_removed();
        break;
    }
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP: {
        int b = pad_button(e->cbutton.button);
        if (e->type == SDL_CONTROLLERBUTTONDOWN) gtn_im_pad(e->cbutton.which);
        if (e->type == SDL_CONTROLLERBUTTONDOWN && a->touch_ui) {
            /* a controller is in use: give the whole screen back (a touch shows them again) */
            int any = 0;
            for (int i = 0; i < MAX_FINGERS; i++) any |= fingers[i].used;
            if (!any) a->touch_ui = 0;
        }
        if (b >= 0) press(a, DEV_PAD, e->cbutton.which, (enum gtn_btn)b, e->type == SDL_CONTROLLERBUTTONDOWN);
        break;
    }
    case SDL_CONTROLLERAXISMOTION:
        if (e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX || e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY)
            stick(a, e->caxis.which, e->caxis.axis, e->caxis.value);
        else if (e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
            /* the left trigger doubles as LB, for pads without shoulder buttons; the right one
             * is a button of its own (hold piece) */
            int who = owner(a, DEV_PAD, e->caxis.which);
            static int held[64][2];
            int t = e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
            int *h = &held[e->caxis.which & 63][t];
            int nv = e->caxis.value > 20000 ? 1 : e->caxis.value < 8000 ? 0 : *h;
            if (nv != *h) {
                *h = nv;
                if (who >= 0) gtn_button(a, who, DEV_PAD, e->caxis.which, t ? BTN_RT : BTN_LB, nv);
            }
        }
        break;
    default: break;
    }
}

void gtn_input_update(gtn_app *a, int dt_ms)
{
    if (a->screen != SCR_GAME) {
        for (int i = 0; i < GTN_MAX_LOCAL; i++) a->pl[i].hold = 0;
        return;
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        gtn_local *p = &a->pl[i];
        if (!p->active || !p->hold) continue;
        p->repeat_ms -= dt_ms;
        if (p->client.spawn_wait > 0) {
            /* no piece to move: the held key moves the next one the moment it is there */
            if (p->repeat_ms < 0) p->repeat_ms = 0;
            continue;
        }
        while (p->repeat_ms <= 0) {
            tn_client_action(&p->client, p->hold < 0 ? TN_ACT_LEFT : TN_ACT_RIGHT);
            p->repeat_ms += gtn_repeat_interval(a->settings.repeat_profile);
        }
    }
}
