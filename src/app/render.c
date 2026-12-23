/*
 * gtetrinet-ng — drawing helpers.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "render.h"
#include "tn_game.h"
#include "i18n.h"
#include "font8x8_basic.h"
#include "font8x8_ext_latin.h"
#include "font8x8_cyrillic.h"
#include "unifont_cjk.h"

#include <string.h>

/* stb_image keeps decoders and helpers this file never calls */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"
#pragma GCC diagnostic pop
#include "blocks_png.h"

SDL_Renderer *gtn_ren;
static SDL_Texture *font_tex;
static SDL_Texture *cjk_tex;   /* 16 glyphs of 16x16 per row (Unifont) */
static SDL_Texture *cjk_small; /* the same characters at 8x8 (Fusion Pixel), for scale 1 */
int gtn_block_style = GTN_BLOCKS_MODERN;

/* A GTetrinet sheet (legacy/themes/default: 20 px blocks; a theme says its own BlockSize): row 0
 * holds the five colors and the nine classic specials at full size, the half-size row below them
 * the same at half size, then the backdrop of the player's own field (12x22 blocks) and, right of
 * it, the small fields' one. */
#define SHEET_CELLS 15 /* cells 1..14: colors and a c n r s b g q o */
#define SHEET_SMALL_Y(bs) (bs)
#define SHEET_BG_Y(bs) ((bs) + (bs) / 2)

typedef struct sheet_t { SDL_Texture *tex; int bs; } sheet_t;
static sheet_t builtin = {NULL, 20}, theme = {NULL, 0};

int gtn_original_blocks_loaded(void) { return builtin.tex != NULL; }
int gtn_theme_blocks_loaded(void) { return theme.tex != NULL; }

/* the sheet the current style draws with, NULL for the modern drawing */
static const sheet_t *sheet(void)
{
    if (gtn_block_style == GTN_BLOCKS_ORIGINAL && builtin.tex) return &builtin;
    if (gtn_block_style == GTN_BLOCKS_THEME && theme.tex) return &theme;
    return NULL;
}

static SDL_Texture *sheet_texture(SDL_Renderer *r, const unsigned char *png, int len, int bs)
{
    int w, h, n;
    SDL_Texture *tex = NULL;
    if (!r || bs < GTN_THEME_BS_MIN || bs > GTN_THEME_BS_MAX) return NULL;
    unsigned char *px = stbi_load_from_memory(png, len, &w, &h, &n, 4);
    if (!px) return NULL;
    /* the full-size blocks, and both backdrops side by side: 12 + 6 blocks wide */
    if (w >= bs * TN_FIELD_W * 3 / 2 && w >= bs * (SHEET_CELLS - 1) && h >= SHEET_BG_Y(bs) + bs * TN_FIELD_H) {
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(px, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32);
        if (s) {
            tex = SDL_CreateTextureFromSurface(r, s);
            SDL_FreeSurface(s);
        }
        if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    }
    stbi_image_free(px);
    return tex;
}

static void load_sheet(SDL_Renderer *r)
{
    builtin.tex = sheet_texture(r, gtn_blocks_png, (int)sizeof gtn_blocks_png, builtin.bs);
}

void gtn_theme_blocks_clear(void)
{
    if (theme.tex) SDL_DestroyTexture(theme.tex);
    theme.tex = NULL;
    theme.bs = 0;
}

int gtn_theme_blocks_load(const unsigned char *png, int len, int block_size)
{
    gtn_theme_blocks_clear();
    theme.tex = sheet_texture(gtn_ren, png, len, block_size);
    if (!theme.tex) return -1;
    theme.bs = block_size;
    return 0;
}

gtn_color gtn_rgb(Uint8 r, Uint8 g, Uint8 b)
{
    gtn_color c = {r, g, b, 255};
    return c;
}

gtn_color gtn_player_color(int i)
{
    /* P1..P8 keep their colours; P9..P12 add lime, white, gold-brown and lavender */
    static const gtn_color pc[12] = {
        {0x4f, 0xa3, 0xff, 255}, {0xff, 0x6b, 0x5e, 255}, {0x6b, 0xdb, 0x6b, 255}, {0xff, 0xd0, 0x3f, 255},
        {0xc0, 0x7b, 0xff, 255}, {0x3f, 0xe0, 0xd8, 255}, {0xff, 0x9a, 0x3c, 255}, {0xff, 0x7b, 0xc8, 255},
        {0xb8, 0xf0, 0x40, 255}, {0xf0, 0xf0, 0xf0, 255}, {0xc8, 0x96, 0x5a, 255}, {0x9a, 0xa8, 0xff, 255},
    };
    return pc[((i % 12) + 12) % 12];
}

enum gtn_effect gtn_special_effect(int sb)
{
    switch (sb) {
    case TN_SB_ADDALL1: case TN_SB_ADDALL2: case TN_SB_ADDALL4: case TN_SB_ADDLINE:
        return GTN_EFFECT_HURT;
    case TN_SB_MUTATE: case TN_SB_DARKNESS: case TN_SB_CONFUSION:
        return GTN_EFFECT_HURT;
    case TN_SB_CLEARLINE: case TN_SB_NUKE: case TN_SB_GRAVITY: case TN_SB_IMMUNITY:
        return GTN_EFFECT_HELP;
    /* Removing random cells can make holes; clearing specials removes collectible
     * effects but also bombs. Swaps, row shifts and bomb debris depend on both fields. */
    case TN_SB_CLEARRANDOM: case TN_SB_SWITCH: case TN_SB_CLEARSPECIAL:
    case TN_SB_QUAKE: case TN_SB_BOMB:
    /* a whole column goes: fewer blocks, but a deep well cut through every row */
    case TN_SB_CLEARCOLUMN:
        return GTN_EFFECT_MIXED;
    default: return GTN_EFFECT_UNKNOWN;
    }
}

gtn_color gtn_special_color(int sb)
{
    switch (gtn_special_effect(sb)) {
    case GTN_EFFECT_HELP: return gtn_rgb(0x73, 0xdf, 0xa0);
    case GTN_EFFECT_HURT: return gtn_rgb(0xff, 0x87, 0x87);
    case GTN_EFFECT_MIXED: return gtn_rgb(0xff, 0xd0, 0x70);
    default: return gtn_rgb(0xe8, 0xe8, 0xf0);
    }
}

const char *gtn_special_cue(int sb)
{
    switch (gtn_special_effect(sb)) {
    case GTN_EFFECT_HELP: return N_("+HELP");
    case GTN_EFFECT_HURT: return N_("-HURT");
    case GTN_EFFECT_MIXED: return N_("?MIX");
    default: return N_("?UNKNOWN");
    }
}

const char *gtn_special_target_hint(int sb, int self)
{
    if (sb == TN_SB_SWITCH) return self ? N_("?Self") : N_("?Both");
    switch (gtn_special_effect(sb)) {
    case GTN_EFFECT_HELP: return self ? N_("+You") : N_("+Them");
    case GTN_EFFECT_HURT: return self ? N_("-You") : N_("-Them");
    case GTN_EFFECT_MIXED: return N_("?MIX");
    default: return "?";
    }
}

int gtn_render_init(SDL_Renderer *r)
{
    gtn_ren = r;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    /* 16x20 glyph atlas (ASCII, U+00A0..U+00FF, U+0400..U+045F), white on transparent, tinted per call */
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 128, 8 * GTN_GLYPHS / 16, 32, SDL_PIXELFORMAT_RGBA32);
    if (!s) return -1;
    SDL_LockSurface(s);
    Uint32 *px = (Uint32 *)s->pixels;
    int pitch = s->pitch / 4;
    Uint32 white = SDL_MapRGBA(s->format, 255, 255, 255, 255);
    Uint32 clear = SDL_MapRGBA(s->format, 0, 0, 0, 0);
    for (int ch = 0; ch < GTN_GLYPHS; ch++) {
        int gx = (ch % 16) * 8, gy = (ch / 16) * 8;
        for (int y = 0; y < 8; y++) {
            unsigned char row = ch < 128 ? font8x8_basic[ch][y] : ch < 224 ? font8x8_ext_latin[ch - 128][y]
                                                                      : font8x8_cyrillic[ch - 224][y];
            for (int x = 0; x < 8; x++) px[(gy + y) * pitch + gx + x] = (row >> x) & 1 ? white : clear;
        }
    }
    SDL_UnlockSurface(s);
    font_tex = SDL_CreateTextureFromSurface(r, s);
    SDL_FreeSurface(s);
    if (!font_tex) return -1;
    SDL_SetTextureBlendMode(font_tex, SDL_BLENDMODE_BLEND);
    s = SDL_CreateRGBSurfaceWithFormat(0, 16 * 16, 16 * ((GTN_CJK_COUNT + 15) / 16), 32, SDL_PIXELFORMAT_RGBA32);
    if (!s) return -1;
    SDL_LockSurface(s);
    px = (Uint32 *)s->pixels;
    pitch = s->pitch / 4;
    for (int k = 0; k < GTN_CJK_COUNT; k++)
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++)
                px[((k / 16) * 16 + y) * pitch + (k % 16) * 16 + x] = (gtn_cjk_bits[k][y * 2 + x / 8] >> (7 - x % 8)) & 1 ? white : clear;
    SDL_UnlockSurface(s);
    cjk_tex = SDL_CreateTextureFromSurface(r, s);
    SDL_FreeSurface(s);
    if (!cjk_tex) return -1;
    SDL_SetTextureBlendMode(cjk_tex, SDL_BLENDMODE_BLEND);
    s = SDL_CreateRGBSurfaceWithFormat(0, 16 * 8, 8 * ((GTN_CJK_COUNT + 15) / 16), 32, SDL_PIXELFORMAT_RGBA32);
    if (!s) return -1;
    SDL_LockSurface(s);
    px = (Uint32 *)s->pixels;
    pitch = s->pitch / 4;
    for (int k = 0; k < GTN_CJK_COUNT; k++)
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                px[((k / 16) * 8 + y) * pitch + (k % 16) * 8 + x] = (gtn_cjk_small[k][y] >> (7 - x)) & 1 ? white : clear;
    SDL_UnlockSurface(s);
    cjk_small = SDL_CreateTextureFromSurface(r, s);
    SDL_FreeSurface(s);
    if (!cjk_small) return -1;
    SDL_SetTextureBlendMode(cjk_small, SDL_BLENDMODE_BLEND);
    load_sheet(r);  /* without it the original style draws modern blocks */
    return 0;
}

void gtn_render_quit(void)
{
    if (font_tex) SDL_DestroyTexture(font_tex);
    font_tex = NULL;
    if (cjk_tex) SDL_DestroyTexture(cjk_tex);
    cjk_tex = NULL;
    if (cjk_small) SDL_DestroyTexture(cjk_small);
    cjk_small = NULL;
    if (builtin.tex) SDL_DestroyTexture(builtin.tex);
    builtin.tex = NULL;
    gtn_theme_blocks_clear();
}

void gtn_fill(int x, int y, int w, int h, gtn_color c)
{
    SDL_Rect rc = {x, y, w, h};
    SDL_SetRenderDrawColor(gtn_ren, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(gtn_ren, &rc);
}

void gtn_frame(int x, int y, int w, int h, int t, gtn_color c)
{
    gtn_fill(x, y, w, t, c);
    gtn_fill(x, y + h - t, w, t, c);
    /* the sides stop short of the top and bottom bars: with a translucent colour, a corner
     * drawn twice would show darker than the edges */
    if (h > 2 * t) {
        gtn_fill(x, y + t, t, h - 2 * t, c);
        gtn_fill(x + w - t, y + t, t, h - 2 * t, c);
    }
}

unsigned gtn_utf8_next(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned cp = p[0];
    int len = cp < 0x80 ? 1 : (cp & 0xe0) == 0xc0 ? 2 : (cp & 0xf0) == 0xe0 ? 3 : (cp & 0xf8) == 0xf0 ? 4 : 0;
    if (len > 1) {
        unsigned v = cp & (0x7fu >> len);
        int k = 1;
        for (; k < len && (p[k] & 0xc0) == 0x80; k++) v = (v << 6) | (p[k] & 0x3f);
        /* overlong forms and surrogates are not text */
        static const unsigned least[] = {0, 0, 0x80, 0x800, 0x10000};
        if (k == len && v >= least[len] && v <= 0x10ffff && (v < 0xd800 || v > 0xdfff)) {
            *s += len;
            return v;
        }
    }
    /* Classic TetriNET clients send Latin-1; a byte that is not UTF-8 is read as that. */
    *s += 1;
    return cp;
}

int gtn_glyph(unsigned cp)
{
    if (cp < 0x80) return (int)cp;
    if (cp >= 0xa0 && cp <= 0xff) return (int)(cp - 0xa0 + 128);
    if (gtn_cyrillic_have(cp)) return (int)(cp - 0x400 + 224);
    if (cp >= 0x2e80) {
        int lo = 0, hi = GTN_CJK_COUNT - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (gtn_cjk_cp[mid] == cp) return GTN_GLYPHS + mid;
            if (gtn_cjk_cp[mid] < cp) lo = mid + 1; else hi = mid - 1;
        }
        return '?';
    }
    /* typographic punctuation, common in the changelog, has a plain ASCII look-alike */
    switch (cp) {
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: return '-';
    case 0x2018: case 0x2019: case 0x201a: return '\'';
    case 0x201c: case 0x201d: case 0x201e: return '"';
    case 0x2022: return 0xb7 - 0xa0 + 128;
    case 0x2026: return '.';
    case 0x2192: return '>';
    default: return '?';
    }
}

int gtn_text_len(const char *s)
{
    int n = 0;
    while (*s) { gtn_utf8_next(&s); n++; }
    return n;
}

int gtn_text_width(int scale, const char *s) { return gtn_text_len(s) * 8 * scale; }

int gtn_text_abbreviated;

int gtn_text(int x, int y, int scale, gtn_color c, const char *s)
{
    int x0 = x;
    SDL_SetTextureColorMod(font_tex, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(font_tex, c.a);
    SDL_Texture *cjk = scale > 1 ? cjk_tex : cjk_small;
    int cs = scale > 1 ? 16 : 8;
    if (cjk) {
        SDL_SetTextureColorMod(cjk, c.r, c.g, c.b);
        SDL_SetTextureAlphaMod(cjk, c.a);
    }
    while (*s) {
        int ch = gtn_glyph(gtn_utf8_next(&s));
        SDL_Rect dst = {x, y, 8 * scale, 8 * scale};
        if (ch >= GTN_GLYPHS) {
            /* in the same cell: Unifont's 16x16 pixel for pixel at scale 2 (the Deck), the 8x8
             * pixel font at scale 1 */
            int k = ch - GTN_GLYPHS;
            SDL_Rect src = {(k % 16) * cs, (k / 16) * cs, cs, cs};
            SDL_RenderCopy(gtn_ren, cjk, &src, &dst);
        } else {
            SDL_Rect src = {(ch % 16) * 8, (ch / 16) * 8, 8, 8};
            SDL_RenderCopy(gtn_ren, font_tex, &src, &dst);
        }
        x += 8 * scale;
    }
    return x - x0;
}

void gtn_text_center(int cx, int y, int scale, gtn_color c, const char *s)
{
    gtn_text(cx - gtn_text_width(scale, s) / 2, y, scale, c, s);
}

void gtn_text_fit(int x, int y, int scale, int maxw, gtn_color c, const char *s)
{
    if (scale < 1) return;
    while (scale > 1 && gtn_text_width(scale, s) > maxw) scale--;
    int fit = maxw / (8 * scale);
    if (fit <= 0) return;
    if (gtn_text_len(s) <= fit) { gtn_text(x, y, scale, c, s); return; }
    gtn_text_abbreviated++;
    char buf[256];
    size_t n = 0;
    const char *e = s;
    /* whole characters only, so a cut never leaves half of an umlaut */
    for (int k = 0; k < fit - 2 && *e; k++) {
        const char *before = e;
        gtn_utf8_next(&e);
        if ((size_t)(e - s) > sizeof buf - 3) { e = before; break; }
    }
    n = (size_t)(e - s);
    memcpy(buf, s, n);
    strcpy(buf + n, fit == 1 ? "." : "..");
    gtn_text(x, y, scale, c, buf);
}

int gtn_text_scale(int scale, int maxw, const char *s)
{
    while (scale > 1 && gtn_text_width(scale, s) > maxw) scale--;
    return scale;
}

void gtn_text_center_fit(int cx, int y, int scale, int maxw, gtn_color c, const char *s)
{
    scale = gtn_text_scale(scale, maxw, s);
    int width = gtn_text_width(scale, s);
    if (width > maxw) width = maxw;
    gtn_text_fit(cx - width / 2, y, scale, maxw, c, s);
}

static const gtn_color cell_colors[6] = {
    {0x12, 0x14, 0x1c, 255},
    {0x2f, 0x6b, 0xff, 255}, /* blue */
    {0xff, 0xd2, 0x2e, 255}, /* yellow */
    {0x2e, 0xc8, 0x4a, 255}, /* green */
    {0xb0, 0x4a, 0xff, 255}, /* purple */
    {0xff, 0x3b, 0x3b, 255}, /* red */
};

static gtn_color shade(gtn_color c, int pct)
{
    gtn_color o = c;
    if (pct > 100) {
        o.r = (Uint8)(c.r + (255 - c.r) * (pct - 100) / 100);
        o.g = (Uint8)(c.g + (255 - c.g) * (pct - 100) / 100);
        o.b = (Uint8)(c.b + (255 - c.b) * (pct - 100) / 100);
    } else {
        o.r = (Uint8)(c.r * pct / 100);
        o.g = (Uint8)(c.g * pct / 100);
        o.b = (Uint8)(c.b * pct / 100);
    }
    return o;
}

/* One block from the sheet; the half-size row reads better once a block is drawn small. */
static void sheet_cell(const sheet_t *sh, int x, int y, int size, int cell, int alpha)
{
    int bs = sh->bs;
    SDL_Rect src = size >= 14 ? (SDL_Rect){(cell - 1) * bs, 0, bs, bs}
                              : (SDL_Rect){(cell - 1) * (bs / 2), SHEET_SMALL_Y(bs), bs / 2, bs / 2};
    SDL_Rect dst = {x, y, size, size};
    SDL_SetTextureAlphaMod(sh->tex, (Uint8)alpha);
    SDL_RenderCopy(gtn_ren, sh->tex, &src, &dst);
    SDL_SetTextureAlphaMod(sh->tex, 255);
}

void gtn_cell(int x, int y, int size, int cell)
{
    if (cell <= 0) return;
    const sheet_t *sh = sheet();
    if (sh && cell < SHEET_CELLS) {
        sheet_cell(sh, x, y, size, cell, 255);
        /* the original letters, framed in the effect color so help and harm still read apart */
        if (cell >= 6 && size >= 8)
            gtn_frame(x, y, size, size, size >= 16 ? 2 : 1, gtn_special_color(tn_sb_from_cell(cell)));
        return;
    }
    if (cell < 6) {
        gtn_color c = cell_colors[cell];
        int b = size >= 8 ? size / 8 : 1;
        gtn_fill(x, y, size, size, c);
        if (size >= 4) {
            gtn_fill(x, y, size, b, shade(c, 150));
            gtn_fill(x, y, b, size, shade(c, 130));
            gtn_fill(x, y + size - b, size, b, shade(c, 55));
            gtn_fill(x + size - b, y, b, size, shade(c, 70));
        }
        return;
    }
    /* Keep classic letters; the tint describes the effect on the recipient. */
    gtn_fill(x, y, size, size, gtn_special_color(tn_sb_from_cell(cell)));
    gtn_frame(x, y, size, size, size >= 12 ? 2 : 1, gtn_rgb(0x50, 0x50, 0x70));
    char s[2] = {tn_cell_char(cell), 0};
    s[0] = (char)(s[0] - 'a' + 'A');
    int sc = size / 8;
    if (sc >= 1) gtn_text(x + (size - 8 * sc) / 2, y + (size - 8 * sc) / 2, sc, gtn_rgb(0x20, 0x20, 0x40), s);
}

void gtn_field(int x, int y, int cs, const tn_field f, int dim)
{
    const sheet_t *sh = sheet();
    if (sh) {
        /* the backdrop is drawn to the field's size: own-field art when large, small-field art when not */
        int bs = sh->bs;
        SDL_Rect src = cs >= 14 ? (SDL_Rect){0, SHEET_BG_Y(bs), bs * TN_FIELD_W, bs * TN_FIELD_H}
                                : (SDL_Rect){bs * TN_FIELD_W, SHEET_BG_Y(bs), bs / 2 * TN_FIELD_W, bs / 2 * TN_FIELD_H};
        SDL_Rect dst = {x, y, cs * TN_FIELD_W, cs * TN_FIELD_H};
        SDL_RenderCopy(gtn_ren, sh->tex, &src, &dst);
    } else {
        gtn_fill(x, y, cs * TN_FIELD_W, cs * TN_FIELD_H, cell_colors[0]);
    }
    if (cs >= 10 && !sh) {
        gtn_color grid = gtn_rgb(0x1b, 0x1e, 0x29);
        for (int i = 1; i < TN_FIELD_W; i++) gtn_fill(x + i * cs, y, 1, cs * TN_FIELD_H, grid);
        for (int i = 1; i < TN_FIELD_H; i++) gtn_fill(x, y + i * cs, cs * TN_FIELD_W, 1, grid);
    }
    for (int r = 0; r < TN_FIELD_H; r++)
        for (int c = 0; c < TN_FIELD_W; c++) gtn_cell(x + c * cs, y + r * cs, cs, f[r][c]);
    if (dim) gtn_fill(x, y, cs * TN_FIELD_W, cs * TN_FIELD_H, (gtn_color){0, 0, 0, 150});
}

void gtn_piece(int x, int y, int cs, int block, int orient, int alpha)
{
    if (block < 0 || block >= 7) return;
    gtn_shape(x, y, cs, tn_block_shape(block, orient), alpha);
}

void gtn_shape(int x, int y, int cs, const char (*sh)[4], int alpha)
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) {
            if (!sh[r][c]) continue;
            if (alpha >= 255) {
                gtn_cell(x + c * cs, y + r * cs, cs, sh[r][c]);
            } else if (sheet() && sh[r][c] < SHEET_CELLS) {
                sheet_cell(sheet(), x + c * cs, y + r * cs, cs, sh[r][c], alpha);
            } else {
                gtn_color col = cell_colors[(int)sh[r][c]];
                col.a = (Uint8)alpha;
                gtn_fill(x + c * cs, y + r * cs, cs, cs, col);
            }
        }
}
