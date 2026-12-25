---
name: bloodyframes
description: Use when making or changing a video with bloodyframes. Scenes are written in Blood.
---

# Making videos with bloodyframes

A film is a folder with a `scene.blood`. It has a function that gets a frame and returns its picture as SVG. `bf` compiles the scene when it
has changed, draws every frame and makes the film. You need no Blood beforehand:
[the reference](references/api.md) has the few facts of the language and everything a scene can use.

Scenes in JSX, from older versions, no longer run. Write them again as `scene.blood`.

## Before the first film

```sh
bf help             # the program
blood --version     # the compiler, which bf runs for each changed scene
ffmpeg -version     # reads and writes sound and video
```

`bf` stands for the program. When it is not on the PATH, write the path to it instead, such as `./bf.exe`. When there is none yet, build it as the
README's [Install](https://github.com/tuancookiez-hub/bloodyframes#install) says. The other two have to be on the PATH, or give FFmpeg's place in `FFMPEG`.

## Order of work

1. **Settle** the length, the size and the times things happen. With a voice or music, those times come from the sound.
2. **Start:** `bf new my-film` makes a folder with a small scene that runs. Put fonts, pictures, sounds and clips in `my-film/media`.
   Scenes name them without the folder: `href='logo.png'`. Keep films outside a copy of the bloodyframes
   repository: building the program compiles every scene in it.
   The folder `.bloodyframes` that appears is what `bf` compiled. It can be deleted at any time.
3. **Read [the reference](references/api.md),** first "The language in two minutes", then the parts you need. Do not guess names.
4. **Write one scene, look at it, fix it,** then write the next. Compiling after a change takes a few seconds; looking again at the same scene takes none.
5. **Tell the user to run** `bf preview my-film`. It follows every save. Or start it yourself and read [their comments](#comments-from-the-preview).
6. **Check** with the list below, then `bf render my-film film.mp4`.

```sh
bf new my-film
bf still my-film 1.5s shot.png                 # one moment
bf strip my-film 0s..2s --count 12 --out sheet.png    # movement, on one sheet
bf inspect my-film                             # mistakes
bf render my-film film.mp4
```

`bf new my-film --template story --size 1080x1920` starts with several scenes, captions and music instead.
One scene, several films: `bf.option("title", "Take one")` in the scene, `--with title="Take two"` for any command.

Open the pictures and look at them. A still shows whether a moment is right. A strip shows jumps, things that arrive late, and two things
moving at once. In a film with scenes, `Intro@1.5s` is a moment of one and `Intro` is all of it.

## A scene file

```blood
namespace scene

const HEAD: bf.Font = bf.Font { size: 140.0, weight: 700 }

pub fn film() -> bf.Film {
    bf.Film { width: 1920, height: 1080, fps: 30, seconds: 4.0, background: "#0a0a0a" }
}

pub fn draw(f: bf.Frame) -> bf.Svg needs { bf.Renderer } {
    let rise = f.move_to(0.2, 0.9, 60.0, 0.0, .EaseOut)
    let line = f.move_to(0.6, 1.2, 0.0, HEAD.width("Hello"), .EaseOut)
    bf.svg"""
    <g transform="translate(160 $rise)" opacity="${f.move_to(0.2, 0.6, 0.0, 1.0)}">
        <text y="540" $HEAD fill="#fff">Hello</text>
    </g>
    <rect x="160" y="580" width="$line" height="12" fill="#dc1f3a"/>
    ${[dot(f, n) for n in 0..5]}
    """
}

/// One of five dots that arrive one after another.
fn dot(f: bf.Frame, n: u64) -> bf.Svg {
    let at = 1.0 + n.to_f64() * 0.1
    bf.svg"<circle cx='${180 + n * 60}' cy='700' r='${f.move_to(at, at + 0.4, 0.0, 20.0, .EaseOut)}' fill='#dc1f3a'/>"
}
```

More to copy from is in [`examples`](https://github.com/tuancookiez-hub/bloodyframes/tree/main/examples): `hello`, `dots` (a spring, measured text), `scenes` (transitions), `text`, `media` (sound and clips), `captions`, `lottie`,
`shaders` and `three` (3D).

## Rules

- **Only the frame counts.** Frames are drawn at the same time and out of order. Nothing stays from one to the next, and chance comes from
  `bf.random_of("star $n")`.
- **Fonts:** put the file in `media` and use its family name; Google Fonts has free ones. A font of this computer works too, and is fine when only the
  finished film is passed on. `bf inspect` warns when a font is missing.
- **Sound:** when the user said nothing about it, a silent film is fine. Tell them that it is silent.
- **Text does not wrap.** Break it with `font.paragraph`, shorten it with `font.fit`, or measure it with `font.width`.
- **Close every tag:** `<rect .../>`, with its slash.
- **An `id` must be the only one in the picture.** Use `bf.unique_id("name")` in anything drawn twice, and different names in two scenes that
  meet in a transition.
- **Time from the sound.** Get word times from the voice file, and use the same numbers for the picture and the sound effects.
- **Music sets the cuts.** `bf beats music.mp3` tells the tempo and the bars. `bf.beats` gives scenes the length of whole bars, and `f.beat(file).pulse()` moves
  things on the beat. Ask the user whether it feels right: you cannot hear it.
- **Footage:** `bf.Grade` changes its light and colours, or uses a `.cube` file. For clips recorded at 29.97 set `ntsc: true` in the film.
- **Pixels are for shaders.** Draw shapes with SVG; textures, liquids and noise with a shader.
- **Glass is one line.** `bf.Glass` for frosted panes and magnifiers; `uBackdrop` in a shader of your own for everything else that changes the picture below.

## Mistakes

A message has the file, the line and mostly what to write instead. Mend the first one and run it again. The table "Traps" in the reference has
the usual ones. If a picture is empty, `bf svg my-film 1.5s` shows what the scene wrote, and `bf.say("x is $x")` prints a value.

## Comments from the preview

The user can write on the film itself. A right click on the picture opens a field there, dragging with the right button draws first, with Shift a
box, and Enter sends. To work from that:

1. **Start the preview yourself,** in the background, with its output in a file or a pipe you can read while it runs:
   `bf preview my-film --json > comments.jsonl` opens a window (Windows). With `--web` it is an editor in the browser, on every system, and its
   address is the first line of standard error. Tell the user that a right click writes to you.
2. **Read lines until the program ends.** Each line is one comment, printed the moment it was sent. No line means that nothing was said yet. When
   the program ends, the user has closed the window.
3. **Take the comments in the order they come.** `frame` counts from 0, and `scenes` names the scene and the frame within it. When there is an
   `image_path`, open that picture first: it is the frame with what the user drew. With an empty `text`, the drawing is the comment.
4. **Change the scene and save.** The open preview shows it; do not start it again. In the browser the user can change the scene's text too, so
   read the file again before you write to it. Then look at the frame yourself: `bf still my-film 126 shot.png`.
5. **Say what you did,** with the number in `id`. The user sees the same number.

After a change of length, an older `frame` can show something else. Go by the scene and the picture then.
[The reference](references/api.md#comments) lists the fields.

## Before calling it done

`inspect` finds crashes, missing pictures, sounds, fonts and characters, unknown colours, tags and attributes, wrong shaders, text that an edge cuts or
that never comes into the picture, and times when nothing is seen. `still` and `strip` tell the same of the frames they show.
None of them says anything about things on top of each other. `bf still NAME TIME out.png --ids` tells what elements are called, and
`--around ID --zoom 4` looks at one closely. In `bf onion NAME 1s..2s` the dots are evenly apart in time: close together is slow.

- [ ] `bf inspect` reports 0 errors, and you know why for each warning.
- [ ] `bf inspect my-film --pops`: nothing jumps that should not. Words that switch on purpose are reported too.
- [ ] With sound, `bf audio my-film`: about -14 LUFS for the web, true peak -1 or less, silence only where it is meant.
- [ ] `bf timeline` shows the scenes and the length you meant.
- [ ] A strip of the whole film, and one of each scene, or in one long shot of each change: nothing jumps, nothing is empty that should not be.
- [ ] Stills of the first and last frame of each scene or part, and of the middle of each change.
- [ ] Every line of text at full size: the right font, not cut, not covered, readable, and on screen long enough to read aloud.
- [ ] After `render`: the file is there and as long as it should be. You cannot hear it, so ask the user to listen.

Tell the user where the film is, how long it is, and what you could not check.

## Making it look good

- **Prefer one continuous shot to a row of slides.** Let something survive every change: a cursor falls and becomes a drop, a word melts into
  the next, the camera flies into a letter and the next scene is inside it. Check neighbouring frames wherever one drawing takes over from another.
- One idea at a time. Give the eye a single thing to follow, and let it rest before the next.
- Start with `.EaseOut` or a spring. `.Linear` is for things that never stop, such as a turning disc.
- Stagger lists by 0.05 to 0.15 s. Most entrances take 0.3 to 0.8 s, and exits half of that.
- Titles need about 0.3 s for each word after they arrive.
- In an upright film keep text away from the top 12% and the bottom 20%, where apps put their buttons.
- Choose two or three colours and one or two fonts, and keep to them.
- Mix music 12 to 18 dB under a voice: `gain_db: -14.0, duck: true`, and `voice: true` on the voice.
