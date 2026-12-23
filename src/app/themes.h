/*
 * gtetrinet-ng — block themes from Warpzone mods. A mod of the category "blocks" holds one
 * GTetrinet theme folder (theme.cfg, the blocks picture, optional sounds) at its top, or several
 * in subfolders. The launcher installs mods with their files unpacked and keeps the active set in
 * <kit home>/mods/gtetrinet-ng/active.lock.json; the game reads that list and offers each theme
 * under Options -> Block style, next to Modern and the compiled-in Original GTetrinet.
 * Also offered: GTetrinet's own "small" theme (compiled in) and theme folders on disk, as old
 * GTetrinet kept them: <preference folder>/themes/<folder>/theme.cfg and, on Linux,
 * ~/.gtetrinet/themes/<folder>/theme.cfg.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GTN_THEMES_H
#define GTN_THEMES_H

#include <stddef.h>

/* GTetrinet's theme.cfg sounds we play: Solidify (a piece locks), LineClear (1-3 lines), Tetris,
 * YouWin, YouLose. Drop, Rotate, SpecialLine, Message, GameStart and MidiFile have no matching
 * effect in this game and are not loaded. */
enum gtn_theme_sound { THEME_SOLIDIFY, THEME_LINECLEAR, THEME_TETRIS, THEME_YOUWIN, THEME_YOULOSE, THEME_SOUNDS };

#define GTN_THEMES_MAX 48
#define GTN_THEME_ID 112

typedef struct gtn_theme {
    /* saved in the settings: "<mod>" or "<mod>/<folder>" for mods, "builtin:small",
     * "folder:<folder>" (preference folder) or "gtetrinet:<folder>" (~/.gtetrinet/themes) */
    char id[GTN_THEME_ID];
    char name[64];           /* theme.cfg [Theme] Name, else the id */
    char author[64];
    char dir[640];           /* the folder holding theme.cfg, with a trailing separator */
    char blocks[128];        /* [Graphics] Blocks, relative to dir */
    int block_size;          /* [Graphics] BlockSize (GTetrinet's default: 16) */
    char sound[THEME_SOUNDS][128];  /* relative to dir, "" = the game's own effect */
    int builtin;             /* the picture is compiled in (dir is "") */
} gtn_theme;

/* theme.cfg text into t (name, author, blocks, block size, sounds); 0 when it names a usable
 * blocks picture. File names with "..", absolute paths or drive letters are refused. */
int gtn_theme_parse(const char *text, gtn_theme *t);

/* The mods folder of this game (the kit's <home>/mods/gtetrinet-ng, "" without the kit); a test
 * may point it elsewhere. */
void gtn_themes_set_dir(const char *dir);
const char *gtn_themes_dir(void);
/* Where players put their own theme folders: <preference folder>/themes/ (made by the scan when
 * missing). The Linux ~/.gtetrinet/themes/ follows $HOME. */
const char *gtn_themes_user_dir(void);

/* The built-in small theme, the theme folders on disk (sorted by folder), then the active
 * lockfile's mods in load order. Returns how many themes there are; called at start and whenever Options opens (the launcher may have changed
 * the set meanwhile). */
int gtn_themes_scan(void);
int gtn_theme_count(void);
const gtn_theme *gtn_theme_get(int i);
int gtn_theme_find(const char *id);   /* index, -1 if not installed (any more) */

struct gtn_settings;
/* Puts the settings' block style into effect: the drawing style, and for a theme its picture and
 * sounds (the game's own effects for the rest). A theme that is not installed or does not load
 * draws Modern meanwhile; the choice stays saved for when it is back. Returns 0 when the chosen
 * style is shown as chosen. */
int gtn_theme_apply(const struct gtn_settings *s);
/* Options: the next/previous style after the current one: Modern, Original GTetrinet, then every
 * theme (the small one first). dir 0 = Modern. */
void gtn_theme_cycle(struct gtn_settings *s, int dir);
/* The name the Options row shows for the current choice (translated for the built-in ones). */
const char *gtn_theme_label(const struct gtn_settings *s);

#endif
