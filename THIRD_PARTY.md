# Third-party components

- GTetrinet (1999–2015): original authors listed in AUTHORS; GPL-2.0-or-later, COPYING.
  Full source/history: https://gitlab.gnome.org/Archive/gtetrinet (retained in legacy/).
- GTetrinet default theme (legacy/themes/default/blocks.png, by Zillidot): part of
  GTetrinet, GPL-2.0-or-later; compiled into the game for Options → Block style.
- stb_image v2.30 (third_party/stb_image.h, PNG decoder only): public domain / MIT,
  notice in the file. https://github.com/nothings/stb
- font8x8: public-domain glyph data, notices preserved in third_party/font8x8_basic.h and
  font8x8_ext_latin.h (Latin-1 glyphs for German, French and Spanish; declared static const here).
  https://github.com/dhepper/font8x8
- Cyrillic 8x8 glyphs (src/app/font8x8_cyrillic.h): drawn for this game in font8x8's style,
  look-alike letters copied from font8x8; GPL-2.0-or-later like the game
  (tools/fonts/gen-fonts.py holds the drawings).
- GNU Unifont 16.0.04 (third_party/unifont_cjk.h: the 16x16 glyphs of the Chinese characters
  the translations use): Roman Czyborra, Paul Hardy and contributors; GPL-2.0-or-later with the
  GNU font embedding exception (or SIL OFL 1.1). https://unifoundry.com/unifont/
- Fusion Pixel Font 8px monospaced zh_hans 2026.11.10 (third_party/unifont_cjk.h, gtn_cjk_small:
  the same characters at 8x8 for small text): Copyright (c) 2022, TakWolf, SIL Open Font
  License 1.1, with glyphs from Misaki (Num Kadoma, free licence), BoutiqueBitmap7x7 (Luke Liu,
  free licence), Galmuri (Lee Minseo, OFL 1.1) and Miseki Bitmap (Mark Li, OFL 1.1). Licence
  texts in third_party/fusion-pixel/, shipped as fusion-pixel-font-license.txt.
  https://github.com/TakWolf/fusion-pixel-font
- SDL2: zlib licence, included in binary distribution. Source/releases:
  https://github.com/libsdl-org/SDL/releases ; Linux package source:
  https://packages.ubuntu.com/jammy/libsdl2-2.0-0
- libsamplerate: BSD licence included in Linux archive; source
  https://github.com/libsndfile/libsamplerate and Ubuntu source package libsamplerate.
- Windows libiconv/libcharset: LGPL-2.1-or-later libraries, dynamically linked and
  replaceable. Matching MSYS2 source archive and licence texts accompany the DLLs.
  https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-libiconv
- Windows GCC runtime libraries: GPL with GCC Runtime Library Exception;
  https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html and
  https://www.msys2.org/ provide licences, source packages and toolchain build recipes.
  MinGW-w64 winpthreads: MIT-style licence, source https://github.com/mingw-w64/mingw-w64.
- libwarpzone 0.3.31 (Warpzone client library, linked statically into the Linux and Windows
  game): MIT OR Apache-2.0; licence and its own third-party notices ship as
  warpzone-license.txt and warpzone-notices.html.
- Android build: SDL2's Java glue (org.libsdl.app, zlib licence) and SDL2 built from the
  2.30.12 source release.
- Linux packaging/Steam shortcut helpers adapted from s25coop (GPL-2.0-or-later),
  originally based on ArnoldSmith86/minecraft-splitscreen (MIT). Attribution retained.
