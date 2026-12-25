# bloodyframes, for coding agents

**Your user wants a video:** read [skills/bloodyframes/SKILL.md](skills/bloodyframes/SKILL.md) and follow it. The short version:

1. Does `bf help` answer, or is there a `bf.exe` (Windows) or `bf` (macOS, Linux) here? If not, build it as [Install](README.md#install) says. Ask before you install programs.
2. `bf new ../films/my-film` makes a small film that runs. Keep films outside this folder: `blood build` compiles every
   `.blood` file in it. Write the scene in `../films/my-film/scene.blood`, with
   [the reference](skills/bloodyframes/references/api.md) open. Do not guess names.
3. Look at what you made: `bf strip ../films/my-film --out ../films/sheet.png`, then open the picture. `bf inspect ../films/my-film` finds mistakes.
4. Go through "Before calling it done" in the skill. This list does not replace it.
5. `bf render ../films/my-film ../films/my-film.mp4`, and tell your user where the file is.

`bf help` lists all commands. All of them but `preview` and `bench` answer in one line of JSON with `--json`, and a mistake is
`{"error", "file", "line"}` there. No server is needed.
`preview --json` prints what your user writes on the film, [one line for each comment](skills/bloodyframes/SKILL.md#comments-from-the-preview).

**Your user wants to change bloodyframes itself:** read on.

# Working on the program

`bf` turns a scene, written in Blood, into a film. The engine is Blood too, with C for the graphics card, OpenGL, the preview window, starting FFmpeg and loading scenes.
[PARITY.md](PARITY.md) compares it with [fframes](https://github.com/dmtrKovalenko/fframes), whose design it follows.

## Commands

```sh
blood pkg fetch          # the packages it uses: once, and after package.lock has changed
blood check              # names and types, in seconds: after every edit
blood test               # all tests, a minute or two
blood test 'NAME'        # one of them
blood build -o bf.exe    # the program (-o bf on Linux)
```

They need the Blood version that `package.blood` names on the PATH, with Clang and, on Windows, the Visual Studio Build Tools ([Install](README.md#install)).

After changing one of these, run its script and commit what it writes:

| Changed | Run | Written |
|---|---|---|
| `kit/`, `web/`, `shader/soft_kit.h` | `python tools/embed.py` | `scene/kit_text.blood`, `web/page.blood`, `shader/soft_text.blood` |
| `gpu/*.glsl`, `gpu/gpu_glsl.h`, `gpu/gpu_NAME_kernel.c` | `python tools/kernel.py [clang [glslc]]` with Clang and the Vulkan SDK | `gpu/*_ptx.h`, `gpu/gpu_spirv.h` |
| `examples/brand/icon.blood` | `uv run --no-project --with pillow tools/icon.py bf.exe`, then `embed.py` | `preview/icon.res`, `docs/assets/icon.png`, `web/index.html` |

Never edit the written files by hand.

## The way of a frame

1. `scene/build.blood` compiles the scene with the files of `kit/` into a small library. `scene/scene_run.c` loads it and asks it for frame `n`.
2. The scene answers with SVG. `paint/tree.blood` reads it, and `paint/svg_draw.blood` records shapes on a `Painter`.
   A shader that reads what is below it only gets its place there. At the end of recording `shader/below.blood` paints what it sees and draws it.
3. `Painter.flush` draws them on the processor, `gpu/gpu.blood` on the graphics card. The kernels there are written once and built twice:
   `gpu/gpu_cuda.c` runs them on NVIDIA's cards, `gpu/gpu_vulkan.c` on all others.
4. What is not SVG comes in as a picture. Clips are decoded on an NVIDIA card (`gpu/gpu_decode.c`, `media/card_clips.blood`) or by an FFmpeg
   (`media/clips.blood`). `shader/shade.c` and `three/three.c` draw with OpenGL, on the one thread that `opengl/gl.c` has for it, and on an NVIDIA
   card what they draw stays there. Without OpenGL, `shader/soft*.blood` turn a shader into C for the processor and `three/soft*.blood` draw the
   triangles. Lottie becomes SVG.
5. `export/export.blood` lets several workers draw and feeds one encoder in order. That is `gpu/gpu_encode.c` when an NVIDIA card can encode:
   frames then stay on it, and `export/mp4.blood` writes what comes out. Otherwise it is an FFmpeg, and `export/encoders.blood` knows how it
   reaches the encoders of other cards. `export/quality.blood` decides how good and how large a film becomes, and `export/trial.blood` lets
   FFmpeg make two black frames before a film with unusual settings is drawn. `preview/` and `web/` show frames instead: `desk_draw` in
   `preview/preview.blood` lets the processor begin and hands a frame that takes too long to the card.

A command starts in `main.blood` and lives in `cli/`. The table under [Developing](README.md#developing) says what each folder holds.

## Rules

- **One namespace.** Everything outside `kit/` and `examples/` is `namespace bloodyframes`, whatever its folder. Names must differ across all
  files, so give private helpers the name of their part: `lottie_...`, `look_...`. `kit/` is what scenes see: `bf`, and `bf3` for 3D.
- **The processor is the reference.** `paint/` defines how things look, and the card has to match it. Change both, and compare with
  `bf still NAME 2s a.png` and the same with `--draw card`, once with `BF_CARD=cuda` and once with `BF_CARD=vulkan` in the environment.
- **Shaders and 3D are drawn in two ways,** with OpenGL and by the processor. A change to one has to be made in both: run the tests once more with
  `BF_NO_OPENGL=1` in the environment.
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
