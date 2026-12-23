/*
 * gtetrinet-ng — the Warpzone baseline: common settings, input mode and glyphs, accounts per
 * seat, sync and the warp state. See baseline.h.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "baseline.h"
#include "i18n.h"
#include "themes.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0700)
#endif

#define GAME "gtetrinet-ng"

/* the stand-in libwarpzone of the room tests has no accounts or sync */
#if defined(GTN_WARPZONE) && !defined(GTN_BASELINE_OFF)
#define GTN_WZB 1
#else
#define GTN_WZB 0
#endif

/* ================================================================ small JSON reader */

#ifdef __GNUC__
#define MAYBE_UNUSED __attribute__((unused))
#else
#define MAYBE_UNUSED
#endif

static const char *ws(const char *p) { while (p && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; return p; }

/* the end of the value at p (a string, object, array or bare token) */
static const char *jskip(const char *p)
{
    p = ws(p);
    if (!p || !*p) return p;
    if (*p == '"') {
        for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++;
        return *p ? p + 1 : p;
    }
    if (*p == '{' || *p == '[') {
        int depth = 0;
        for (; *p; p++) {
            if (*p == '"') { p = jskip(p) - 1; continue; }
            if (*p == '{' || *p == '[') depth++;
            else if ((*p == '}' || *p == ']') && --depth == 0) return p + 1;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n') p++;
    return p;
}

/* a string's text (simple escapes), or a bare token as written */
static void jtext(const char *p, const char *end, char *out, size_t n)
{
    size_t k = 0;
    if (*p == '"') {
        for (p++; p < end && *p != '"' && k + 1 < n; p++) {
            if (*p == '\\' && p + 1 < end) {
                p++;
                if (*p == 'u') { out[k++] = '?'; p += 4; continue; }
                out[k++] = *p == 'n' ? ' ' : *p;
            } else out[k++] = *p;
        }
    } else {
        for (; p < end && k + 1 < n; p++) out[k++] = *p;
    }
    if (n) out[k] = 0;
}

/* the member key of the object at obj: its value's start, NULL when missing */
static const char *jfind(const char *obj, const char *key)
{
    const char *p = ws(obj);
    if (!p || *p != '{') return NULL;
    p++;
    size_t kl = strlen(key);
    for (;;) {
        p = ws(p);
        if (*p != '"') return NULL;
        const char *ke = jskip(p);
        int match = (size_t)(ke - p) == kl + 2 && !strncmp(p + 1, key, kl);
        p = ws(ke);
        if (*p != ':') return NULL;
        p = ws(p + 1);
        if (match) return p;
        p = ws(jskip(p));
        if (*p != ',') return NULL;
        p++;
    }
}

/* 1 with the text of a member that is there and not null */
static int jget(const char *obj, const char *key, char *out, size_t n)
{
    const char *v = jfind(obj, key);
    if (n) out[0] = 0;
    if (!v || !strncmp(v, "null", 4)) return 0;
    jtext(v, jskip(v), out, n);
    return 1;
}

MAYBE_UNUSED static long jnum(const char *obj, const char *key, long dflt)
{
    char t[32];
    return jget(obj, key, t, sizeof t) ? strtol(t, NULL, 10) : dflt;
}

/* the elements of an array one by one: *it starts at the array */
MAYBE_UNUSED static const char *jnext(const char **it)
{
    const char *p = ws(*it);
    if (!p || !*p) return NULL;
    if (*p == '[' || *p == ',') p = ws(p + 1);
    if (!*p || *p == ']') return NULL;
    *it = ws(jskip(p));
    return p;
}

MAYBE_UNUSED static void jesc(char *out, size_t n, const char *s)
{
    size_t k = 0;
    for (; *s && k + 2 < n; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20 || c >= 0x7f) continue;
        if (c == '"' || c == '\\') out[k++] = '\\';
        out[k++] = (char)c;
    }
    out[k] = 0;
}

/* ================================================================ glyph names and keycaps */

static const struct { const char *name, *label; } cap_names[] = {
    {"south", "A"}, {"east", "B"}, {"west", "X"}, {"north", "Y"}, {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"},
    {"lb", "LB"}, {"rb", "RB"}, {"lt", "LT"}, {"rt", "RT"}, {"menu", "Start"}, {"view", "Back"},
    {"dpad", "D-pad"}, {"dpad-updown", "Up/Down"}, {"dpad-leftright", "Left/Right"}, {"dpad-all", "D-pad"},
    {"ls", "LS"}, {"rs", "RS"}, {"ls-press", "LS"}, {"rs-press", "RS"},
    {"key:enter", "Enter"}, {"key:esc", "Esc"}, {"key:space", "Space"}, {"key:tab", "Tab"},
    {"key:backspace", "Bksp"}, {"key:shift", "Shift"}, {"key:ctrl", "Ctrl"}, {"key:up", "Up"},
    {"key:down", "Down"}, {"key:left", "Left"}, {"key:right", "Right"},
};

static const char *cap_label(const char *name)
{
    for (size_t i = 0; i < sizeof cap_names / sizeof *cap_names; i++)
        if (!strcmp(cap_names[i].name, name)) return cap_names[i].label;
    if (!strncmp(name, "key:", 4)) return name + 4;
    return name;
}

#if GTN_WZB
#include "warpzone.h"
#include <SDL_thread.h>

/* ================================================================ common settings */

static float effects_gain = 1.0f;

void gtn_common_read(gtn_common *c)
{
    char buf[1024];
    memset(c, 0, sizeof *c);
    if (!wz_settings_json(buf, sizeof buf)) return;
    c->have = 1;
    char v[64];
    jget(buf, "display", v, sizeof v);
    c->display = !strcmp(v, "windowed") ? 0 : !strcmp(v, "fullscreen") ? 2 : 1;
    const char *r = jfind(buf, "resolution");
    if (r && *r == '[') {
        const char *it = r, *e;
        if ((e = jnext(&it))) c->w = atoi(e);
        if ((e = jnext(&it))) c->h = atoi(e);
    }
    c->effects = wz_settings_effects_gain();
    effects_gain = c->effects;
    jget(buf, "language", c->lang, sizeof c->lang);
    if (!c->lang[0]) snprintf(c->lang, sizeof c->lang, "auto");
}

/* ================================================================ input mode and glyphs */

static wz_input_tracker *im;
static int im_forced;

static uint32_t pad_family(SDL_JoystickID pad)
{
    SDL_GameController *gc = SDL_GameControllerFromInstanceID(pad);
    SDL_Joystick *j = gc ? SDL_GameControllerGetJoystick(gc) : SDL_JoystickFromInstanceID(pad);
    if (!j) return WZ_PAD_XBOX;
    char guid[64];
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j), guid, sizeof guid);
    uint32_t f = wz_pad_family_from_guid(guid);
    return f <= WZ_PAD_NINTENDO ? f : WZ_PAD_XBOX;
}

void gtn_im_init(int touch) { if (!im) im = wz_input_tracker_new(touch); }
void gtn_im_pad_connected(SDL_JoystickID pad) { if (im) wz_input_pad_connected(im, pad_family(pad)); }
void gtn_im_pad_removed(void) { if (im) wz_input_pad_disconnected(im); }
void gtn_im_pad(SDL_JoystickID pad) { if (im) wz_input_pad(im, pad_family(pad)); }
void gtn_im_key(void) { if (im) wz_input_key(im); }
void gtn_im_mouse(float dx, float dy) { if (im) wz_input_mouse_moved(im, dx, dy); }
void gtn_im_touch(void) { if (im) wz_input_touch(im); }
void gtn_im_force(int h) { im_forced = h; }

int gtn_im_hints(void)
{
    if (im_forced) return im_forced;
    /* nothing used yet, or the mouse: this game is played with keys, so keycaps */
    return im && wz_input_hints(im) == 2 ? 2 : 1;
}

static uint32_t im_family(void) { return im && wz_input_hints(im) == 2 ? wz_input_family(im) : WZ_PAD_XBOX; }

#define GLYPH_CACHE 96
static struct { char name[24]; int h; uint32_t fam; SDL_Texture *t; int w; } gcache[GLYPH_CACHE];

static SDL_Texture *glyph(const char *name, int h, int *w)
{
    uint32_t fam = strncmp(name, "key:", 4) ? im_family() : 0;
    int free_at = -1;
    for (int i = 0; i < GLYPH_CACHE; i++) {
        if (!gcache[i].name[0]) { if (free_at < 0) free_at = i; continue; }
        if (gcache[i].h == h && gcache[i].fam == fam && !strcmp(gcache[i].name, name)) { *w = gcache[i].w; return gcache[i].t; }
    }
    if (free_at < 0) { gtn_glyphs_quit(); free_at = 0; }
    wz_glyph_style st = {.family = fam, .pixel_art = h < 18, .dark = 0, .pressed = 0};
    uint32_t gw = wz_glyph_width(name, (uint32_t)h, &st);
    if (!gw || !gtn_ren) { *w = 0; return NULL; }
    size_t cap = (size_t)gw * (size_t)h * 4;
    uint8_t *px = malloc(cap);
    SDL_Texture *t = NULL;
    if (px && wz_glyph_render(name, (uint32_t)h, &st, px, cap)) {
        t = SDL_CreateTexture(gtn_ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, (int)gw, h);
        if (t) { SDL_UpdateTexture(t, NULL, px, (int)gw * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND); }
    }
    free(px);
    snprintf(gcache[free_at].name, sizeof gcache[free_at].name, "%s", name);
    gcache[free_at].h = h;
    gcache[free_at].fam = fam;
    gcache[free_at].t = t;
    gcache[free_at].w = t ? (int)gw : 0;
    *w = gcache[free_at].w;
    return t;
}

void gtn_glyphs_quit(void)
{
    for (int i = 0; i < GLYPH_CACHE; i++) {
        if (gcache[i].t) SDL_DestroyTexture(gcache[i].t);
        memset(&gcache[i], 0, sizeof gcache[i]);
    }
}

/* one glyph: its width, drawn when draw is set */
static int glyph_draw(const char *name, int x, int y, int scale, int draw)
{
    int h = 10 * scale, w = 0;
    SDL_Texture *t = glyph(name, h, &w);
    if (!t) return 0;
    if (draw) {
        SDL_Rect r = {x, y - scale, w, h};
        SDL_RenderCopy(gtn_ren, t, NULL, &r);
    }
    return w;
}

#else /* ------------------------------------------------ without Warpzone: keycaps by the game */

static float effects_gain = 1.0f;
static int im_last = 1, im_forced;

void gtn_common_read(gtn_common *c) { memset(c, 0, sizeof *c); c->effects = effects_gain; }
void gtn_im_init(int touch) { (void)touch; }
void gtn_im_pad_connected(SDL_JoystickID pad) { (void)pad; im_last = 2; }
void gtn_im_pad_removed(void) {}
void gtn_im_pad(SDL_JoystickID pad) { (void)pad; im_last = 2; }
void gtn_im_key(void) { im_last = 1; }
void gtn_im_mouse(float dx, float dy) { (void)dx; (void)dy; }
void gtn_im_touch(void) {}
void gtn_im_force(int h) { im_forced = h; }
int gtn_im_hints(void) { return im_forced ? im_forced : im_last; }
void gtn_glyphs_quit(void) {}

static int glyph_draw(const char *name, int x, int y, int scale, int draw)
{
    (void)name; (void)x; (void)y; (void)scale; (void)draw;
    return 0;
}
#endif

/* a glyph, or a keycap drawn by the game when there is no glyph for it */
static int one_glyph(const char *name, int x, int y, int scale, gtn_color c, int draw)
{
    int w = glyph_draw(name, x, y, scale, draw);
    if (w) return w;
    const char *label = cap_label(name);
    w = gtn_text_width(scale, label) + 4 * scale;
    if (draw) {
        gtn_frame(x, y - scale, w, 10 * scale, scale > 1 ? scale / 2 + 1 : 1, c);
        gtn_text(x + 2 * scale, y, scale, c, label);
    }
    return w;
}

/* draws (or measures) the rich text; returns the width */
static int rich(int x, int y, int scale, gtn_color c, const char *s, int draw)
{
    int x0 = x;
    char plain[256];
    size_t k = 0;
    int mode = gtn_im_hints();
    for (const char *p = s;; p++) {
        if (*p == '{' || !*p) {
            plain[k] = 0;
            if (k) x += draw ? gtn_text(x, y, scale, c, plain) : gtn_text_width(scale, plain);
            k = 0;
            if (!*p) break;
            const char *bar = strchr(p, '|'), *end = strchr(p, '}');
            if (!end) break;
            if (!bar || bar > end) bar = end;
            /* the side for the input in use, the other when it has none */
            const char *from = mode == 2 ? p + 1 : bar + 1, *to = mode == 2 ? bar : end;
            if (from >= to) { from = mode == 2 ? bar + 1 : p + 1; to = mode == 2 ? end : bar; }
            if (from > to) from = to;
            char names[96];
            size_t n = (size_t)(to - from) < sizeof names - 1 ? (size_t)(to - from) : sizeof names - 1;
            memcpy(names, from, n);
            names[n] = 0;
            int first = 1;
            for (char *tok = strtok(names, ","); tok; tok = strtok(NULL, ",")) {
                if (!first) x += scale * 2;
                x += one_glyph(tok, x, y, scale, c, draw);
                first = 0;
            }
            p = end;
            continue;
        }
        if (k + 1 < sizeof plain) plain[k++] = *p;
    }
    return x - x0;
}

int gtn_rich_width(int scale, const char *s) { return rich(0, 0, scale, (gtn_color){0, 0, 0, 0}, s, 0); }
int gtn_rich(int x, int y, int scale, gtn_color c, const char *s) { return rich(x, y, scale, c, s, 1); }

/* the text without its last "   "-separated hint; 0 when nothing is left */
static int drop_last(char *t)
{
    char *cut = NULL;
    for (char *p = strstr(t, "   "); p; p = strstr(p + 3, "   ")) cut = p;
    if (!cut) return 0;
    *cut = 0;
    return 1;
}

static int fit_scale(int scale, int maxw, char *t)
{
    while (scale > 1 && gtn_rich_width(scale, t) > maxw) scale--;
    while (gtn_rich_width(scale, t) > maxw) {
        gtn_text_abbreviated++;
        if (!drop_last(t)) break;
    }
    return scale;
}

void gtn_rich_fit(int x, int y, int scale, int maxw, gtn_color c, const char *s)
{
    char t[512];
    snprintf(t, sizeof t, "%s", s);
    scale = fit_scale(scale, maxw, t);
    gtn_rich(x, y, scale, c, t);
}

void gtn_rich_center(int cx, int y, int scale, int maxw, gtn_color c, const char *s)
{
    char t[512];
    snprintf(t, sizeof t, "%s", s);
    scale = fit_scale(scale, maxw, t);
    gtn_rich(cx - gtn_rich_width(scale, t) / 2, y, scale, c, t);
}


int gtn_acc_is_primary(const char *id) { return !strcmp(id, "primary"); }

/* ================================================================ hint bars with glyphs */

/* the screens' hint texts name buttons the way they always did ("A/Enter: join", "Hoch/Runter:
 * wählen"); each hint becomes glyphs for the input in use */
static const struct { const char *word, *pad, *key; } hint_words[] = {
    {"A", "south", "key:enter"}, {"B", "east", "key:esc"}, {"X", "west", "key:S"}, {"Y", "north", "key:N"},
    {"LB", "lb", "key:Q"}, {"RB", "rb", "key:E"}, {"LT", "lt", NULL}, {"RT", "rt", "key:C"}, {"LS", "ls-press", "key:V"},
    {"Start", "menu", "key:P"}, {"Back", "view", "key:D"},
    {"Up", "dpad-up", "key:up"}, {"Hoch", "dpad-up", "key:up"}, {"Down", "dpad-down", "key:down"},
    {"Runter", "dpad-down", "key:down"}, {"Auf", "dpad-up", "key:up"}, {"Ab", "dpad-down", "key:down"}, {"Left", "dpad-left", "key:left"}, {"Links", "dpad-left", "key:left"},
    {"Right", "dpad-right", "key:right"}, {"Rechts", "dpad-right", "key:right"},
    {"D-pad", "dpad", "key:up,key:down,key:left,key:right"}, {"Steuerkreuz", "dpad", "key:up,key:down,key:left,key:right"},
    {"Kreuz", "dpad", "key:up,key:down,key:left,key:right"},
    {"Enter", NULL, "key:enter"}, {"Esc", NULL, "key:esc"}, {"GO", NULL, NULL}, {"LOS", NULL, NULL},
};

static int hint_word(const char *w)
{
    for (size_t i = 0; i < sizeof hint_words / sizeof *hint_words; i++)
        if (!strcmp(hint_words[i].word, w)) return (int)i;
    /* a single capital or digit: a key of the keyboard (S, N, Q, E, 1-8) */
    if (strlen(w) == 1 && ((*w >= 'A' && *w <= 'Z') || (*w >= '0' && *w <= '9'))) return -2;
    return -1;
}

static void add_name(char *list, size_t n, const char *name)
{
    if (!name) return;
    /* "dpad-up" + "dpad-down" is one glyph */
    char *up = strstr(list, "dpad-up");
    if (up && !strcmp(name, "dpad-down") && (up[7] == ',' || !up[7])) { memmove(up + 11, up + 7, strlen(up + 7) + 1); memcpy(up, "dpad-updown", 11); return; }
    char *lf = strstr(list, "dpad-left");
    if (lf && !strcmp(name, "dpad-right") && (lf[9] == ',' || !lf[9])) { memmove(lf + 14, lf + 9, strlen(lf + 9) + 1); memcpy(lf, "dpad-leftright", 14); return; }
    if (strstr(list, name)) return;
    size_t k = strlen(list);
    snprintf(list + k, n - k, "%s%s", k ? "," : "", name);
}

static void hint_segment(const char *seg, size_t len, char *out, size_t n)
{
    size_t k = strlen(out);
    const char *colon = NULL;
    for (size_t i = 0; i + 1 < len; i++) if (seg[i] == ':' && seg[i + 1] == ' ') { colon = seg + i; break; }
    if (!colon) { snprintf(out + k, n - k, "%.*s", (int)len, seg); return; }
    /* the button part: words split by '/', a leading phrase ("New pad A") stays text */
    char keys[96], prefix[100] = "", pads[128] = "", dirs[96] = "", caps[96] = "", explicit[96] = "";
    snprintf(keys, sizeof keys, "%.*s", (int)(colon - seg), seg);
    char *last_space = strrchr(keys, ' ');
    char *words = keys;
    if (last_space) { *last_space = 0; snprintf(prefix, sizeof prefix, "%s ", keys); words = last_space + 1; }
    int known = 0;
    for (char *w = strtok(words, "/"); w; w = strtok(NULL, "/")) {
        int i = hint_word(w);
        if (i == -1) { snprintf(out + k, n - k, "%.*s", (int)len, seg); return; }   /* not a button list */
        known++;
        if (i == -2) { char kc[16]; snprintf(kc, sizeof kc, "key:%s", w); add_name(explicit, sizeof explicit, kc); continue; }
        add_name(pads, sizeof pads, hint_words[i].pad);
        if (!hint_words[i].pad) add_name(explicit, sizeof explicit, hint_words[i].key);
        else if (hint_words[i].key && !strncmp(hint_words[i].pad, "dpad", 4)) add_name(dirs, sizeof dirs, hint_words[i].key);
        else if (hint_words[i].key) add_name(caps, sizeof caps, hint_words[i].key);
    }
    if (!known) { snprintf(out + k, n - k, "%.*s", (int)len, seg); return; }
    /* keyboard side: the keys the text names, else the keys those buttons have */
    char kb[200];
    const char *rest = explicit[0] ? explicit : caps;
    snprintf(kb, sizeof kb, "%s%s%s", dirs, dirs[0] && rest[0] ? "," : "", rest);
    snprintf(out + k, n - k, "%s{%s|%s}%.*s", prefix, pads, kb, (int)(len - (size_t)(colon - seg)), colon);
}

void gtn_hint_rich(const char *text, char *out, size_t n)
{
    out[0] = 0;
    const char *p = text;
    for (;;) {
        const char *e = strstr(p, "   ");
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (strchr(p, '{') && (!e || strchr(p, '{') < e)) {
            size_t k = strlen(out);
            snprintf(out + k, n - k, "%.*s", (int)len, p);   /* already glyphs */
        } else hint_segment(p, len, out, n);
        if (!e) break;
        size_t k = strlen(out);
        snprintf(out + k, n - k, "   ");
        p = e + 3;
    }
}

/* ================================================================ the warp menu's rows */

static const struct { const char *action, *label, *pad, *key; } menu_rows[] = {
    {"resume", N_("Resume"), "south", "key:esc"},
    {"change_mode", N_("Change mode"), "north", "key:M"},
    {"switch_game", N_("Switch game"), "west", "key:G"},
    {"players", N_("Players"), "rb", "key:P"},
    {"quit_to_menu", N_("Quit to menu"), "east", "key:Q"},
};

void gtn_menu_action(int row, char *label, size_t n, char *glyphs, size_t gn)
{
    if (row < 0 || row >= (int)(sizeof menu_rows / sizeof *menu_rows)) { label[0] = glyphs[0] = 0; return; }
    snprintf(label, n, "%s", gtn_tr(menu_rows[row].label));
    char pad[24], key[24];
    snprintf(pad, sizeof pad, "%s", menu_rows[row].pad);
    snprintf(key, sizeof key, "%s", menu_rows[row].key);
#if GTN_WZB
    /* the buttons come from Warpzone, so they are the same in every game */
    static char *bind;
    if (!bind && (bind = malloc(4096)) && !wz_warp_menu_bindings_json(bind, 4096)) bind[0] = 0;
    const char *b = bind ? jfind(bind, "bindings") : NULL, *o;
    while (b && (o = jnext(&b))) {
        char act[32];
        jget(o, "action", act, sizeof act);
        if (strcmp(act, menu_rows[row].action)) continue;
        jget(o, "button", pad, sizeof pad);
        jget(o, "key", key, sizeof key);
        break;
    }
#endif
    snprintf(glyphs, gn, "{%s|%s}", pad, key);
}

#if GTN_WZB
/* ================================================================ accounts */

enum { JOB_FETCH = 1, JOB_UPLOAD, JOB_FLUSH, JOB_RECONCILE, JOB_SWITCHABLE, JOB_LINK };
static void submit(int kind, const char *acc);


static int acc_on = -1;

int gtn_acc_available(void)
{
    if (acc_on < 0) acc_on = SDL_getenv("GTN_NO_ACCOUNTS") == NULL && wz_accounts_count() > 0;
    return acc_on;
}

static void acc_from(const char *o, gtn_account *a)
{
    char t[64];
    memset(a, 0, sizeof *a);
    jget(o, "id", a->id, sizeof a->id);
    if (!jget(o, "username", t, sizeof t)) jget(o, "pending_name", t, sizeof t);
    gtn_nick_clean(a->name, sizeof a->name, t);
    jget(o, "name_conflict", t, sizeof t);
    a->conflict = !strcmp(t, "true");
    a->registered = jget(o, "account_id", t, sizeof t);
}

int gtn_acc_list(gtn_account *out, int max)
{
    if (!gtn_acc_available()) return 0;
    char *l = wz_accounts_list();
    if (!l) return 0;
    long used[GTN_ACCOUNTS];
    int n = 0;
    const char *it = l, *o;
    while ((o = jnext(&it)) && n < max && n < GTN_ACCOUNTS) {
        acc_from(o, &out[n]);
        used[n] = jnum(o, "last_used", 0);
        if (out[n].id[0]) n++;
    }
    wz_string_free(l);
    /* most recently used first (insertion sort keeps creation order among equals) */
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && used[j] > used[j - 1]; j--) {
            gtn_account t = out[j]; out[j] = out[j - 1]; out[j - 1] = t;
            long u = used[j]; used[j] = used[j - 1]; used[j - 1] = u;
        }
    return n;
}

static gtn_account cache[GTN_ACCOUNTS];
static int ncache = -1;
static Uint64 cache_at;

void gtn_acc_invalidate(void) { ncache = -1; }

int gtn_acc_cached(const gtn_account **out)
{
    /* the list is files on disk: read again after a change, or every few seconds (the launcher
     * may add one) */
    if (ncache < 0 || SDL_GetTicks64() - cache_at > 3000) {
        ncache = gtn_acc_list(cache, GTN_ACCOUNTS);
        cache_at = SDL_GetTicks64();
    }
    *out = cache;
    return ncache;
}

int gtn_acc_find(const char *id, gtn_account *out)
{
    const gtn_account *l;
    int n = gtn_acc_cached(&l);
    for (int i = 0; i < n; i++)
        if (!strcmp(l[i].id, id)) { *out = l[i]; return 1; }
    return 0;
}

int gtn_acc_create(const char *name, gtn_account *out)
{
    char *r = wz_accounts_create(name);
    if (!r) return -1;
    acc_from(r, out);
    wz_string_free(r);
    gtn_acc_invalidate();
    submit(JOB_RECONCILE, NULL);   /* claims the name when the server can be reached */
    return out->id[0] ? 0 : -1;
}

int gtn_acc_rename(const char *id, const char *name)
{
    char *r = wz_accounts_rename(id, name);
    if (!r) return -1;
    wz_string_free(r);
    gtn_acc_invalidate();
    submit(JOB_RECONCILE, NULL);
    return 0;
}

void gtn_acc_touch(const char *id) { if (id[0]) { wz_accounts_touch(id); gtn_acc_invalidate(); } }

void gtn_acc_player_get(const char *id, char *team, size_t n)
{
    team[0] = 0;
    if (!id[0] || !gtn_acc_available()) return;
    char *s = wz_accounts_settings(id, GAME);
    if (s) jget(s, "team", team, n);
    wz_string_free(s);
}

void gtn_acc_player_set(const char *id, const char *team)
{
    if (!id[0] || !gtn_acc_available()) return;
    char t[32], json[64];
    jesc(t, sizeof t, team);
    snprintf(json, sizeof json, "{\"team\":\"%s\"}", t);
    wz_accounts_set_settings(id, GAME, json);
}

void gtn_acc_local_players(const gtn_app *a, char *out, size_t n)
{
    size_t k = (size_t)snprintf(out, n, "[");
    int first = 1;
    for (int i = 0; i < GTN_MAX_LOCAL && k + 48 < n; i++) {
        const gtn_local *p = &a->pl[i];
        if (!p->active || p->dev == DEV_BOT || !p->account[0] || !strcmp(p->account, "primary")) continue;
        gtn_account acc;
        if (!gtn_acc_find(p->account, &acc) || !acc.registered) continue;
        k += (size_t)snprintf(out + k, n - k, "%s\"%s\"", first ? "" : ",", p->account);
        first = 0;
    }
    snprintf(out + k, n - k, "]");
}

/* ================================================================ sync worker */

typedef struct job { int kind; char acc[40]; char *result; } job;
#define JOBS 32
static job todo[JOBS], done_[JOBS];
static int ntodo, ndone, busy;
static SDL_mutex *mu;
static SDL_cond *cv;
static SDL_Thread *worker;
static int stopping;
static char *switchable;     /* the last scan; NULL until one finished */
static int switch_scanning;

static int worker_main(void *arg)
{
    (void)arg;
    SDL_LockMutex(mu);
    for (;;) {
        while (!ntodo && !stopping) SDL_CondWait(cv, mu);
        if (!ntodo && stopping) break;
        job j = todo[0];
        memmove(todo, todo + 1, (size_t)(--ntodo) * sizeof *todo);
        busy = 1;
        SDL_UnlockMutex(mu);
        const char *acc = j.acc[0] ? j.acc : NULL;
        switch (j.kind) {
        case JOB_FETCH: j.result = wz_sync_fetch(acc, GAME, NULL); break;
        case JOB_UPLOAD: j.result = wz_sync_upload(acc, GAME, NULL); break;
        case JOB_FLUSH: j.result = wz_sync_flush(acc, GAME, NULL); break;
        case JOB_RECONCILE: j.result = wz_accounts_reconcile(NULL); break;
        case JOB_LINK:
            j.result = wz_accounts_link(j.acc, NULL);
            if (!j.result) {
                char *e = malloc(200);
                if (e) snprintf(e, 200, "!%s", wz_last_error());
                j.result = e;
            }
            break;
        case JOB_SWITCHABLE: {
            char *buf = malloc(65536);
            if (buf && !wz_warp_switchable_json(GAME, NULL, buf, 65536)) snprintf(buf, 65536, "[]");
            j.result = buf;
            break;
        }
        }
        if (!j.result && j.kind == JOB_FETCH) SDL_Log("sync: fetch %s: %s (playing on with the local copy)", j.acc, wz_last_error());
        SDL_LockMutex(mu);
        busy = 0;
        if (ndone < JOBS) done_[ndone++] = j;
        else free(j.result);
    }
    SDL_UnlockMutex(mu);
    return 0;
}

static int sync_on(void) { return gtn_acc_available() && !SDL_getenv("GTN_NO_SYNC"); }

static void submit(int kind, const char *acc)
{
    if (!sync_on() && kind != JOB_SWITCHABLE && kind != JOB_LINK) return;
    if (!mu) { mu = SDL_CreateMutex(); cv = SDL_CreateCond(); }
    if (!worker) worker = SDL_CreateThread(worker_main, "gtn-sync", NULL);
    SDL_LockMutex(mu);
    int dup = 0;
    for (int i = 0; i < ntodo; i++) dup |= todo[i].kind == kind && !strcmp(todo[i].acc, acc ? acc : "");
    if (!dup && ntodo < JOBS) {
        memset(&todo[ntodo], 0, sizeof todo[ntodo]);
        todo[ntodo].kind = kind;
        snprintf(todo[ntodo].acc, sizeof todo[ntodo].acc, "%s", acc ? acc : "");
        ntodo++;
    }
    SDL_CondSignal(cv);
    SDL_UnlockMutex(mu);
}

static int idle_worker(void)
{
    if (!mu) return 1;
    SDL_LockMutex(mu);
    int idle = !ntodo && !busy;
    SDL_UnlockMutex(mu);
    return idle;
}

void gtn_sync_shutdown(void)
{
    if (!worker) return;
    SDL_LockMutex(mu);
    stopping = 1;
    SDL_CondSignal(cv);
    SDL_UnlockMutex(mu);
    SDL_WaitThread(worker, NULL);
    worker = NULL;
    for (int i = 0; i < ndone; i++) free(done_[i].result);
    ndone = 0;
    free(switchable);
    switchable = NULL;
}

/* ---- stats: progress */

void gtn_stats_get(const char *acc, gtn_stats *st)
{
    memset(st, 0, sizeof *st);
    if (!acc[0] || !gtn_acc_available()) return;
    char *v = wz_sync_get(acc, GAME, "stats");
    if (v && *v == '{') {
        st->games = (int)jnum(v, "games", 0);
        st->wins = (int)jnum(v, "wins", 0);
        st->best_lines = (int)jnum(v, "best_lines", 0);
        st->lines = jnum(v, "lines", 0);
        st->tetrises = jnum(v, "tetrises", 0);
        st->specials = jnum(v, "specials", 0);
        st->best_score = (int)jnum(v, "best_score", 0);
    }
    wz_string_free(v);
}

void gtn_stats_add(const char *acc, const gtn_game_result *g)
{
    if (!acc[0] || !gtn_acc_available()) return;
    gtn_stats st;
    gtn_stats_get(acc, &st);
    st.games++;
    st.wins += g->won != 0;
    if (g->lines > st.best_lines) st.best_lines = g->lines;
    st.lines += g->lines;
    st.tetrises += g->tetrises;
    st.specials += g->specials;
    if (g->score > st.best_score) st.best_score = g->score;
    char json[256];
    snprintf(json, sizeof json, "{\"games\":%d,\"wins\":%d,\"best_lines\":%d,\"lines\":%lld,\"tetrises\":%lld,\"specials\":%lld,\"best_score\":%d}",
             st.games, st.wins, st.best_lines, st.lines, st.tetrises, st.specials, st.best_score);
    wz_sync_set(acc, GAME, "stats", json, 0);
}

/* ---- settings that are not the machine's: the deciding account's (gtn_saves_account) */

static gtn_settings pushed;
static int pushed_ok;
static char saves_acc[40];

static const char *settings_acc(void) { return saves_acc[0] ? saves_acc : "primary"; }
const char *gtn_saves_account(void) { return saves_acc; }

/* the host settings newer than the first sync format: the custom piece shares (versions
 * before them ignore "pieces" 3 and keep their mix) and the entry delay */
static const char *host_extra_json(const gtn_settings *s)
{
    static char out[96];
    const int *w = s->piece_shares;
    snprintf(out, sizeof out, "\"piece_shares\":\"%d,%d,%d,%d,%d,%d,%d\",\"entry_delay\":%d",
             w[0], w[1], w[2], w[3], w[4], w[5], w[6], gtn_entry_delays[gtn_entry_delay_index(s->entry_delay)]);
    return out;
}

static void apply_host_extra(gtn_settings *s, const char *o)
{
    char sh[64];
    if (jget(o, "piece_shares", sh, sizeof sh)) tn_piece_shares_parse(sh, s->piece_shares);
    long pc = jnum(o, "pieces", s->pieces);
    if (pc >= 0 && pc < GTN_PIECE_CHOICES) s->pieces = (int)pc;
    long ed = jnum(o, "entry_delay", s->entry_delay);
    s->entry_delay = gtn_entry_delays[gtn_entry_delay_index((int)ed)];
}

static void settings_json(const gtn_settings *s, char *out, size_t n)
{
    char pad[64] = "";
    for (int i = 0; i < PAD_ACTIONS; i++)
        snprintf(pad + strlen(pad), sizeof pad - strlen(pad), "%s%d", i ? "," : "", s->pad_map[i]);
    /* a theme id has no quotes or backslashes (themes.c); versions before themes read blocks 2 as
     * the original blocks */
    snprintf(out, n, "{\"repeat\":%d,\"pad\":\"%s\",\"rumble_off\":%d,\"bot_level\":%d,\"blocks\":%d,\"rules_tn2\":%d,"
             "\"specials_off\":%d,\"special_lines\":%d,\"garbage\":%d,\"pieces\":%d,\"theme\":\"%s\",%s}",
             s->repeat_profile, pad, s->rumble_off, s->bot_level, s->blocks, s->rules_tn2,
             s->specials_off, s->special_lines, s->garbage, s->pieces, s->blocks == GTN_BLOCKS_THEME ? s->theme : "",
             host_extra_json(s));
}

static int synced_differs(const gtn_settings *a, const gtn_settings *b)
{
    char x[512], y[512];
    settings_json(a, x, sizeof x);
    settings_json(b, y, sizeof y);
    return strcmp(x, y) != 0;
}

/* the synced settings over the local ones; 1 when something changed */
static int apply_synced(gtn_settings *s)
{
    char *v = wz_sync_get(settings_acc(), GAME, "settings");
    int changed = 0;
    if (v && *v == '{') {
        gtn_settings n = *s;
        n.repeat_profile = (int)jnum(v, "repeat", n.repeat_profile);
        char pad[64];
        if (jget(v, "pad", pad, sizeof pad)) {
            int map[PAD_ACTIONS], k = 0;
            for (char *t = strtok(pad, ","); t && k < PAD_ACTIONS; t = strtok(NULL, ",")) map[k++] = atoi(t);
            if (k == PAD_ACTIONS - 1) map[k++] = BTN_LS;   /* synced before the shuffle existed */
            if (k == PAD_ACTIONS && gtn_pad_valid(map)) memcpy(n.pad_map, map, sizeof map);
        }
        n.rumble_off = (int)jnum(v, "rumble_off", n.rumble_off) != 0;
        long bl = jnum(v, "bot_level", n.bot_level);
        if (bl >= 0 && bl < TN_BOT_LEVELS) n.bot_level = (int)bl;
        long bk = jnum(v, "blocks", n.blocks);
        char th[sizeof n.theme];
        int th_ok = jget(v, "theme", th, sizeof th) && th[0] && !strpbrk(th, "\"\\\r\n");
        if (bk == GTN_BLOCKS_THEME && th_ok) {
            n.blocks = GTN_BLOCKS_THEME;
            snprintf(n.theme, sizeof n.theme, "%s", th);
        } else if (bk == GTN_BLOCKS_MODERN || bk == GTN_BLOCKS_ORIGINAL) {
            n.blocks = (int)bk;
            n.theme[0] = 0;
        }
        n.rules_tn2 = (int)jnum(v, "rules_tn2", n.rules_tn2) != 0;
        n.specials_off = (int)jnum(v, "specials_off", n.specials_off) != 0;
        long sl = jnum(v, "special_lines", n.special_lines);
        if (sl >= 1 && sl <= GTN_SPECIAL_LINES_MAX) n.special_lines = (int)sl;
        long g = jnum(v, "garbage", n.garbage);
        if (g >= 0 && g <= GTN_GARBAGE_MAX && g % 2 == 0) n.garbage = (int)g;
        apply_host_extra(&n, v);
        if (n.repeat_profile < 0 || n.repeat_profile >= REPEAT_COUNT) n.repeat_profile = s->repeat_profile;
        changed = synced_differs(&n, s);
        *s = n;
    }
    wz_string_free(v);
    return changed;
}

/* ---- prompts */

#define PROMPTS 13
static gtn_prompt prompts[PROMPTS];
static int nprompts;
static int quitting;         /* 0, 1 asking/uploading, 2 ready */
static Uint64 quit_deadline;

const gtn_prompt *gtn_prompt_current(void) { return nprompts ? &prompts[0] : NULL; }

static void prompt_push(int kind, const char *acc, const char *who, const char *device, long ago)
{
    for (int i = 0; i < nprompts; i++)
        if (prompts[i].kind == kind && !strcmp(prompts[i].acc, acc)) return;
    if (nprompts >= PROMPTS) return;
    gtn_prompt *p = &prompts[nprompts++];
    memset(p, 0, sizeof *p);
    p->active = 1;
    p->kind = kind;
    snprintf(p->acc, sizeof p->acc, "%s", acc);
    snprintf(p->who, sizeof p->who, "%s", who);
    snprintf(p->device, sizeof p->device, "%s", device);
    p->ago_s = ago;
}

static void acc_label(gtn_app *a, const char *acc, char *out, size_t n)
{
    gtn_account x;
    if (gtn_acc_find(acc, &x) && x.name[0]) snprintf(out, n, "%s", x.name);
    else snprintf(out, n, "%s", !strcmp(acc, "primary") ? a->settings.nick : acc);
}

static void reload_after_sync(gtn_app *a, const char *acc)
{
    if (!strcmp(acc, settings_acc()) || !acc[0]) {
        gtn_settings s = a->settings;
        if (apply_synced(&s)) {
            a->settings = s;
            gtn_theme_apply(&a->settings);
            gtn_settings_save(&a->settings);
        }
        pushed = a->settings;
        pushed_ok = 1;
    }
    for (int i = 0; i < GTN_MAX_LOCAL; i++)
        if (a->pl[i].active && !strcmp(a->pl[i].account, acc[0] ? acc : "primary")) gtn_stats_get(a->pl[i].account, &a->pl[i].stats);
}

void gtn_prompt_answer(gtn_app *a, enum gtn_btn b)
{
    if (!nprompts) return;
    gtn_prompt p = prompts[0];
    memmove(prompts, prompts + 1, (size_t)(--nprompts) * sizeof *prompts);
    int yes = b == BTN_A || b == BTN_START, always = b == BTN_Y;
    if (p.kind == 1) {
        wz_sync_resolve(p.acc, GAME, always ? "newest" : yes ? "use_remote" : "keep_local", NULL);
        if (always) wz_sync_set_prefs(p.acc, GAME, "{\"download\":\"always\"}");
        reload_after_sync(a, p.acc);
    } else {
        if (always) wz_sync_set_prefs(p.acc, GAME, "{\"upload\":\"always\"}");
        if (yes || always) submit(JOB_UPLOAD, p.acc);
    }
}

/* ---- start, every frame, quit */

void gtn_sync_start(gtn_app *a)
{
    (void)a;
    if (!sync_on()) return;
    submit(JOB_RECONCILE, NULL);
    submit(JOB_FETCH, settings_acc());
}

void gtn_sync_fetch(const char *acc) { if (acc[0]) submit(JOB_FETCH, acc); }

static void fetched(gtn_app *a, job *j)
{
    if (!j->result) return;      /* offline: the local copy */
    char t[16];
    jget(j->result, "needs_prompt", t, sizeof t);
    if (!strcmp(t, "true")) {
        const char *np = jfind(j->result, "newest_pending");
        char dev[48] = "";
        long ago = -1;
        if (np && *np == '{') {
            jget(np, "remote_device", dev, sizeof dev);
            long at = jnum(np, "remote_updated_at", 0);
            if (at > 0) ago = (long)time(NULL) - at;
        }
        char who[GTN_NAME_MAX];
        acc_label(a, j->acc, who, sizeof who);
        prompt_push(1, j->acc, who, dev, ago);
        return;
    }
    reload_after_sync(a, j->acc);
}

/* a link code brought an account here (or failed): the seat that asked takes it */
static void linked(gtn_app *a, job *j)
{
    gtn_acc_invalidate();
    if (!j->result || j->result[0] == '!') {
        gtn_set_status(a, gtn_tr("The link code did not work: %s"), j->result ? j->result + 1 : "?");
        return;
    }
    gtn_account acc;
    acc_from(j->result, &acc);
    if (acc.id[0] && a->link_who >= 0) gtn_seat_account(a, a->link_who, acc.id);
    a->link_who = -1;
}

void gtn_acc_link(gtn_app *a, int who, const char *code)
{
    a->link_who = who;
    gtn_set_status(a, "%s", gtn_tr("Linking the account..."));
    submit(JOB_LINK, code);
}

static void push_settings(gtn_app *a)
{
    if (!pushed_ok) { pushed = a->settings; pushed_ok = 1; return; }
    if (!synced_differs(&pushed, &a->settings)) return;
    char json[512];
    settings_json(&a->settings, json, sizeof json);
    wz_sync_set(settings_acc(), GAME, "settings", json, 1);
    pushed = a->settings;
    submit(JOB_FLUSH, settings_acc());
}

void gtn_sync_update(gtn_app *a)
{
    if (!gtn_acc_available()) return;
    if (!sync_on() && !mu) return;
    if (mu) {
        SDL_LockMutex(mu);
        job got[JOBS];
        int n = ndone;
        memcpy(got, done_, (size_t)n * sizeof *got);
        ndone = 0;
        SDL_UnlockMutex(mu);
        for (int i = 0; i < n; i++) {
            if (got[i].kind == JOB_FETCH) fetched(a, &got[i]);
            if (got[i].kind == JOB_RECONCILE) {
                gtn_acc_invalidate();
                /* names claimed or taken: the seats show them */
                for (int k = 0; k < GTN_MAX_LOCAL; k++) {
                    gtn_account x;
                    gtn_local *p = &a->pl[k];
                    if (p->active && p->account[0] && strcmp(p->account, "primary") && gtn_acc_find(p->account, &x) && x.name[0])
                        snprintf(p->nick, sizeof p->nick, "%s", x.name);
                }
            }
            if (got[i].kind == JOB_LINK) linked(a, &got[i]);
            if (got[i].kind == JOB_SWITCHABLE) { free(switchable); switchable = got[i].result; got[i].result = NULL; switch_scanning = 0; }
            free(got[i].result);
        }
    }
    /* settings changes go to the deciding account (queued: they upload without asking) */
    static Uint64 next_check;
    Uint64 now = SDL_GetTicks64();
    if (now >= next_check) {
        next_check = now + 1000;
        push_settings(a);
    }
}

/* ---- save data per account */

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    if (!in) return -1;
    FILE *out = fopen(to, "wb");
    if (!out) { fclose(in); return -1; }
    char buf[4096];
    size_t k;
    int bad = 0;
    while ((k = fread(buf, 1, sizeof buf, in)) > 0) bad |= fwrite(buf, 1, k, out) != k;
    bad |= ferror(in);
    fclose(in);
    bad |= fclose(out) != 0;
    return bad ? -1 : 0;
}

void gtn_saves_begin(int argc, char **argv)
{
    saves_acc[0] = 0;
    gtn_settings_set_dir(NULL);
    if (!gtn_acc_available()) return;
    /* seat 1 of the launcher's players, else the machine's current player */
    char players[GTN_MAX_LOCAL][40], devices[GTN_MAX_LOCAL][64], id[40] = "";
    int n = 0;
    if (argc > 0) gtn_warp_launch(argc, argv, players, GTN_MAX_LOCAL, &n, devices);
    if (n > 0 && players[0][0]) snprintf(id, sizeof id, "%s", players[0]);
    else {
        char *act = wz_accounts_active();
        snprintf(id, sizeof id, "%s", act && *act ? act : "primary");
        wz_string_free(act);
    }
    char *dir = wz_accounts_save_dir(id, GAME);
    if (!dir) { SDL_Log("saves: %s", wz_last_error()); return; }
    /* settings of a version before save folders: the preference folder also holds logs and
     * crash notes (and on Android Warpzone's own home), so only settings.ini goes over */
    char old[1200], stage[1200], staged[1300];
    snprintf(old, sizeof old, "%ssettings.ini", gtn_pref_dir());
    snprintf(stage, sizeof stage, "%slegacy-save", gtn_pref_dir());
    snprintf(staged, sizeof staged, "%s/settings.ini", stage);
    FILE *f = fopen(old, "r");
    if (f) {
        fclose(f);
        make_dir(stage);
        if (copy_file(old, staged) == 0 && wz_accounts_adopt_legacy_saves(id, GAME, stage) < 0)
            SDL_Log("saves: %s", wz_last_error());
        remove(staged);
        remove(stage);
    }
    gtn_settings_set_dir(dir);
    wz_string_free(dir);
    snprintf(saves_acc, sizeof saves_acc, "%s", id);
}

int gtn_saves_follow(gtn_app *a, const char *id)
{
    if (!saves_acc[0] || !id || !id[0] || !strcmp(id, saves_acc)) return 0;
    char *dir = wz_accounts_save_dir(id, GAME);
    if (!dir) { SDL_Log("saves: %s", wz_last_error()); return 0; }
    /* what the old account changed goes to its folder and its synced settings first */
    if (pushed_ok) push_settings(a);
    gtn_settings_save(&a->settings);
    gtn_settings_set_dir(dir);
    wz_string_free(dir);
    if (wz_accounts_set_active(id) != 0) SDL_Log("saves: %s", wz_last_error());
    snprintf(saves_acc, sizeof saves_acc, "%s", id);
    pushed_ok = 0;               /* the next check takes the new account's settings as pushed */
    return 1;
}

static int prefs_always_upload(const char *acc)
{
    char *s = wz_sync_status(acc, GAME);
    int always = 0;
    if (s) {
        const char *pr = jfind(s, "prefs");
        char t[16];
        if (pr && jget(pr, "upload", t, sizeof t)) always = !strcmp(t, "always");
    }
    wz_string_free(s);
    return always;
}

int gtn_sync_quit(gtn_app *a)
{
    if (!sync_on() || quitting == 2) return 1;
    if (!quitting) {
        quitting = 1;
        /* every account that played here and has progress the server does not have yet */
        char seen[GTN_ACCOUNTS][40];
        int ns = 0;
        for (int i = -1; i < GTN_MAX_LOCAL; i++) {
            const char *acc = i < 0 ? "primary" : a->pl[i].account;
            if (i >= 0 && (!a->pl[i].account[0] || a->pl[i].dev == DEV_BOT)) continue;
            int dup = 0;
            for (int k = 0; k < ns; k++) dup |= !strcmp(seen[k], acc);
            if (dup || ns >= GTN_ACCOUNTS) continue;
            snprintf(seen[ns++], sizeof seen[0], "%s", acc);
            if (wz_sync_has_local_changes(acc, GAME) != 1) { submit(JOB_FLUSH, acc); continue; }
            if (prefs_always_upload(acc)) { submit(JOB_UPLOAD, acc); continue; }
            char who[GTN_NAME_MAX];
            acc_label(a, acc, who, sizeof who);
            prompt_push(2, acc, who, "", -1);
        }
        quit_deadline = 0;
    }
    if (nprompts) return 0;
    if (!quit_deadline) quit_deadline = SDL_GetTicks64() + 6000;  /* offline: it stays queued */
    if (idle_worker() || SDL_GetTicks64() >= quit_deadline) { quitting = 2; return 1; }
    return 0;
}

/* ================================================================ warp */

int gtn_warp_launch(int argc, char **argv, char players[][40], int max, int *n, char devices[][64])
{
    *n = 0;
    char *buf = malloc(16384);
    if (!buf) return 0;
    int warp = 0;
    if (wz_warp_launch_json(argc, (const char *const *)argv, buf, 16384)) {
        char t[16];
        jget(buf, "warp", t, sizeof t);
        char join[8];
        int joins = jget(buf, "join", join, sizeof join) || jget(buf, "code", join, sizeof join);
        jget(buf, "host", join, sizeof join);
        warp = !strcmp(t, "true") && !joins && strcmp(join, "true");
        const char *it = jfind(buf, "players"), *e;
        if (it && *it == '[')
            while ((e = jnext(&it)) && *n < max) {
                jtext(e, jskip(e), players[*n], 40);
                devices[*n][0] = 0;
                (*n)++;
            }
        /* a hand-off from another game names each player's controller */
        const char *h = jfind(buf, "handoff");
        const char *hp = h && *h == '{' ? jfind(h, "players") : NULL;
        if (hp && *hp == '[') {
            *n = 0;
            while ((e = jnext(&hp)) && *n < max) {
                jget(e, "account", players[*n], 40);
                jget(e, "device", devices[*n], 64);
                (*n)++;
            }
        }
    }
    free(buf);
    return warp;
}

/* the accounts of the people playing here (no computer players), in seat order */
static int player_set(const gtn_app *a, char *csv, size_t n)
{
    size_t k = 0;
    int count = 0;
    csv[0] = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        const gtn_local *p = &a->pl[i];
        if (!p->active || p->dev == DEV_BOT || !p->account[0]) continue;
        k += (size_t)snprintf(csv + k, k < n ? n - k : 0, "%s%s", count ? "," : "", p->account);
        count++;
    }
    return count;
}

static void apply_warp_settings(gtn_settings *s, const char *o)
{
    s->rules_tn2 = (int)jnum(o, "rules_tn2", s->rules_tn2) != 0;
    s->specials_off = (int)jnum(o, "specials_off", s->specials_off) != 0;
    long sl = jnum(o, "special_lines", s->special_lines);
    if (sl >= 1 && sl <= GTN_SPECIAL_LINES_MAX) s->special_lines = (int)sl;
    long g = jnum(o, "garbage", s->garbage);
    if (g >= 0 && g <= GTN_GARBAGE_MAX && g % 2 == 0) s->garbage = (int)g;
    apply_host_extra(s, o);
}

int gtn_warp_load(gtn_app *a, int *bots, int *bot_level)
{
    *bots = 0;
    *bot_level = a->settings.bot_level;
    if (!gtn_acc_available()) return 0;
    char csv[600], key[64];
    if (!player_set(a, csv, sizeof csv)) return 0;
    wz_warp_player_set_key(csv, key, sizeof key);
    /* the newest state any of the players has for this set */
    long best = -1;
    int found = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        const gtn_local *p = &a->pl[i];
        if (!p->active || p->dev == DEV_BOT || !p->account[0]) continue;
        char *v = wz_sync_get(p->account, GAME, "_wz.warp");
        const char *st = v && *v == '{' ? jfind(v, key) : NULL;
        if (st && *st == '{') {
            long at = jnum(st, "updated_at", 0);
            const char *set = jfind(st, "settings");
            if (at > best && set && *set == '{') {
                best = at;
                found = 1;
                apply_warp_settings(&a->settings, set);
                *bots = (int)jnum(set, "bots", 0);
                long bl = jnum(set, "bot_level", *bot_level);
                if (bl >= 0 && bl < TN_BOT_LEVELS) *bot_level = (int)bl;
            }
        }
        wz_string_free(v);
    }
    if (*bots < 0 || *bots > GTN_MAX_LOCAL) *bots = 0;
    return found;
}

void gtn_warp_save(gtn_app *a)
{
    if (!gtn_acc_available()) return;
    char csv[600], key[64];
    if (!player_set(a, csv, sizeof csv)) return;
    wz_warp_player_set_key(csv, key, sizeof key);
    int bots = 0;
    for (int i = 0; i < GTN_MAX_LOCAL; i++) bots += a->pl[i].active && a->pl[i].dev == DEV_BOT;
    const gtn_settings *s = &a->settings;
    char entry[512];
    snprintf(entry, sizeof entry,
             "{\"mode\":\"%s\",\"settings\":{\"rules_tn2\":%d,\"specials_off\":%d,\"special_lines\":%d,\"garbage\":%d,"
             "\"pieces\":%d,%s,\"bots\":%d,\"bot_level\":%d},\"save\":null,\"updated_at\":%ld}",
             s->rules_tn2 ? "tetrinet2" : "classic", s->rules_tn2, s->specials_off, s->special_lines, s->garbage,
             s->pieces, host_extra_json(s), bots, s->bot_level, (long)time(NULL));
    for (int i = 0; i < GTN_MAX_LOCAL; i++) {
        const gtn_local *p = &a->pl[i];
        if (!p->active || p->dev == DEV_BOT || !p->account[0]) continue;
        /* keep the other player sets' states (a few), replace this one */
        char *old = wz_sync_get(p->account, GAME, "_wz.warp");
        char *out = malloc(8192);
        if (!out) { wz_string_free(old); continue; }
        size_t k = (size_t)snprintf(out, 8192, "{\"%s\":%s", key, entry);
        int kept = 0;
        const char *q = old && *old == '{' ? ws(old + 1) : NULL;
        while (q && *q == '"' && kept < 7) {
            const char *ke = jskip(q);
            char name[80];
            jtext(q, ke, name, sizeof name);
            const char *v = ws(ke);
            if (*v != ':') break;
            v = ws(v + 1);
            const char *ve = jskip(v);
            if (strcmp(name, key) && (size_t)(ve - v) + strlen(name) + 8 < 8192 - k) {
                k += (size_t)snprintf(out + k, 8192 - k, ",\"%s\":%.*s", name, (int)(ve - v), v);
                kept++;
            }
            q = ws(ve);
            if (*q != ',') break;
            q = ws(q + 1);
        }
        snprintf(out + k, 8192 - k, "}");
        wz_sync_set(p->account, GAME, "_wz.warp", out, 1);
        free(out);
        wz_string_free(old);
    }
}

void gtn_switch_request(void)
{
    if (switch_scanning) return;
    switch_scanning = 1;
    submit(JOB_SWITCHABLE, NULL);
}

int gtn_switch_list(char ids[][48], char names[][64], int max)
{
    if (!switchable) return -1;
    int n = 0;
    const char *it = switchable, *o;
    while ((o = jnext(&it)) && n < max) {
        jget(o, "id", ids[n], 48);
        if (!jget(o, "name", names[n], 64)) snprintf(names[n], 64, "%s", ids[n]);
        if (ids[n][0] && strcmp(ids[n], GAME)) n++;
    }
    return n;
}

void gtn_device_name(const gtn_local *p, char *out, size_t n)
{
    if (p->dev == DEV_KEYBOARD) { snprintf(out, n, "keyboard"); return; }
    if (p->dev != DEV_PAD || p->pad < 0) { snprintf(out, n, "%s", ""); return; }
    SDL_GameController *gc = SDL_GameControllerFromInstanceID(p->pad);
    SDL_Joystick *j = gc ? SDL_GameControllerGetJoystick(gc) : NULL;
    char guid[64] = "0";
    if (j) SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j), guid, sizeof guid);
    snprintf(out, n, "pad:%s#%d", guid, (int)p->pad);
}

int gtn_switch_to(gtn_app *a, const char *id)
{
    char players[2048];
    size_t k = (size_t)snprintf(players, sizeof players, "[");
    int seat = 0;
    for (int i = 0; i < GTN_MAX_LOCAL && k + 200 < sizeof players; i++) {
        const gtn_local *p = &a->pl[i];
        if (!p->active || p->dev == DEV_BOT) continue;
        char dev[96];
        gtn_device_name(p, dev, sizeof dev);
        k += (size_t)snprintf(players + k, sizeof players - k, "%s{\"account\":\"%s\",\"device\":\"%s\",\"seat\":%d}",
                              seat ? "," : "", p->account[0] ? p->account : "primary", dev, seat);
        seat++;
    }
    snprintf(players + k, sizeof players - k, "]");
    if (wz_warp_switch(GAME, id, players, "null") != 0) {
        gtn_set_status(a, gtn_tr("Could not switch: %s"), wz_last_error());
        return -1;
    }
    return 0;
}

#else /* ------------------------------------------------ without Warpzone */

int gtn_acc_available(void) { return 0; }
void gtn_saves_begin(int argc, char **argv) { (void)argc; (void)argv; }
const char *gtn_saves_account(void) { return ""; }
int gtn_saves_follow(gtn_app *a, const char *id) { (void)a; (void)id; return 0; }
int gtn_acc_list(gtn_account *out, int max) { (void)out; (void)max; return 0; }
int gtn_acc_find(const char *id, gtn_account *out) { (void)id; (void)out; return 0; }
int gtn_acc_cached(const gtn_account **out) { *out = NULL; return 0; }
void gtn_acc_invalidate(void) {}
void gtn_acc_link(gtn_app *a, int who, const char *code) { (void)a; (void)who; (void)code; }
int gtn_acc_create(const char *name, gtn_account *out) { (void)name; (void)out; return -1; }
int gtn_acc_rename(const char *id, const char *name) { (void)id; (void)name; return -1; }
void gtn_acc_touch(const char *id) { (void)id; }
void gtn_acc_player_get(const char *id, char *team, size_t n) { (void)id; if (n) team[0] = 0; }
void gtn_acc_player_set(const char *id, const char *team) { (void)id; (void)team; }
void gtn_acc_local_players(const gtn_app *a, char *out, size_t n) { (void)a; snprintf(out, n, "[]"); }
void gtn_stats_get(const char *acc, gtn_stats *st) { (void)acc; memset(st, 0, sizeof *st); }
void gtn_stats_add(const char *acc, const gtn_game_result *g) { (void)acc; (void)g; }
void gtn_sync_start(gtn_app *a) { (void)a; }
void gtn_sync_fetch(const char *acc) { (void)acc; }
void gtn_sync_update(gtn_app *a) { (void)a; }
int gtn_sync_quit(gtn_app *a) { (void)a; return 1; }
void gtn_sync_shutdown(void) {}
const gtn_prompt *gtn_prompt_current(void) { return NULL; }
void gtn_prompt_answer(gtn_app *a, enum gtn_btn b) { (void)a; (void)b; }
int gtn_warp_launch(int argc, char **argv, char players[][40], int max, int *n, char devices[][64])
{
    (void)argc; (void)argv; (void)players; (void)max; (void)devices;
    *n = 0;
    return 0;
}
int gtn_warp_load(gtn_app *a, int *bots, int *bot_level) { *bots = 0; *bot_level = a->settings.bot_level; return 0; }
void gtn_warp_save(gtn_app *a) { (void)a; }
void gtn_switch_request(void) {}
int gtn_switch_list(char ids[][48], char names[][64], int max) { (void)ids; (void)names; (void)max; return 0; }
int gtn_switch_to(gtn_app *a, const char *id) { (void)a; (void)id; return -1; }
void gtn_device_name(const gtn_local *p, char *out, size_t n) { snprintf(out, n, "%s", p->dev == DEV_KEYBOARD ? "keyboard" : ""); }
#endif
