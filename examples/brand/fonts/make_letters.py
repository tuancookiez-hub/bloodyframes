"""Turns Anton into data that scenes can use: outlines, and signed distances for the wet letters.

uv run --no-project --with fonttools --with pillow --with numpy --with scipy make_letters.py Anton-Regular.ttf ../anton.blood
"""
import sys

import numpy as np
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt

SOURCE, OUT = sys.argv[1:3]
CAP, PAD, REACH, FINE = 56, 8, 8, 16  # cells per capital height, cells around it, furthest distance kept, samples per cell
WET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.!?-:"
PLAIN = [chr(c) for c in range(32, 127)] + ["×"]
CODE = "".join(chr(c) for c in range(35, 127) if chr(c) not in "\\`$")  # characters that need no escape
LEVELS = (len(CODE) - 1) // 2

font = TTFont(SOURCE)
glyphs, names, capital = font.getGlyphSet(), font.getBestCmap(), font["OS/2"].sCapHeight
picture_font = ImageFont.truetype(SOURCE, round(CAP * FINE * font["head"].unitsPerEm / capital))


def kerning():
    """Pair values from the GPOS table, in font units."""
    pairs, back = {}, {}
    for c in PLAIN:
        back.setdefault(names[ord(c)], []).append(c)
    for lookup in font["GPOS"].table.LookupList.Lookup if "GPOS" in font else []:
        for t in lookup.SubTable:
            t = getattr(t, "ExtSubTable", t)
            if t.LookupType != 2:
                continue
            for a in t.Coverage.glyphs:
                if a not in back:
                    continue
                if t.Format == 1:
                    found = [(r.SecondGlyph, r.Value1) for r in t.PairSet[t.Coverage.glyphs.index(a)].PairValueRecord]
                else:
                    row = t.Class1Record[t.ClassDef1.classDefs.get(a, 0)].Class2Record
                    found = [(b, row[t.ClassDef2.classDefs.get(b, 0)].Value1) for b in back]
                for b, v in found:
                    if b in back and v and getattr(v, "XAdvance", 0):
                        for x in back[a]:
                            for y in back[b]:
                                pairs.setdefault(x + y, v.XAdvance)
    return pairs


def distances(c):
    """Rows of cells, one character each: the square root of the distance to the edge, positive inside."""
    wide = int(np.ceil(picture_font.getlength(c) / FINE)) + 2 * PAD
    size = (wide * FINE, (CAP + 2 * PAD) * FINE)
    im = Image.new("L", size)
    ImageDraw.Draw(im).text((PAD * FINE, (PAD + CAP) * FINE), c, 255, font=picture_font, anchor="ls")
    on = np.asarray(im) > 127
    d = (distance_transform_edt(on) - distance_transform_edt(~on)) / FINE
    d = d[FINE // 2 :: FINE, FINE // 2 :: FINE]
    v = np.sign(d) * np.sqrt(np.minimum(np.abs(d) / REACH, 1)) * LEVELS
    return wide, "".join(CODE[int(round(x)) + LEVELS] for x in v.ravel())


def text(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def char(c):
    return str(ord(c)) if ord(c) > 126 else "'" + c.replace("\\", "\\\\").replace("'", "\\'") + "'"


def outline(c):
    pen = SVGPathPen(glyphs, ntos=lambda v: str(round(v)))
    glyphs[names[ord(c)]].draw(pen)
    return pen.getCommands()


kern = {}
for pair, v in sorted(kerning().items()):
    kern.setdefault(pair[0], []).append(f"{char(pair[1])} => {float(v)}")
skipped = [c for c in "$\\`" if ord(c) < ord(CODE[-1])]
lines = [
    "/// Made by fonts/make_letters.py from Anton (SIL Open Font License 1.1, see fonts/Anton-OFL.txt). This data keeps that licence.",
    "namespace anton",
    "",
    "/// How high capitals are, in the units of the outlines.",
    f"pub const CAP_HEIGHT: f64 = {float(capital)}",
    "/// Cells per capital height, cells around a letter, and the furthest distance that is kept, in cells.",
    f"pub const CAP: f64 = {float(CAP)}",
    f"pub const PAD: f64 = {float(PAD)}",
    f"pub const REACH: f64 = {float(REACH)}",
    "",
    "/// What a sign of the distances means: from -1, far outside, to 1, deep inside. It is the square root of the distance.",
    f"pub fn level(sign: u8) -> f64 {{",
    f"    let n = sign.to_f64() - {float(ord(CODE[0]))}",
    *[f"    if sign > {ord(c)}u8 {{ n -= 1.0 }}" for c in skipped],
    f"    (n - {float(LEVELS)}) / {float(LEVELS)}",
    "}",
    "",
    "/// How far the next letter moves towards this one.",
    "pub fn kern(c: u32, next: u32) -> f64 {",
    "    match c {",
    *[f"        {char(c)} => match next {{ {', '.join(rows)}, _ => 0.0 }}," for c, rows in kern.items()],
    "        _ => 0.0,",
    "    }",
    "}",
    "",
    "/// How wide a character is, and its outline. Other characters than these are as wide as a space.",
    "pub fn plain(c: u32) -> (f64, view str) {",
    "    match c {",
    *[f"        {char(c)} => ({float(glyphs[names[ord(c)]].width)}, {text(outline(c))})," for c in PLAIN if c != " "],
    f"        _ => ({float(glyphs[names[32]].width)}, \"\"),",
    "    }",
    "}",
    "",
    "/// Cells across, and the distance of each cell to the edge, row by row. 0 for a character without them.",
    "pub fn wet(c: u32) -> (u64, view str) {",
    "    match c {",
]
for c in WET:
    wide, cells = distances(c)
    lines.append(f"        {char(c)} => ({wide}, {text(cells)}),")
lines += ['        _ => (0, ""),', "    }", "}", ""]
open(OUT, "w", encoding="utf-8", newline="\n").write("\n".join(lines))
