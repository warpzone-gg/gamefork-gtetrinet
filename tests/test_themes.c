/* SPDX-License-Identifier: GPL-2.0-or-later
 * Block themes from Warpzone mods: theme.cfg parsing, the mods folder as the launcher leaves it
 * (active.lock.json, <mod>/<version>/files/), a 16 px theme sheet drawn from its own pixels, its
 * sounds replacing the synthesized ones, the Options row cycling Modern -> Original -> themes, and
 * the choice saved, kept while the mod is gone and back once it returns. Also GTetrinet's small
 * theme compiled in, and theme folders on disk: <preference folder>/themes/ and the old
 * ~/.gtetrinet/themes/ (bad folders skipped). */
#define SDL_MAIN_HANDLED
#define main gtn_app_entry
#include "../src/app/main.c"
#undef main

static const char *pref_path;
static char *test_pref_path(const char *org, const char *app) { return SDL_strdup(pref_path); }
#define SDL_GetPrefPath test_pref_path
#include "../src/app/settings.c"
#undef SDL_GetPrefPath

#define STBI_NO_STDIO
#include "stb_image.h" /* the decoder itself is compiled into render.c */

#include <sys/stat.h>

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #c); } } while (0)

static char root[700];          /* the mods folder of the game */
static char home[700];          /* $HOME for ~/.gtetrinet/themes */
static char srcdir[700];

static void pad(gtn_app *a, Uint8 button, int down)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    e.cbutton.which = 42;
    e.cbutton.button = button;
    gtn_input_event(a, &e);
}

static void press(gtn_app *a, Uint8 button) { pad(a, button, 1); pad(a, button, 0); }

static void mkdirs(const char *path)
{
    char p[800];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') { *s = 0; mkdir(p, 0700); *s = '/'; }
    mkdir(p, 0700);
}

static void write_file(const char *dir, const char *name, const void *data, size_t n)
{
    char p[900];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fwrite(data, 1, n, f);
    fclose(f);
}

static void write_text(const char *dir, const char *name, const char *text) { write_file(dir, name, text, strlen(text)); }

static unsigned char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)len);
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
    fclose(f);
    if (b) *n = (size_t)len;
    return b;
}

/* an 8-bit stereo WAV at 11025 Hz, len frames: the theme's "Tetris" sound */
static void write_wav(const char *dir, const char *name, int len)
{
    unsigned char h[44 + 2 * 4000];
    if (len > 4000) len = 4000;
    unsigned data = (unsigned)len * 2, riff = 36 + data;
    memcpy(h, "RIFF", 4);
    for (int i = 0; i < 4; i++) h[4 + i] = (unsigned char)(riff >> (8 * i));
    memcpy(h + 8, "WAVEfmt ", 8);
    const unsigned char fmt[20] = {16, 0, 0, 0, 1, 0, 2, 0, 0x11, 0x2b, 0, 0, 0x22, 0x56, 0, 0, 2, 0, 8, 0};
    memcpy(h + 16, fmt, 20);
    memcpy(h + 36, "data", 4);
    for (int i = 0; i < 4; i++) h[40 + i] = (unsigned char)(data >> (8 * i));
    for (int i = 0; i < len * 2; i++) h[44 + i] = (unsigned char)(128 + ((i / 2) % 20 < 10 ? 60 : -60));
    write_file(dir, name, h, 44 + data);
}

static void mod_dir(char *out, size_t n, const char *mod, const char *ver, const char *sub)
{
    snprintf(out, n, "%s/%s/%s/files%s%s", root, mod, ver, sub ? "/" : "", sub ? sub : "");
    mkdirs(out);
}

static void check_parse(void)
{
    gtn_theme t;
    char p[900];
    size_t n = 0;
    snprintf(p, sizeof p, "%s/legacy/themes/default/theme.cfg", srcdir);
    char *cfg = (char *)slurp(p, &n);
    CHECK(cfg != NULL);
    if (cfg) {
        char *z = realloc(cfg, n + 1);
        if (z) { cfg = z; cfg[n] = 0; }
        CHECK(gtn_theme_parse(cfg, &t) == 0);
        CHECK(!strcmp(t.name, "GTetrinet Default Theme") && !strcmp(t.blocks, "blocks.png") && t.block_size == 20);
        CHECK(!strncmp(t.author, "Zillidot", 8));
        free(cfg);
    }
    /* GTetrinet's defaults: blocks.png, 16 px; sounds by key, case-insensitive, CRLF and a BOM */
    CHECK(gtn_theme_parse("\xef\xbb\xbf[Theme]\r\nName = Plain\r\n[Sounds]\r\ntetris=t.wav\r\nYouWin=../win.wav\r\nRotate=r.wav\r\n", &t) == 0);
    CHECK(!strcmp(t.name, "Plain") && !strcmp(t.blocks, "blocks.png") && t.block_size == 16);
    CHECK(!strcmp(t.sound[THEME_TETRIS], "t.wav") && !t.sound[THEME_YOUWIN][0] && !t.sound[THEME_SOLIDIFY][0]);
    /* a blocks file outside the folder, or a block size the layout cannot use, is no theme */
    CHECK(gtn_theme_parse("[Graphics]\nBlocks=../../x.png\n", &t) != 0);
    CHECK(gtn_theme_parse("[Graphics]\nBlocks=/etc/x.png\n", &t) != 0);
    CHECK(gtn_theme_parse("[Graphics]\nBlocks=C:\\x.png\n", &t) != 0);
    CHECK(gtn_theme_parse("[Graphics]\nBlockSize=200\n", &t) != 0);
    CHECK(gtn_theme_parse("[Graphics]\nBlocks=art/b..png\nBlockSize=24\n", &t) == 0 && t.block_size == 24);
}

/* the mods as the launcher leaves them; returns the small sheet's bytes for the pixel checks */
static void make_mods(void)
{
    char d[800], p[900];
    size_t n = 0;
    snprintf(p, sizeof p, "%s/legacy/themes/small/blocks.png", srcdir);
    unsigned char *small = slurp(p, &n);
    CHECK(small != NULL);
    /* one theme at the top of the mod, with a sound */
    mod_dir(d, sizeof d, "tiny-blocks", "1.2.0", NULL);
    write_text(d, "theme.cfg", "[Theme]\nName=Tiny blocks\nAuthor=Test\n[Graphics]\nBlocks=blocks.png\nBlockSize=16\n"
                               "[Sounds]\nTetris=tetris.wav\nSolidify=missing.wav\n");
    if (small) write_file(d, "blocks.png", small, n);
    write_wav(d, "tetris.wav", 2000);
    /* an older version of it, not the active one */
    mod_dir(d, sizeof d, "tiny-blocks", "1.0.0", NULL);
    write_text(d, "theme.cfg", "[Theme]\nName=Old tiny\n");
    /* a pack: a theme per folder; Beta's picture is missing, a folder without theme.cfg is none */
    mod_dir(d, sizeof d, "pack", "2.0.0", "Beta");
    write_text(d, "theme.cfg", "[Theme]\nName=Beta\n[Graphics]\nBlockSize=16\n");
    mod_dir(d, sizeof d, "pack", "2.0.0", "Alpha");
    write_text(d, "theme.cfg", "[Graphics]\nBlockSize=16\n");
    if (small) write_file(d, "blocks.png", small, n);
    mod_dir(d, sizeof d, "pack", "2.0.0", "docs");
    write_text(d, "readme.txt", "no theme here");
    /* an installed mod the lockfile does not name */
    mod_dir(d, sizeof d, "inactive", "1.0.0", NULL);
    write_text(d, "theme.cfg", "[Theme]\nName=Inactive\n");
    free(small);
    /* "order" puts pack first; a version climbing out of the folder and a mod that is not
     * installed are skipped */
    write_text(root, "active.lock.json",
               "{\"format\":1,\"game\":\"gtetrinet-ng\",\"game_version\":\"0.1.36\",\"mods\":["
               "{\"name\":\"tiny-blocks\",\"version\":\"1.2.0\",\"sha256\":\"00\",\"size\":1,\"category\":\"blocks\"},"
               "{\"name\":\"evil\",\"version\":\"../../..\",\"sha256\":\"00\",\"size\":1,\"category\":\"blocks\"},"
               "{\"name\":\"gone\",\"version\":\"1.0.0\",\"sha256\":\"00\",\"size\":1,\"category\":\"blocks\"},"
               "{\"name\":\"pack\",\"version\":\"2.0.0\",\"sha256\":\"00\",\"size\":1,\"category\":\"blocks\"}],"
               "\"order\":[\"evil\",\"gone\",\"pack\",\"tiny-blocks\"],\"hash\":\"ab\"}");
}

/* theme folders on disk, as old GTetrinet kept them */
static void make_folders(void)
{
    char d[800], p[900];
    size_t n = 0;
    snprintf(p, sizeof p, "%s/legacy/themes/small/blocks.png", srcdir);
    unsigned char *small = slurp(p, &n);
    /* the preference folder's themes/ is made by the scan; a theme dropped there later is found */
    snprintf(d, sizeof d, "%sthemes/Zebra", pref_path);
    mkdirs(d);
    write_text(d, "theme.cfg", "[Theme]\nName=Zebra\n[Graphics]\nBlockSize=16\n");
    if (small) write_file(d, "blocks.png", small, n);
    snprintf(d, sizeof d, "%sthemes/.hidden", pref_path);
    mkdirs(d);
    write_text(d, "theme.cfg", "[Theme]\nName=Hidden\n");
    snprintf(d, sizeof d, "%sthemes/broken", pref_path);
    mkdirs(d);
    write_text(d, "theme.cfg", "[Graphics]\nBlocks=../../../etc/passwd\n");
    /* the old GTetrinet's user themes: a copy of its default theme */
    snprintf(d, sizeof d, "%s/.gtetrinet/themes/default", home);
    mkdirs(d);
    size_t cn = 0;
    snprintf(p, sizeof p, "%s/legacy/themes/default/theme.cfg", srcdir);
    unsigned char *cfg = slurp(p, &cn);
    CHECK(cfg != NULL);
    if (cfg) write_file(d, "theme.cfg", cfg, cn);
    free(cfg);
    snprintf(p, sizeof p, "%s/legacy/themes/default/blocks.png", srcdir);
    unsigned char *big = slurp(p, &cn);
    if (big) write_file(d, "blocks.png", big, cn);
    free(big);
    free(small);
}

static void check_scan(void)
{
    gtn_themes_set_dir(root);
    /* without a lockfile or folders: the small theme alone, and themes/ is made for the player */
    char lock[800], moved[800], p[800];
    snprintf(lock, sizeof lock, "%s/active.lock.json", root);
    snprintf(moved, sizeof moved, "%s/active.lock.json.off", root);
    CHECK(rename(lock, moved) == 0);
    CHECK(gtn_themes_scan() == 1);
    const gtn_theme *b = gtn_theme_get(0);
    CHECK(b && b->builtin && !strcmp(b->id, "builtin:small") && b->block_size == 16);
    snprintf(p, sizeof p, "%sthemes/", pref_path);
    struct stat sb;
    CHECK(stat(p, &sb) == 0 && S_ISDIR(sb.st_mode) && !strcmp(gtn_themes_user_dir(), p));
    CHECK(rename(moved, lock) == 0);
    make_folders();
    /* small, the preference folder's, the old ~/.gtetrinet ones, then the mods */
    CHECK(gtn_themes_scan() == 6);
    const gtn_theme *f0 = gtn_theme_get(1), *f1 = gtn_theme_get(2);
    CHECK(f0 && !strcmp(f0->id, "folder:Zebra") && !strcmp(f0->name, "Zebra") && !f0->builtin);
    CHECK(f1 && !strcmp(f1->id, "gtetrinet:default") && !strcmp(f1->name, "GTetrinet Default Theme") && f1->block_size == 20);
    CHECK(gtn_theme_find("folder:broken") < 0 && gtn_theme_find("folder:.hidden") < 0);
    const gtn_theme *t0 = gtn_theme_get(3), *t1 = gtn_theme_get(4), *t2 = gtn_theme_get(5);
    CHECK(t0 && !strcmp(t0->id, "pack/Alpha") && !strcmp(t0->name, "pack/Alpha"));
    CHECK(t1 && !strcmp(t1->id, "pack/Beta") && !strcmp(t1->name, "Beta"));
    CHECK(t2 && !strcmp(t2->id, "tiny-blocks") && !strcmp(t2->name, "Tiny blocks") && t2->block_size == 16);
    CHECK(t2 && strstr(t2->dir, "/tiny-blocks/1.2.0/files/") != NULL);
    CHECK(gtn_theme_find("inactive") < 0 && gtn_theme_find("evil") < 0 && gtn_theme_get(6) == NULL);
}

static unsigned char *sheet;
static int sheet_w, sheet_h;

static int from_sheet(SDL_Surface *s, int x, int y, int sx, int sy)
{
    Uint8 r, g, b, al;
    SDL_GetRGBA(((Uint32 *)((char *)s->pixels + y * s->pitch))[x], s->format, &r, &g, &b, &al);
    const unsigned char *p = sheet + 4 * (sy * sheet_w + sx);
    return abs(r - p[0]) <= 2 && abs(g - p[1]) <= 2 && abs(b - p[2]) <= 2;
}

static void draw_field(SDL_Renderer *ren, int cs)
{
    tn_field f;
    memset(f, 0, sizeof f);
    f[21][0] = 3;
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    gtn_field(0, 0, cs, f, 0);
    SDL_RenderPresent(ren);
}

static void check_apply_and_render(void)
{
    char p[900];
    size_t n = 0;
    snprintf(p, sizeof p, "%s/legacy/themes/small/blocks.png", srcdir);
    unsigned char *png = slurp(p, &n);
    sheet = png ? stbi_load_from_memory(png, (int)n, &sheet_w, &sheet_h, NULL, 4) : NULL;
    free(png);
    CHECK(sheet && sheet_w == 288 && sheet_h == 376);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 400, 480, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *ren = s ? SDL_CreateSoftwareRenderer(s) : NULL;
    CHECK(ren != NULL);
    if (!ren || !sheet) return;
    CHECK(gtn_render_init(ren) == 0);

    gtn_settings st;
    memset(&st, 0, sizeof st);
    st.blocks = GTN_BLOCKS_THEME;
    snprintf(st.theme, sizeof st.theme, "tiny-blocks");
    CHECK(gtn_theme_apply(&st) == 0);
    CHECK(gtn_block_style == GTN_BLOCKS_THEME && gtn_theme_blocks_loaded());
    /* its Tetris sound replaces the synthesized one (8-bit stereo 11025 Hz -> mono 22050 Hz);
     * Solidify names a missing file: the game's own lock sound stays */
    CHECK(gtn_sound_theme_len(SFX_CLEAR4) >= 3900 && gtn_sound_theme_len(SFX_CLEAR4) <= 4100);
    CHECK(gtn_sound_theme_len(SFX_LOCK) == 0 && gtn_sound_theme_len(SFX_CLEAR1) == 0);
    CHECK(!strcmp(gtn_theme_label(&st), "Tiny blocks"));

    /* a 16 px field: green block, backdrop from the theme's 16 px sheet */
    draw_field(ren, 16);
    int same = 0, total = 0;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            total += 2;
            same += from_sheet(s, x, 21 * 16 + y, 2 * 16 + x, y);
            same += from_sheet(s, 5 * 16 + x, 3 * 16 + y, 5 * 16 + x, 24 + 3 * 16 + y);
        }
    CHECK(same == total);
    /* 8 px: the half-size row and the small backdrop */
    draw_field(ren, 8);
    same = total = 0;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            total += 2;
            same += from_sheet(s, x, 21 * 8 + y, 2 * 8 + x, 16 + y);
            same += from_sheet(s, 40 + x, 24 + y, 192 + 40 + x, 24 + 24 + y);
        }
    CHECK(same == total);

    /* the compiled-in small theme draws the same sheet; it has no sounds */
    snprintf(st.theme, sizeof st.theme, "builtin:small");
    CHECK(gtn_theme_apply(&st) == 0 && gtn_theme_blocks_loaded() && gtn_sound_theme_len(SFX_CLEAR4) == 0);
    CHECK(!strcmp(gtn_theme_label(&st), "Original GTetrinet (small)"));
    gtn_lang_set(GTN_LANG_DE);
    CHECK(!strcmp(gtn_theme_label(&st), "Original-GTetrinet (klein)"));
    gtn_lang_set(GTN_LANG_EN);
    draw_field(ren, 16);
    same = total = 0;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            total += 2;
            same += from_sheet(s, x, 21 * 16 + y, 2 * 16 + x, y);
            same += from_sheet(s, 5 * 16 + x, 3 * 16 + y, 5 * 16 + x, 24 + 3 * 16 + y);
        }
    CHECK(same == total);
    /* a folder theme from ~/.gtetrinet with GTetrinet's 20 px sheet */
    snprintf(st.theme, sizeof st.theme, "gtetrinet:default");
    CHECK(gtn_theme_apply(&st) == 0 && gtn_theme_blocks_loaded());
    CHECK(!strcmp(gtn_theme_label(&st), "GTetrinet Default Theme"));

    /* a theme whose picture is missing draws modern and keeps its sounds out */
    snprintf(st.theme, sizeof st.theme, "pack/Beta");
    CHECK(gtn_theme_apply(&st) != 0);
    CHECK(!gtn_theme_blocks_loaded() && gtn_sound_theme_len(SFX_CLEAR4) == 0);
    draw_field(ren, 20);
    Uint8 r, g, b, al;
    SDL_GetRGBA(((Uint32 *)((char *)s->pixels + 430 * s->pitch))[10], s->format, &r, &g, &b, &al);
    CHECK(r == 0x2e && g == 0xc8 && b == 0x4a);
    /* back to a working theme, then Original: the theme's picture and sound are let go */
    snprintf(st.theme, sizeof st.theme, "pack/Alpha");
    CHECK(gtn_theme_apply(&st) == 0 && gtn_theme_blocks_loaded());
    st.blocks = GTN_BLOCKS_ORIGINAL;
    CHECK(gtn_theme_apply(&st) == 0 && !gtn_theme_blocks_loaded() && gtn_block_style == GTN_BLOCKS_ORIGINAL);
    /* a sheet too small for the layout is refused */
    CHECK(gtn_theme_blocks_load((const unsigned char *)"not a png", 9, 16) != 0);

    gtn_render_quit();
    SDL_DestroyRenderer(ren);
    SDL_FreeSurface(s);
    stbi_image_free(sheet);
}

static void check_options(gtn_app *a, const char *ini)
{
    gtn_settings loaded;
    remove(ini);
    gtn_settings_load(&a->settings);
    snprintf(a->settings.nick, sizeof a->settings.nick, "Themes");
    snprintf(a->settings.last_version, sizeof a->settings.last_version, "fixture");
    a->screen = SCR_TITLE;
    press(a, SDL_CONTROLLER_BUTTON_X);
    CHECK(a->screen == SCR_INPUT && gtn_theme_count() == 6);
    press(a, SDL_CONTROLLER_BUTTON_DPAD_UP);
    CHECK(a->options_row == 6);
    /* Modern -> Original -> small -> Zebra -> ~/.gtetrinet default -> pack/Alpha -> pack/Beta ->
     * tiny-blocks -> Modern */
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(a->settings.blocks == GTN_BLOCKS_ORIGINAL);
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(a->settings.blocks == GTN_BLOCKS_THEME && !strcmp(a->settings.theme, "builtin:small"));
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(!strcmp(a->settings.theme, "folder:Zebra") && gtn_theme_blocks_loaded());
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(!strcmp(a->settings.theme, "gtetrinet:default"));
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(a->settings.blocks == GTN_BLOCKS_THEME && !strcmp(a->settings.theme, "pack/Alpha"));
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    press(a, SDL_CONTROLLER_BUTTON_A);
    CHECK(!strcmp(a->settings.theme, "tiny-blocks") && gtn_theme_blocks_loaded());
    gtn_settings_load(&loaded);
    CHECK(loaded.blocks == GTN_BLOCKS_THEME && !strcmp(loaded.theme, "tiny-blocks"));
    FILE *f = fopen(ini, "r");
    char text[2048] = "";
    if (f) { size_t k = fread(text, 1, sizeof text - 1, f); text[k] = 0; fclose(f); }
    CHECK(strstr(text, "blocks=theme:tiny-blocks\n") != NULL);
    press(a, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    CHECK(a->settings.blocks == GTN_BLOCKS_MODERN && !gtn_theme_blocks_loaded());
    press(a, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    CHECK(!strcmp(a->settings.theme, "tiny-blocks"));
    press(a, SDL_CONTROLLER_BUTTON_Y);
    CHECK(a->settings.blocks == GTN_BLOCKS_MODERN && !a->settings.theme[0]);
    press(a, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    CHECK(!strcmp(a->settings.theme, "tiny-blocks"));
    press(a, SDL_CONTROLLER_BUTTON_B);

    /* the launcher removes the mod: Modern is drawn and shown, the choice stays saved */
    char lock[800], moved[800];
    snprintf(lock, sizeof lock, "%s/active.lock.json", root);
    snprintf(moved, sizeof moved, "%s/active.lock.json.off", root);
    CHECK(rename(lock, moved) == 0);
    press(a, SDL_CONTROLLER_BUTTON_X);
    CHECK(gtn_theme_count() == 3 && !gtn_theme_blocks_loaded());
    CHECK(a->settings.blocks == GTN_BLOCKS_THEME && !strcmp(gtn_theme_label(&a->settings), "Modern"));
    gtn_settings_load(&loaded);
    CHECK(!strcmp(loaded.theme, "tiny-blocks"));
    press(a, SDL_CONTROLLER_BUTTON_B);
    /* and back: Options finds it again */
    CHECK(rename(moved, lock) == 0);
    press(a, SDL_CONTROLLER_BUTTON_X);
    CHECK(gtn_theme_count() == 6 && gtn_theme_blocks_loaded());
    press(a, SDL_CONTROLLER_BUTTON_B);

    /* settings from a version before themes and nonsense stay readable */
    f = fopen(ini, "w");
    if (f) { fputs("blocks=theme:\n", f); fclose(f); }
    gtn_settings_load(&loaded);
    CHECK(loaded.blocks == GTN_BLOCKS_MODERN && !loaded.theme[0]);
    f = fopen(ini, "w");
    if (f) { fputs("blocks=original\n", f); fclose(f); }
    gtn_settings_load(&loaded);
    CHECK(loaded.blocks == GTN_BLOCKS_ORIGINAL);
}

/* ---- the catalog against a stand-in archive: it installs into the mods folder as libwarpzone does */

static int fail_list, fail_change, zebra_active;
static char lock_before[4096];

static void write_lock(void)
{
    char text[4096];
    snprintf(text, sizeof text, "%s", lock_before);
    if (zebra_active) {
        /* zebra-blocks after the others */
        char *end = strstr(text, "],\"order\"");
        if (end) {
            char tail[2048];
            snprintf(tail, sizeof tail, "%s", end);
            snprintf(end, sizeof text - (size_t)(end - text), ",{\"name\":\"zebra-blocks\",\"version\":\"1.0.0\",\"sha256\":\"00\","
                     "\"size\":1,\"category\":\"blocks\"}%s", tail);
        }
    }
    write_text(root, "active.lock.json", text);
}

static void release(char *s) { free(s); }
static char *fake_list(void)
{
    if (fail_list) return NULL;
    /* a map of another category, a name the store cannot hold, nested data and a brace in a text */
    return strdup("[{\"game\":\"gtetrinet-ng\",\"name\":\"tiny-blocks\",\"title\":\"Tiny blocks\",\"category\":\"blocks\","
                  "\"author\":\"Nora\",\"latest\":\"1.2.0\",\"description\":\"small {and} round\",\"downloads\":3,"
                  "\"updated\":1,\"tags\":[\"small\"]},"
                  "{\"game\":\"gtetrinet-ng\",\"name\":\"a-map\",\"title\":\"A map\",\"category\":\"maps\",\"author\":\"Ben\","
                  "\"latest\":\"1.0.0\",\"description\":\"\",\"downloads\":0,\"updated\":1,\"tags\":[]},"
                  "{\"game\":\"gtetrinet-ng\",\"name\":\"../evil\",\"title\":\"Evil\",\"category\":\"blocks\",\"author\":\"Ben\","
                  "\"latest\":\"1.0.0\",\"description\":\"\",\"downloads\":0,\"updated\":1,\"tags\":[]},"
                  "{\"game\":\"gtetrinet-ng\",\"name\":\"zebra-blocks\",\"title\":\"Zebra \\\"stripes\\\"\",\"category\":\"blocks\","
                  "\"author\":\"Max\",\"latest\":\"1.0.0\",\"description\":\"\",\"downloads\":9,\"updated\":2,\"tags\":[]}]");
}

static char *fake_change(const char *name, int add)
{
    if (fail_change || strcmp(name, "zebra-blocks")) return NULL;
    SDL_Delay(30);   /* the network */
    if (add) {
        char d[800], p[900];
        size_t n = 0;
        snprintf(p, sizeof p, "%s/legacy/themes/small/blocks.png", srcdir);
        unsigned char *small = slurp(p, &n);
        mod_dir(d, sizeof d, "zebra-blocks", "1.0.0", NULL);
        write_text(d, "theme.cfg", "[Theme]\nName=Zebra stripes\n[Graphics]\nBlockSize=16\n");
        if (small) write_file(d, "blocks.png", small, n);
        free(small);
    }
    zebra_active = add;
    write_lock();
    return strdup("{\"lockfile\":{},\"paths\":[]}");
}

static void wait_catalog(gtn_app *a)
{
    for (int i = 0; i < 400 && gtn_cat.busy; i++) {
        SDL_Delay(5);
        themes_update(a);
    }
    CHECK(!gtn_cat.busy);
}

static void check_catalog(gtn_app *a, const char *ini)
{
    char lock[800];
    snprintf(lock, sizeof lock, "%s/active.lock.json", root);
    size_t n = 0;
    char *text = (char *)slurp(lock, &n);
    CHECK(text != NULL);
    if (text) { snprintf(lock_before, sizeof lock_before, "%.*s", (int)n, text); free(text); }

    /* without libwarpzone there is no catalog: A on Block style cycles as before */
    CHECK(!gtn_catalog_available() && gtn_catalog_open() != 0);
    static const gtn_catalog_backend fake = {fake_list, fake_change, release};
    gtn_catalog_set_backend(&fake);
    CHECK(gtn_catalog_available());

    a->screen = SCR_TITLE;
    a->status[0] = 0;
    press(a, SDL_CONTROLLER_BUTTON_X);
    press(a, SDL_CONTROLLER_BUTTON_DPAD_UP);
    CHECK(a->screen == SCR_INPUT && a->options_row == 6);
    gtn_draw(a);
    /* the archive cannot be reached: said so, A asks again */
    fail_list = 1;
    press(a, SDL_CONTROLLER_BUTTON_A);
    CHECK(a->screen == SCR_THEMES && gtn_cat.busy == 1);
    gtn_draw(a);
    wait_catalog(a);
    CHECK(gtn_cat.failed && !gtn_cat.loaded && strstr(a->status, "could not be loaded"));
    gtn_draw(a);
    fail_list = 0;
    press(a, SDL_CONTROLLER_BUTTON_A);
    wait_catalog(a);
    /* block themes only, names the store can hold; tiny-blocks is in the active set */
    CHECK(gtn_cat.loaded && !gtn_cat.failed && gtn_cat.n == 2);
    CHECK(!strcmp(gtn_cat.e[0].name, "tiny-blocks") && gtn_cat.e[0].active && !strcmp(gtn_cat.e[0].author, "Nora"));
    CHECK(!strcmp(gtn_cat.e[1].name, "zebra-blocks") && !gtn_cat.e[1].active && !strcmp(gtn_cat.e[1].title, "Zebra \"stripes\""));
    CHECK(!strcmp(gtn_cat.e[1].latest, "1.0.0"));
    gtn_draw(a);

    /* install: chosen, drawn and saved */
    press(a, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    CHECK(gtn_cat.sel == 1);
    press(a, SDL_CONTROLLER_BUTTON_A);
    CHECK(gtn_cat.busy == 2 && gtn_cat.busy_on == 1);
    gtn_draw(a);
    press(a, SDL_CONTROLLER_BUTTON_A);   /* one request at a time */
    wait_catalog(a);
    CHECK(gtn_cat.e[1].active && gtn_theme_find("zebra-blocks") >= 0);
    CHECK(a->settings.blocks == GTN_BLOCKS_THEME && !strcmp(a->settings.theme, "zebra-blocks") && gtn_theme_blocks_loaded());
    CHECK(!strcmp(gtn_theme_label(&a->settings), "Zebra stripes"));
    gtn_settings loaded;
    gtn_settings_load(&loaded);
    CHECK(!strcmp(loaded.theme, "zebra-blocks"));
    /* the other themes are still there */
    CHECK(gtn_theme_find("tiny-blocks") >= 0 && gtn_theme_find("pack/Alpha") >= 0);

    /* a failing change is said and changes nothing */
    fail_change = 1;
    a->status[0] = 0;
    press(a, SDL_CONTROLLER_BUTTON_A);
    wait_catalog(a);
    CHECK(gtn_cat.e[1].active && strstr(a->status, "could not be installed"));
    fail_change = 0;

    /* remove: Modern is drawn, the choice stays saved for when it is back */
    press(a, SDL_CONTROLLER_BUTTON_A);
    CHECK(gtn_cat.busy == 3);
    wait_catalog(a);
    CHECK(!gtn_cat.e[1].active && gtn_theme_find("zebra-blocks") < 0 && !gtn_theme_blocks_loaded());
    CHECK(!strcmp(gtn_theme_label(&a->settings), "Modern"));
    gtn_settings_load(&loaded);
    CHECK(!strcmp(loaded.theme, "zebra-blocks"));

    /* B goes back to Options; a request still running there finishes */
    press(a, SDL_CONTROLLER_BUTTON_A);
    press(a, SDL_CONTROLLER_BUTTON_B);
    CHECK(a->screen == SCR_INPUT);
    wait_catalog(a);
    CHECK(!strcmp(a->settings.theme, "zebra-blocks") && gtn_theme_blocks_loaded());
    press(a, SDL_CONTROLLER_BUTTON_DPAD_LEFT);   /* Left/Right still cycle with a catalog */
    CHECK(strcmp(a->settings.theme, "zebra-blocks"));
    gtn_catalog_quit();
    gtn_catalog_set_backend(NULL);
    (void)ini;
}

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    pref_path = argv[1];
    snprintf(srcdir, sizeof srcdir, "%s", argv[2]);
    snprintf(root, sizeof root, "%smods/gtetrinet-ng", pref_path);
    mkdirs(root);
    snprintf(home, sizeof home, "%shome", pref_path);
    mkdirs(home);
    setenv("HOME", home, 1);
    static gtn_app a;
    char ini[1200];
    snprintf(ini, sizeof ini, "%ssettings.ini", pref_path);
    SDL_SetMainReady();
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    CHECK(SDL_Init(SDL_INIT_EVENTS) == 0);

    check_parse();
    make_mods();
    check_scan();
    check_apply_and_render();
    /* the Options screen draws onto a software renderer, so the theme's sheet loads there too */
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 800, 600, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer *ren = s ? SDL_CreateSoftwareRenderer(s) : NULL;
    CHECK(ren && gtn_render_init(ren) == 0);
    check_options(&a, ini);
    check_catalog(&a, ini);
    gtn_render_quit();
    if (ren) SDL_DestroyRenderer(ren);
    SDL_FreeSurface(s);

    SDL_Quit();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
