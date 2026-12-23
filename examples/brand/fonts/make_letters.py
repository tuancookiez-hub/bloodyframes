"""Turns Anton into data that scenes can use: outlines, and signed distances for the wet letters.

uv run --no-project --with fonttools --with pillow --with numpy --with scipy make_letters.py Anton-Regular.ttf ../anton.js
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


lines = [
    "// Made by fonts/make_letters.py from Anton (SIL Open Font License 1.1, see fonts/Anton-OFL.txt). This data keeps that licence.",
    f"export const unitsPerEm = {font['head'].unitsPerEm}, capHeight = {capital}, cells = {{ cap: {CAP}, pad: {PAD}, reach: {REACH}, levels: {LEVELS} }}",
    f"export const code = {CODE!r}",
    "// character: [advance, outline]",
    "export const plain = {",
]
for c in PLAIN:
    pen = SVGPathPen(glyphs, ntos=lambda v: str(round(v)))
    glyphs[names[ord(c)]].draw(pen)
    lines.append(f"  {c!r}: [{glyphs[names[ord(c)]].width}, '{pen.getCommands()}'],")
lines += ["}", "export const kern = {" + ", ".join(f"{k!r}: {v}" for k, v in sorted(kerning().items())) + "}", "// character: [cells across, distances]", "export const wet = {"]
for c in WET:
    wide, text = distances(c)
    lines.append(f"  {c!r}: [{wide}, {text!r}],")
lines.append("}\n")
open(OUT, "w", encoding="utf-8", newline="\n").write("\n".join(lines))
