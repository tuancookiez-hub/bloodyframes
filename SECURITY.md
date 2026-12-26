# Security

**Found a weakness?** Please tell it in private: on GitHub, under **Security**, then **Report a vulnerability**. Do not open a public issue for it.
Only the newest version gets fixes.

## Good to know

- **A scene is a program.** The Blood code of a film runs with your rights, like any program you start, and its shaders run on your graphics card.
  Read films by people you do not know before you open them.
- **bloodyframes starts other programs, and has to:** `ffmpeg` reads and writes films and sounds, `blood` compiles scenes, and `clang` compiles shaders
  where the processor has to draw them. The editor in the browser also starts bloodyframes itself, and the system's own
  opener for its page. It takes those it finds on your PATH, or the ones
  you name. Each gets its arguments as a list and never through a shell, so a file name cannot become a command.
- **Unsafe code:** the program's own Blood has none. The few lines that are written around each scene when it is compiled use `std.Unsafe` once, to call
  back into the program (`scene/build.blood`). C is where a driver or the system is called: the graphics card, OpenGL, the preview window, starting FFmpeg and
  loading a scene. Blood cannot check that part.
- **The editor in the browser** can be reached from your own computer only. It turns away requests from other web sites, and has a new key at each start.
- **It sends nothing anywhere.** There are no accounts, no statistics and no updates by itself.
