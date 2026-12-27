# How Clove works

One program, `clove`, is the home screen, the reader, the music player and the installer. It draws straight to the framebuffer, reads the buttons with evdev and plays sound through ALSA, so it needs no libraries from GarlicOS.

## What the installer changes

| File | Change |
|---|---|
| `CFW/clove/` | New: the program and its start script |
| `Roms/APPS/Clove.sh`, `Reader.sh`, `Music.sh`, `RetroArch.sh` | New: one per icon |
| `Books`, `Music`, `Roms/APPS/reader`, `Roms/APPS/music` | New folders, for your files and saved positions |
| `CFW/start` | A few lines added, so that Clove's home screen comes first and the power menu can restart the console |
| `CFW/skin/settings.json`, `CFW/lang/*.json` | The label "RetroArch" on the menu's fourth button becomes "Home" |
| `CFW/skin/ic-retroarch-*.png` | A house painted on that button |
| `ramdisk.img`, `*_charger_frame.bmp.gz`, `battery_low.bmp.gz` (first partition) | Only with "New charging pictures": other battery pictures |

Everything else stays as it is, including games, saves, RetroArch and its settings.

## Safety

- **Known files only.** `CFW/start`, the icons and `ramdisk.img` are changed only if their MD5 sums match the official GarlicOS download. An unknown `start` stops the installer before it changes anything.
- **The originals are kept** in `CFW/garlic-backup`, plus `CFW/start.garlic` and `ramdisk.old` next to the files they belong to.
- **Written beside, checked, then swapped.** Each new file is written as `NAME.new`, read back from the card, compared, and only then renamed.
- **The start file comes last** when installing and first when removing, so stopping between any two steps leaves a console that starts.
- **If Home fails, GarlicOS opens.** The changed `CFW/start` does this when the program is missing, crashes, or hangs for 20 seconds while starting.

## The charging pictures

`ramdisk.img` is a U-Boot header (64 bytes) and a cpio archive. Android's `charger` program inside it shows eight PNG files. Clove's PNGs are filled up to exactly the old sizes, so only picture data and two checksums change. The result must have one known MD5 sum, or it isn't written.

## Coming from GarlicOS's side

GarlicOS maps `Roms/APPS` to `/bin/sh`, so every `.sh` file there is a menu entry. Its menu quits, `CFW/start` runs the script, and the menu starts again. Clove's home screen exits with code 10 when you choose Consoles, and `CFW/start` then opens the GarlicOS menu.
