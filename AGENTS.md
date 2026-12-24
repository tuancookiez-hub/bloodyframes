# bloodyframes, for coding agents

**Your user wants a video:** read [skills/bloodyframes/SKILL.md](skills/bloodyframes/SKILL.md) and follow it. The short version:

1. Is there a `bf.exe` (Windows) or `bf` (Linux) here? If not, build it as [Install](README.md#install) says. Ask before you install programs.
2. `./bf.exe new ../films/my-film` makes a small film that runs. Keep films outside this folder: `blood build` compiles every
   `.blood` file in it. Write the scene in `../films/my-film/scene.blood`, with
   [the reference](skills/bloodyframes/references/api.md) open. Do not guess names.
3. Look at what you made: `./bf.exe strip ../films/my-film --out ../films/sheet.png`, then open the picture. `./bf.exe inspect ../films/my-film` finds mistakes.
4. Go through "Before calling it done" in the skill. This list does not replace it.
5. `./bf.exe render ../films/my-film ../films/my-film.mp4`, and tell your user where the file is.

`./bf.exe help` lists all commands. `inspect`, `audio`, `onion` and `still` with `--ids` also answer in JSON with `--json`.

**Your user wants to change bloodyframes itself:** read on.

# Working on the program

`bf` turns a scene, written in Blood, into a film. The engine is Blood too, with C for the graphics card, OpenGL and the preview window.
It is a rewrite of [fframes](https://github.com/dmtrKovalenko/fframes); [PARITY.md](PARITY.md) says what is still missing.

## Commands

```sh
blood check              # names and types, in seconds: after every edit
blood test               # all tests, up to a minute
blood test 'NAME'        # one of them
blood build -o bf.exe    # the program (-o bf on Linux)
```

They need the Blood version in `package.lock` on the PATH, with Clang and, on Windows, the Visual Studio Build Tools ([Install](README.md#install)).

After changing one of these, run its script and commit what it writes:

| Changed | Run | Written |
|---|---|---|
| `kit/`, `web/` | `python tools/embed.py` | `scene/kit_text.blood`, `web/page.blood` |
| `gpu/gpu_kernel.c`, `gpu/gpu_filter_kernel.c`, `gpu/gpu_blend.h` | `python tools/kernel.py [clang]` | `gpu/*_ptx.h` |
| `examples/brand/icon.blood` | `uv run --no-project --with pillow tools/icon.py bf.exe`, then `embed.py` | `preview/icon.res`, `docs/assets/icon.png`, `web/index.html` |

Never edit the written files by hand.

## The way of a frame

1. `scene/build.blood` compiles the scene with the files of `kit/` into a small library. `scene/scene_run.c` loads it and asks it for frame `n`.
2. The scene answers with SVG. `paint/tree.blood` reads it, and `paint/svg_draw.blood` records shapes on a `Painter`.
3. `Painter.flush` draws them on the processor, `gpu/gpu.blood` on an NVIDIA card. Shaders, 3D and Lottie come in as pictures or SVG.
4. `export/export.blood` lets several workers draw and feeds one encoder in order. That is `gpu/gpu_encode.c` when the card can encode: frames
   then stay on it, and `export/mp4.blood` writes what comes out. Otherwise it is an FFmpeg. `preview/` and `web/` show frames instead.

A command starts in `main.blood` and lives in `cli/`. The table under [Developing](README.md#developing) says what each folder holds.

## Rules

- **One namespace.** Everything outside `kit/` and `examples/` is `namespace bloodyframes`, whatever its folder. Names must differ across all
  files, so give private helpers the name of their part: `lottie_...`, `look_...`. `kit/` is what scenes see: `bf`, and `bf3` for 3D.
- **The processor is the reference.** `paint/` defines how things look, and the card has to match it. Change both, and compare with
  `bf still NAME 2s a.png` and the same with `--draw card`.
- **A frame depends only on its number.** Workers draw out of order. What they share needs a lock.
- **The card may fail at any time.** The processor then draws that frame, and the film goes on.
- **Mistakes in a scene are told with file, line and what to write instead,** see `scene/told.blood`. A scene must not be able to stop the program.
- **Speed is measured, not guessed.** Report processor time and memory beside seconds, as the middle of several runs in turns.
- Tests sit beside what they test, in files that end in `tests.blood`.
- Comments say what the code cannot. Short, plain English, no history.

## Before you finish

- [ ] `blood test` passes, and `blood build` works.
- [ ] After a change that should not alter pictures: stills and a short `--encoder x264` film are the same, byte for byte, as before.
- [ ] After one that should: you have looked at the pictures.
- [ ] Something new for users is in `cli/help.blood`, `skills/bloodyframes/references/api.md`, `README.md` and `PARITY.md`.
- [ ] No local paths and no measured number that was not measured.
