#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generates the game's extra glyphs:

  src/app/font8x8_cyrillic.h   our own 8x8 Cyrillic (U+0400..U+045F; А..я, Ё, ё), drawn below
                               in the style of font8x8 (two-pixel strokes, look-alikes copied)
  third_party/unifont_cjk.h    for every character at or above U+2E80 that src/app/i18n.c uses
                               (the Chinese texts, 简体中文): its 16x16 glyph from GNU Unifont, drawn
                               at scale 2 and up, and its 8x8 glyph from Fusion Pixel Font 8px
                               (zh_hans, monospaced), drawn at scale 1 where a halved 16x16 glyph
                               would be unreadable (the small fields of an 8- or 12-player game)

Run after changing the Chinese texts (keep both downloads in a folder outside the tree):
  python3 -I tools/fonts/gen-fonts.py unifont-16.0.04.hex.gz fusion-pixel-8px-monospaced-zh_hans.bdf
test_i18n fails when a translation uses a character that has no glyph.
"""
import gzip, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

def font8x8(name):
    text = (ROOT / 'third_party' / (name + '.h')).read_text()
    rows = re.findall(r'\{([^}]*)\}', text.split('=', 1)[1])
    return [[int(v, 16) for v in re.findall(r'0x[0-9A-Fa-f]+', r)] for r in rows]

BASIC = font8x8('font8x8_basic')
LATIN = font8x8('font8x8_ext_latin')   # U+00A0..U+00FF

# Letters that look like Latin ones are taken from font8x8 so both scripts match.
SAME = {'А': 'A', 'В': 'B', 'Е': 'E', 'К': 'K', 'М': 'M', 'Н': 'H', 'О': 'O', 'Р': 'P', 'С': 'C',
        'Т': 'T', 'Х': 'X', 'З': '3', 'а': 'a', 'е': 'e', 'о': 'o', 'р': 'p', 'с': 'c', 'у': 'y',
        'х': 'x', 'Ё': 'Ë', 'ё': 'ë'}

ART = '''
Б #######. .##...#. .##..... .#####.. .##..##. .##..##. ######.. ........
Г #######. .##...#. .##..... .##..... .##..... .##..... ####.... ........
Д ..#####. .##.##.. .##.##.. .##.##.. ##..##.. #######. ##...##. ........
Ж ##.#.##. ##.#.##. .#####.. ..###... .#####.. ##.#.##. ##.#.##. ........
И ##...##. ##..###. ##.####. #######. ####.##. ###..##. ##...##. ........
Й ..###... ##...##. ##..###. ##.####. ####.##. ###..##. ##...##. ........
Л ...####. ..##.##. .##..##. .##..##. .##..##. .##..##. ##...##. ........
П #######. ##...##. ##...##. ##...##. ##...##. ##...##. ##...##. ........
У ##...##. ##...##. ##...##. .######. .....##. ##...##. .#####.. ........
Ф ...#.... .#####.. ##.#.##. ##.#.##. .#####.. ...#.... ..###... ........
Ц ##..##.. ##..##.. ##..##.. ##..##.. ##..##.. #######. .....##. .....##.
Ч ##..##.. ##..##.. ##..##.. .#####.. ....##.. ....##.. ....##.. ........
Ш ##.#.##. ##.#.##. ##.#.##. ##.#.##. ##.#.##. ##.#.##. #######. ........
Щ ##.#.##. ##.#.##. ##.#.##. ##.#.##. ##.#.##. ######## ......## ........
Ъ ###..... .##..... .##..... .#####.. .##..##. .##..##. .#####.. ........
Ы ##...##. ##...##. ##...##. ####.##. ##.####. ##.####. ####.##. ........
Ь ##...... ##...... ##...... #####... ##..##.. ##..##.. #####... ........
Э .####... ##..##.. ....##.. ..####.. ....##.. ##..##.. .####... ........
Ю #..###.. #.##.##. #.##.##. ####.##. #.##.##. #.##.##. #..###.. ........
Я .#####.. ##..##.. ##..##.. .#####.. ..####.. .##.##.. ##..##.. ........
б ..####.. .##..... ##...... #####... ##..##.. ##..##.. .####... ........
в ........ ........ #####... ##..##.. #####... ##..##.. #####... ........
г ........ ........ ######.. ##...... ##...... ##...... ##...... ........
д ........ ........ ..####.. .##.##.. .##.##.. ######.. ##..##.. ........
ж ........ ........ ##.#.##. .#####.. ..###... .#####.. ##.#.##. ........
з ........ ........ .####... ....##.. ..###... ....##.. .####... ........
и ........ ........ ##..##.. ##.###.. ######.. ###.##.. ##..##.. ........
й .#..#... ..##.... ##..##.. ##.###.. ######.. ###.##.. ##..##.. ........
к ........ ........ ##..##.. ##.##... ####.... ##.##... ##..##.. ........
л ........ ........ ..####.. .##.##.. .##.##.. .##.##.. ##..##.. ........
м ........ ........ ##...##. ###.###. #######. ##.#.##. ##...##. ........
н ........ ........ ##..##.. ##..##.. ######.. ##..##.. ##..##.. ........
п ........ ........ ######.. ##..##.. ##..##.. ##..##.. ##..##.. ........
т ........ ........ ######.. ..##.... ..##.... ..##.... ..##.... ........
ф ........ ...#.... .#####.. ##.#.##. ##.#.##. .#####.. ...#.... ...#....
ц ........ ........ ##..##.. ##..##.. ##..##.. ##..##.. #######. .....##.
ч ........ ........ ##..##.. ##..##.. .#####.. ....##.. ....##.. ........
ш ........ ........ ##.#.##. ##.#.##. ##.#.##. ##.#.##. #######. ........
щ ........ ........ ##.#.##. ##.#.##. ##.#.##. ##.#.##. ######## ......##
ъ ........ ........ ###..... .##..... .####... .##.##.. .####... ........
ы ........ ........ ##...##. ##...##. ####.##. ##.#.##. ####.##. ........
ь ........ ........ ##...... ##...... #####... ##..##.. #####... ........
э ........ ........ .####... ....##.. ..####.. ....##.. .####... ........
ю ........ ........ #..###.. #.##.##. ####.##. #.##.##. #..###.. ........
я ........ ........ .#####.. ##..##.. .#####.. .##.##.. ##..##.. ........
'''

def cyrillic():
    glyphs = {}
    for line in ART.strip().splitlines():
        ch, *rows = line.split()
        assert len(rows) == 8 and all(len(r) == 8 for r in rows), ch
        glyphs[ch] = [sum(1 << x for x, c in enumerate(r) if c == '#') for r in rows]
    for ch, src in SAME.items():
        o = ord(src)
        glyphs[ch] = BASIC[o] if o < 128 else LATIN[o - 0xa0]
    have = [ch for ch in map(chr, range(0x400, 0x460)) if ch in glyphs]
    assert len(have) == 66, len(have)
    out = ['/* SPDX-License-Identifier: GPL-2.0-or-later',
           ' * Generated by tools/fonts/gen-fonts.py: 8x8 Cyrillic for U+0400..U+045F (rows, bit 0 left).',
           ' * Only А..я, Ё and ё are drawn; gtn_cyrillic_have marks them. */',
           'static const unsigned char font8x8_cyrillic[96][8] = {']
    for cp in range(0x400, 0x460):
        g = glyphs.get(chr(cp), [0] * 8)
        out.append('    {%s},   /* U+%04X %s */' % (', '.join('0x%02x' % v for v in g), cp, chr(cp) if chr(cp) in glyphs else ''))
    out.append('};')
    out.append('#define gtn_cyrillic_have(cp) ((cp) == 0x401 || ((cp) >= 0x410 && (cp) <= 0x44f) || (cp) == 0x451)')
    (ROOT / 'src/app/font8x8_cyrillic.h').write_text('\n'.join(out) + '\n', encoding='utf-8')

def bdf8(path):
    """8x8 cells (rows, bit 7 left) from a BDF with FONT_ASCENT 7 / FONT_DESCENT 1."""
    glyphs, cp, bbx, rows = {}, None, None, None
    for line in open(path, encoding='utf-8'):
        w = line.split()
        if not w: continue
        if w[0] == 'ENCODING': cp = int(w[1])
        elif w[0] == 'BBX': bbx = list(map(int, w[1:5]))
        elif w[0] == 'BITMAP': rows = []
        elif w[0] == 'ENDCHAR':
            bw, bh, bx, by = bbx
            cell = [0] * 8
            top = 7 - (by + bh)
            for i, r in enumerate(rows):
                y = top + i
                v = int(r, 16) >> (4 * len(r) - 8)   # the leftmost eight pixels, bit 7 left
                if 0 <= y < 8: cell[y] |= (v >> bx) & 0xff
            glyphs[cp] = cell
            rows = None
        elif rows is not None: rows.append(w[0])
    return glyphs

def cjk(hexgz, bdf):
    used = sorted({ord(c) for c in (ROOT / 'src/app/i18n.c').read_text(encoding='utf-8') if ord(c) >= 0x2e80})
    font = {}
    with gzip.open(hexgz, 'rt') as f:
        for line in f:
            cp, bits = line.strip().split(':')
            if int(cp, 16) in used: font[int(cp, 16)] = bits
    missing = [hex(c) for c in used if c not in font or len(font[c]) != 64]
    assert not missing, missing
    small = bdf8(bdf)
    missing = [chr(c) for c in used if c not in small or not any(small[c])]
    assert not missing, missing
    out = ['/* Generated by tools/fonts/gen-fonts.py from GNU Unifont %s: the 16x16 glyphs of the' % Path(hexgz).name.split('.hex')[0].split('-', 1)[1],
           ' * characters at or above U+2E80 that src/app/i18n.c uses (rows of two bytes, bit 7 left).',
           ' * GNU Unifont: GPL-2.0-or-later with the GNU font embedding exception, or SIL OFL 1.1;',
           ' * Roman Czyborra, Paul Hardy and contributors, https://unifoundry.com/unifont/',
           ' * gtn_cjk_small: the same characters from %s (8x8, rows, bit 7 left),' % Path(bdf).name,
           ' * Fusion Pixel Font, Copyright (c) 2022, TakWolf, SIL Open Font License 1.1 (with glyphs',
           ' * from Misaki, BoutiqueBitmap7x7, Galmuri and Miseki Bitmap; third_party/fusion-pixel/). */',
           '#define GTN_CJK_COUNT %d' % len(used),
           'static const unsigned gtn_cjk_cp[GTN_CJK_COUNT] = {']
    for i in range(0, len(used), 10):
        out.append('    ' + ' '.join('0x%04x,' % c for c in used[i:i + 10]))
    out.append('};')
    out.append('static const unsigned char gtn_cjk_bits[GTN_CJK_COUNT][32] = {')
    for c in used:
        b = bytes.fromhex(font[c])
        out.append('    {%s}, /* %s */' % (','.join('0x%02x' % v for v in b), chr(c)))
    out.append('};')
    out.append('static const unsigned char gtn_cjk_small[GTN_CJK_COUNT][8] = {')
    for c in used:
        out.append('    {%s}, /* %s */' % (','.join('0x%02x' % v for v in small[c]), chr(c)))
    out.append('};')
    (ROOT / 'third_party/unifont_cjk.h').write_text('\n'.join(out) + '\n', encoding='utf-8')
    print(len(used), 'CJK glyphs')

if __name__ == '__main__':
    if len(sys.argv) != 3: sys.exit(__doc__)
    cyrillic()
    cjk(sys.argv[1], sys.argv[2])
