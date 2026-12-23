# bloodyframes

Videos from code, written in [Blood](https://blood-lang.org). A rewrite of [fframes](https://github.com/dmtrKovalenko/fframes),
which is written in Rust.

**Early work in progress.** It draws circles and text and exports MP4, on the processor or an NVIDIA GPU, on Windows.
The goal is everything fframes does; [PARITY.md](PARITY.md) tracks what is missing.

## Speed so far

fframes' own stress test: 99,000 moving circles and 1,000 digits, 3840x2160, 300 frames. Both tools draw and encode
(H.264, NVENC) on an RTX 3070 on Windows, taking turns, five runs each.

| | Median export | Range |
|---|---|---|
| bloodyframes | 13.2 s | 10.6 to 18.8 s |
| fframes | 30.9 s | 29.9 to 37.5 s |

Read this with care:

- The PC was busy with other work. In an earlier, quieter session fframes took 16 to 17 s.
- The scene suits bloodyframes, which skips circles hidden behind others. Ordinary videos hide far less and are not measured yet.
- It compares two designs, not two languages. The code that runs on the GPU is C.

## Live scenes

A video is a JSX file that returns SVG for each frame. There is no build step: change the file and render again.

```jsx
import { Easing } from 'bloodyframes'

export default {
  fps: 30, width: 1920, height: 1080, duration: 2,
  render: (frame) => (
    <circle cx="960" cy="540" fill="tomato"
      r={frame.animate([{ at: 0, duration: 1, from: 1, to: 200, ease: Easing.EaseOut }])} />
  ),
}
```

```sh
bf.exe still examples/hello/scene.jsx 45 frame.png
bf.exe render examples/hello/scene.jsx hello.mp4 path/to/ffmpeg.exe nvenc gpu 4   # or: x264 cpu 12
```

## Build

Needs Blood 0.0.19, Clang and the MSVC build tools. FFmpeg does the encoding.

```sh
blood test
blood build -o bf.exe
bf.exe frame FONT.ttf 3 frame.png
bf.exe export FONT.ttf 300 out path/to/ffmpeg.exe nvenc gpu 4   # or: x264 cpu 12
```

The last number is how many segments are encoded at once. Ten at once filled an 8 GB card and stalled; four works.

After changing `gpu_kernel.c`, run `python tools/kernel.py`.

## Licence

MIT. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for fframes.
