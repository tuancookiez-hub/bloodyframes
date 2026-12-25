# Parity with fframes

Compared with fframes 1.5.0 (`71b9259`). A box is ticked when it works, and has a test or was looked at, on Windows. What is open says why.
The list goes by what fframes can do. What bloodyframes has beyond that is at the end.

**Composing: film, scenes, time, movement, text**
- [x] Size and frame rate of the film
- [x] Background colour, also transparent
- [x] Length in seconds or frames
- [x] Length from the scenes or from the sound
- [x] Length from a sound or film file, added and subtracted
- [x] Scenes one after another, with data of their own
- [x] Sound that belongs to a scene and moves with it
- [x] Scenes that overlap the one before, the one after or both
- [x] Facts about a scene: number, first and last frame, length, how many there are
- [x] Something around all scenes
- [x] A scene shown inside another picture at its own time
- [x] Frame number and time in the scene and in the film
- [x] Asking whether somebody watches the preview or the film is being made (`f.preview`)
- [x] Moving a number between keyframes, with holds, gaps and early ends
- [x] Movement that starts again
- [x] Movement with values known only while it runs
- [x] Easings: linear, in, out, in and out, any CSS curve
- [x] Springs with mass, stiffness and damping, which end by themselves
- [x] Moving colours
- [x] Moving transforms: place, turn around a point, scale, skew
- [x] Moving two, three or four numbers together
- [x] Moving types of your own
- [x] Colours from hex, rgb, rgba, with another alpha, and the usual constants
- [x] Measuring how wide a text is
- [x] Breaking text into lines, aligned, with line height
- [x] Height of the broken text
- [x] Cutting text to fit, with an ellipsis, a sign of your own or nothing
- [x] Choosing a font by family, size, weight, italic, oblique, width

**Drawing: SVG and text**
- [x] Shapes, paths, arcs, rounded corners, nested `svg`, `symbol`, `use`, `switch`, `a`
- [x] Strokes: width, caps, joins, miter limit, dashes with offset
- [x] Line join `miter-clip`
- [x] Linear and radial gradients with stops, spread, units, transform and `href`
- [x] Patterns, also with a `viewBox`
- [x] Markers at the start, the middle and the end of lines
- [x] Clip paths, nested and with rules
- [x] Masks by brightness and by alpha
- [x] Opacity of groups, `isolation`, `paint-order`, `visibility`, `display`
- [x] All 16 blend modes
- [x] Filters: blur, offset, flood, blend, composite, merge, drop shadow
- [x] Filters: colour matrix, colour curves, grow and shrink
- [x] Filters: turbulence, displacement, convolution, tiles, images, diffuse and specular light
- [x] Filter functions such as `blur()` and `drop-shadow()`
- [x] Pictures inside the drawing, with fitting, slicing and pixelated scaling
- [x] `style` attributes
- [x] Text with `tspan`, position lists, `rotate`, anchors, baselines, `textLength`
- [x] Text along a path
- [x] Lines under, over and through words, letter and word spacing
- [x] Kerning, ligatures, right-to-left and Arabic writing
- [x] Text written from top to bottom, Chinese and Japanese upright
- [x] Narrow and wide letters (`font-stretch`)
- [x] Axes and features of a font by their names
- [x] Small capitals
- [x] Kerning off, optical size off
- [x] `tref`, text taken from another element
- [x] Emoji and coloured letters from `COLR` tables and Apple's font
- [x] Coloured letters kept as bitmaps (Noto Color Emoji) or SVG inside the font
- [x] Fonts from files: ttf, otf, ttc, otc, variable ones, PostScript outlines
- [x] Fonts of the system, and another font for letters that are missing
- [x] Mistakes in tags, attributes, colours and fonts are told with their line, in the preview and before an export too

**Pictures, clips and files**
- [x] Pictures from the media folder: PNG and JPEG
- [x] Size of a picture
- [x] Photos are shown upright, by what the camera wrote into them (EXIF)
- [ ] The rest of what a camera wrote, such as date and lens, for a scene to read
- [x] Pictures made of pixels by the scene itself
- [x] Film clips: a part of a file, from any moment of the scene
- [x] Clips faster, slower, backwards and in a loop
- [x] The length of a clip as the length of its scene
- [x] One frame of a film that stands still
- [x] Clips read at the size they are shown
- [x] Clips that are see-through
- [x] Colours of clips by their own matrix and range, square pixels
- [x] Sound inside film files
- [x] Kinds of sound and film files
- [x] Clips decoded on NVIDIA cards
- [ ] Clips decoded on other hardware: Vulkan, VideoToolbox, VAAPI, D3D11, DXVA2, Quick Sync, MediaCodec: the processor decodes them there
- [ ] Files read while the film runs, with a list of what was left out: any file is found when it is asked for; a file of a kind nobody can read is not listed
- [ ] Data from the web or from other programs: text and JSON files of the media folder can be read; a scene cannot ask the web, and a script has to fetch the file first

**Sound**
- [x] Sound files at any time of the film or scene, to a time or to their end
- [x] Times taken from the length of another file, added and subtracted
- [x] Level in decibels or as a factor
- [x] Left and right
- [x] Fades in and out with four curves
- [x] Starting inside the file
- [x] Music that goes down under a voice, with all five settings
- [x] Faster and slower, with the pitch
- [x] Bringing a file to a loudness (LUFS)
- [x] High pass and low pass, with Q
- [x] Shelves and a bell
- [x] Compressor with all six settings
- [x] Stereo width, and a mono file made wide
- [x] Several effects in an order of your own
- [x] Exact mix: sample-true starts, good resampling, no clicks at cuts, a limiter at -1 dB
- [x] Setting the master: overall level, limiter ceiling, look-ahead, release or no limiter, no de-click
- [x] Loudness of each pitch for pictures that follow the sound: size, window, smoothing
- [x] Putting the low pitches in the middle of the picture: three lines in a scene, they are in the reference
- [x] The samples of a sound, its length and rate
- [x] The samples of the left and right side apart

**Captions**
- [x] WebVTT files, with names, notes, places and styles in them
- [x] Timed words in JSON
- [x] The words said now, looked up in a scene
- [x] Captions drawn by themselves in four ways, with colours, outline, box and underline
- [x] Your own drawing for each word or for the one being said
- [x] Where each word is, its state, its progress, notes from the file, cutting and masking to it
- [x] Phrases and words made in the scene
- [x] Mistakes in caption files told with their place
- [x] Captions written out as JSON

**The film as a file**
- [x] MP4, MOV, MKV and WebM by the ending of the file
- [x] Every other container that FFmpeg writes, by its ending
- [x] H.264, H.265, AV1, VP9, ProRes, FFV1
- [x] Any other encoder of FFmpeg by its name
- [x] Bitrate, or quality with a preset
- [x] Any setting of the encoder, such as `tune`, `maxrate` or `profile`
- [x] Pixel format: 4:4:4, 4:2:2, 10 bit
- [x] Colours by BT.709 for HD, by BT.601 below
- [x] Distance between keyframes
- [x] Limits for the quantiser and the bitrate
- [x] Sample rate, bitrate and codec of the sound in a film
- [x] A mark for the codec, such as `hvc1`
- [x] See-through films
- [x] A part of the film with its sound
- [x] A larger or smaller film
- [x] Another frame rate than the film's own
- [x] A folder for temporary files
- [x] Several parts drawn and encoded at once
- [x] Encoding on NVIDIA cards
- [ ] Encoding on AMD and Intel cards: written, but nobody has run it on such a card
- [x] Encoding on Apple's hardware (VideoToolbox): seen working on GitHub's Mac
- [ ] Encoding with Vulkan Video: the makers' own encoders take its place
- [ ] Frames that go from drawing to the encoder without leaving the card, with their shaders and 3D: on NVIDIA cards only
- [x] Drawing on the processor
- [x] Drawing on NVIDIA cards
- [ ] Drawing on AMD and Intel cards: written for Vulkan and tried on an NVIDIA card only
- [ ] Drawing on Apple's cards (Metal): Macs draw on the processor
- [x] Choosing where to draw for a single run

**Shaders**
- [x] Shaders in Skia's language
- [x] Shaders pasted from Shadertoy
- [x] Numbers, vectors and colours handed to a shader
- [x] Pictures and film frames as input
- [x] A shader that changes what is already painted below it (`uBackdrop`): glass, lenses and ripples
- [x] Shaders without a graphics card
- [x] Testing a shader before a film is made
- [ ] Drawing with your own passes on the graphics card (`wgpu_layer`): only pixel shaders; no compute or vertex programs of one's own

**3D**
- [x] Scenes of nodes inside nodes, with names, found and changed later
- [x] Boxes, rounded boxes, spheres and domes, cylinders, cones, capsules, rings, tori, planes, floors, lathes, tubes, icosahedra
- [x] Flat shapes made thick, with holes and rounded edges
- [x] Words in 3D from a font
- [x] Each letter as a shape of its own, with its place
- [x] Triangles of your own, colours, smoothing, flat faces, merging, bounds
- [x] Bones and morph targets on shapes of your own
- [x] STL files
- [x] glTF models with materials, bones, morph targets, clips and lamps
- [x] Playing and blending the clips of a model, looped
- [x] Clips of keyframes written in the scene
- [x] Metal and rough materials, clear coat, glow, light of their own, see-through, matt, mirror
- [x] Textures from files, films and drawings, repeated and moved
- [x] Textures worked out by the scene point by point
- [x] Sun, lamps, spots, ambient and sky light; soft shadows of the sun
- [x] A studio or a panorama as surroundings
- [x] A mirroring floor
- [x] Particles, copies of one shape
- [x] Fog, depth of field, motion blur, bloom, three tone mappings, exposure
- [x] Cameras: perspective, orthographic, orbit, roll, shift, focus
- [x] Where a point in 3D is in the picture, and how large
- [x] Putting one 3D scene into another
- [x] Size of a part of the scene, of all that is in it
- [ ] Reading the pixels of a 3D picture in the scene: a scene never sees finished pixels
- [x] 3D without a graphics card, the same picture

**Lottie**
- [x] Lottie files played in a scene: start, speed, loop, place, size
- [x] One moment of a Lottie, its length and size
- [x] A Lottie made in the scene or from any file
- [x] Shapes, fills, strokes, gradients, trims, repeaters, masks, mattes, compositions, old files

**Preview window**
- [x] A window that plays the film with its sound, on Windows
- [ ] The same window on macOS and Linux: there the editor opens in the browser instead
- [x] Preview drawn on the graphics card, for films that need it (tried with an NVIDIA card)
- [x] The film follows a save while the window is open
- [x] Play, pause, one frame, one second, first and last frame, scene before and after
- [x] Keys 0 to 9 jump to that tenth of the film
- [x] Dragging through the film
- [x] Loop, full screen, no sound
- [x] Time line under the picture: ruler, scenes with names, small pictures, sound tracks with their waves
- [x] Frame under the pointer without going there
- [x] Making the time line larger, or hiding it
- [x] Starting at a time or scene, paused, without loop or sound
- [x] Comments: a right click writes, dragging draws, with Shift a box, Enter sends
- [x] Undo and redo of words and marks, deleting whole words
- [x] Comments as cards beside their frame, marked on the bar, `Copy all`
- [x] Each comment told at once as a line of JSON with frame, scenes, place and a marked picture, or in words in a terminal

**Editor in the browser**
- [x] An editor in the browser for any film
- [x] Following every change of the scene
- [x] Time line with scenes, small pictures, sound waves and a ruler, zoomed and moved
- [x] Play, seek, volume, full screen, scene before and after, with keys
- [x] A place that play goes back to (magnet)
- [x] List of the media with pictures, lengths, fonts, numbers of captions
- [x] How fast the preview plays
- [x] Previewing at a lower frame rate
- [x] A light look, or the one of the system
- [x] Remembering volume, place, zoom
- [ ] The film runs in the browser itself (WebAssembly): `bf` draws and the page shows it, so a film cannot be put on a web site as a program

**Commands**
- [x] `render`: the film, or a part of it
- [x] `render --draft`: half the size, encoded quicker and coarser
- [x] `--scale` for a larger or smaller picture
- [x] `frame`: a moment as a picture
- [x] Pictures of several moments at once
- [x] `--crop`, `--zoom` and `--ids`: close-ups, and the names of elements
- [x] Problems told along with a picture
- [x] `strip`: many frames on one sheet
- [x] `strip` of chosen moments, or of a part of the picture
- [x] `onion`: a movement in one picture
- [x] `svg`: a frame as SVG
- [x] `timeline`: size, length and scenes
- [x] `timeline` with every sound track
- [x] `inspect`: missing files and fonts, crashes, wrong numbers, text cut at the side
- [x] `inspect`: characters that no font has, times without content, text cut at any edge, text that is never seen
- [x] `inspect --fail-on`: when a script should stop
- [x] `inspect --pops`: what appears, vanishes or jumps
- [x] `audio`: loudness in whole and by scene, true peak, silence, a picture of the wave
- [x] `audio`: the mix as a WAV file
- [x] `audio`: that file with 32-bit numbers (`--float`)
- [x] `audio`: what plays at a moment, how loud, where in its file
- [x] Moments and ranges: frames, seconds, percent, scenes, moments in scenes
- [x] `--json` for every command that looks at a film or makes one, for mistakes, and for progress
- [x] A log for looking into trouble (`-v`)
- [x] Options of a film's own: `--with title="Take two"`
- [x] Export settings that belong to the film
- [ ] Making films from a program of one's own: another program can start `bf` and read its JSON; there is no library

**Starting**
- [x] A new project with one command
- [x] Choosing size, frame rate, title, or a template with several scenes for it
- [x] Installing with one command, on Windows: it gets what is missing and builds the program from source
- [ ] A ready-made download: a scene is compiled, so Blood, Clang and Microsoft's C++ tools would be needed even then
- [x] Quick rebuilds after a change
- [x] Example films to copy from

**Agents**
- [x] A skill for coding agents, with a reference of everything a scene can use
- [x] Rules for agents that work on the program itself
- [x] Comments on the film that reach the agent at once

**Systems**
- [x] Windows
- [ ] Linux: 64-bit Intel and AMD, tried under WSL2 only; no automatic check, and the preview opens in the browser
- [ ] Linux on ARM: never tried. Blood has a release for it, so it may only need the trying
- [ ] macOS: builds, passes its tests and makes films on a Mac of GitHub with Apple's processor. Nobody has used it on a desk; no preview window, nothing runs on Apple's graphics card, and Macs with Intel processors are left out because Blood has no release for them

**Beyond fframes**
- [x] The preview window compiles the scene again after each save and goes on from there; a mistake is shown with its line
- [x] The editor in the browser opens for any film with one switch
- [x] In that editor: changing the text of the scene
- [x] In that editor: comments
- [x] In that editor: making the film, or a part of it
- [x] In that editor: where a media file is used and which ones are missing
- [x] In that editor: picking an element of the picture to learn its name and place
- [x] Zooming into the picture while previewing, a still saved with a key, a marked part played in a loop
- [x] Fade, slide and wipe between scenes, ready to use
- [x] Codec, quality, encoder, frames at once and transparency chosen on the command line
- [x] Finding an encoder on the card that works here, and going on with the processor when none does
- [x] GIF with colours of its own, moving WebP, and numbered PNG pictures, by the ending of the file
- [x] Captions from SRT files and from Whisper
- [x] Lottie: texts, pictures, changed time, blend modes
- [x] Shaders from Shadertoy as they are: `texture()`, `while`, macros with arguments
- [x] How a shader reads a picture: sharp, smooth or with smaller copies, repeated or not
- [x] Pictures in WebP, GIF and SVG files
- [x] `<style>` rules and `class` in a scene's SVG
- [x] Models from OBJ files, and glTF with its parts in files of their own, moved textures and clear coat
- [x] `still --around NAME`: a close-up of an element by its name
- [x] `onion` draws the way of each element and says how far it goes
- [x] The sound of a film as .mp3, .m4a or .flac, and advice on its loudness
- [x] `inspect` checks shaders and tells an unknown tag, attribute, colour or font with its line and a likely word
- [x] A scene that never ends or takes too much memory is given up after 10 seconds or 2 GB, and the program lives on
- [x] A finer spectrum of a sound, up to 16384 samples
- [x] The tempo, beats, bars and strikes of a piece of music
- [x] Colour grading with sliders and `.cube` files, on the graphics card too

# What HyperFrames has

Compared with HyperFrames 0.10.72, by its commands and its catalogue. Only what differs from the list above.

- [x] Beats and strikes of music, also the bars
- [x] Colour grades for clips and photos
- [x] 23.976, 29.97 and 59.94 frames a second
- [ ] Ready-made parts: it has over 400, such as titles, charts, code and phone frames. Here there are the examples
- [ ] Transitions made of shaders: it has 14. Here there are fade, slide and wipe, and those you write
- [ ] Many films from one list: a script can call `render --with` once for each
- [ ] Two versions side by side, or measured against each other
- [ ] HDR
- [ ] Making voices, captions from speech, removing backgrounds, rendering in the cloud: left out on purpose, other programs do it
