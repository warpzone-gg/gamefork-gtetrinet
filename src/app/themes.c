/*
 * gtetrinet-ng — block themes from Warpzone mods (see themes.h).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "themes.h"
#include "render.h"
#include "replay.h"
#include "settings.h"
#include "sound.h"
#include "i18n.h"
#include "small_png.h"
#include "version.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define SEP '\\'
#else
#include <dirent.h>
#include <sys/stat.h>
#define SEP '/'
#endif

#if defined(GTN_WARPZONE) && !defined(GTN_BASELINE_OFF)
#include "warpzone.h"
#define GTN_CATALOG_WZ 1
#endif

#define GAME "gtetrinet-ng"
#define CFG_MAX (64 << 10)
#define PNG_MAX (8 << 20)
#define SUBDIRS 16   /* theme folders looked at per mod */

static gtn_theme themes[GTN_THEMES_MAX];
static int nthemes;
static char dir_override[600];
static char dir_cache[600];
static char user_dir[1100];
static char lock_names[GTN_THEMES_MAX][64];   /* the mods of the active set, as the scan read them */
static int nlock;

/* ---------------------------------------------------------------- theme.cfg */

static void trim(char *s)
{
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
    size_t i = 0;
    while (s[i] == ' ' || s[i] == '\t') i++;
    if (i) memmove(s, s + i, n - i + 1);
}

/* a file inside the theme folder: no way out of it, no absolute path, no drive */
static int safe_rel(const char *p)
{
    if (!*p || *p == '/' || *p == '\\' || strchr(p, ':')) return 0;
    for (const char *s = p; *s; s++) {
        if ((unsigned char)*s < 0x20) return 0;
        if (s[0] == '.' && s[1] == '.' && (s == p || s[-1] == '/' || s[-1] == '\\') &&
            (!s[2] || s[2] == '/' || s[2] == '\\'))
            return 0;
    }
    return 1;
}

int gtn_theme_parse(const char *text, gtn_theme *t)
{
    static const char *sound_keys[THEME_SOUNDS] = {"Solidify", "LineClear", "Tetris", "YouWin", "YouLose"};
    char section[32] = "";
    snprintf(t->blocks, sizeof t->blocks, "blocks.png");
    t->block_size = 16;
    t->name[0] = t->author[0] = 0;
    for (int i = 0; i < THEME_SOUNDS; i++) t->sound[i][0] = 0;
    const char *p = text;
    /* a UTF-8 byte order mark */
    if ((unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) p += 3;
    while (*p) {
        char line[256];
        size_t n = strcspn(p, "\n");
        snprintf(line, sizeof line, "%.*s", (int)(n < sizeof line - 1 ? n : sizeof line - 1), p);
        p += n + (p[n] == '\n');
        trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '[') {
            char *e = strchr(line, ']');
            if (e) *e = 0;
            snprintf(section, sizeof section, "%s", line + 1);
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        trim(k);
        trim(v);
        if (!SDL_strcasecmp(section, "Theme")) {
            if (!SDL_strcasecmp(k, "Name")) snprintf(t->name, sizeof t->name, "%s", v);
            else if (!SDL_strcasecmp(k, "Author")) snprintf(t->author, sizeof t->author, "%s", v);
        } else if (!SDL_strcasecmp(section, "Graphics")) {
            if (!SDL_strcasecmp(k, "Blocks")) snprintf(t->blocks, sizeof t->blocks, "%s", v);
            else if (!SDL_strcasecmp(k, "BlockSize")) t->block_size = atoi(v);
        } else if (!SDL_strcasecmp(section, "Sounds")) {
            for (int i = 0; i < THEME_SOUNDS; i++)
                if (!SDL_strcasecmp(k, sound_keys[i]))
                    snprintf(t->sound[i], sizeof t->sound[i], "%s", safe_rel(v) ? v : "");
        }
    }
    if (t->block_size < GTN_THEME_BS_MIN || t->block_size > GTN_THEME_BS_MAX || !safe_rel(t->blocks)) return -1;
    return 0;
}

/* ---------------------------------------------------------------- files */

/* the whole file, NUL-terminated; NULL when missing or larger than max */
static unsigned char *read_file(const char *path, size_t max, size_t *len)
{
    SDL_RWops *rw = SDL_RWFromFile(path, "rb");
    if (!rw) return NULL;
    Sint64 size = SDL_RWsize(rw);
    unsigned char *buf = NULL;
    if (size >= 0 && (size_t)size <= max && (buf = malloc((size_t)size + 1))) {
        if (SDL_RWread(rw, buf, 1, (size_t)size) != (size_t)size) { free(buf); buf = NULL; }
        else { buf[size] = 0; if (len) *len = (size_t)size; }
    }
    SDL_RWclose(rw);
    return buf;
}

/* a folder name a theme id may carry: printable, no separators or quotes, not hidden */
static int safe_folder(const char *s)
{
    if (!*s || *s == '.' || strlen(s) > 40) return 0;
    for (; *s; s++)
        if ((unsigned char)*s < 0x20 || strchr("/\\\"=:*?<>|", *s)) return 0;
    return 1;
}

static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

/* subfolders of dir, sorted; at most max */
static int subfolders(const char *dir, char (*out)[48], int max)
{
    int n = 0;
#ifdef _WIN32
    char p[700];
    wchar_t pat[700];
    snprintf(p, sizeof p, "%s*", dir);
    if (MultiByteToWideChar(CP_UTF8, 0, p, -1, pat, 700) <= 0) return 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char name[300];
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        if (WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof name, NULL, NULL) <= 0) continue;
        if (safe_folder(name) && n < max) snprintf(out[n++], 48, "%s", name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e;
    while ((e = readdir(d)))
        if (safe_folder(e->d_name) && n < max) {
            char p[700];
            snprintf(p, sizeof p, "%s%s", dir, e->d_name);
            DIR *sub = opendir(p);
            if (!sub) continue;
            closedir(sub);
            snprintf(out[n++], 48, "%.47s", e->d_name);
        }
    closedir(d);
#endif
    qsort(out, (size_t)n, sizeof out[0], by_name);
    return n;
}

/* the theme in dir (ending in a separator), added under id when its theme.cfg is usable */
static void add_theme(const char *dir, const char *id)
{
    if (nthemes >= GTN_THEMES_MAX) return;
    char cfg[700];
    snprintf(cfg, sizeof cfg, "%stheme.cfg", dir);
    char *text = (char *)read_file(cfg, CFG_MAX, NULL);
    if (!text) return;
    gtn_theme t;
    memset(&t, 0, sizeof t);
    if (gtn_theme_parse(text, &t) == 0) {
        snprintf(t.id, sizeof t.id, "%s", id);
        snprintf(t.dir, sizeof t.dir, "%s", dir);
        if (!t.name[0]) snprintf(t.name, sizeof t.name, "%s", id);
        themes[nthemes++] = t;
    }
    free(text);
}

/* ---------------------------------------------------------------- the lockfile */

static const char *jstr(const char *p, char *out, size_t n)
{
    /* p at the opening quote; the plain characters of a mod name or version suffice */
    size_t k = 0;
    for (p++; *p && *p != '"'; p++) {
        if (*p == '\\' && p[1]) p++;
        if (k + 1 < n) out[k++] = *p;
    }
    if (n) out[k] = 0;
    return *p ? p + 1 : p;
}

/* the string value of key in the object starting at obj, up to its end (no nesting needed) */
static int jfield(const char *obj, const char *end, const char *key, char *out, size_t n)
{
    char pat[40];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    for (const char *p = obj; (p = strstr(p, pat)) && p < end; p += strlen(pat)) {
        const char *q = p + strlen(pat);
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != ':') continue;
        q++;
        while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
        if (*q != '"') return 0;
        jstr(q, out, n);
        return 1;
    }
    return 0;
}

static int mod_token(const char *s, const char *extra)
{
    if (!*s || strlen(s) > 48) return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '_' || *s == '-' || strchr(extra, *s)))
            return 0;
    return 1;
}

void gtn_themes_set_dir(const char *dir) { snprintf(dir_override, sizeof dir_override, "%s", dir ? dir : ""); }

const char *gtn_themes_dir(void)
{
    if (dir_override[0]) return dir_override;
    if (!dir_cache[0]) {
        char home[500];
        if (gtn_kit_home(home, sizeof home) == 0)
            snprintf(dir_cache, sizeof dir_cache, "%s%cmods%c%s%c", home, SEP, SEP, GAME, SEP);
    }
    return dir_cache;
}

const char *gtn_themes_user_dir(void)
{
    snprintf(user_dir, sizeof user_dir, "%sthemes%c", gtn_pref_dir(), SEP);
    return user_dir;
}

static void make_dir(const char *dir)
{
#ifdef _WIN32
    wchar_t w[700];
    if (MultiByteToWideChar(CP_UTF8, 0, dir, -1, w, 700) > 0) CreateDirectoryW(w, NULL);
#else
    mkdir(dir, 0755);
#endif
}

/* every theme folder in base (ending in a separator), as "<prefix><folder>" */
static void add_folders(const char *base, const char *prefix)
{
    char sub[GTN_THEMES_MAX][48];
    int ns = subfolders(base, sub, GTN_THEMES_MAX);
    for (int k = 0; k < ns; k++) {
        char d[760], id[GTN_THEME_ID];
        snprintf(d, sizeof d, "%s%s%c", base, sub[k], SEP);
        snprintf(id, sizeof id, "%s%s", prefix, sub[k]);
        add_theme(d, id);
    }
}

/* GTetrinet's own small theme (legacy/themes/small: 16 px blocks, no sounds), compiled in */
static void add_builtin(void)
{
    gtn_theme *t = &themes[nthemes++];
    memset(t, 0, sizeof *t);
    snprintf(t->id, sizeof t->id, "builtin:small");
    snprintf(t->name, sizeof t->name, "%s", N_("Original GTetrinet (small)"));
    snprintf(t->author, sizeof t->author, "Zillidot");
    snprintf(t->blocks, sizeof t->blocks, "blocks.png");
    t->block_size = 16;
    t->builtin = 1;
}

static void scan_mods(void);

int gtn_themes_scan(void)
{
    nthemes = 0;
    add_builtin();
    const char *user = gtn_themes_user_dir();
    make_dir(user);
    add_folders(user, "folder:");
#if !defined(_WIN32) && !defined(__ANDROID__)
    const char *home = getenv("HOME");
    if (home && *home) {
        char old[700];
        snprintf(old, sizeof old, "%s/.gtetrinet/themes/", home);
        add_folders(old, "gtetrinet:");
    }
#endif
    scan_mods();
    return nthemes;
}

static void scan_mods(void)
{
    nlock = 0;
    const char *root = gtn_themes_dir();
    if (!root[0]) return;
    char path[700];
    size_t rl = strlen(root);
    char sep = rl && (root[rl - 1] == '/' || root[rl - 1] == '\\') ? 0 : SEP;
    snprintf(path, sizeof path, "%s%.1sactive.lock.json", root, sep ? &sep : "");
    char *lock = (char *)read_file(path, 1 << 20, NULL);
    if (!lock) return;
    /* the "mods" entries in the order of "order" (dependencies first); without one, as listed */
    typedef struct { char name[64], version[64]; int rank; } entry;
    entry mods[GTN_THEMES_MAX];
    int nmods = 0;
    const char *m = strstr(lock, "\"mods\"");
    const char *arr = m ? strchr(m, '[') : NULL;
    const char *order = strstr(lock, "\"order\"");
    for (const char *p = arr; p && *p && *p != ']' && nmods < GTN_THEMES_MAX;) {
        const char *o = strchr(p, '{');
        const char *close = strchr(p, ']');
        if (!o || (close && close < o)) break;
        const char *e = strchr(o, '}');
        if (!e) break;
        char name[64], ver[64];
        if (jfield(o, e, "name", name, sizeof name) && jfield(o, e, "version", ver, sizeof ver) &&
            mod_token(name, "") && mod_token(ver, ".+") && strcmp(ver, ".") && !strstr(ver, "..")) {
            snprintf(mods[nmods].name, sizeof mods[nmods].name, "%s", name);
            snprintf(mods[nmods].version, sizeof mods[nmods].version, "%s", ver);
            char q[72];
            snprintf(q, sizeof q, "\"%s\"", name);
            const char *at = order ? strstr(order, q) : NULL;
            mods[nmods].rank = at ? (int)(at - order) : 1 << 30;
            nmods++;
        }
        p = e + 1;
    }
    free(lock);
    for (int i = 0; i < nmods; i++) snprintf(lock_names[nlock++], sizeof lock_names[0], "%s", mods[i].name);
    for (int i = 1; i < nmods; i++)   /* stable: equal ranks keep the listed order */
        for (int k = i; k > 0 && mods[k - 1].rank > mods[k].rank; k--) {
            entry t = mods[k];
            mods[k] = mods[k - 1];
            mods[k - 1] = t;
        }
    for (int i = 0; i < nmods; i++) {
        char files[700];
        snprintf(files, sizeof files, "%s%.1s%s%c%s%cfiles%c", root, sep ? &sep : "", mods[i].name, SEP,
                 mods[i].version, SEP, SEP);
        int before = nthemes;
        add_theme(files, mods[i].name);
        if (nthemes != before) continue;
        /* a pack: one theme per subfolder */
        char sub[SUBDIRS][48];
        int ns = subfolders(files, sub, SUBDIRS);
        for (int k = 0; k < ns; k++) {
            char d[760], id[GTN_THEME_ID];
            snprintf(d, sizeof d, "%s%s%c", files, sub[k], SEP);
            snprintf(id, sizeof id, "%s/%s", mods[i].name, sub[k]);
            add_theme(d, id);
        }
    }
}

int gtn_theme_count(void) { return nthemes; }
const gtn_theme *gtn_theme_get(int i) { return i >= 0 && i < nthemes ? &themes[i] : NULL; }

int gtn_theme_find(const char *id)
{
    for (int i = 0; i < nthemes; i++)
        if (!strcmp(themes[i].id, id)) return i;
    return -1;
}

/* ---------------------------------------------------------------- applying */

static char applied[GTN_THEME_ID];   /* the theme whose picture and sounds are loaded */
static char applied_dir[640];        /* and its folder: a newer version of the mod is another one */

static void theme_sounds(const gtn_theme *t)
{
    /* the theme sound + 1 per effect, 0 = none of GTetrinet's sounds matches it */
    static const int map[SFX_COUNT] = {
        [SFX_LOCK] = 1 + THEME_SOLIDIFY, [SFX_CLEAR1] = 1 + THEME_LINECLEAR, [SFX_CLEAR2] = 1 + THEME_LINECLEAR,
        [SFX_CLEAR3] = 1 + THEME_LINECLEAR, [SFX_CLEAR4] = 1 + THEME_TETRIS, [SFX_WIN] = 1 + THEME_YOUWIN,
        [SFX_LOSE] = 1 + THEME_YOULOSE,
    };
    for (int s = 0; s < SFX_COUNT; s++) {
        char path[900] = "";
        if (t && map[s] && t->sound[map[s] - 1][0]) snprintf(path, sizeof path, "%s%s", t->dir, t->sound[map[s] - 1]);
        gtn_sound_theme_set((enum gtn_sfx)s, path);
    }
}

int gtn_theme_apply(const gtn_settings *s)
{
    int style = s->blocks >= 0 && s->blocks < GTN_BLOCK_STYLES ? s->blocks : GTN_BLOCKS_MODERN;
    gtn_block_style = style;
    if (style != GTN_BLOCKS_THEME) {
        if (applied[0]) { gtn_theme_blocks_clear(); theme_sounds(NULL); applied[0] = 0; }
        return style == GTN_BLOCKS_ORIGINAL && !gtn_original_blocks_loaded() ? -1 : 0;
    }
    const gtn_theme *t = gtn_theme_get(gtn_theme_find(s->theme));
    if (t && applied[0] && !strcmp(applied, t->id) && !strcmp(applied_dir, t->dir) && gtn_theme_blocks_loaded()) return 0;
    applied[0] = 0;
    gtn_theme_blocks_clear();
    theme_sounds(NULL);
    if (!t) return -1;
    int ok;
    if (t->builtin) {
        ok = gtn_theme_blocks_load(gtn_small_png, (int)sizeof gtn_small_png, t->block_size) == 0;
    } else {
        char path[900];
        snprintf(path, sizeof path, "%s%s", t->dir, t->blocks);
        size_t len = 0;
        unsigned char *png = read_file(path, PNG_MAX, &len);
        ok = png && gtn_theme_blocks_load(png, (int)len, t->block_size) == 0;
        free(png);
    }
    if (!ok) return -1;
    theme_sounds(t);
    snprintf(applied, sizeof applied, "%s", t->id);
    snprintf(applied_dir, sizeof applied_dir, "%s", t->dir);
    return 0;
}

void gtn_theme_cycle(gtn_settings *s, int dir)
{
    /* 0 Modern, 1 Original, 2.. the installed themes */
    int n = 2 + nthemes, cur = s->blocks == GTN_BLOCKS_ORIGINAL ? 1 : 0;
    if (s->blocks == GTN_BLOCKS_THEME) {
        int k = gtn_theme_find(s->theme);
        cur = k >= 0 ? 2 + k : 0;
    }
    int next = dir ? (cur + n + (dir > 0 ? 1 : -1)) % n : 0;
    if (next < 2) {
        s->blocks = next ? GTN_BLOCKS_ORIGINAL : GTN_BLOCKS_MODERN;
        s->theme[0] = 0;
    } else {
        s->blocks = GTN_BLOCKS_THEME;
        snprintf(s->theme, sizeof s->theme, "%s", themes[next - 2].id);
    }
}

const char *gtn_theme_label(const gtn_settings *s)
{
    if (s->blocks == GTN_BLOCKS_THEME) {
        const gtn_theme *t = gtn_theme_get(gtn_theme_find(s->theme));
        return t ? (t->builtin ? gtn_tr(t->name) : t->name) : gtn_tr("Modern");
    }
    return gtn_tr(s->blocks == GTN_BLOCKS_ORIGINAL ? N_("Original GTetrinet") : N_("Modern"));
}

int gtn_themes_mod_active(const char *name)
{
    for (int i = 0; i < nlock; i++)
        if (!strcmp(lock_names[i], name)) return 1;
    return 0;
}

/* ---------------------------------------------------------------- the catalog */

gtn_catalog gtn_cat;

#if GTN_CATALOG_WZ
static char *wz_list(void) { return wz_mods_list(GAME, "blocks", NULL, NULL); }
static char *wz_change(const char *name, int add)
{
    return add ? wz_mods_add(GAME, TN_VERSION, name, 1, NULL) : wz_mods_remove(GAME, TN_VERSION, name, 1, NULL);
}
static const gtn_catalog_backend wz_backend = {wz_list, wz_change, wz_string_free};
static const gtn_catalog_backend *backend = &wz_backend;
#else
static const gtn_catalog_backend *backend;
#endif

void gtn_catalog_set_backend(const gtn_catalog_backend *b) { backend = b; }
int gtn_catalog_available(void) { return backend && backend->list && backend->change; }

/* one request at a time: the worker fills these, then sets done */
static SDL_Thread *worker;
static SDL_atomic_t done;
static int job_kind;            /* the busy value it runs for */
static char job_name[49];
static char *job_result;

static int catalog_main(void *arg)
{
    (void)arg;
    job_result = job_kind == 1 ? backend->list() : backend->change(job_name, job_kind == 2);
    SDL_AtomicSet(&done, 1);
    return 0;
}

static int start_job(int kind, const char *name)
{
    if (!gtn_catalog_available() || worker) return -1;
    job_kind = kind;
    snprintf(job_name, sizeof job_name, "%s", name ? name : "");
    job_result = NULL;
    SDL_AtomicSet(&done, 0);
    worker = SDL_CreateThread(catalog_main, "gtn-themes", NULL);
    if (!worker) return -1;
    gtn_cat.busy = kind;
    return 0;
}

int gtn_catalog_open(void)
{
    gtn_cat.failed = 0;
    return start_job(1, NULL);
}

int gtn_catalog_toggle(int i)
{
    if (i < 0 || i >= gtn_cat.n || worker) return -1;
    if (start_job(gtn_cat.e[i].active ? 3 : 2, gtn_cat.e[i].name) != 0) return -1;
    gtn_cat.busy_on = i;
    return 0;
}

/* the end of the JSON object starting at o (strings skipped), or NULL */
static const char *object_end(const char *o)
{
    int depth = 0;
    for (const char *p = o; *p; p++) {
        if (*p == '"') {
            for (p++; *p && *p != '"'; p++)
                if (*p == '\\' && p[1]) p++;
            if (!*p) return NULL;
        } else if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') {
            if (--depth == 0) return p;
        }
    }
    return NULL;
}

static void parse_list(const char *json)
{
    gtn_cat.n = 0;
    const char *p = json ? strchr(json, '[') : NULL;
    while (p && gtn_cat.n < GTN_CATALOG_MAX) {
        const char *o = strchr(p, '{');
        if (!o) break;
        const char *e = object_end(o);
        if (!e) break;
        gtn_catalog_entry *c = &gtn_cat.e[gtn_cat.n];
        memset(c, 0, sizeof *c);
        char cat[32] = "";
        /* only what the store can hold under its name, and only block themes */
        if (jfield(o, e, "name", c->name, sizeof c->name) && mod_token(c->name, "") &&
            (!jfield(o, e, "category", cat, sizeof cat) || !strcmp(cat, "blocks"))) {
            if (!jfield(o, e, "title", c->title, sizeof c->title) || !c->title[0])
                memcpy(c->title, c->name, sizeof c->name);   /* name is the shorter */
            jfield(o, e, "author", c->author, sizeof c->author);
            jfield(o, e, "latest", c->latest, sizeof c->latest);
            c->active = gtn_themes_mod_active(c->name);
            gtn_cat.n++;
        }
        p = e + 1;
    }
    if (gtn_cat.sel >= gtn_cat.n) gtn_cat.sel = gtn_cat.n ? gtn_cat.n - 1 : 0;
}

int gtn_catalog_poll(gtn_settings *s)
{
    if (!worker || !SDL_AtomicGet(&done)) return 0;
    SDL_WaitThread(worker, NULL);
    worker = NULL;
    int kind = job_kind;
    char *r = job_result;
    job_result = NULL;
    gtn_cat.busy = 0;
    int ret;
    if (kind == 1) {
        if (r) { parse_list(r); gtn_cat.loaded = 1; }
        else gtn_cat.failed = 1;
        ret = r ? GTN_CAT_LISTED : GTN_CAT_LIST_FAILED;
    } else if (!r) {
        ret = GTN_CAT_CHANGE_FAILED;
    } else {
        gtn_themes_scan();
        for (int i = 0; i < gtn_cat.n; i++) gtn_cat.e[i].active = gtn_themes_mod_active(gtn_cat.e[i].name);
        ret = kind == 2 ? GTN_CAT_ADDED : GTN_CAT_REMOVED;
        if (kind == 2 && s) {
            /* the new mod's theme, or its pack's first one */
            size_t nl = strlen(job_name);
            for (int i = 0; i < nthemes; i++)
                if (!strncmp(themes[i].id, job_name, nl) && (!themes[i].id[nl] || themes[i].id[nl] == '/')) {
                    s->blocks = GTN_BLOCKS_THEME;
                    snprintf(s->theme, sizeof s->theme, "%s", themes[i].id);
                    break;
                }
        }
        if (s) gtn_theme_apply(s);
    }
    if (r) backend->release(r);
    return ret;
}

void gtn_catalog_quit(void)
{
    if (!worker) return;
    SDL_WaitThread(worker, NULL);
    worker = NULL;
    if (job_result) backend->release(job_result);
    job_result = NULL;
    gtn_cat.busy = 0;
}
