# Using Clove

**Power button everywhere:** a short press turns the screen off or on. Hold it for 1.5 seconds to shut down. The screen also turns off after 5 minutes without a button press.

## Home

| Button | Does |
|---|---|
| D-pad, A, B | Move, open, back |
| L1 / R1 | Previous / next page of icons |
| SELECT | Next theme: Dark, Black, Light |
| START or MENU, held while the console starts | Skip Clove and open GarlicOS |

**Consoles** opens the GarlicOS menu with your games. Its fourth button, **Home**, leads back. RetroArch has its own icon on the home screen.

**Your own apps:** every `Roms/APPS/<Name>.sh` gets an icon with its first letter. To give it a picture, add a square PNG as `Roms/APPS/<name in lower case>/icon.png`.

## Books

Copy EPUB files without DRM into `Books`.

| Button | While reading | In the library |
|---|---|---|
| Right, Down, R1, A | Next page | Right/R1: next screen, Down: next book, A: open |
| Left, Up, L1 | Previous page | Left/L1: previous screen, Up: previous book |
| L2 / R2 | Previous / next chapter | |
| Y | Contents | |
| X | Pick a link or footnote, A to follow, B to return | |
| START | Contents, size, margins, spacing, font, theme, brightness | |
| SELECT | Next theme: Light, Sepia, Dark, Black | Same |
| B | Back to the library | Leave |

More fonts: put `.ttf` or `.otf` files in `Roms/APPS/reader/fonts`.

## Music

Copy MP3, FLAC or Ogg files into `Music`, in any folders. New songs appear when the player is opened. Covers come from the file, or from a `cover.jpg` or `folder.jpg` next to it.

| Button | Lists | Playing screen |
|---|---|---|
| A | Open or play | Play / pause |
| B | Back, or leave | Back to the lists |
| X | Play everything mixed | Shuffle |
| Y | Open the playing screen | Repeat: off, all, this song |
| L1 / R1 | Albums, Artists, Songs | Previous / next song |
| Left / Right | One page up / down | 10 seconds back / forward |
| Up / Down | Move | Volume |
| START, volume buttons, MENU | Play / pause, volume, leave | Same |

## Limits

- Music stops when you leave the player.
- Books: no DRM, audio, search or bookmarks. Right-to-left text hasn't been checked.
- Headphones, HDMI sound and Ogg files with different left and right channels haven't been tested.
