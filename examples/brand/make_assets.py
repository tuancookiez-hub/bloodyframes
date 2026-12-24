"""Draws every picture and film of the README again, from the scenes in this folder, into docs/assets.

uv run --no-project --with pillow examples/brand/make_assets.py bf.exe [NAME ...]
Run it from the repository folder, with the Blood compiler on PATH. Without names it makes everything. `features` shows a film,
which needs ffmpeg on PATH.
"""
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

HERE, OUT = Path("examples/brand"), Path("docs/assets")
# scene: (frames, the frame of the still or None). Every scene runs at 20 frames per second.
SCENES = {
    "banner": (160, 118), "banner-mobile": (160, 118), "explainer": (600, 65), "explainer-mobile": (600, 65), "ball": (60, 8),
    "features": (80, 42), "features-mobile": (80, 42), "speed": (1, 0), "speed-mobile": (1, 0), "how": (60, 8), "how-mobile": (60, 8),
    "tools": (1, 0), "tools-mobile": (1, 0),
}
SHADED = {"features", "features-mobile", "tools", "tools-mobile"}  # these need all colours
TOOLS = {"tools", "tools-mobile"}


def palette():
    """The inks of blood.blood and the steps between those that touch. Few colours keep lossless films small and sharp."""
    ground, blood, light, dark, glint = "0a0a0a", "dc1f3a", "ff4258", "7a0f20", "ffe3dc"
    text, quiet, line, sand, panel, hatch = "e3e1dd", "a8a195", "686868", "d1bc8c", "161412", "3a3937"
    pairs = [(ground, blood, 6), (blood, light, 3), (blood, dark, 4), (ground, dark, 3), (blood, glint, 4), (ground, text, 8),
             (ground, quiet, 6), (ground, line, 4), (panel, sand, 4), (ground, light, 4), (ground, hatch, 3), (panel, text, 3)]
    colors = []
    for a, b, steps in pairs:
        a, b = bytes.fromhex(a), bytes.fromhex(b)
        for n in range(steps + 1):
            c = tuple(round(x + (y - x) * n / steps) for x, y in zip(a, b))
            if c not in colors:
                colors.append(c)
    im = Image.new("P", (1, 1))
    im.putpalette([v for c in colors for v in c] + list(colors[0]) * (256 - len(colors)))
    return im


INKS = palette()


def draw(bf, scene, frame, folder):
    out = Path(folder) / f"{frame}.png"
    done = subprocess.run([bf, "still", str(HERE / f"{scene}.blood"), str(frame), str(out)], capture_output=True, text=True)
    if done.returncode or not out.exists():
        sys.exit(f"{scene}, frame {frame}: {done.stderr}")
    with Image.open(out) as im:
        im = im.convert("RGB")
        return im if scene in SHADED else im.quantize(palette=INKS, dither=Image.Dither.NONE)


def main():
    bf, names = str(Path(sys.argv[1]).resolve()), sys.argv[2:] or list(SCENES)
    OUT.mkdir(parents=True, exist_ok=True)
    if TOOLS & set(names):
        film, media = "examples/brand/check.blood", "examples/brand/media/"
        for made in (["still", film, "1s", media + "tool-ids.png", "--ids"], ["onion", film, "0s..2s", "--count", "9", "--out", media + "tool-onion.png"],
                     ["audio", film, "--waveform", media + "tool-wave.png", "--width", "800"]):
            subprocess.run([bf, *made], check=True)
    if (SHADED - TOOLS) & set(names):
        made = ["examples/brand/runner.blood", "examples/brand/media/runner.mp4", "--encoder", "x264", "--draw", "processor", "--crf", "14"]
        subprocess.run([bf, "render", *made], check=True)
    for name in names:
        count, still = SCENES[name]
        with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(3) as pool:
            # The first frame compiles the scene, the others find it ready.
            frames = [draw(bf, name, 0, folder), *pool.map(lambda n: draw(bf, name, n, folder), range(1, count))]
        if still is not None:
            frames[still].save(OUT / f"{name}.png", optimize=True)
        if count > 1:
            frames = [im.convert("RGB") for im in frames]
            frames[0].save(OUT / f"{name}.webp", save_all=True, append_images=frames[1:], duration=50, loop=0, lossless=name not in SHADED, quality=86 if name in SHADED else 70, method=4)
        for made in sorted(OUT.glob(f"{name}.*")):
            print(made.as_posix(), f"{made.stat().st_size / 1e6:.2f} MB")


main()
