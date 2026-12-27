# Developing

## Build

Needs macOS with clang, Python 3 and the Android NDK 27 (set `NDK` or `ANDROID_HOME`). Linux should work but hasn't been tried.

```bash
./build.sh
```

The first run downloads MuPDF 1.28.7 (69 MB, checked by SHA-256), applies `tools/patch-engine.py` and builds it. It makes:

- `build/clove`: the program for the console, static ARM
- `build/clove-preview`: the same apps for your computer, with memory checks, run by scripted key presses

## The design

How screens look and behave is in [DESIGN.md](../DESIGN.md). Read it before changing or adding a screen.

## The code

| File | What it is |
|---|---|
| `src/app.h` | The interface every app implements: keys, idle work, saving |
| `src/programs.c` | Picks the app: `clove home`, `reader`, `music` or `setup` |
| `src/main_rg35xx.c`, `src/main_preview.c` | The console and the test front end |
| `src/look.c` | The design language in code: colours, icons, rows, titles |
| `src/ui.c` | Drawing, text, page themes, small saved files |
| `src/home.c`, `src/reader.c`, `src/music.c`, `src/setup.c` | The four apps |
| `src/install.c` | The installer's work |
| `src/power.c` | The power menu, which lies over any app |
| `src/engine.c`, `src/decode.c`, `src/sound.c` | Playback, music files, the sound chip |
| `tools/charging.py` | Draws `assets/charging` |

## Test

```bash
build/clove-preview reader BOOKS STATE FONTS 'aw!5r!' OUT    # keys are explained in src/script.c; ! saves a picture
test/contact-sheet.sh OUT                                    # all pictures in one PNG
test/engine-test.sh                                          # music against ffmpeg (needs ffmpeg and lame)
test/install-test.py GARLIC                                  # the installer on copies of a plain GarlicOS card
```

`GARLIC` is the unpacked "CopyPasteOnTopOfStock" download from GarlicOS's developer. It is not in this repo and must never be. The installer test covers installing, repeating, removing (every GarlicOS file must come back unchanged), stopping after each step, a card that refuses a write, a damaged download, another GarlicOS version and a clash with another app. It also runs the changed `CFW/start` through eleven situations (`test/test_startup.py`).

## Test on the console

Turn on ADB by making an empty file `enableADB` in the card's first partition, next to `uImage`. This turns off USB gamepads.

```bash
tools/send.sh        # sends build/clove; then open Clove on the console and choose Update or repair
```

The console's own shell has few commands. Use `/system/bin/busybox <command>`, or GarlicOS's side with `busybox chroot /cfw /bin/sh` and `PATH=/usr/sbin:/usr/bin:/sbin:/bin`. To run something from the computer, pause what is on screen and always resume it: `kill -STOP` and `kill -CONT` on `$(pidof clove main)`.

## Release

1. Change `VERSION` and `CHANGELOG.md`.
2. `./build.sh`, both tests above, then the zip on a real console.
3. `./package.sh` makes `dist/Clove-VERSION.zip` and prints its SHA-256.
4. Commit, tag `vVERSION`, push, and add the zip to a GitHub release.

The repo must be public when a zip is shared: the AGPL requires the source of exactly that version. Never add GarlicOS files, games, BIOS files, books or music.

## Traps we hit

1. **App flashes black and returns to the menu.** The menu leaves the screen in 32-bit mode when it launches an app. Set 16-bit yourself. Pausing the menu hides this.
2. **"TLS segment is underaligned".** Static NDK programs need a 32-byte-aligned `_Thread_local` variable and `-fno-emulated-tls`.
3. **`dirname: not found`.** Use `${0%/*}` in launch scripts.
5. **Bengali needs shaping.** MuPDF does it here (HarfBuzz and FreeType).
6. **`__android_log_print` missing** when linking static C libraries: define it yourself (see `src/main_rg35xx.c`).
8. **`rename()` fails silently on the console.** Android's version needs Linux 3.15 and this is 3.10. Use `syscall(__NR_rename, ...)`. Other calls newer than 2013 may fail the same way: check return values and test saving on the console, not only on the Mac.
9. **False colours for a moment when switching programs.** The console works in 32-bit colour between programs and ours draw in 16-bit. Clear all of `/dev/fb0` to black before changing the depth, and change nothing if it is already 16-bit (`set_depth` and `leave_screen` in `src/main_rg35xx.c`).

