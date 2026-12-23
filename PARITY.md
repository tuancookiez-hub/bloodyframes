# Parity with fframes

Compared with fframes 1.5.0 (`71b9259`). A box is ticked only when it works and has a test or a compared picture.

**Drawing**
- [x] Solid circles, processor and GPU
- [x] TrueType text, left to right, one font
- [ ] All SVG shapes, paths and strokes
- [ ] Gradients, patterns, clips, masks, opacity groups, filters
- [ ] Images
- [ ] Font fallback, shaping, text layout
- [ ] Shader layers
- [ ] 3D scenes
- [ ] Lottie

**Composing**
- [x] A scene format to write videos in: live JSX files (fframes: the `svgr!` macro)
- [ ] Animation, easing, timelines, scenes, transitions
- [ ] Captions and subtitle files

**Media**
- [x] H.264 MP4 export, x264 and NVENC, in parallel segments
- [ ] Other codecs and containers
- [ ] Audio tracks, mixing, effects
- [ ] Audio analysis and visualisers
- [ ] Video clips inside videos

**Tools**
- [ ] Live preview player
- [ ] Editor
- [ ] Project starter and command line
- [ ] Agent skill

**Platforms**
- [x] Windows
- [ ] Linux
- [ ] macOS

**Proof**
- [ ] Each fframes example recreated and compared side by side
- [ ] Speed measured on ordinary scenes, not only the stress test
