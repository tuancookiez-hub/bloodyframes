# blood-hello

A 3 second film whose scene is written in Blood. `main.blood` is the whole thing: `Hello` implements
`bloodyframes.Draw`, and `frame(index)` builds that frame's SVG.

```sh
blood pkg lock
blood build --release -o hello.exe
./hello.exe still 1.2s hello.png
./hello.exe render hello.mp4
```

`--range`, `--scale`, `--draft`, `--encoder`, `--jobs`, `--ffmpeg`, `--silent`, `--crf` and `--preset` work as they do
for `bf render`. It needs a Blood workspace that includes this package; the repository's root `workspace.blood` does.
