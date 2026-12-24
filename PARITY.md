# Parity with fframes

Compared with fframes 1.5.0 (`71b9259`). A box is ticked when it works and has a test or was looked at.

**Drawing**
- [x] SVG shapes, paths, strokes, markers
- [x] Gradients, patterns, clips, masks, opacity groups, blend modes, filters
- [x] Pictures: png, jpeg, webp, gif, svg
- [x] Fonts by family and weight, fallback, right-to-left text, line breaking, text on a path
- [x] Colour emoji, from fonts with `COLR` colours such as Segoe UI Emoji
- [x] Shader layers, from Shadertoy or Skia source, on graphics cards with OpenGL 3.3
- [ ] Shaders without a graphics card (fframes can)
- [x] 3D scenes with lights, shadows, models and text, on graphics cards with OpenGL 3.3
- [ ] 3D without a graphics card (fframes can)
- [x] Lottie, without effects and expressions

**Composing**
- [x] Scenes in Blood, as fframes has them in Rust: `bf.svg"..."` for the `svgr!` macro, with values, lists and pictures in it
- [x] Numbers, colours, transforms, lists and your own structs that move; easings, springs, steps, loops
- [x] Films of several scenes: fade, slide, wipe, overlaps, transitions of your own, something around all scenes
- [x] Lengths taken from sound, footage or Lottie files
- [x] Measured text: width, cut to fit, broken into lines, paragraphs
- [x] Captions from WebVTT, SRT, Whisper and timed words, in four modes, with a drawing of your own for each word
- [x] Mistakes told with file and line

**Media**
- [x] MP4, MOV, MKV, WebM, GIF, WebP and pictures; H.264, H.265, AV1, VP9, ProRes; transparent films
- [x] Sound: tracks of the film and of scenes, fades, ducking, effects, loudness, a limiter
- [x] Spectrum and waveform for pictures that follow the sound
- [x] Video clips inside videos: cut, slowed down, sped up, looped, backwards

**Tools**
- [x] Live preview window on Windows, which compiles the scene again after each save
- [x] Preview in the browser, for every system (tried in Chrome on Windows)
- [x] Project starter, stills, strips, timeline, inspection
- [ ] Loudness report, and the sound of one moment or alone in a file (`audio`)
- [ ] Close-ups with names of elements, a movement in one picture (`onion`), a search for sudden changes (`inspect --pops`)
- [ ] Comments in the preview, and the editor in the browser
- [x] Agent skill (`skills/bloodyframes`)

**Platforms**
- [x] Windows
- [x] Linux (x86_64), without the preview window
- [ ] macOS: the settings are there, nobody has built it yet

**The graphics card**
- [x] Encoding, and drawing whole frames on NVIDIA cards: shapes, text, gradients, pictures, footage, groups, clips, masks, blend modes
- [x] SVG and CSS filters on the card
- [ ] Drawing on cards that are not NVIDIA's (fframes uses Vulkan)

**Checking a film**
- [x] Close-ups with names of elements, a movement in one picture (`onion`), a search for sudden changes (`inspect --pops`)
- [x] Loudness report, a picture of the wave, and the sound of a film, a part or a moment as a file (`audio`)
