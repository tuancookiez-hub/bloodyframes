"""Draws the icon again from examples/brand/icon.blood: preview/icon.res, docs/assets/icon.png and the one in web/index.html.
Run tools/embed.py afterwards.

uv run --no-project --with pillow tools/icon.py bf.exe
Run it from the repository folder, with the Blood compiler on PATH.
"""
import base64
import io
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

# size: the frame of the scene it is made from
SIZES = {16: 2, 20: 2, 24: 2, 32: 2, 40: 1, 48: 1, 64: 1, 128: 0, 256: 0}


def main():
    bf = str(Path(sys.argv[1]).resolve())
    with tempfile.TemporaryDirectory() as folder:
        frames = []
        for n in range(3):
            out = Path(folder) / f"{n}.png"
            subprocess.run([bf, "still", "examples/brand/icon.blood", str(n), str(out)], check=True, capture_output=True)
            with Image.open(out) as im:
                frames.append(im.convert("RGBA"))
    images = {}
    for size, n in SIZES.items():
        data = io.BytesIO()
        frames[n].resize((size, size), Image.Resampling.LANCZOS).save(data, "PNG", optimize=True)
        images[size] = data.getvalue()
    Path("docs/assets/icon.png").write_bytes(images[256])

    page = Path("web/index.html")
    link = f'<link rel="icon" href="data:image/png;base64,{base64.b64encode(images[32]).decode()}">'
    page.write_text(re.sub(r'<link rel="icon" [^>]*>', link, page.read_text(encoding="utf-8")), encoding="utf-8", newline="\n")

    # What a resource compiler makes of an icon: each picture (kind 3), then the list of them (kind 14), which Windows shows by number 1.
    listed = struct.pack("<3H", 0, 1, len(images))
    out = resource(0, 0, b"", 0)
    for n, (size, data) in enumerate(images.items(), 1):
        out += resource(3, n, data)
        listed += struct.pack("<4B2HIH", size % 256, size % 256, 0, 0, 1, 32, len(data), n)
    Path("preview/icon.res").write_bytes(out + resource(14, 1, listed))


def resource(kind, number, data, language=1033):
    head = struct.pack("<2I4HI2H2I", len(data), 32, 0xFFFF, kind, 0xFFFF, number, 0, 0x1010 if kind else 0, language, 0, 0)
    return head + data + bytes(-len(data) % 4)


main()
