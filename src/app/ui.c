/*
 * gtetrinet-ng — drawing the screens.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "app.h"
#include "achieve.h"
#include "baseline.h"
#include "render.h"
#include "replay.h"
#include "sound.h"
#include "themes.h"
#include "i18n.h"
#include "version.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>

const char *const gtn_osk_rows[] = {
    "1 2 3 4 5 6 7 8 9 0",
    "q w e r t y u i o p",
    "a s d f g h j k l",
    "z x c v b n m . - :",
    "DEL GO",
};
int gtn_osk_nrows(void) { return (int)(sizeof gtn_osk_rows / sizeof *gtn_osk_rows); }

/* Names are one word, so there is no space key; Aa switches to capitals. */
const char *const gtn_name_rows[] = {
    "1 2 3 4 5 6 7 8 9 0",
    "q w e r t y u i o p",
    "a s d f g h j k l _",
    "z x c v b n m . - !",
    "Aa DEL OK",
};
int gtn_name_nrows(void) { return (int)(sizeof gtn_name_rows / sizeof *gtn_name_rows); }

static gtn_color BG = {0x0b, 0x0d, 0x14, 255};
static gtn_color PANEL = {0x16, 0x19, 0x24, 255};
static gtn_color TEXT = {0xe6, 0xe8, 0xf0, 255};
static gtn_color MUTED = {0x8a, 0x90, 0xa6, 255};
static gtn_color ACCENT = {0xff, 0xc8, 0x3d, 255};
static gtn_color BAD = {0xff, 0x4a, 0x4a, 255};

static int ts(const gtn_app *a) { return a->h >= 700 && a->w >= 1000 ? 2 : 1; }

/* Something a finger can tap, in the screen's coordinates (only while the touch controls are
 * on). Later ones win where two overlap. */
static void gtn_tap_add2(gtn_app *a, int x, int y, int w, int h, int *sel, int val, int *sel2, int val2, enum gtn_btn b)
{
    if (!a->touch_ui || a->ntaps >= GTN_TAPS || w <= 0 || h <= 0) return;
    a->taps[a->ntaps++] = (gtn_tap){x + a->view_x, y + a->view_y, w, h, sel, val, sel2, val2, b};
}
static void gtn_tap_add(gtn_app *a, int x, int y, int w, int h, int *sel, int val, enum gtn_btn b)
{
    gtn_tap_add2(a, x, y, w, h, sel, val, NULL, 0, b);
}

/* the client whose view of the lobby we show: the first connected local player */
static const tn_client *view_client(const gtn_app *a)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED) return &a->pl[i].client;
    return NULL;
}

/* which local player (index) sits in a slot, -1 if a remote one */
static int local_of_slot(const gtn_app *a, int slot)
{
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && a->pl[i].client.me == slot) return i;
    return -1;
}

static void hints(gtn_app *a, const char *text)
{
    if (a->touch_ui) return;   /* the touch keys say what they do */
    int s = ts(a);
    gtn_fill(0, a->h - 14 * s, a->w, 14 * s, PANEL);
    /* controller glyphs or keycaps, whichever was used last */
    char rich[600];
    gtn_hint_rich(text, rich, sizeof rich);
    gtn_rich_fit(8 * s, a->h - 11 * s, s, a->w - 16 * s, MUTED, rich);
}

static void status_line(gtn_app *a)
{
    if (!a->status[0]) return;
    int s = ts(a);
    int w = gtn_text_width(s, a->status) + 24 * s;
    if (w > a->w - 20) w = a->w - 20;
    int x = (a->w - w) / 2, y = a->h - 44 * s;
    gtn_fill(x, y, w, 20 * s, gtn_rgb(0x40, 0x16, 0x16));
    gtn_text_fit(x + 12 * s, y + 6 * s, s, w - 24 * s, TEXT, a->status);
}

void gtn_logo_at(gtn_app *a, int y, int s)
{
    /* "gtetrinet-ng" with each letter in a block colour */
    static const gtn_color cols[] = {{0x2f, 0x6b, 0xff, 255}, {0xff, 0xd2, 0x2e, 255}, {0x2e, 0xc8, 0x4a, 255},
                                     {0xb0, 0x4a, 0xff, 255}, {0xff, 0x3b, 0x3b, 255}};
    const char *t = "GTetrinet NG";
    int x = (a->w - gtn_text_width(s, t)) / 2, sh = s > 2 ? s / 2 : 1;
    for (int i = 0; t[i]; i++) {
        char c[2] = {t[i], 0};
        gtn_text(x + sh, y + sh, s, gtn_rgb(0, 0, 0), c);
        x += gtn_text(x, y, s, cols[i % 5], c);
    }
}

static void logo(gtn_app *a, int y) { gtn_logo_at(a, y, a->w >= 1000 ? 7 : 4); }

/* A seat on the title screen: "P<n>" in the player's colour, the name and the device. Cards are
 * GTN_CARD_H * s high: P label (16 s), name and device (12 s each) with gaps. */
#define GTN_CARD_H 52
static void player_card(gtn_app *a, int i, int x, int y, int w, int h)
{
    int s = ts(a);
    const gtn_local *p = &a->pl[i];
    gtn_color pc = gtn_player_color(i);
    gtn_fill(x, y, w, h, PANEL);
    if (!p->active) {
        gtn_frame(x, y, w, h, 1, gtn_rgb(0x2a, 0x2e, 0x3c));
        if (a->touch_ui) { gtn_text_center_fit(x + w / 2, y + h / 2 - 4 * s, s, w - 8, MUTED, gtn_tr("- free -")); return; }
        gtn_text_center_fit(x + w / 2, y + h / 2 - 12 * s, s, w - 8, MUTED, gtn_tr("Press A"));
        gtn_text_center_fit(x + w / 2, y + h / 2 + 2 * s, s, w - 8, MUTED, gtn_tr("to join"));
        return;
    }
    gtn_frame(x, y, w, h, 2 * s, pc);
    char n[32];
    snprintf(n, sizeof n, "P%d", i + 1);
    gtn_text(x + 6 * s, y + 6 * s, 2 * s, pc, n);
    gtn_text_fit(x + 6 * s, y + h - 28 * s, s, w - 12 * s, TEXT, p->nick);
    if (gtn_acc_available() && p->dev != DEV_BOT)
        gtn_text_fit(x + 30 * s, y + 10 * s, s, w - 36 * s, p->account[0] ? MUTED : BAD, p->account[0] ? gtn_tr("account") : gtn_tr("guest"));
    gtn_text_fit(x + 6 * s, y + h - 14 * s, s, w - 12 * s, MUTED,
                 gtn_tr(p->dev == DEV_BOT ? "Computer" : p->dev == DEV_KEYBOARD ? "Keyboard" : p->pad < 0 ? "No pad!" : "Gamepad"));
}

static void draw_title(gtn_app *a)
{
    int s = ts(a);
    logo(a, a->h / 10);
    char v[96];
    snprintf(v, sizeof v, gtn_tr("TetriNET for up to 12 players - version %s"), TN_VERSION);
    gtn_text_center_fit(a->w / 2, a->h / 10 + (a->w >= 1000 ? 70 : 40), s, a->w - 32, MUTED, v);

    /* the seats in two rows of six */
    enum { PER_ROW = (GTN_MAX_LOCAL + 1) / 2 };
    int cw = (a->w - 40) / PER_ROW, chh = GTN_CARD_H * s, gap = 4 * s;
    if (cw > 170) cw = 170;
    int x0 = (a->w - cw * PER_ROW) / 2, y0 = a->h / 10 + (a->w >= 1000 ? 92 : 58);
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        player_card(a, i, x0 + (i % PER_ROW) * cw + 3, y0 + (i / PER_ROW) * (chh + gap), cw - 6, chh);
    int cards_h = 2 * chh + gap;

    static const char *const items[] = {N_("Play here (everyone on this screen)"), N_("Play online"),
                                        N_("Play over Warpzone"), N_("What's new"), N_("Quit"),
                                        N_("Warp: play again as last time"), N_("Replays")};
    int order[8], nitems = gtn_title_items(a, order);
    int y = y0 + cards_h + 24 * s;
    int step = nitems > 6 ? 20 * s : nitems > 5 ? 23 * s : a->wz.available ? 30 * s : 34 * s;
    for (int k = 0; k < nitems; k++) {
        int i = order[k];
        int sel = a->menu_sel == i;
        const char *item = gtn_tr(items[i]);
        int ms = gtn_text_scale(2 * s, a->w - 48 * s, item);
        int w = gtn_text_width(ms, item);
        int tw = w + 24 * s > a->w / 2 ? w + 24 * s : a->w / 2;
        gtn_tap_add(a, (a->w - tw) / 2, y - 6 * s, tw, step, &a->menu_sel, i, BTN_A);
        if (sel) gtn_fill((a->w - w) / 2 - 12 * s, y - 6 * s, w + 24 * s, step < 28 * s ? step : 28 * s, gtn_rgb(0x2a, 0x30, 0x48));
        gtn_text_center_fit(a->w / 2, y, ms, a->w - 48 * s, sel ? ACCENT : TEXT, item);
        y += step;
    }
    if (a->touch_ui && gtn_local_count(a) == 0)
        gtn_text_center_fit(a->w / 2, y + 6 * s, s, a->w - 32, ACCENT, gtn_tr("Tap a game to play; controllers join with A"));
    else if (a->touch_ui)
        gtn_text_center_fit(a->w / 2, y + 6 * s, s, a->w - 32, MUTED, gtn_tr("Your name: tap NAME"));
    else if (gtn_local_count(a) == 0)
        gtn_text_center_fit(a->w / 2, y + 6 * s, s, a->w - 32, ACCENT, gtn_tr("Everyone who wants to play: press A on your controller (or Enter)"));
    else if (gtn_acc_available())
        gtn_text_center_fit(a->w / 2, y + 6 * s, s, a->w - 32, MUTED, gtn_tr("Account, name and team: press Y on your controller (or N on the keyboard)"));
    else
        gtn_text_center_fit(a->w / 2, y + 6 * s, s, a->w - 32, MUTED, gtn_tr("Your name: press Y on your controller (or N on the keyboard)"));
    hints(a, gtn_tr("A/Enter: join / choose   B: leave   Up/Down: menu   X/S: options"));
}

/* The language row names each choice in its own language, and Automatic in the current one. */
static void language_value(char *out, size_t n, int choice)
{
    if (choice > LANG_AUTO && choice < LANG_CHOICES) snprintf(out, n, "%s", gtn_lang_endonym((enum gtn_lang)(choice - 1)));
    else snprintf(out, n, gtn_tr("Automatic (%s)"), gtn_lang_endonym(gtn_lang_detect()));
}

static void choice_row(gtn_app *a, int *var, int row, int y, const char *label, const char *value)
{
    int s = ts(a), sel = *var == row;
    char buf[128];
    /* a finger: the left third goes back a choice, the right third on, the middle like A */
    int x0 = a->w / 6, tw = a->w * 2 / 3;
    gtn_tap_add(a, x0, y - 4 * s, tw / 3, 40 * s, var, row, BTN_LEFT);
    gtn_tap_add(a, x0 + tw / 3, y - 4 * s, tw - 2 * (tw / 3), 40 * s, var, row, BTN_A);
    gtn_tap_add(a, x0 + tw - tw / 3, y - 4 * s, tw / 3, 40 * s, var, row, BTN_RIGHT);
    if (sel) gtn_fill(a->w / 6, y - 4 * s, a->w * 2 / 3, 40 * s, gtn_rgb(0x2a, 0x30, 0x48));
    gtn_text_center_fit(a->w / 2, y, 2 * s, a->w - 32, sel ? TEXT : MUTED, label);
    snprintf(buf, sizeof buf, "< %s >", value);
    gtn_text_center_fit(a->w / 2, y + 20 * s, 2 * s, a->w - 32, sel ? ACCENT : TEXT, buf);
}

static void option_row(gtn_app *a, int row, int y, const char *label, const char *value)
{
    choice_row(a, &a->options_row, row, y, label, value);
}

static const char *rule_set_name(const gtn_app *a)
{
    return gtn_tr(a->settings.rules_tn2 ? N_("TetriNET 2") : N_("Classic TetriNET"));
}

static const char *piece_mix_name(int mix)
{
    switch (mix) {
    case TN_PIECES_NO_SZ: return gtn_tr("No S/Z pieces");
    case TN_PIECES_LONG_BARS: return gtn_tr("More long bars");
    case GTN_PIECES_CUSTOM: return gtn_tr("Own piece mix");
    default: return gtn_tr("Classic mix");
    }
}

static const char *entry_delay_name(int ms, char *buf, size_t n)
{
    if (ms < 0) return gtn_tr("Each player's own");
    if (ms == 0) return gtn_tr("No pause");
    snprintf(buf, n, gtn_tr("%d ms"), ms);
    return buf;
}

/* The own piece mix: a share per piece, and what that makes of 100 %. */
static void draw_pieces(gtn_app *a)
{
    int s = ts(a), y = a->h >= 440 * s ? a->h / 16 : 20 * s, rowh = a->h >= 440 * s ? 34 * s : 30 * s;
    char buf[64];
    gtn_text_center_fit(a->w / 2, y, 3 * s, a->w - 32, TEXT, gtn_tr("Own piece mix"));
    y += 30 * s;
    gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("More shares, more often: each piece gets its share of all pieces."));
    y += 22 * s;
    tn_rules r;
    tn_rules_default(&r);
    tn_rules_piece_shares(&r, a->settings.piece_shares);
    int x0 = a->w / 6, tw = a->w * 2 / 3, cell = 6 * s;
    for (int i = 0; i < 7; i++, y += rowh) {
        int sel = a->pieces_row == i;
        gtn_tap_add(a, x0, y - 4 * s, tw / 3, rowh - 4 * s, &a->pieces_row, i, BTN_LEFT);
        gtn_tap_add(a, x0 + tw / 3, y - 4 * s, tw - 2 * (tw / 3), rowh - 4 * s, &a->pieces_row, i, BTN_A);
        gtn_tap_add(a, x0 + tw - tw / 3, y - 4 * s, tw / 3, rowh - 4 * s, &a->pieces_row, i, BTN_RIGHT);
        if (sel) gtn_fill(x0, y - 4 * s, tw, rowh - 4 * s, gtn_rgb(0x2a, 0x30, 0x48));
        /* the piece itself, as it spawns, centred on its own cells in the left third */
        const char (*shape)[4] = tn_block_shape(i, 0);
        int minx = 4, maxx = -1, miny = 4, maxy = -1;
        for (int yy = 0; yy < 4; yy++)
            for (int xx = 0; xx < 4; xx++)
                if (shape[yy][xx]) {
                    if (xx < minx) minx = xx;
                    if (xx > maxx) maxx = xx;
                    if (yy < miny) miny = yy;
                    if (yy > maxy) maxy = yy;
                }
        int px = x0 + tw / 6 - (minx + maxx + 1) * cell / 2, py = y - 4 * s + (rowh - 4 * s) / 2 - (miny + maxy + 1) * cell / 2;
        gtn_shape(px, py, cell, shape, sel ? 255 : 170);
        snprintf(buf, sizeof buf, "< %d >", a->settings.piece_shares[i]);
        gtn_text_center_fit(a->w / 2, y + (rowh - 12 * s) / 2 - 2 * s, 2 * s, tw / 3, sel ? ACCENT : TEXT, buf);
        snprintf(buf, sizeof buf, "%d %%", r.blockfreq[i]);
        gtn_text_center_fit(x0 + tw - tw / 6, y + (rowh - 12 * s) / 2 - 2 * s, 2 * s, tw / 3, sel ? TEXT : MUTED, buf);
    }
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   Left/Right: change   Y: all the same   B/Esc: back"));
}

static void draw_rules(gtn_app *a)
{
    if (a->pieces_edit) { draw_pieces(a); return; }
    int s = ts(a), y = a->h >= 440 * s ? a->h / 16 : 20 * s, gap = 44 * s;
    char buf[128];
    gtn_text_center_fit(a->w / 2, y, 3 * s, a->w - 32, TEXT, gtn_tr("Rules for games here"));
    y += 30 * s;
    gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("For games on this machine; online servers set their own."));
    y += 22 * s;
    const gtn_settings *st = &a->settings;
    choice_row(a, &a->rules_row, 0, y, gtn_tr("Rule set"), rule_set_name(a));
    y += gap;
    choice_row(a, &a->rules_row, 1, y, gtn_tr("Specials"), gtn_tr(st->specials_off ? N_("Off (pure)") : N_("On")));
    y += gap;
    snprintf(buf, sizeof buf, "%d", st->special_lines);
    choice_row(a, &a->rules_row, 2, y, gtn_tr("Lines cleared per special"), st->specials_off ? "-" : buf);
    y += gap;
    if (st->garbage) snprintf(buf, sizeof buf, gtn_tr("%d rows"), st->garbage);
    choice_row(a, &a->rules_row, 3, y, gtn_tr("Starting garbage"), st->garbage ? buf : gtn_tr("None"));
    y += gap;
    choice_row(a, &a->rules_row, 4, y, gtn_tr("Pieces"), piece_mix_name(st->pieces));
    y += gap;
    choice_row(a, &a->rules_row, 5, y, gtn_tr("Pause before the next piece"), entry_delay_name(st->entry_delay, buf, sizeof buf));
    y += gap + 4 * s;
    if (!a->status[0] && y + 10 * s <= a->h - 14 * s) {
        const char *note = gtn_tr("The next game started here uses them.");
        if (a->rules_row == 4 && st->pieces == GTN_PIECES_CUSTOM) note = gtn_tr("A: set how often each piece comes");
        else if (a->rules_row == 5) note = gtn_tr("The same for everybody here; other TetriNET clients keep their own.");
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, note);
    }
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   Left/Right/A: change   Y: default   B/Esc/Start: back"));
}

static void draw_input_options(gtn_app *a)
{
    int s = ts(a), y = a->h >= 440 * s ? a->h / 20 : 24 * s;
    char buf[128];
    gtn_text_center_fit(a->w / 2, y, 3 * s, a->w - 32, TEXT, gtn_tr("Options"));
    y += 36 * s;
    option_row(a, 0, y, gtn_tr("Movement repeat"), gtn_tr(gtn_repeat_name(a->settings.repeat_profile)));
    /* seven rows leave room for the repeat timings only on a tall screen, or while that row is chosen */
    int roomy = a->h >= 440 * s;
    if (roomy || a->options_row == 0) {
        y += 46 * s;
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("Holding Left/Right moves repeatedly after a short delay."));
        y += 11 * s;
        snprintf(buf, sizeof buf, gtn_tr("First repeat: %d ms   Next repeats: every %d ms"),
                 gtn_repeat_delay(a->settings.repeat_profile), gtn_repeat_interval(a->settings.repeat_profile));
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, TEXT, buf);
        y += 18 * s;
    } else {
        y += 42 * s;
    }
    language_value(buf, sizeof buf, a->settings.lang);
    int gap = roomy || a->options_row != 0 ? 42 * s : 38 * s;
    option_row(a, 1, y, gtn_tr("Language"), buf);
    y += gap;
    option_row(a, 2, y, gtn_tr("Controller buttons"),
               gtn_tr(gtn_pad_is_default(a->settings.pad_map) || !gtn_pad_valid(a->settings.pad_map) ? N_("Standard") : N_("Custom")));
    y += gap;
    option_row(a, 3, y, gtn_tr("Sound effects"), gtn_tr(gtn_volume_name(a->settings.volume)));
    y += gap;
    option_row(a, 4, y, gtn_tr("Controller rumble"), gtn_tr(a->settings.rumble_off ? N_("Off") : N_("On")));
    y += gap;
    if (gtn_host_custom(&a->settings)) snprintf(buf, sizeof buf, gtn_tr("%s, custom"), rule_set_name(a));
    else snprintf(buf, sizeof buf, "%s", rule_set_name(a));
    option_row(a, 5, y, gtn_tr("Rules for games here"), buf);
    y += gap;
    option_row(a, 6, y, gtn_tr("Block style"), gtn_theme_label(&a->settings));
    y += gap + 4 * s;
    /* the status line (a failed save) takes this place at Deck height */
    if (!a->status[0] && y + 10 * s <= a->h - 14 * s)
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED,
                            a->options_row == 6 && gtn_catalog_available() ? gtn_tr("A: more block themes from Warpzone")
                                                                           : gtn_tr("Saved for all local players, keyboard and controllers."));
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   Left/Right/A: change   Y: default   B/Esc/Start: back"));
}

static void draw_controls(gtn_app *a)
{
    int s = ts(a), y = a->h / 10;
    gtn_text_center_fit(a->w / 2, y, 3 * s, a->w - 32, TEXT, gtn_tr("Controller buttons"));
    y += 34 * s;
    gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("In a game, for every controller. Left/Right/Down move, Start pauses."));
    y += 22 * s;
    int x0 = a->w / 8, x1 = a->w - a->w / 8, rowh = 26 * s;
    /* one text size for all rows, the largest at which the longest label still fits */
    int scale = 2 * s, namew = gtn_text_width(scale, gtn_btn_name(BTN_START)) + 24 * s;
    for (int i = 0; i < PAD_ACTIONS; i++) {
        int k = gtn_text_scale(2 * s, x1 - x0 - 16 * s - namew, gtn_tr(gtn_pad_action_name(i)));
        if (k < scale) scale = k;
    }
    int map[PAD_ACTIONS];
    memcpy(map, a->settings.pad_map, sizeof map);
    if (!gtn_pad_valid(map)) gtn_pad_defaults(map);
    for (int i = 0; i < PAD_ACTIONS; i++, y += rowh) {
        int sel = a->controls_row == i;
        gtn_tap_add(a, x0, y - 4 * s, x1 - x0, rowh, &a->controls_row, i, BTN_A);
        if (sel) gtn_fill(x0, y - 4 * s, x1 - x0, rowh - 2 * s, gtn_rgb(0x2a, 0x30, 0x48));
        gtn_text_fit(x0 + 8 * s, y, scale, x1 - x0 - 16 * s - namew, sel ? TEXT : MUTED, gtn_tr(gtn_pad_action_name(i)));
        const char *name = sel && a->controls_capture ? "?" : gtn_btn_name(map[i]);
        gtn_text(x1 - 8 * s - gtn_text_width(scale, name), y, scale, sel ? ACCENT : TEXT, name);
    }
    y += 8 * s;
    if (a->controls_capture) {
        char buf[160];
        snprintf(buf, sizeof buf, gtn_tr("Press the controller button for: %s"), gtn_tr(gtn_pad_action_name(a->controls_row)));
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, ACCENT, buf);
    } else {
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("A button that is taken swaps with the old one."));
    }
    status_line(a);
    hints(a, a->controls_capture ? gtn_tr("Press a button on the controller   Start or any key: cancel")
                                 : gtn_tr("Up/Down: choose   A: new button   Y: all standard   B/Start: back"));
}

/* Draws the keys from y down and returns the y below the last row. */
static int draw_osk(gtn_app *a, const char *const *rows, int nrows, int ky, int shift)
{
    int s = ts(a), kh = 30 * s;
    for (int r = 0; r < nrows; r++) {
        char key[8];
        int n = 0;
        for (const char *q = rows[r]; *q; ) { q = tn_word(q, key, sizeof key); n++; }
        int kw = r == nrows - 1 ? 80 * s : 34 * s;
        int x = (a->w - n * (kw + 4 * s)) / 2, col = 0;
        for (const char *q = rows[r]; *q; col++) {
            q = tn_word(q, key, sizeof key);
            int sel = r == a->osk_row && col == a->osk_col;
            gtn_tap_add2(a, x - 2 * s, ky - 2 * s, kw + 4 * s, kh + 4 * s, &a->osk_row, r, &a->osk_col, col, BTN_A);
            if (shift && !key[1] && key[0] >= 'a' && key[0] <= 'z') key[0] = (char)(key[0] - 'a' + 'A');
            gtn_fill(x, ky, kw, kh, sel ? gtn_rgb(0x3a, 0x44, 0x6a) : PANEL);
            if (sel) gtn_frame(x, ky, kw, kh, s, ACCENT);
            gtn_text_center(x + kw / 2, ky + kh / 2 - 8 * s, 2 * s, sel ? ACCENT : TEXT, gtn_tr(key));
            x += kw + 4 * s;
        }
        ky += kh + 4 * s;
    }
    return ky;
}

static void draw_name(gtn_app *a)
{
    int s = ts(a), who = a->name_who;
    char buf[160];
    snprintf(buf, sizeof buf, gtn_tr("Name for P%d"), who + 1);
    gtn_text_center_fit(a->w / 2, a->h / 10, 3 * s, a->w - 32, gtn_player_color(who), buf);
    gtn_text_center_fit(a->w / 2, a->h / 10 + 36 * s, s, a->w - 32, MUTED,
                        gtn_tr("Everyone sees it, online too. One word, at most 15 characters."));
    int bw = a->w / 2, bx = (a->w - bw) / 2, by = a->h / 10 + 56 * s;
    gtn_fill(bx, by, bw, 28 * s, PANEL);
    gtn_frame(bx, by, bw, 28 * s, s, gtn_player_color(who));
    snprintf(buf, sizeof buf, "%s_", a->entry);
    gtn_text_fit(bx + 8 * s, by + 6 * s, 2 * s, bw - 16 * s, TEXT, buf);
    int ky = draw_osk(a, gtn_name_rows, gtn_name_nrows(), by + 50 * s, a->osk_shift);
    gtn_text_center_fit(a->w / 2, ky + 12 * s, s, a->w - 32, MUTED, gtn_tr("Saved for this seat; the next game uses it."));
    status_line(a);
    hints(a, gtn_tr("D-pad/A: type   X: delete   Y: Aa   Start: save   B: back"));
}

static void draw_online(gtn_app *a)
{
    int s = ts(a);
    int code = a->wz.entering_code, fr = a->wz.entering_friend;
    gtn_text_center_fit(a->w / 2, a->h / 10, 3 * s, a->w - 32, TEXT, gtn_tr(fr ? "Friends" : code ? "Play over Warpzone" : "Play online"));
    gtn_text_center_fit(a->w / 2, a->h / 10 + 36 * s, s, a->w - 32, MUTED,
                        gtn_tr(fr == 1 ? "Their Warpzone name"
                               : fr == 2 ? "Their friend code (they see it at the top of their Friends)"
                               : code ? "The code of the room (the host sees it in the lobby)" : "Server address (TetriNET 1.13 or gtetrinet-ng-server)"));
    int bw = a->w * 2 / 3, bx = (a->w - bw) / 2, by = a->h / 10 + 56 * s;
    gtn_fill(bx, by, bw, 28 * s, PANEL);
    gtn_frame(bx, by, bw, 28 * s, s, ACCENT);
    char buf[160];
    snprintf(buf, sizeof buf, "%s_", a->entry);
    gtn_text_fit(bx + 8 * s, by + 6 * s, 2 * s, bw - 16 * s, TEXT, buf);

    int ky = draw_osk(a, gtn_osk_rows, gtn_osk_nrows(), by + 50 * s, 0);
    if (fr) {
        status_line(a);
        hints(a, gtn_tr("D-pad/A: type   X: delete   Start/GO/Enter: ask   B/Esc: back"));
        return;
    }
    if (code) {
        status_line(a);
        hints(a, gtn_tr("D-pad/A: type   X: delete   Start/GO/Enter: join   B/Esc: back"));
        return;
    }
    snprintf(buf, sizeof buf, gtn_tr("Mode: %s (Y to change)"), a->settings.fast ? "TetriFast" : gtn_tr("classic TetriNET"));
    gtn_text_center_fit(a->w / 2, ky + 12 * s, s, a->w - 32, MUTED, buf);
    gtn_text_center_fit(a->w / 2, ky + 28 * s, s, a->w - 32, MUTED, gtn_tr("Everybody who joined plays on that server, each as their own player."));
    status_line(a);
    hints(a, gtn_tr("D-pad/A: type   X: delete   Start/GO/Enter: connect   B/Esc: back"));
}

/* one line about a server: what the background query found out */
static void server_status(const gtn_server_entry *e, char *out, size_t n, gtn_color *col)
{
    *col = MUTED;
    if (e->state == GTN_PROBE_ASKING) { snprintf(out, n, "%s", gtn_tr("asking...")); return; }
    if (e->state != GTN_PROBE_DONE) { out[0] = 0; return; }
    if (!e->res.reachable) { *col = BAD; snprintf(out, n, "%s", gtn_tr("not reachable")); return; }
    *col = TEXT;
    if (!e->res.answered) { snprintf(out, n, gtn_tr("online, %d ms"), e->res.ms); return; }
    if (e->res.players > 0) *col = ACCENT;
    if (e->res.nchan == 1) snprintf(out, n, gtn_tr("%d playing, one channel, %d ms"), e->res.players, e->res.ms);
    else snprintf(out, n, gtn_tr("%d playing, %d channels, %d ms"), e->res.players, e->res.nchan, e->res.ms);
}

static void draw_servers(gtn_app *a)
{
    int s = ts(a);
    gtn_browser *br = &a->browser;
    gtn_text_center_fit(a->w / 2, a->h / 14, 3 * s, a->w - 32, TEXT, gtn_tr("Play online"));
    gtn_text_center_fit(a->w / 2, a->h / 14 + 32 * s, s, a->w - 32, MUTED,
                        gtn_tr("Servers you played on and public TetriNET servers, asked who is there right now"));
    int bw = a->w * 5 / 6, bx = (a->w - bw) / 2, by = a->h / 14 + 50 * s, row = 20 * s;
    int rows = br->n + 1;
    gtn_fill(bx, by, bw, row * rows + 8 * s, PANEL);
    char buf[320];
    for (int i = 0; i < rows; i++) {
        int y = by + 4 * s + i * row, sel = br->sel == i;
        gtn_tap_add(a, bx, y, bw, row, &a->browser.sel, i, BTN_A);
        if (sel) gtn_fill(bx + 2 * s, y, bw - 4 * s, row, gtn_rgb(0x2a, 0x30, 0x48));
        if (i == br->n) {
            gtn_text_fit(bx + 10 * s, y + 3 * s, 2 * s, bw - 20 * s, sel ? ACCENT : TEXT, gtn_tr("Type an address..."));
            continue;
        }
        const gtn_server_entry *e = &br->e[i];
        int nw = bw * 2 / 5, tw = 11 * 8 * s;
        gtn_text_fit(bx + 10 * s, y + 3 * s, 2 * s, nw - 10 * s, sel ? ACCENT : TEXT, e->addr);
        gtn_text_fit(bx + nw + 4 * s, y + 7 * s, s, tw, MUTED, gtn_tr(e->known ? "public" : "recent"));
        gtn_color col;
        server_status(e, buf, sizeof buf, &col);
        int sx = bx + nw + tw + 8 * s;
        gtn_text_fit(sx, y + 7 * s, s, bx + bw - sx - 8 * s, col, buf);
    }

    /* the chosen server in more detail: its version and the busiest channels */
    int y = by + row * rows + 20 * s;
    if (br->sel < br->n) {
        const gtn_server_entry *e = &br->e[br->sel];
        if (e->state == GTN_PROBE_DONE && !e->res.reachable) {
            char why[160];
            gtn_tr_log(gtn_tr(e->res.err), why, sizeof why);
            snprintf(buf, sizeof buf, "%s: %s", e->addr, why);
            gtn_text_fit(bx, y, s, bw, BAD, buf);
        } else if (e->state == GTN_PROBE_DONE && !e->res.answered) {
            gtn_text_fit(bx, y, s, bw, MUTED, gtn_tr("This server does not tell who is playing; connect to see."));
        } else if (e->state == GTN_PROBE_DONE) {
            snprintf(buf, sizeof buf, gtn_tr("Server: %s"), e->res.version[0] ? e->res.version : "?");
            gtn_text_fit(bx, y, s, bw, MUTED, buf);
            int shown[TN_QUERY_CHANNELS] = {0};
            int nch = e->res.nchan < TN_QUERY_CHANNELS ? e->res.nchan : TN_QUERY_CHANNELS, k;
            for (k = 0; k < 4 && k < nch; k++) {
                int best = -1;
                for (int c = 0; c < nch; c++)
                    if (!shown[c] && (best < 0 || e->res.chan[c].players > e->res.chan[best].players)) best = c;
                shown[best] = 1;
                const tn_query_channel *ch = &e->res.chan[best];
                snprintf(buf, sizeof buf, "#%s  %d/%d  %s", ch->name, ch->players, ch->max, ch->desc);
                gtn_text_fit(bx + 8 * s, y + (14 + k * 12) * s, s, bw - 8 * s, ch->players ? TEXT : MUTED, buf);
            }
            if (nch) gtn_text_fit(bx, y + (18 + k * 12) * s, s, bw, MUTED, gtn_tr("Local players join the server's first channel."));
        }
    }
    snprintf(buf, sizeof buf, gtn_tr("Mode: %s (Y to change)"), a->settings.fast ? "TetriFast" : gtn_tr("classic TetriNET"));
    gtn_text_center_fit(a->w / 2, a->h - 34 * s, s, a->w - 32, MUTED, buf);
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   A/Enter: connect   X/S: ask again   Y/N: mode   B/Esc: back"));
}

/* Friends online and requests to answer, for the Friends row of the Warpzone screen. */
static void friends_summary(const gtn_wz *w, char *out, size_t n)
{
    int asks = 0, on = 0;
    for (int i = 0; i < w->nfriends; i++) {
        asks += w->friends[i].kind == GTN_FRIEND_INCOMING;
        on += w->friends[i].kind == GTN_FRIEND && w->friends[i].online;
    }
    if (asks == 1) snprintf(out, n, "%s", gtn_tr("1 friend request"));
    else if (asks) snprintf(out, n, gtn_tr("%d friend requests"), asks);
    else if (on) snprintf(out, n, gtn_tr("%d online"), on);
    else out[0] = 0;
}

static void draw_warpzone(gtn_app *a)
{
    int s = ts(a);
    gtn_wz *w = &a->wz;
    char buf[200];
    gtn_text_center_fit(a->w / 2, a->h / 14, 3 * s, a->w - 32, TEXT, gtn_tr("Play over Warpzone"));
    if (w->state[0]) snprintf(buf, sizeof buf, "%s", w->state);
    else if (w->user[0]) snprintf(buf, sizeof buf, gtn_tr("Signed in to Warpzone as %s"), w->user);
    else snprintf(buf, sizeof buf, "%s", gtn_tr("Connecting to Warpzone..."));
    gtn_text_center_fit(a->w / 2, a->h / 14 + 32 * s, s, a->w - 32, w->online ? MUTED : BAD, buf);
    int bw = a->w * 5 / 6, bx = (a->w - bw) / 2, by = a->h / 14 + 50 * s, row = 20 * s;
    int rows = GTN_WZ_ROWS + w->nrooms, shown = rows + (w->nrooms ? 0 : 1);
    /* the list ends above the status line; the two lines under it go first when it is long */
    int bottom = a->h - 46 * s, info = 1;
    if (by + row * shown + 8 * s + 50 * s > bottom) info = 0;
    if (by + row * shown + 8 * s > bottom) row = (bottom - by - 8 * s) / shown;
    int big = row >= 20 * s, ty = big ? 3 * s : (row - 8 * s) / 2;
    gtn_fill(bx, by, bw, row * shown + 8 * s, PANEL);
    static const char *const fixed[GTN_WZ_ROWS] = {N_("Open a room here"), N_("Open a room for friends only"),
                                                   N_("Join with a code..."), N_("Friends..."),
                                                   N_("Ranked games..."), N_("Leaderboards...")};
    for (int i = 0; i < rows; i++) {
        int y = by + 4 * s + i * row, sel = w->sel == i;
        gtn_tap_add(a, bx, y, bw, row, &a->wz.sel, i, BTN_A);
        if (sel) gtn_fill(bx + 2 * s, y, bw - 4 * s, row, gtn_rgb(0x2a, 0x30, 0x48));
        int nw = bw * 3 / 5;
        if (i < GTN_WZ_ROWS) {
            gtn_text_fit(bx + 10 * s, y + ty, big ? 2 * s : s, (i == 3 ? nw : bw) - 20 * s, sel ? ACCENT : TEXT, gtn_tr(fixed[i]));
            if (i == 3) {
                friends_summary(w, buf, sizeof buf);
                gtn_text_fit(bx + nw + 4 * s, y + (big ? 7 * s : ty), s, bw - nw - 12 * s, ACCENT, buf);
            }
            continue;
        }
        const gtn_wz_room *r = &w->rooms[i - GTN_WZ_ROWS];
        gtn_text_fit(bx + 10 * s, y + ty, big ? 2 * s : s, nw - 10 * s, sel ? ACCENT : r->friends ? ACCENT : TEXT, r->name[0] ? r->name : r->id);
        snprintf(buf, sizeof buf, "%s%s%d/%d  %s", r->friends ? gtn_tr("friends only") : "", r->friends ? "  " : "", r->players, r->max, r->version);
        gtn_text_fit(bx + nw + 4 * s, y + (big ? 7 * s : ty), s, bw - nw - 12 * s, strcmp(r->version, TN_VERSION) ? MUTED : TEXT, buf);
    }
    if (!w->nrooms)
        gtn_text_fit(bx + 10 * s, by + 4 * s + GTN_WZ_ROWS * row + (big ? 7 * s : ty), s, bw - 20 * s, MUTED,
                     gtn_tr(w->listed ? "No open rooms right now: open one, others see it here" : "asking..."));
    if (info) {
        int y = by + row * shown + 8 * s + 14 * s;
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("Linux, Windows, Steam Deck and Android play together; no ports to open."));
        gtn_text_center_fit(a->w / 2, y + 14 * s, s, a->w - 32, MUTED, gtn_tr("Everybody who joined on this screen plays, each as their own player."));
    }
    status_line(a);
    if (w->sel >= GTN_WZ_ROWS && w->sel - GTN_WZ_ROWS < w->nrooms)
        hints(a, gtn_tr("A/Enter: join   Y/N: watch   X/S: ask again   B/Esc: back"));
    else hints(a, gtn_tr("Up/Down: choose   A/Enter: open or join   X/S: ask again   B/Esc: back"));
}

/* One row of a standing or a board: rank, name, value (and games/wins of a standing). */
static void rank_row(gtn_app *a, int x, int y, int w, int s, const gtn_wz_rank *r, int standing, int mine)
{
    char buf[80];
    gtn_color col = mine ? ACCENT : TEXT;
    snprintf(buf, sizeof buf, "%d.", r->rank);
    gtn_text(x, y, s, MUTED, r->rank ? buf : "-");
    int nx = x + gtn_text_width(s, "000.") + 6 * s, vw = gtn_text_width(s, standing ? "0000  000 / 000" : "000000000");
    gtn_text_fit(nx, y, s, w - (nx - x) - vw - 10 * s, col, r->name);
    if (standing) snprintf(buf, sizeof buf, "%lld  %d / %d", r->value, r->wins, r->games);
    else snprintf(buf, sizeof buf, "%lld", r->value);
    gtn_text(x + w - gtn_text_width(s, buf), y, s, col, buf);
}

static void draw_ranked(gtn_app *a)
{
    int s = ts(a);
    gtn_wz *w = &a->wz;
    char buf[200];
    gtn_text_center_fit(a->w / 2, a->h / 14, 3 * s, a->w - 32, TEXT, gtn_tr("Ranked games"));
    if (!w->online) snprintf(buf, sizeof buf, "%s", w->state[0] ? w->state : gtn_tr("Connecting to Warpzone..."));
    else if (w->queued) snprintf(buf, sizeof buf, gtn_tr("Waiting for players: %d in the queue (%d s)"), w->waiting, w->queued_ms / 1000);
    else if (w->me.rank) snprintf(buf, sizeof buf, gtn_tr("%s: rating %lld, rank %d"), w->user, w->me.value, w->me.rank);
    else snprintf(buf, sizeof buf, gtn_tr("%s: no rating yet (five games place you)"), w->user);
    gtn_text_center_fit(a->w / 2, a->h / 14 + 32 * s, s, a->w - 32, !w->online ? BAD : w->queued ? ACCENT : MUTED, buf);
    /* the queues, side by side */
    int bw = a->w * 5 / 6, bx = (a->w - bw) / 2, by = a->h / 14 + 50 * s, qw = bw / GTN_WZ_QUEUES, qh = 22 * s;
    for (int i = 0; i < GTN_WZ_QUEUES; i++) {
        int x = bx + i * qw, sel = w->rsel == i;
        gtn_tap_add(a, x, by, qw - 4 * s, qh, &a->wz.rsel, i, BTN_X);
        gtn_fill(x, by, qw - 4 * s, qh, sel ? gtn_rgb(0x2a, 0x30, 0x48) : PANEL);
        gtn_text_center_fit(x + (qw - 4 * s) / 2, by + qh / 2 - 4 * s, s, qw - 12 * s, sel ? ACCENT : TEXT, gtn_tr(gtn_wz_queues[i].title));
    }
    /* the standings of the chosen queue in this season */
    int ty = by + qh + 10 * s;
    if (w->standings_for == w->rsel + 1 && w->season[0])
        snprintf(buf, sizeof buf, gtn_tr("Season %s - rating, wins / games"), w->season);
    else snprintf(buf, sizeof buf, "%s", gtn_tr("asking..."));
    gtn_text_fit(bx, ty, s, bw, MUTED, buf);
    int row = 12 * s, y = ty + 16 * s, bottom = a->h - 46 * s - 16 * s;
    gtn_fill(bx, y - 4 * s, bw, row * (GTN_WZ_RANKS + 1) + 8 * s > bottom - y ? bottom - y : row * (GTN_WZ_RANKS + 1) + 8 * s, PANEL);
    if (w->standings_for == w->rsel + 1) {
        int shown_me = 0;
        for (int i = 0; i < w->nstandings && y + row <= bottom; i++, y += row) {
            int mine = w->user[0] && !strcmp(w->standings[i].name, w->user);
            shown_me |= mine;
            rank_row(a, bx + 8 * s, y, bw - 16 * s, s, &w->standings[i], 1, mine);
        }
        if (!w->nstandings) {
            gtn_text_fit(bx + 8 * s, y, s, bw - 16 * s, MUTED, gtn_tr("Nobody is rated in this queue yet"));
            y += row;
        }
        if (w->me.rank && !shown_me && y + row <= bottom) rank_row(a, bx + 8 * s, y, bw - 16 * s, s, &w->me, 1, 1), y += row;
        if (w->placing && y + row <= bottom) {
            snprintf(buf, sizeof buf, gtn_tr("%d more still playing their first five games"), w->placing);
            gtn_text_fit(bx + 8 * s, y, s, bw - 16 * s, MUTED, buf);
        }
    }
    status_line(a);
    hints(a, gtn_tr(w->queued ? "A/Enter or B/Esc: leave the queue" : "Left/Right: queue   A/Enter: play ranked   X/S: ask again   B/Esc: back"));
}

static void draw_boards(gtn_app *a)
{
    int s = ts(a);
    gtn_wz *w = &a->wz;
    char buf[200];
    const gtn_wz_board *b = &gtn_wz_boards[w->bsel];
    gtn_text_center_fit(a->w / 2, a->h / 14, 3 * s, a->w - 32, TEXT, gtn_tr("Leaderboards"));
    snprintf(buf, sizeof buf, "< %s >", gtn_tr(b->title));
    gtn_text_center_fit(a->w / 2, a->h / 14 + 30 * s, 2 * s, a->w - 32, ACCENT, buf);
    gtn_tap_add(a, 0, a->h / 14 + 26 * s, a->w / 3, 24 * s, NULL, 0, BTN_LEFT);
    gtn_tap_add(a, a->w * 2 / 3, a->h / 14 + 26 * s, a->w / 3, 24 * s, NULL, 0, BTN_RIGHT);
    gtn_text_center_fit(a->w / 2, a->h / 14 + 50 * s, s, a->w - 32, MUTED, gtn_tr(b->what));
    int bw = a->w * 2 / 3, bx = (a->w - bw) / 2, row = 13 * s, y = a->h / 14 + 70 * s, bottom = a->h - 46 * s - 16 * s;
    gtn_fill(bx, y - 4 * s, bw, row * (GTN_WZ_RANKS + 1) + 8 * s > bottom - y ? bottom - y : row * (GTN_WZ_RANKS + 1) + 8 * s, PANEL);
    if (!w->online) gtn_text_fit(bx + 8 * s, y, s, bw - 16 * s, BAD, w->state[0] ? w->state : gtn_tr("Connecting to Warpzone..."));
    else if (w->board_for != w->bsel + 1) gtn_text_fit(bx + 8 * s, y, s, bw - 16 * s, MUTED, gtn_tr("asking..."));
    else {
        int shown_me = 0;
        for (int i = 0; i < w->nboard && y + row <= bottom; i++, y += row) {
            int mine = w->user[0] && !strcmp(w->board[i].name, w->user);
            shown_me |= mine;
            rank_row(a, bx + 8 * s, y, bw - 16 * s, s, &w->board[i], 0, mine);
        }
        if (!w->nboard) { gtn_text_fit(bx + 8 * s, y, s, bw - 16 * s, MUTED, gtn_tr("Nobody is on this board yet")); y += row; }
        if (w->board_me.rank && !shown_me && y + row <= bottom) rank_row(a, bx + 8 * s, y, bw - 16 * s, s, &w->board_me, 0, 1);
    }
    gtn_text_center_fit(a->w / 2, a->h - 46 * s - 10 * s, s, a->w - 32, MUTED,
                        gtn_tr("Every player with a Warpzone account gets onto the boards after each game."));
    status_line(a);
    hints(a, gtn_tr("Left/Right: board   X/S: ask again   B/Esc: back"));
}

/* One friends-screen entry's state, and its colour. */
static const char *friend_line(const gtn_app *a, int i, char *buf, size_t n, gtn_color *col)
{
    const gtn_wz *w = &a->wz;
    const gtn_wz_friend *f = &w->friends[i];
    *col = MUTED;
    if (w->fconfirm == i + 3) {
        *col = ACCENT;
        if (w->fconfirm_btn == 'Y') return gtn_tr("Press again to block (they are not told)");
        if (f->kind == GTN_FRIEND) return gtn_tr("Press again to remove from your friends");
        if (f->kind == GTN_FRIEND_OUTGOING) return gtn_tr("Press again to take the request back");
        return gtn_tr("Press again to unblock");
    }
    switch (f->kind) {
    case GTN_FRIEND_INCOMING: *col = ACCENT; return gtn_tr("wants to be your friend - A: yes, X: no");
    case GTN_FRIEND_OUTGOING: return gtn_tr("asked, no answer yet");
    case GTN_FRIEND_BLOCKED: return gtn_tr("blocked");
    default: break;
    }
    if (!f->online) return gtn_tr("offline");
    *col = TEXT;
    if (gtn_wz_friend_room(a, f->name) >= 0) { *col = ACCENT; return gtn_tr("room open - A: join"); }
    if (!strcmp(f->game, "gtetrinet-ng")) return gtn_tr("online, playing TetriNET");
    if (f->game[0]) { snprintf(buf, n, gtn_tr("online, playing %s"), f->game); return buf; }
    return gtn_tr("online");
}

static void draw_friends(gtn_app *a)
{
    int s = ts(a);
    gtn_wz *w = &a->wz;
    char buf[200];
    gtn_text_center_fit(a->w / 2, a->h / 14, 3 * s, a->w - 32, TEXT, gtn_tr("Friends"));
    if (!w->online) snprintf(buf, sizeof buf, "%s", w->state[0] ? w->state : gtn_tr("Connecting to Warpzone..."));
    else if (w->friend_code[0]) snprintf(buf, sizeof buf, gtn_tr("%s - your friend code: %s"), w->user, w->friend_code);
    else snprintf(buf, sizeof buf, gtn_tr("Signed in to Warpzone as %s"), w->user);
    gtn_text_center_fit(a->w / 2, a->h / 14 + 32 * s, s, a->w - 32, w->online ? MUTED : BAD, buf);
    int bw = a->w * 5 / 6, bx = (a->w - bw) / 2, by = a->h / 14 + 50 * s, row = 20 * s;
    int rows = 2 + w->nfriends, empty = w->nfriends ? 0 : 1;
    int fit = (a->h - 46 * s - 30 * s - by - 8 * s) / row;
    if (fit < 3) fit = 3;
    int vis = rows + empty < fit ? rows + empty : fit;
    int top = 0;
    if (rows > vis) {
        top = w->fsel - vis / 2;
        if (top > rows - vis) top = rows - vis;
        if (top < 0) top = 0;
    }
    gtn_fill(bx, by, bw, row * vis + 8 * s, PANEL);
    int nw = bw / 3;
    for (int k = 0; k < vis && top + k < rows; k++) {
        int i = top + k, y = by + 4 * s + k * row, sel = w->fsel == i;
        gtn_tap_add(a, bx, y, bw, row, &a->wz.fsel, i, BTN_A);
        if (sel) gtn_fill(bx + 2 * s, y, bw - 4 * s, row, gtn_rgb(0x2a, 0x30, 0x48));
        if (i < 2) {
            gtn_text_fit(bx + 10 * s, y + 3 * s, 2 * s, bw - 20 * s, sel ? ACCENT : TEXT,
                         gtn_tr(i ? "Add a friend by friend code..." : "Add a friend by name..."));
            continue;
        }
        const gtn_wz_friend *f = &w->friends[i - 2];
        gtn_color col;
        const char *line = friend_line(a, i - 2, buf, sizeof buf, &col);
        gtn_text_fit(bx + 10 * s, y + 3 * s, 2 * s, nw - 14 * s, sel ? ACCENT : f->kind == GTN_FRIEND && f->online ? TEXT : MUTED, f->name);
        gtn_text_fit(bx + nw + 4 * s, y + 7 * s, s, bw - nw - 12 * s, col, line);
    }
    if (empty)
        gtn_text_fit(bx + 10 * s, by + 4 * s + 2 * row + 7 * s, s, bw - 20 * s, MUTED,
                     gtn_tr(w->friends_listed || !w->online ? "No friends yet: add one by their Warpzone name or friend code" : "asking..."));
    int y = by + row * vis + 8 * s + 12 * s;
    gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("Friends see when you play and find your friends-only rooms."));
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   A/Enter: OK   X/S: remove   Y/N: block   B/Esc: back"));
}

static void draw_connecting(gtn_app *a)
{
    int s = ts(a);
    char buf[200];
    int looking = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        looking |= a->pl[i].active && tn_connector_resolving(a->pl[i].client.connector);
    if (looking && !a->hosting)
        snprintf(buf, sizeof buf, gtn_tr("Looking up %s ..."), a->host);
    else
        snprintf(buf, sizeof buf, gtn_tr("Connecting to %s ..."), a->hosting ? gtn_tr("the game on this machine") : a->host);
    gtn_text_center_fit(a->w / 2, a->h / 2 - 10 * s, 2 * s, a->w - 32, TEXT, buf);
    status_line(a);
    hints(a, gtn_tr("B: cancel"));
}

/* What a hosted game will be played with, when it is anything but the classic defaults. */
/* Drawn at the top of the chat panel; returns the lines it took. */
static int draw_lobby_rules(gtn_app *a, const tn_rules *r, int x, int y, int w)
{
    int s = ts(a), n = 1;
    int mix = tn_rules_piece_mix(r);
    int specials = r->specials_added == 0 ? 0 : r->lines_per_special != 1 ? 2 : 1;
    if (!r->tn2 && specials == 1 && !r->stack && mix == TN_PIECES_CLASSIC && r->entry_delay < 0) return 0;
    gtn_text_fit(x, y, s, w, ACCENT, r->tn2 ? gtn_tr("Rules: TetriNET 2 (hold piece, 14 specials)") : gtn_tr("Rules: Classic TetriNET"));
    char buf[160];
    if (specials != 1) {
        y += 12 * s, n++;
        if (specials) snprintf(buf, sizeof buf, gtn_tr("A special for every %d lines cleared"), r->lines_per_special);
        gtn_text_fit(x, y, s, w, ACCENT, specials ? buf : gtn_tr("No specials (pure)"));
    }
    if (r->stack || mix != TN_PIECES_CLASSIC) {
        y += 12 * s, n++;
        buf[0] = 0;
        if (r->stack) snprintf(buf, sizeof buf, gtn_tr("%d rows of garbage"), r->stack);
        if (mix != TN_PIECES_CLASSIC)
            snprintf(buf + strlen(buf), sizeof buf - strlen(buf), "%s%s", buf[0] ? ", " : "",
                     mix > 0 ? piece_mix_name(mix) : gtn_tr("Own piece mix"));
        gtn_text_fit(x, y, s, w, ACCENT, buf);
    }
    if (r->entry_delay >= 0) {
        y += 12 * s, n++;
        char ms[32];
        snprintf(buf, sizeof buf, gtn_tr("Pause before the next piece: %s"), entry_delay_name(r->entry_delay, ms, sizeof ms));
        gtn_text_fit(x, y, s, w, ACCENT, buf);
    }
    return n;
}

static void draw_lobby(gtn_app *a)
{
    int s = ts(a);
    const tn_client *c = view_client(a);
    if (!c) { draw_connecting(a); return; }
    char buf[256];
    if (a->hosting && a->wz.hosting && a->wz.friends_only && !a->wz.state[0])
        snprintf(buf, sizeof buf, "%s", gtn_tr("Warpzone room for friends only - your friends find it under Play over Warpzone"));
    else if (a->hosting && a->wz.hosting && a->wz.code[0])
        snprintf(buf, sizeof buf, gtn_tr("Warpzone room open - code %s - others join it from Play over Warpzone"), a->wz.code);
    else if (a->hosting && a->wz.hosting)
        snprintf(buf, sizeof buf, "%s", a->wz.state[0] ? a->wz.state : gtn_tr("Warpzone room open - others join it from Play over Warpzone"));
    else if (a->hosting)
        snprintf(buf, sizeof buf, gtn_tr("Game on this machine (port %d) - others on your network can join it"), a->server.port);
    else if (a->wz.guest)
        snprintf(buf, sizeof buf, gtn_tr("Over Warpzone: %s%s"), a->wz.room_name[0] ? a->wz.room_name : a->wz.room,
                 a->wz.relayed ? gtn_tr(" (relayed)") : "");
    else
        snprintf(buf, sizeof buf, gtn_tr("Online: %s"), a->host);
    gtn_text(16 * s, 12 * s, 2 * s, TEXT, gtn_tr(a->hosting ? "Local game" : "Online game"));
    gtn_text_fit(16 * s, 34 * s, s, a->w - 32 * s, MUTED, buf);

    /* twelve rows of 17 s: as tall as the eight rows of 26 s were, so the rest stays put */
    int lx = 16 * s, ly = 56 * s, lw = a->w / 2 - 24 * s, row = 17 * s;
    gtn_fill(lx, ly, lw, row * TN_MAX_SLOTS + 8 * s, PANEL);
    int mod = 0;
    for (int i = 1; i <= TN_MAX_SLOTS; i++) if (c->slot[i].present) { mod = i; break; }
    for (int i = 1; i <= TN_MAX_SLOTS; i++) {
        int y = ly + 4 * s + (i - 1) * row;
        const tn_slot *sl = &c->slot[i];
        int loc = local_of_slot(a, i);
        gtn_color col = loc >= 0 ? gtn_player_color(loc) : TEXT;
        snprintf(buf, sizeof buf, "%d", i);
        gtn_text(lx + 6 * s, y, 2 * s, MUTED, buf);
        if (!sl->present) { gtn_text(lx + 52 * s, y + 4 * s, s, MUTED, gtn_tr("- free -")); continue; }
        if (loc >= 0) gtn_fill(lx + 42 * s, y, 4 * s, row - 2 * s, col);
        snprintf(buf, sizeof buf, "%s%s%s%s", sl->nick, sl->team[0] ? "  [" : "", sl->team, sl->team[0] ? "]" : "");
        gtn_text_fit(lx + 52 * s, y, 2 * s, lw - 160 * s, col, buf);
        if (i == mod) gtn_text(lx + lw - 100 * s, y + 4 * s, s, ACCENT, gtn_tr("moderator"));
    }

    /* chat and server messages */
    int cx = a->w / 2 + 8 * s, cy = 56 * s, cw = a->w / 2 - 24 * s, chh = a->h - cy - 70 * s;
    gtn_fill(cx, cy, cw, chh, PANEL);
    int lines = (chh - 8 * s) / (12 * s);
    if (a->hosting) {
        int taken = draw_lobby_rules(a, &a->server.rules, cx + 6 * s, cy + 6 * s, cw - 12 * s);
        if (taken) lines -= taken + 1;
    }
    for (int i = 0; i < lines && i < c->chat.count; i++) {
        char line[TN_LOG_LEN + 64];
        gtn_tr_log(tn_log_get(&c->chat, i), line, sizeof line);
        gtn_text_fit(cx + 6 * s, cy + chh - (i + 1) * 12 * s, s, cw - 12 * s, TEXT, line);
    }

    int by = ly + row * TN_MAX_SLOTS + 24 * s;
    if (a->hosting) {
        if (!a->touch_ui) gtn_text_fit(lx, by - 10 * s, s, lw, MUTED, gtn_tr("X/S: add computer player   LB/Q: remove one"));
        char lbl[64];
        snprintf(buf, sizeof buf, a->touch_ui ? gtn_tr("Computer strength: %s") : gtn_tr("RB/E: computer strength: %s"),
                 gtn_bot_level_label(a->settings.bot_level, lbl, sizeof lbl));
        gtn_text_fit(lx, by + 2 * s, s, lw, MUTED, buf);
        by += 24 * s;
    }
    if (c->last_winner && a->banner_ms > 0) {
        const tn_slot *w = &c->slot[c->last_winner];
        snprintf(buf, sizeof buf, gtn_tr("%s wins!"), w->team[0] ? w->team : w->nick);
        gtn_text_fit(lx, by, 3 * s, lw, ACCENT, buf);
        by += 34 * s;
    }
    if (c->winlist[0]) {
        gtn_text(lx, by, s, MUTED, gtn_tr("Winners so far:"));
        char wl[512];
        snprintf(wl, sizeof wl, "%s", c->winlist);
        int y = by + 14 * s, k = 0;
        /* stop above the moderator prompt; with eight players and a banner there is less room */
        for (char *tok = strtok(wl, " "); tok && k < 6 && y + 8 * s < a->h - 56 * s; tok = strtok(NULL, " "), k++) {
            char *semi = strchr(tok, ';');
            if (semi) *semi = 0;
            snprintf(buf, sizeof buf, "%s%s  %s", tok[0] == 't' ? gtn_tr("Team ") : "", tok + 1, semi ? semi + 1 : "");
            gtn_text(lx + 8 * s, y, s, TEXT, buf);
            y += 12 * s;
        }
    }
    int m = -1;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED && tn_client_moderator(&a->pl[i].client)) m = i;
    if (m >= 0 && a->touch_ui) snprintf(buf, sizeof buf, gtn_tr("Tap START to begin the game (%s is the moderator)."), a->pl[m].nick);
    else if (m >= 0) snprintf(buf, sizeof buf, gtn_tr("Press Start or A to begin the game (%s is the moderator)."), a->pl[m].nick);
    else snprintf(buf, sizeof buf, gtn_tr("Waiting for the moderator (%s) to start the game."), mod ? c->slot[mod].nick : "?");
    gtn_text_center_fit(a->w / 2, a->h - 52 * s, s, a->w - 32, ACCENT, buf);
    status_line(a);
    hints(a, gtn_tr("Start/A: start   Y: team   B: leave/end   Back: news   New pad A: join"));
}

static void draw_news(gtn_app *a)
{
    int s = ts(a);
    gtn_text_center_fit(a->w / 2, 14 * s, 3 * s, a->w - 32, TEXT, gtn_tr("What's new"));
    int maxc = (a->w - 48 * s) / (8 * s), lh = 12 * s;
    int y0 = 50 * s, y = y0, line = 0;
    const char *p = a->news;
    while (*p && y < a->h - 30 * s) {
        const char *e = strchr(p, '\n');
        int n = e ? (int)(e - p) : (int)strlen(p);
        int head = n >= 3 && !strncmp(p, "## ", 3);
        const char *q = p;
        int left = n;
        do {
            int limit = head ? maxc / 2 : maxc;
            /* k bytes holding at most `limit` whole characters; prefer breaking at a space */
            const char *r = q;
            for (int ch = 0; ch < limit && r < q + left; ch++) gtn_utf8_next(&r);
            if (r > q + left) r = q + left;
            int k = (int)(r - q);
            if (k < left) { int b = k; while (b > k / 2 && q[b] != ' ') b--; if (q[b] == ' ') k = b; }
            if (line >= a->news_scroll && y < a->h - 30 * s) {
                char buf[512];
                snprintf(buf, sizeof buf, "%.*s", k, q);
                gtn_text(24 * s, y, head ? 2 * s : s, head ? ACCENT : TEXT, head && q == p ? buf + 3 : buf);
                y += head ? 2 * lh : lh;
            }
            line++;
            q += k;
            left -= k;
            while (left > 0 && *q == ' ') { q++; left--; }
        } while (left > 0);
        if (n == 0) { if (line > a->news_scroll) y += lh / 2; line++; }
        p = e ? e + 1 : p + n;
    }
    if (a->news_scroll > line) a->news_scroll = line;
    hints(a, gtn_tr("Up/Down: scroll   LB/RB: page   A/B: close"));
}

/* ---------------------------------------------------------------- game */

/* A panel is a field of 12 cells, a side column and the specials under it: 18.5 cells wide and
 * 25.5 high plus 10 px. When the side column is narrower than nine characters ("2 Name"; cells
 * under 14 px, i.e. nine or more fields on a Deck), the target and timers go in lines under the
 * specials instead. */
#define GTN_PANEL_LINE 11
#define GTN_PANEL_LINES 3   /* target, hint, timers; the last attack only where there is room */
static int panel_side_width(int cs, int w) { return w - (cs / 2 + TN_FIELD_W * cs + cs / 2) - cs / 3; }
static int panel_narrow(int cs, int w) { return panel_side_width(cs, w) < 9 * 8; }

static void panel(gtn_app *a, int li, int x, int y, int w, int h, int cs)
{
    const gtn_local *p = &a->pl[li];
    const tn_client *c = &p->client;
    int s = cs >= 14 ? 2 : 1;
    gtn_color pc = gtn_player_color(li);
    gtn_fill(x, y, w, h, PANEL);
    gtn_frame(x, y, w, h, p->flash_ms > 0 ? 4 : 2, p->flash_ms > 0 ? BAD : pc);

    int fx = x + cs / 2, fy = y + cs + cs / 2;
    char buf[96];
    snprintf(buf, sizeof buf, "%d %s", c->me, p->nick);
    gtn_text_fit(fx, y + cs / 3, s, TN_FIELD_W * cs, pc, buf);

    tn_field f;
    tn_client_view(c, f);
    gtn_field(fx, fy, cs, f, !c->playing);
    int piece = c->playing && c->game.block != TN_NO_BLOCK && c->spawn_wait == 0;
    if (piece && !c->dark_ms) {
        int gy = tn_game_drop_y(&c->game);
        if (gy > c->game.by) gtn_shape(fx + c->game.bx * cs, fy + gy * cs, cs, tn_game_shape(&c->game, c->game.block, c->game.orient), 60);
    }
    int fw = TN_FIELD_W * cs, fh = TN_FIELD_H * cs;
    if (c->playing && c->dark_ms > 0) {
        /* Darkness: only the falling piece and two cells around it can be seen */
        gtn_color black = {0, 0, 0, 250};
        int x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        if (piece) {
            x0 = c->game.bx - 2; x1 = c->game.bx + 6; y0 = c->game.by - 2; y1 = c->game.by + 6;
            if (x0 < 0) x0 = 0;
            if (y0 < 0) y0 = 0;
            if (x1 > TN_FIELD_W) x1 = TN_FIELD_W;
            if (y1 > TN_FIELD_H) y1 = TN_FIELD_H;
        }
        gtn_fill(fx, fy, fw, y0 * cs, black);
        gtn_fill(fx, fy + y1 * cs, fw, fh - y1 * cs, black);
        gtn_fill(fx, fy + y0 * cs, x0 * cs, (y1 - y0) * cs, black);
        gtn_fill(fx + x1 * cs, fy + y0 * cs, fw - x1 * cs, (y1 - y0) * cs, black);
    }
    gtn_frame(fx - 1, fy - 1, fw + 2, fh + 2, 1, gtn_rgb(0x40, 0x46, 0x5c));
    if (c->playing && c->immune[c->me] > 0) gtn_frame(fx - 3, fy - 3, fw + 6, fh + 6, 2, gtn_special_color(TN_SB_IMMUNITY));
    if (!c->playing && c->ingame)
        gtn_text_center(fx + fw / 2, fy + fh / 2 - 8 * s, 2 * s, c->last_winner == c->me ? ACCENT : TEXT,
                        gtn_tr(c->last_winner == c->me ? "WINNER" : "OUT"));

    /* side: next piece, level, lines, target */
    int sx = fx + fw + cs / 2, sw = x + w - sx - cs / 3;
    s = sw >= 8 * 2 * 8 ? 2 : 1; /* "TARGET"/"DANACH" must fit */
    gtn_text(sx, fy, s, MUTED, gtn_tr("NEXT"));
    if (c->playing) gtn_shape(sx, fy + 10 * s, sw / 4 < cs ? sw / 4 : cs, tn_game_shape(&c->game, c->game.next, c->game.next_orient), 255);
    int ty = fy + 10 * s + 4 * cs + cs / 2;
    if (c->ingame && c->rules.hold) {
        int hs = (sw / 4 < cs ? sw / 4 : cs) * 3 / 4;
        gtn_text(sx, ty, s, MUTED, gtn_tr("HOLD"));
        if (c->playing && c->game.hold != TN_NO_BLOCK)
            gtn_shape(sx, ty + 10 * s, hs, tn_game_shape(&c->game, c->game.hold, 0), c->game.hold_used ? 120 : 255);
        ty += 10 * s + 4 * hs + cs / 3;
    }
    snprintf(buf, sizeof buf, gtn_tr("LVL %d"), c->playing ? c->game.level : c->slot[c->me].level);
    gtn_text_fit(sx, ty, s, sw, TEXT, buf);
    snprintf(buf, sizeof buf, gtn_tr("LNS %d"), c->game.lines);
    gtn_text_fit(sx, ty + 12 * s, s, sw, TEXT, buf);
    /* the target, a hint what the next special does to it, TetriNET 2 timers with their
     * seconds (so a player knows why the piece misbehaves), the last attacks */
    int t = p->target >= 1 && c->slot[p->target].playing ? p->target : 0;
    char tbuf[96];
    gtn_color tcol = MUTED;
    if (t) {
        int lt = local_of_slot(a, t);
        snprintf(tbuf, sizeof tbuf, "%d %s", t, c->slot[t].nick);
        if (t == c->me) snprintf(tbuf, sizeof tbuf, "%s", gtn_tr("yourself"));
        tcol = lt >= 0 ? gtn_player_color(lt) : TEXT;
    } else {
        snprintf(tbuf, sizeof tbuf, "LB/RB");
    }
    const char *hint = NULL;
    int hint_sb = 0;
    if (t && c->playing && c->game.nspecials > 0) {
        hint_sb = tn_sb_from_cell(c->game.specials[0]);
        hint = gtn_tr(gtn_special_target_hint(hint_sb, t == c->me));
    }
    const struct { int ms; const char *label; int sb; } fx2[] = {
        {c->immune[c->me], N_("IMMUNE %d"), TN_SB_IMMUNITY},
        {c->confused_ms, N_("MIXUP %d"), TN_SB_CONFUSION},
        {c->dark_ms, N_("DARK %d"), TN_SB_DARKNESS},
    };

    /* specials queue under the field */
    int qy = fy + fh + cs / 3, qs = cs * 3 / 4 > 6 ? cs * 3 / 4 : 6;
    int maxq = (w - cs) / qs;
    for (int i = 0; i < c->game.nspecials && i < maxq && c->playing; i++) {
        gtn_cell(fx + i * qs, qy, qs, c->game.specials[i]);
        if (i == 0) gtn_frame(fx - 1, qy - 1, qs + 2, qs + 2, 1, ACCENT);
    }
    if (c->playing && c->game.nspecials > 0) {
        int sb = tn_sb_from_cell(c->game.specials[0]);
        /* The queue must never consume the effect label's width. */
        snprintf(buf, sizeof buf, "%s %s", gtn_tr(gtn_special_cue(sb)), gtn_tr_special(sb));
        /* narrow panels: the cue's symbol (+ - ?) alone, so the special's name stays whole */
        if (gtn_text_width(1, buf) > x + w - fx - 4) snprintf(buf, sizeof buf, "%c%s", gtn_tr(gtn_special_cue(sb))[0], gtn_tr_special(sb));
        gtn_text_fit(fx, qy + qs + 2, 1, x + w - fx - 4, gtn_special_color(sb), buf);
    }

    if (panel_narrow(cs, w)) {
        /* Ten or more fields: the side column is too narrow for names, so all of this goes in
         * lines under the specials (draw_game made the panel GTN_PANEL_LINES lines taller). */
        int bx = fx, bw = x + w - fx - 4, by = qy + qs + 2 + GTN_PANEL_LINE;
        int lw = gtn_text(bx, by, 1, MUTED, gtn_tr("TARGET")) + 8;
        gtn_text_fit(bx + lw, by, 1, bw - lw, tcol, tbuf);
        by += GTN_PANEL_LINE;
        if (hint) gtn_text_fit(bx, by, 1, bw, gtn_special_color(hint_sb), hint);
        by += GTN_PANEL_LINE;
        if (c->playing) {
            /* the timers side by side on one line */
            int tx = bx;
            for (int i = 0; i < 3; i++) {
                if (fx2[i].ms <= 0) continue;
                snprintf(buf, sizeof buf, gtn_tr(fx2[i].label), (fx2[i].ms + 999) / 1000);
                if (tx + gtn_text_width(1, buf) > bx + bw) break;
                tx += gtn_text(tx, by, 1, gtn_special_color(fx2[i].sb), buf) + 8;
            }
        }
        by += GTN_PANEL_LINE;
        if (c->attacks.count > 0 && by + 8 <= y + h - 2) {
            char line[TN_LOG_LEN + 64];
            gtn_tr_log(tn_log_get(&c->attacks, 0), line, sizeof line);
            gtn_text_fit(bx, by, 1, bw, TEXT, line);
        }
        return;
    }

    gtn_text(sx, ty + 32 * s, s, MUTED, gtn_tr("TARGET"));
    gtn_text_fit(sx, ty + 44 * s, s, sw, tcol, tbuf);
    if (hint) gtn_text_fit(sx, ty + 56 * s, s, sw, gtn_special_color(hint_sb), hint);
    /* under the target, above the attacks, so nothing else moves when they come and go */
    int ey = ty + 68 * s;
    if (c->playing) {
        for (int i = 0; i < 3; i++) {
            if (fx2[i].ms <= 0) continue;
            snprintf(buf, sizeof buf, gtn_tr(fx2[i].label), (fx2[i].ms + 999) / 1000);
            gtn_text_fit(sx, ey, s, sw, gtn_special_color(fx2[i].sb), buf);
            ey += 12 * s;
        }
    }
    /* last attacks */
    for (int i = 0; i < 3 && i < c->attacks.count; i++) {
        int ly = fy + fh - (i + 1) * 11 * s;
        if (ly < ey) break;
        char line[TN_LOG_LEN + 64];
        gtn_tr_log(tn_log_get(&c->attacks, i), line, sizeof line);
        gtn_text_fit(sx, ly, 1, sw, i == 0 ? TEXT : MUTED, line);
    }
}

static void mini(gtn_app *a, const tn_client *c, int slot, int x, int y, int cs)
{
    const tn_slot *sl = &c->slot[slot];
    char buf[64];
    snprintf(buf, sizeof buf, "%d %s", slot, sl->nick);
    gtn_text_fit(x, y, 1, TN_FIELD_W * cs, TEXT, buf);
    gtn_field(x, y + 10, cs, (const char (*)[TN_FIELD_W])sl->field, !sl->playing);
    gtn_frame(x - 1, y + 9, TN_FIELD_W * cs + 2, TN_FIELD_H * cs + 2, 1, gtn_rgb(0x40, 0x46, 0x5c));
    if (sl->playing && c->immune[slot] > 0)
        gtn_frame(x - 2, y + 8, TN_FIELD_W * cs + 4, TN_FIELD_H * cs + 4, 1, gtn_special_color(TN_SB_IMMUNITY));
    /* which local players aim at this one */
    int k = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].target == slot) {
            gtn_fill(x + k * 8, y + 12 + TN_FIELD_H * cs, 6, 6, gtn_player_color(i));
            k++;
        }
}

static void draw_menu(gtn_app *a);

static void draw_game(gtn_app *a)
{
    const tn_client *c = view_client(a);
    if (!c) return;
    int idx[GTN_MAX_LOCAL], n = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && a->pl[i].client.state == TN_CONNECTED) idx[n++] = i;
    int remote[TN_MAX_SLOTS], r = 0;
    for (int sl = 1; sl <= TN_MAX_SLOTS; sl++)
        if (c->slot[sl].present && local_of_slot(a, sl) < 0) remote[r++] = sl;

    int W = a->w, H = a->h;
    int stripw = 0, mcs = 0, mcols = 1;
    if (r > 0) {
        mcols = r > 3 ? 2 : 1;
        int mrows = (r + mcols - 1) / mcols;
        mcs = (H - 10) / (mrows * (TN_FIELD_H + 2));
        int maxw = W / 4 / mcols / (TN_FIELD_W + 1);
        if (mcs > maxw) mcs = maxw;
        if (mcs < 3) mcs = 3;
        stripw = mcols * (TN_FIELD_W + 1) * mcs + 10;
        W -= stripw;
    }
    /* the grid that gives the biggest cells */
    int best = 0, bc = 1;
    for (int cols = 1; cols <= n; cols++) {
        int rows = (n + cols - 1) / cols;
        int pw = W / cols, ph = H / rows;
        int cs = pw * 2 / 37;            /* 18.5 cells wide */
        if ((ph - 10) * 2 / 51 < cs) cs = (ph - 10) * 2 / 51; /* 25.5 cells high */
        if (panel_narrow(cs, cs * 37 / 2) && (ph - 10 - GTN_PANEL_LINES * GTN_PANEL_LINE) * 2 / 51 < cs)
            cs = (ph - 10 - GTN_PANEL_LINES * GTN_PANEL_LINE) * 2 / 51;
        if (cs > best) { best = cs; bc = cols; }
    }
    int cols = bc, rows = (n + cols - 1) / cols, cs = best;
    if (cs < 4) cs = 4;
    int pw = W / cols, ph = H / rows;
    int panw = cs * 37 / 2, panh = cs * 51 / 2 + 10;
    if (panw > pw) panw = pw;
    if (panel_narrow(cs, panw)) panh += GTN_PANEL_LINES * GTN_PANEL_LINE;
    if (panh > ph) panh = ph;
    for (int k = 0; k < n; k++) {
        int cx = k % cols, cy = k / cols;
        /* centre a last, incomplete row */
        int inrow = cy == rows - 1 ? n - cols * (rows - 1) : cols;
        int offx = (W - inrow * pw) / 2;
        panel(a, idx[k], offx + cx * pw + (pw - panw) / 2, cy * ph + (ph - panh) / 2, panw, panh, cs);
    }
    for (int k = 0; k < r; k++) {
        int mrows = (r + mcols - 1) / mcols;
        int cx = k / mrows, cy = k % mrows;
        mini(a, c, remote[k], W + 6 + cx * (TN_FIELD_W + 1) * mcs, 6 + cy * (TN_FIELD_H + 2) * mcs, mcs);
    }
    if (a->menu_open) {
        draw_menu(a);
        return;
    }
    if (c->paused) {
        gtn_fill(0, 0, a->w, a->h, (gtn_color){0, 0, 0, 140});
        gtn_text_center_fit(a->w / 2, a->h / 2 - 20, 4, a->w - 32, ACCENT, gtn_tr("PAUSED"));
        gtn_text_center_fit(a->w / 2, a->h / 2 + 24, 2, a->w - 32, TEXT,
                            a->touch_ui ? gtn_tr("PAUSE: continue   END: end the game") : gtn_tr("Start: continue   Back+Start: end the game"));
    }
    status_line(a);
}


/* ---------------------------------------------------------------- player setup and pause menu */

/* ---- achievements: icons of 4x4 cells, the toast of a new one */
static void ach_icon(int x, int y, int cell, int ach, int earned)
{
    const char *ic = gtn_ach_defs[ach].icon;
    gtn_fill(x - 1, y - 1, 4 * cell + 2, 4 * cell + 2, gtn_rgb(0x10, 0x12, 0x1c));
    for (int k = 0; k < 16; k++) gtn_cell(x + (k % 4) * cell, y + (k / 4) * cell, cell, tn_cell_from_char(ic[k]));
    if (!earned) gtn_fill(x - 1, y - 1, 4 * cell + 2, 4 * cell + 2, (gtn_color){0x10, 0x12, 0x1c, 180});
}

static void draw_toast(gtn_app *a)
{
    const gtn_ach_toast *t = gtn_ach_toast_current();
    if (!t) return;
    int s = ts(a), cell = 6 * s, pad = 6 * s;
    char top[96];
    snprintf(top, sizeof top, gtn_tr("%s: achievement unlocked"), t->who);
    const char *name = gtn_tr(gtn_ach_defs[t->ach].name);
    int tw = gtn_text_width(s, top), nw = gtn_text_width(2 * s, name);
    int w = 4 * cell + 3 * pad + (tw > nw ? tw : nw), h = 4 * cell + 2 * pad;
    if (w > a->w - 16) w = a->w - 16;
    int x = (a->w - w) / 2, y = 6 * s;
    gtn_fill(x, y, w, h, PANEL);
    gtn_frame(x, y, w, h, s, ACCENT);
    ach_icon(x + pad, y + pad, cell, t->ach, 1);
    int tx = x + 4 * cell + 2 * pad, room = w - (tx - x) - pad;
    gtn_text_fit(tx, y + pad, s, room, MUTED, top);
    gtn_text_fit(tx, y + pad + 12 * s, 2 * s, room, ACCENT, name);
}

static void draw_seat(gtn_app *a)
{
    int s = ts(a), who = a->seat_who, y = a->h >= 440 * s ? a->h / 14 : 16 * s, gap = 46 * s;
    const gtn_local *p = &a->pl[who];
    char buf[160];
    snprintf(buf, sizeof buf, gtn_tr("Player %d"), who + 1);
    gtn_text_center_fit(a->w / 2, y, 3 * s, a->w - 32, gtn_player_color(who), buf);
    y += 30 * s;
    gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("Your Warpzone account keeps your name, team and progress on every machine."));
    y += 22 * s;
    const gtn_account *l;
    int cur, n = gtn_seat_choices(a, who, &cur), accs = n - 2;
    gtn_acc_cached(&l);
    const char *val;
    if (cur == accs) val = gtn_tr("Enter a link code...");
    else if (cur == accs + 1) val = gtn_tr("New account...");
    else if (cur >= 0 && l[cur].name[0]) val = l[cur].name;
    else if (cur >= 0) val = a->settings.nick;
    else val = gtn_tr("Guest (no account)");
    choice_row(a, &a->seat_row, 0, y, gtn_tr("Account"), val);
    y += gap;
    choice_row(a, &a->seat_row, 1, y, gtn_tr("Name"), p->nick);
    y += gap;
    choice_row(a, &a->seat_row, 2, y, gtn_tr("Team"), p->team[0] ? p->team : gtn_tr("No team"));
    y += gap;
    /* achievements: the chosen one by name, all of them as icons, its description */
    unsigned got = gtn_ach_earned(p->account);
    int nget = 0, sel = a->seat_ach >= 0 && a->seat_ach < ACH_COUNT ? a->seat_ach : 0;
    for (int k = 0; k < ACH_COUNT; k++) nget += (got >> k) & 1;
    snprintf(buf, sizeof buf, gtn_tr("Achievements (%d of %d)"), nget, ACH_COUNT);
    choice_row(a, &a->seat_row, 3, y, buf, gtn_tr(gtn_ach_defs[sel].name));
    y += 42 * s;
    int cell = 5 * s, step = 4 * cell + 8 * s, gx = (a->w - ACH_COUNT * step + 8 * s) / 2;
    for (int k = 0; k < ACH_COUNT; k++) {
        int x = gx + k * step;
        if (k == sel) gtn_frame(x - 3 * s, y - 3 * s, 4 * cell + 6 * s, 4 * cell + 6 * s, s, a->seat_row == 3 ? ACCENT : MUTED);
        ach_icon(x, y, cell, k, (got >> k) & 1);
        gtn_tap_add2(a, x - 3 * s, y - 3 * s, step, 4 * cell + 6 * s, &a->seat_row, 3, &a->seat_ach, k, GTN_TAP_NONE);
    }
    y += 4 * cell + 8 * s;
    if (!p->account[0])
        snprintf(buf, sizeof buf, "%s", gtn_tr("Guests earn no achievements: choose an account"));
    else
        snprintf(buf, sizeof buf, "%s%s", (got >> sel) & 1 ? "" : gtn_tr("Not yet: "), gtn_tr(gtn_ach_defs[sel].desc));
    gtn_text_center_fit(a->w / 2, y, s, a->w - 32, (got >> sel) & 1 ? TEXT : MUTED, buf);
    y += 18 * s;
    if (p->account[0]) {
        snprintf(buf, sizeof buf, gtn_tr("%d games, %d won, best %d lines"), p->stats.games, p->stats.wins, p->stats.best_lines);
        gtn_text_center_fit(a->w / 2, y, s, a->w - 32, TEXT, buf);
        y += 14 * s;
        gtn_account x;
        if (gtn_acc_find(p->account, &x) && x.conflict)
            gtn_text_center_fit(a->w / 2, y, s, a->w - 32, BAD, gtn_tr("That name is taken on Warpzone: choose Name and pick another"));
        else if (!gtn_acc_is_primary(p->account) && gtn_acc_find(p->account, &x) && !x.registered)
            gtn_text_center_fit(a->w / 2, y, s, a->w - 32, MUTED, gtn_tr("The name is claimed on Warpzone as soon as it can be reached."));
    }
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   Left/Right: change   A: open   B: back"));
}

static const char *ctl_name(const gtn_local *p)
{
    if (p->dev == DEV_BOT || p->ctl == CTL_AI) return gtn_tr("Computer");
    if (p->ctl == CTL_IDLE) return gtn_tr("Idle");
    if (p->late) return gtn_tr("Next game");
    if (p->dev == DEV_PAD && p->pad < 0) return gtn_tr("No pad!");
    return gtn_tr("Player");
}

/* what plays a local seat, for its tile: the controller, the keyboard or touch keys, the computer */
static void seat_device(const gtn_app *a, int who, char *out, size_t n)
{
    const gtn_local *p = &a->pl[who];
    if (p->dev == DEV_BOT || p->ctl == CTL_AI) snprintf(out, n, "%s", gtn_tr("Computer"));
    else if (p->ctl == CTL_IDLE) snprintf(out, n, "%s", gtn_tr("Idle"));
    else if (p->dev == DEV_PAD && p->pad < 0) snprintf(out, n, "%s", gtn_tr("No pad!"));
    else if (p->dev == DEV_PAD) {
        int k = 1;
        for (int i = 0; i < who; i++) k += a->pl[i].active && a->pl[i].dev == DEV_PAD;
        snprintf(out, n, gtn_tr("Controller %d"), k);
    } else snprintf(out, n, "%s", gtn_tr(a->touch_ui ? N_("Touch keys") : N_("Keyboard")));
}

/* the seats of the game: those of the server here, six on a classic one, more if taken */
static int menu_seat_count(const gtn_app *a, const tn_client *c)
{
    if (!c || !c->me) return 0;
    /* free seats past the sixth only show up when somebody sits behind them */
    int max = a->hosting && a->server.max_slots > 0 ? a->server.max_slots : 6, n = 6;
    for (int s = 1; s <= TN_MAX_SLOTS; s++) if (c->slot[s].present && s > n) n = s;
    if (c->me > n) n = c->me;
    if (n > max && max >= c->me) n = max;
    return n > TN_MAX_SLOTS ? TN_MAX_SLOTS : n;
}

/* a tile per seat (players here, players online, computer, idle and free seats), then the
 * players here who join with the next game; returns the height used */
static int menu_tiles(gtn_app *a, int x, int y, int w, int draw)
{
    int s = ts(a), seat[TN_MAX_SLOTS + GTN_MAX_LOCAL], who[TN_MAX_SLOTS + GTN_MAX_LOCAL], n = 0;
    const tn_client *c = view_client(a);
    int ns = menu_seat_count(a, c);
    for (int k = 1; k <= ns; k++) {
        seat[n] = k;
        who[n] = -1;
        for (int i = 0; i < GTN_MAX_LOCAL; i++)
            if (a->pl[i].active && a->pl[i].client.me == k) who[n] = i;
        n++;
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && (!ns || a->pl[i].client.me <= 0 || a->pl[i].client.me > ns)) { seat[n] = 0; who[n] = i; n++; }
    if (!n) return 0;
    int per = n <= 4 ? n : (n + 1) / 2;
    if (per > 6) per = 6;
    int rows = (n + per - 1) / per, tw = w / per, th = 40 * s;
    if (!draw) return rows * (th + 4 * s);
    for (int k = 0; k < n; k++) {
        int tx = x + (k % per) * tw, ty = y + (k / per) * (th + 4 * s), i = who[k];
        const tn_slot *sl = seat[k] && c ? &c->slot[seat[k]] : NULL;
        char head[16], dev[64];
        const char *name = "", *team = "";
        gtn_color col = MUTED, frame = gtn_rgb(0x3a, 0x3f, 0x52);
        if (i >= 0) {
            seat_device(a, i, dev, sizeof dev);
            if (a->pl[i].late || !seat[k]) snprintf(dev + strlen(dev), sizeof dev - strlen(dev), " - %s", gtn_tr("Next game"));
            name = a->pl[i].nick;
            team = a->pl[i].team;
            col = frame = gtn_player_color(i);
        } else if (sl && sl->present) {
            snprintf(dev, sizeof dev, "%s", gtn_tr("Online"));
            name = sl->nick;
            team = sl->team;
            col = TEXT;
            frame = MUTED;
        } else {
            snprintf(dev, sizeof dev, "%s", gtn_tr("Free"));
        }
        /* the seat number, the name; what plays it; the team */
        if (seat[k]) snprintf(head, sizeof head, "%d", seat[k]);
        else snprintf(head, sizeof head, "%s", "+");
        gtn_fill(tx + 2 * s, ty, tw - 4 * s, th, (gtn_color){0x0b, 0x0d, 0x14, 220});
        gtn_frame(tx + 2 * s, ty, tw - 4 * s, th, s, frame);
        int hw = gtn_text(tx + 6 * s, ty + 4 * s, s, MUTED, head) + 6 * s;
        if (name[0]) gtn_text_fit(tx + 6 * s + hw, ty + 4 * s, s, tw - 12 * s - hw, col, name);
        gtn_text_fit(tx + 6 * s, ty + 15 * s, s, tw - 12 * s, name[0] ? TEXT : MUTED, dev);
        if (team[0]) gtn_text_fit(tx + 6 * s, ty + 26 * s, s, tw - 12 * s, MUTED, team);
    }
    return rows * (th + 4 * s);
}

/* the hold-to-quit ring: dots around (cx, cy), filled clockwise from the top */
static void hold_ring(int cx, int cy, int r, int t, int permille, gtn_color on)
{
    gtn_color off = {0x3a, 0x3f, 0x52, 255};
    int steps = 48;
    for (int k = 0; k < steps; k++) {
        double ang = 6.283185307179586 * k / steps - 1.5707963267948966;
        int px = cx + (int)lround(r * cos(ang)), py = cy + (int)lround(r * sin(ang));
        gtn_fill(px - t / 2, py - t / 2, t, t, k * 1000 < permille * steps ? on : off);
    }
}

static void draw_menu(gtn_app *a)
{
    int s = ts(a);
    if (a->menu_page == 3) {
        /* Change mode: the rules screen over the dimmed game */
        gtn_fill(0, 0, a->w, a->h, (gtn_color){0x0b, 0x0d, 0x14, 225});
        draw_rules(a);
        return;
    }
    /* the game stays visible, dimmed, behind the menu */
    gtn_fill(0, 0, a->w, a->h, (gtn_color){0, 0, 0, 110});
    gtn_color panel = {PANEL.r, PANEL.g, PANEL.b, 228};
    int bw = a->w * 3 / 4 > 300 * s ? a->w * 3 / 4 : a->w - 16, bx = (a->w - bw) / 2, by = 16 * s;
    if (bw > 560 * s) { bw = 560 * s; bx = (a->w - bw) / 2; }
    char buf[200], label[64], glyphs[64];
    const tn_client *c = view_client(a);
    if (a->menu_page == 0) {
        int row = 15 * s, nact = 5;
        int h = 8 * s + 14 * s + (a->menu_reason[0] ? 12 * s : 0) + 14 * s + nact * row + 8 * s
              + menu_tiles(a, 0, 0, bw - 12 * s, 0) + 6 * s;
        by = (a->h - 14 * s - h) / 2;
        if (by < 4 * s) by = 4 * s;
        gtn_fill(bx, by, bw, h, panel);
        gtn_frame(bx, by, bw, h, 1, gtn_rgb(0x3a, 0x3f, 0x52));
        /* the game mode at the top, (Y) or a click changes it */
        gtn_menu_action(1, label, sizeof label, glyphs, sizeof glyphs);
        snprintf(buf, sizeof buf, "%s - %s   %s %s", rule_set_name(a), piece_mix_name(a->settings.pieces), glyphs, label);
        gtn_tap_add(a, bx, by + 4 * s, bw, 14 * s, &a->menu_row, 1, BTN_A);
        gtn_rich_fit(bx + 10 * s, by + 8 * s, s, bw - 20 * s, TEXT, buf);
        int y = by + 22 * s;
        if (a->menu_reason[0]) {
            gtn_text_fit(bx + 10 * s, y, s, bw - 20 * s, BAD, a->menu_reason);
            y += 12 * s;
        }
        if (c && !c->paused) gtn_text_fit(bx + 10 * s, y, s, bw - 20 * s, MUTED, gtn_tr("The game goes on: only the moderator can pause it"));
        else gtn_text_fit(bx + 10 * s, y, s, bw - 20 * s, ACCENT, gtn_tr("PAUSED"));
        y += 14 * s;
        /* glyph + label, the labels in one column */
        int gw = 0;
        for (int r = 0; r < nact; r++) {
            gtn_menu_action(r, label, sizeof label, glyphs, sizeof glyphs);
            int w = gtn_rich_width(s, glyphs);
            if (w > gw) gw = w;
        }
        for (int r = 0; r < nact; r++) {
            int sel = a->menu_row == r;
            gtn_tap_add(a, bx, y, bw, row, &a->menu_row, r, BTN_A);
            if (sel) gtn_fill(bx + 4 * s, y, bw - 8 * s, row, gtn_rgb(0x2a, 0x30, 0x48));
            gtn_menu_action(r, label, sizeof label, glyphs, sizeof glyphs);
            gtn_rich(bx + 12 * s, y + 3 * s, s, sel ? ACCENT : TEXT, glyphs);
            gtn_text_fit(bx + 20 * s + gw, y + 3 * s, s, bw - 40 * s - gw, sel ? ACCENT : TEXT, label);
            if (r == 4) {
                int lw = gtn_text_width(s, label), cx = bx + 20 * s + gw + lw + 12 * s;
                if (cx > bx + bw - 12 * s) cx = bx + bw - 12 * s;
                hold_ring(cx, y + row / 2, 5 * s, s + 1, a->menu_hold_ms > 0 ? a->menu_hold_ms * 1000 / 800 : 0, BAD);
            }
            y += row;
        }
        y += 8 * s;
        menu_tiles(a, bx + 6 * s, y, bw - 12 * s, 1);
        status_line(a);
        hints(a, gtn_tr("{south|key:enter}: choose   {east|key:Q} (hold): quit to the menu"));
        return;
    }
    gtn_fill(bx, by, bw, a->h - by - 22 * s, panel);
    int y = by + 8 * s;
    if (a->menu_page == 1) {
        gtn_text_center_fit(a->w / 2, y, 2 * s, bw - 20 * s, TEXT, gtn_tr("Players"));
        y += 22 * s;
        int n = 0;
        for (int i = 0; i < GTN_MAX_LOCAL; i++) {
            const gtn_local *p = &a->pl[i];
            if (!p->active) continue;
            int sel = a->menu_row == n;
            gtn_tap_add(a, bx, y, bw, 16 * s, &a->menu_row, n, BTN_A);
            if (sel) gtn_fill(bx + 4 * s, y - 2 * s, bw - 8 * s, 16 * s, gtn_rgb(0x2a, 0x30, 0x48));
            snprintf(buf, sizeof buf, "P%d  %s", i + 1, p->nick);
            gtn_text_fit(bx + 14 * s, y + 2 * s, s, bw / 2, gtn_player_color(i), buf);
            snprintf(buf, sizeof buf, "< %s >", ctl_name(p));
            gtn_text_fit(bx + bw / 2 + 10 * s, y + 2 * s, s, bw / 2 - 24 * s, sel ? ACCENT : TEXT, buf);
            y += 16 * s;
            n++;
        }
        if (a->hosting) {
            int sel = a->menu_row == n;
            gtn_tap_add(a, bx, y, bw, 16 * s, &a->menu_row, n, BTN_A);
            if (sel) gtn_fill(bx + 4 * s, y - 2 * s, bw - 8 * s, 16 * s, gtn_rgb(0x2a, 0x30, 0x48));
            gtn_text_fit(bx + 14 * s, y + 2 * s, s, bw - 28 * s, sel ? ACCENT : MUTED, gtn_tr("+ Add a computer player"));
        }
        status_line(a);
        hints(a, gtn_tr("A/Left/Right: player, computer or idle   X: remove   B: back"));
        return;
    }
    /* switch game */
    gtn_text_center_fit(a->w / 2, y, 2 * s, bw - 20 * s, TEXT, gtn_tr("Switch game"));
    y += 22 * s;
    char ids[16][48], names[16][64];
    int n = gtn_switch_list(ids, names, 16);
    if (n < 0) gtn_text_center_fit(a->w / 2, y, s, bw - 20 * s, MUTED, gtn_tr("Looking for games everybody here can play..."));
    else if (n == 0) gtn_text_center_fit(a->w / 2, y, s, bw - 20 * s, MUTED, gtn_tr("No other Warpzone game everybody here can play"));
    for (int i = 0; i < n; i++) {
        int sel = a->menu_row == i;
        gtn_tap_add(a, bx, y, bw, 18 * s, &a->menu_row, i, BTN_A);
        if (sel) gtn_fill(bx + 4 * s, y - 2 * s, bw - 8 * s, 18 * s, gtn_rgb(0x2a, 0x30, 0x48));
        gtn_text_fit(bx + 14 * s, y + 2 * s, 2 * s, bw - 28 * s, sel ? ACCENT : TEXT, names[i]);
        y += 18 * s;
    }
    status_line(a);
    hints(a, gtn_tr("A: switch (everybody comes along)   B: back"));
}

/* a sync question over every screen */
static void draw_prompt(gtn_app *a)
{
    const gtn_prompt *q = gtn_prompt_current();
    if (!q) return;
    int s = ts(a), bw = a->w * 4 / 5, bh = 90 * s, bx = (a->w - bw) / 2, by = (a->h - bh) / 2;
    gtn_fill(0, 0, a->w, a->h, (gtn_color){0, 0, 0, 160});
    gtn_fill(bx, by, bw, bh, PANEL);
    gtn_frame(bx, by, bw, bh, s, ACCENT);
    char buf[200], when[48] = "";
    if (q->ago_s >= 0) {
        long m = q->ago_s / 60;
        if (m < 60) snprintf(when, sizeof when, gtn_tr("%ld min ago"), m);
        else if (m < 48 * 60) snprintf(when, sizeof when, gtn_tr("%ld h ago"), m / 60);
        else snprintf(when, sizeof when, gtn_tr("%ld days ago"), m / 1440);
    }
    if (q->kind == 1) {
        snprintf(buf, sizeof buf, gtn_tr("Newer progress of %s is on Warpzone"), q->who);
        gtn_text_center_fit(a->w / 2, by + 12 * s, 2 * s, bw - 20 * s, TEXT, buf);
        snprintf(buf, sizeof buf, "%s%s%s", q->device, q->device[0] && when[0] ? ", " : "", when);
        gtn_text_center_fit(a->w / 2, by + 34 * s, s, bw - 20 * s, MUTED, buf);
        gtn_text_center_fit(a->w / 2, by + 48 * s, s, bw - 20 * s, TEXT, gtn_tr("Use it instead of the progress on this machine?"));
        snprintf(buf, sizeof buf, "%s", gtn_tr("{south|key:enter}: use it   {east|key:esc}: keep this machine's   {north|key:N}: always the newest"));
    } else {
        snprintf(buf, sizeof buf, gtn_tr("Upload the progress of %s to Warpzone?"), q->who);
        gtn_text_center_fit(a->w / 2, by + 16 * s, 2 * s, bw - 20 * s, TEXT, buf);
        gtn_text_center_fit(a->w / 2, by + 40 * s, s, bw - 20 * s, MUTED, gtn_tr("Then it follows you to every machine."));
        snprintf(buf, sizeof buf, "%s", gtn_tr("{south|key:enter}: upload   {east|key:esc}: not now   {north|key:N}: always"));
    }
    gtn_rich_center(a->w / 2, by + bh - 20 * s, s, bw - 20 * s, ACCENT, buf);
}

/* ---------------------------------------------------------------- replays */

static void clock_text(char *out, size_t n, unsigned long long ticks)
{
    unsigned long long sec = ticks / TN_RP_TICK_RATE;
    snprintf(out, n, "%llu:%02llu", sec / 60, sec % 60);
}

static void draw_replays(gtn_app *a)
{
    int s = ts(a);
    gtn_text_center_fit(a->w / 2, 14 * s, 3 * s, a->w - 32, TEXT, gtn_tr("Replays"));
    int bx = 24 * s, bw = a->w - 48 * s, rh = 26 * s, y0 = 50 * s;
    int rows = (a->h - y0 - 40 * s) / rh;
    if (rows < 1) rows = 1;
    if (gtn_replay_nfiles == 0)
        gtn_text_center_fit(a->w / 2, a->h / 2 - 8 * s, 2 * s, a->w - 32, MUTED, gtn_tr("No replays yet: every game played here is recorded"));
    int first = gtn_replay_sel >= rows ? gtn_replay_sel - rows + 1 : 0;
    for (int i = first; i < gtn_replay_nfiles && i < first + rows; i++) {
        const gtn_replay_file *f = &gtn_replay_files[i];
        int y = y0 + (i - first) * rh, sel = i == gtn_replay_sel;
        gtn_tap_add(a, bx, y, bw, rh - 2 * s, &gtn_replay_sel, i, BTN_A);
        gtn_fill(bx, y, bw, rh - 2 * s, sel ? gtn_rgb(0x2a, 0x30, 0x48) : PANEL);
        char when[40] = "", len[24];
        time_t t = (time_t)f->started;
        struct tm *tm = localtime(&t);
        if (tm) strftime(when, sizeof when, "%Y-%m-%d %H:%M", tm);
        clock_text(len, sizeof len, f->ticks);
        int tx = bx + 8 * s, ty = y + (rh - 2 * s) / 2 - 4 * s;
        gtn_text(tx, ty, s, sel ? ACCENT : TEXT, when);
        tx += gtn_text_width(s, "0000-00-00 00:00") + 16 * s;
        gtn_text(tx, ty, s, MUTED, len);
        tx += gtn_text_width(s, "00:00") + 16 * s;
        gtn_text_fit(tx, ty, s, bx + bw - 8 * s - tx, sel ? ACCENT : TEXT, f->names);
    }
    status_line(a);
    hints(a, gtn_tr("Up/Down: choose   A/Enter: watch   B/Esc: back"));
}

static void draw_themes(gtn_app *a)
{
    int s = ts(a);
    gtn_text_center_fit(a->w / 2, 14 * s, 3 * s, a->w - 32, TEXT, gtn_tr("Block themes"));
    int bx = 24 * s, bw = a->w - 48 * s, rh = 26 * s, y0 = 50 * s;
    int rows = (a->h - y0 - 40 * s) / rh;
    if (rows < 1) rows = 1;
    const char *empty = NULL;
    if (gtn_cat.busy == 1) empty = gtn_tr("Loading the theme catalog...");
    else if (gtn_cat.failed) empty = gtn_tr("The theme catalog could not be loaded");
    else if (gtn_cat.loaded && !gtn_cat.n) empty = gtn_tr("No block themes in the catalog yet");
    if (empty) gtn_text_center_fit(a->w / 2, a->h / 2 - 8 * s, 2 * s, a->w - 32, MUTED, empty);
    int first = gtn_cat.sel >= rows ? gtn_cat.sel - rows + 1 : 0;
    for (int i = first; gtn_cat.busy != 1 && i < gtn_cat.n && i < first + rows; i++) {
        const gtn_catalog_entry *e = &gtn_cat.e[i];
        int y = y0 + (i - first) * rh, sel = i == gtn_cat.sel;
        gtn_tap_add(a, bx, y, bw, rh - 2 * s, &gtn_cat.sel, i, BTN_A);
        gtn_fill(bx, y, bw, rh - 2 * s, sel ? gtn_rgb(0x2a, 0x30, 0x48) : PANEL);
        const char *mark = gtn_cat.busy && gtn_cat.busy_on == i
                               ? gtn_tr(gtn_cat.busy == 2 ? N_("Installing...") : N_("Removing..."))
                               : e->active ? gtn_tr("Installed") : "";
        int ty = y + (rh - 2 * s) / 2 - 4 * s, mw = gtn_text_width(s, mark);
        int tx = bx + 8 * s, room = bw - 24 * s - mw;
        int title_w = gtn_text_width(s, e->title);
        gtn_text_fit(tx, ty, s, room, sel ? ACCENT : TEXT, e->title);
        if (e->author[0] && title_w + 16 * s < room) {
            char by[96];
            snprintf(by, sizeof by, gtn_tr("by %s"), e->author);
            gtn_text_fit(tx + title_w + 16 * s, ty, s, room - title_w - 16 * s, MUTED, by);
        }
        if (*mark) gtn_text(bx + bw - 8 * s - mw, ty, s, e->active ? ACCENT : MUTED, mark);
    }
    status_line(a);
    hints(a, gtn_cat.failed ? gtn_tr("A: try again   B/Esc: back") : gtn_tr("Up/Down: choose   A: install or remove   B/Esc: back"));
}

static void slot_name_of(const gtn_replay_view *v, int sl, char *out, size_t n)
{
    if (sl >= 1 && sl <= TN_MAX_SLOTS && v->names[sl][0]) snprintf(out, n, "%s", v->names[sl]);
    else snprintf(out, n, gtn_tr("Player %d"), sl);
}

static void draw_replay(gtn_app *a)
{
    int s = ts(a);
    const gtn_replay_view *v = &gtn_rv;
    const tn_rp_state *st = &v->st;
    int idx[TN_MAX_SLOTS], n = 0;
    for (int sl = 1; sl <= TN_MAX_SLOTS; sl++)
        if (st->slot[sl].present || v->names[sl][0]) idx[n++] = sl;
    /* the top line, the time bar and the hints take their rows; the fields share the rest */
    int top = 22 * s, bottom = 40 * s;
    char buf[200], now[24], end[24], nm[TN_NICK_MAX + 16];
    clock_text(now, sizeof now, v->tick);
    clock_text(end, sizeof end, v->end_tick);
    int sp = gtn_replay_speed_permille();
    char speed[16];
    if (sp < 1000) snprintf(speed, sizeof speed, "1/2x");
    else snprintf(speed, sizeof speed, "%dx", sp / 1000);
    if (v->live) snprintf(buf, sizeof buf, "%s   %s", gtn_tr("Watching live"), now);
    else snprintf(buf, sizeof buf, "%s   %s / %s   %s", gtn_tr("Replays"), now, end, speed);
    gtn_text_fit(10 * s, 6 * s, s, a->w / 2 - 10 * s, TEXT, buf);
    if (v->live && (v->waiting || !n))
        gtn_text_center_fit(a->w / 2, a->h / 2 - 8 * s, 2 * s, a->w - 32, MUTED, gtn_tr("Waiting for the game..."));
    if (v->paused) gtn_text_fit(a->w / 2, 6 * s, s, a->w / 4, ACCENT, gtn_tr("PAUSED"));
    if (st->winner && !st->ingame) {
        slot_name_of(v, st->winner, nm, sizeof nm);
        snprintf(buf, sizeof buf, gtn_tr("%s wins"), nm);
        gtn_text_fit(a->w * 3 / 4, 6 * s, s, a->w / 4 - 10 * s, ACCENT, buf);
    }
    int W = a->w, H = a->h - top - bottom, nn = n ? n : 1;
    int best = 0, bc = 1;
    for (int cols = 1; cols <= nn; cols++) {
        int rws = (nn + cols - 1) / cols;
        int cs = (W / cols - 8) / (TN_FIELD_W + 1);
        int ch = (H / rws - 24) / TN_FIELD_H;
        if (ch < cs) cs = ch;
        if (cs > best) { best = cs; bc = cols; }
    }
    int cs = best < 2 ? 2 : best, cols = bc, rws = (nn + cols - 1) / cols;
    int pw = W / cols, ph = H / rws;
    for (int k = 0; k < n; k++) {
        int sl = idx[k];
        const tn_rp_slot *p = &st->slot[sl];
        int cx = k % cols, cy = k / cols;
        int inrow = cy == rws - 1 ? n - cols * (rws - 1) : cols;
        int offx = (W - inrow * pw) / 2;
        int fw = TN_FIELD_W * cs, fh = TN_FIELD_H * cs;
        int ls = cs >= 16 ? 2 : 1;
        int x = offx + cx * pw + (pw - fw) / 2, y = top + cy * ph + (ph - fh - 10 * ls - 12) / 2;
        char name[TN_NICK_MAX + 24];
        slot_name_of(v, sl, nm, sizeof nm);
        snprintf(name, sizeof name, "%d %s", sl, nm);
        int win = st->winner == sl;
        gtn_text_fit(x, y, ls, fw, win ? ACCENT : p->present ? TEXT : MUTED, name);
        int fy = y + 10 * ls;
        gtn_field(x, fy, cs, (const char (*)[TN_FIELD_W])p->field, !p->playing);
        gtn_frame(x - 1, fy - 1, fw + 2, fh + 2, win ? 2 : 1, win ? ACCENT : gtn_rgb(0x40, 0x46, 0x5c));
        snprintf(buf, sizeof buf, gtn_tr("LVL %d"), p->level);
        gtn_text_fit(x, fy + fh + 3, 1, fw / 2, MUTED, buf);
        if (p->team) {
            snprintf(buf, sizeof buf, "T%d", p->team);
            gtn_text(x + fw - gtn_text_width(1, buf), fy + fh + 3, 1, gtn_player_color((p->team - 1) % 8), buf);
        }
    }
    /* the newest special, as the game's attack line says it */
    if (st->nattacks) {
        const tn_rp_attack *at = &st->attack[0];
        char from[TN_NICK_MAX + 16], to[TN_NICK_MAX + 16], line[200], tr[300];
        if (at->from) slot_name_of(v, at->from, from, sizeof from);
        else snprintf(from, sizeof from, "server");
        slot_name_of(v, at->to, to, sizeof to);
        if (at->to) snprintf(line, sizeof line, "%s on %s by %s", tn_sb_name(at->sb), to, from);
        else snprintf(line, sizeof line, "%s to All by %s", tn_sb_name(at->sb), from);
        gtn_tr_log(line, tr, sizeof tr);
        gtn_text_fit(10 * s, a->h - bottom + 2 * s, 1, a->w / 2 - 20 * s, gtn_special_color(at->sb), tr);
    }
    if (v->desync)
        gtn_text_fit(a->w / 2, a->h - bottom + 2 * s, 1, a->w / 2 - 10 * s, BAD, gtn_tr("From here on the replay may differ from the game"));
    if (v->live) {
        status_line(a);
        hints(a, gtn_tr("You are watching: nobody sees you, you take no seat   B/Esc: leave"));
        return;
    }
    /* the time bar with the losses (grey) and the win (gold) */
    int by = a->h - bottom + 14 * s, bx = 10 * s, bw = a->w - 20 * s, bh = 6 * s;
    gtn_fill(bx, by, bw, bh, PANEL);
    if (v->end_tick) {
        gtn_fill(bx, by, (int)((long long)bw * (long long)v->tick / (long long)v->end_tick), bh, gtn_rgb(0x4a, 0x58, 0x90));
        for (int i = 0; i < v->nmarks; i++) {
            int mx = bx + (int)((long long)bw * (long long)v->mark[i].tick / (long long)v->end_tick);
            gtn_fill(mx - 1, by - 2 * s, 3, bh + 4 * s, v->mark[i].won ? ACCENT : MUTED);
        }
    }
    status_line(a);
    hints(a, gtn_tr("A: play/pause   Left/Right: 10 s   Up/Down: speed   B: back"));
}

void gtn_draw(gtn_app *a)
{
    a->ntaps = 0;
    SDL_SetRenderDrawColor(a->ren, BG.r, BG.g, BG.b, 255);
    SDL_RenderClear(a->ren);
    switch (a->screen) {
    case SCR_TITLE: draw_title(a); status_line(a); break;
    case SCR_SERVERS: draw_servers(a); break;
    case SCR_WARPZONE: draw_warpzone(a); break;
    case SCR_ONLINE: draw_online(a); break;
    case SCR_CONNECTING: draw_connecting(a); break;
    case SCR_LOBBY: draw_lobby(a); break;
    case SCR_GAME: draw_game(a); break;
    case SCR_NEWS: draw_news(a); break;
    case SCR_INPUT: draw_input_options(a); break;
    case SCR_CONTROLS: draw_controls(a); break;
    case SCR_RULES: draw_rules(a); break;
    case SCR_NAME: draw_name(a); break;
    case SCR_SEAT: draw_seat(a); break;
    case SCR_FRIENDS: draw_friends(a); break;
    case SCR_REPLAYS: draw_replays(a); break;
    case SCR_REPLAY: draw_replay(a); break;
    case SCR_RANKED: draw_ranked(a); break;
    case SCR_BOARDS: draw_boards(a); break;
    case SCR_THEMES: draw_themes(a); break;
    }
    draw_toast(a);
    draw_prompt(a);
}

/* ---- touch keys: icons drawn as triangles */
static SDL_Renderer *a_ren_for_icons;
static void tri(float x1, float y1, float x2, float y2, float x3, float y3, gtn_color c)
{
    SDL_Color col = {c.r, c.g, c.b, c.a};
    SDL_Vertex v[3] = {{{x1, y1}, col, {0, 0}}, {{x2, y2}, col, {0, 0}}, {{x3, y3}, col, {0, 0}}};
    SDL_RenderGeometry(a_ren_for_icons, NULL, v, 3, NULL, 0);
}

/* an arrow head at (x, y) pointing along angle ang (radians), size s */
static void head(float x, float y, float ang, float s, gtn_color c)
{
    float dx = SDL_cosf(ang), dy = SDL_sinf(ang);
    tri(x + dx * s, y + dy * s, x - dy * s * 0.8f, y + dx * s * 0.8f, x + dy * s * 0.8f, y - dx * s * 0.8f, c);
}

static void touch_icon(enum gtn_touch_icon icon, float cx, float cy, float r, gtn_color c)
{
    const float pi = 3.14159265f;
    switch (icon) {
    case TI_LEFT: tri(cx - r, cy, cx + r * 0.6f, cy - r * 0.9f, cx + r * 0.6f, cy + r * 0.9f, c); break;
    case TI_RIGHT: tri(cx + r, cy, cx - r * 0.6f, cy - r * 0.9f, cx - r * 0.6f, cy + r * 0.9f, c); break;
    case TI_UP: tri(cx, cy - r, cx - r * 0.9f, cy + r * 0.6f, cx + r * 0.9f, cy + r * 0.6f, c); break;
    case TI_DOWN: tri(cx, cy + r, cx - r * 0.9f, cy - r * 0.6f, cx + r * 0.9f, cy - r * 0.6f, c); break;
    case TI_DROP:
        /* a down arrow onto the floor: drop the piece all the way */
        gtn_fill((int)(cx - r * 0.18f), (int)(cy - r), (int)(r * 0.36f), (int)(r * 0.9f), c);
        tri(cx, cy + r * 0.55f, cx - r * 0.7f, cy - r * 0.2f, cx + r * 0.7f, cy - r * 0.2f, c);
        gtn_fill((int)(cx - r), (int)(cy + r * 0.72f), (int)(r * 2), (int)(r * 0.26f), c);
        break;
    case TI_ROT_CW:
    case TI_ROT_CCW: {
        /* three quarters of a ring with an arrow head at its end */
        int cw = icon == TI_ROT_CW;
        float ro = r * 0.95f, ri = r * 0.62f, a0 = pi * 0.8f, a1 = a0 + pi * 1.4f;
        const int steps = 24;
        for (int i = 0; i < steps; i++) {
            float t0 = a0 + (a1 - a0) * i / steps, t1 = a0 + (a1 - a0) * (i + 1) / steps;
            float sx = cw ? 1.0f : -1.0f;
            float x00 = cx + sx * SDL_cosf(t0) * ri, y00 = cy + SDL_sinf(t0) * ri;
            float x01 = cx + sx * SDL_cosf(t0) * ro, y01 = cy + SDL_sinf(t0) * ro;
            float x10 = cx + sx * SDL_cosf(t1) * ri, y10 = cy + SDL_sinf(t1) * ri;
            float x11 = cx + sx * SDL_cosf(t1) * ro, y11 = cy + SDL_sinf(t1) * ro;
            tri(x00, y00, x01, y01, x11, y11, c);
            tri(x00, y00, x11, y11, x10, y10, c);
        }
        /* the head sits at the end of the ring, pointing along the turn */
        float sx = cw ? 1.0f : -1.0f, mr = (ro + ri) / 2;
        float hx = cx + sx * SDL_cosf(a1) * mr, hy = cy + SDL_sinf(a1) * mr;
        head(hx, hy, SDL_atan2f(SDL_cosf(a1), -sx * SDL_sinf(a1)), r * 0.5f, c);
        break;
    }
    default: break;
    }
}

/* The touch controls, over the whole window (outside the screens' viewport). */
void gtn_draw_touch(gtn_app *a)
{
    gtn_touch_key k[GTN_TOUCH_KEYS];
    int n = gtn_touch_keys(a, k);
    a_ren_for_icons = a->ren;
    SDL_SetRenderDrawBlendMode(a->ren, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < n; i++) {
        int down = (a->touch_down >> k[i].b) & 1;
        gtn_color ink = {0xe8, 0xec, 0xf8, 255};   /* opaque: overlapping icon parts show no seams */
        if (k[i].primary) {
            /* the screen's main action stands out, as an app's main button does */
            gtn_fill(k[i].x, k[i].y, k[i].w, k[i].h, down ? (gtn_color){0xc8, 0x98, 0x20, 255} : ACCENT);
            ink = BG;
        } else {
            /* the fill only inside the frame, so no part of a key is drawn twice */
            int th = k[i].h / 14 > 1 ? k[i].h / 14 : 1;
            gtn_fill(k[i].x + th, k[i].y + th, k[i].w - 2 * th, k[i].h - 2 * th,
                     down ? (gtn_color){0x5a, 0x6a, 0xa0, 200} : (gtn_color){0x2a, 0x30, 0x48, 130});
            gtn_frame(k[i].x, k[i].y, k[i].w, k[i].h, th, (gtn_color){0x8a, 0x96, 0xc8, 160});
        }
        if (k[i].icon != TI_NONE) {
            int m = k[i].w < k[i].h ? k[i].w : k[i].h;
            touch_icon(k[i].icon, k[i].x + k[i].w / 2.0f, k[i].y + k[i].h / 2.0f, m * 0.28f, ink);
        } else if (k[i].label) {
            /* one size for every word that fits (seven letters), smaller only for longer ones */
            int sc = k[i].h / 20;
            if (sc > k[i].w * 4 / 5 / 56) sc = k[i].w * 4 / 5 / 56;
            int lw = gtn_text_width(1, k[i].label);
            if (lw > 0 && sc * lw > k[i].w * 4 / 5) sc = k[i].w * 4 / 5 / lw;
            if (sc < 1) sc = 1;
            gtn_text_center(k[i].x + k[i].w / 2, k[i].y + (k[i].h - 8 * sc) / 2, sc, ink, k[i].label);
        }
        if (k[i].caption && i + 1 < n) {
            int x0 = k[i].x, x1 = k[i + 1].x + k[i + 1].w;
            int sc = k[i].h / 30;
            if (sc < 1) sc = 1;
            int cw = x1 - x0;
            while (sc > 1 && gtn_text_width(sc, k[i].caption) > cw) sc--;
            gtn_text_center((x0 + x1) / 2, k[i].y - 10 * sc, sc, (gtn_color){0x8a, 0x96, 0xc8, 220}, k[i].caption);
        }
    }
}
