# Parity with fframes

Compared with fframes 1.5.0 (`71b9259`). A box is ticked when it works and has a test or was looked at.

**Drawing**
- [x] SVG shapes, paths, strokes, markers
- [x] Gradients, patterns, clips, masks, opacity groups, blend modes, filters
- [x] Pictures: png, jpeg, webp, gif, svg
- [x] Fonts by family and weight, fallback, right-to-left text, line breaking, text on a path
- [ ] Colour emoji (drawn in one colour)
- [x] Shader layers, from Shadertoy or Skia source
- [x] 3D scenes with lights, shadows, models and text, on graphics cards with OpenGL 3.3 (fframes also draws them without one)
- [x] Lottie, without effects and expressions

**Composing**
- [x] Live JSX files (fframes: the `svgr!` macro)
- [x] Scenes in compiled code (fframes: Rust; here Blood), with text, movement, footage, sound, shaders and transitions
- [ ] Captions, Lottie and 3D in scenes written in Blood (JSX has them)
- [x] Animation, easing, springs, timelines, scenes, transitions
- [x] Captions from WebVTT, SRT, Whisper and timed words, in four modes

**Media**
- [x] MP4, MOV, MKV, WebM, GIF, WebP and pictures; H.264, H.265, AV1, VP9, ProRes; transparent films
- [x] Sound: tracks, fades, ducking, effects, loudness
- [x] Spectrum and waveform for pictures that follow the sound
- [x] Video clips inside videos: cut, sped up, looped, backwards

**Tools**
- [x] Live preview window on Windows
- [x] Preview in the browser, for every system (tried in Chrome on Windows)
- [x] Project starter, stills, strips, timeline, inspection
- [x] Agent skill (`skills/bloodyframes`)

**Platforms**
- [x] Windows
- [x] Linux (x86_64), without the preview window
- [ ] macOS: the settings are there, nobody has built it yet

**The graphics card**
- [x] Encoding, and drawing plain shapes, strokes and text on NVIDIA cards
- [ ] Gradients, pictures, layers and filters on the card (the processor draws them)
