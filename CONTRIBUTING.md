# Contributing to bloodyframes

Bug reports, ideas and pull requests are welcome, also small ones such as a typo.

## Report a bug

[Open an issue](https://github.com/tuancookiez-hub/bloodyframes/issues) with what you did, what you expected and what happened instead. Please add:

- what `bf version` says, your system and your graphics card
- the command you ran, and all it said
- the smallest scene that shows it

Found a security hole? Not in an issue, please: see [SECURITY.md](SECURITY.md).

Take passwords, keys and private things out of logs and screenshots first.

## Before a big change

Open an issue first, so that we agree on it before you spend your time. Small fixes can come straight as a pull request.

**Good places to help:** AMD and Intel graphics cards, Linux and macOS. None of them has been used much here. [PARITY.md](PARITY.md) lists what is still missing.

## Build it

You need what [Install](README.md#install) gets: the Blood that `package.blood` names, Clang, FFmpeg and, on Windows, Microsoft's C++ tools. In this folder:

```sh
blood pkg fetch          # the packages it uses, once
blood check              # names and types, in seconds
blood test               # all tests, a minute or two
blood build -o bf.exe    # the program; -o bf on macOS and Linux
```

Keep your own films outside this folder, because building compiles every scene in it.

## Where things are

The README says [what each folder holds](README.md#developing). [AGENTS.md](AGENTS.md) has the rest, for people and coding agents alike: the way of a frame through the program, all
rules, and which files are written by scripts.

## Rules

The three that matter most. All of them are in [AGENTS.md](AGENTS.md#rules).

- **A frame depends only on its number.** Frames are drawn at the same time and out of order.
- **The processor is the reference.** The graphics card has to draw the same, so a change to one is a change to both.
- **Speed is measured, not guessed.** Give processor time and memory as well as seconds, and the middle of several runs.

After changing `kit/` or `web/`, run `python tools/embed.py` and commit what it writes.

## Before you send it

- [ ] `blood test` passes, and `blood build` works.
- [ ] You looked at the pictures that your change touches.
- [ ] Something new for users is in the help, the README and the [reference](skills/bloodyframes/references/api.md).
- [ ] The pull request does one thing, and says what changed, why, and how you tried it.

By contributing, you agree that your work is shared under this project's licence, the [MIT License](LICENSE).
