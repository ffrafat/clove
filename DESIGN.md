# Clove's design language: Ink

Black, white, and one thing at a time. The content is the only colour on the screen: covers, pictures, games. Everything Clove draws itself is black, white or grey.

Every screen follows this file. If something isn't covered, add the rule here first, then build it.

## Principles

1. **White means "you are here".** The selected item is filled white with black on it. Nothing else on the screen is a filled white shape, except the play button and progress.
2. **Few things, large.** The screen is 3.5 inches wide and held at arm's length. If it doesn't fit at these sizes, remove something; don't shrink it.
3. **Position before decoration.** Order, size and empty space do the work. No boxes around things, no gradients, shadows, outlines or tinted cards.
4. **Colour belongs to content.** Red is the one exception, for a low battery and for things that can't be undone.
5. **Buttons first.** Everything works with the D-pad, A and B. There is always exactly one selected item.

## Colours

| Name | Ink (default) | Paper | Use |
|---|---|---|---|
| `ground` | `#000000` | `#FFFFFF` | Background |
| `ink` | `#FFFFFF` | `#000000` | Titles, names, the selected shape, progress |
| `on` | `#000000` | `#FFFFFF` | Text and icons on the selected shape |
| `icon` | `#D8D8D8` | `#303030` | Icons that aren't selected |
| `dim` | `#9A9A9A` | `#585858` | Second lines, values, hints |
| `panel` | `#1A1A1A` | `#EAEAEA` | Power menu, placeholder covers |
| `line` | `#303030` | `#D0D0D0` | The empty part of a progress line, separators |
| `alert` | `#FF5A4A` | `#C62A1C` | Battery at 15% or less, removing, failures |

- These two are the only themes. Settings on Home switches them, and every app follows.
- **Book pages are the exception.** They keep their own reading themes (Light, Sepia, Dark, Black), because reading comfort comes first. The library and menus around them are Ink.
- New greys must stay neutral in 16-bit colour: `value & 4` must be 0. `test/check-colors.py` checks this and the contrast.

## Text

Plus Jakarta Sans, and Anek Bangla for Bengali. Medium and Bold only. Sizes in pixels on the 640x480 screen:

| Style | Size | Weight | Use |
|---|---|---|---|
| Display | 44 | Bold | The one name that matters: the song playing |
| Title | 30 | Bold | Screen titles |
| Row | 22 | Medium | List items, choices |
| Label | 17 | Medium | Icon names, second lines, values, hints, status bar |

- Nothing is smaller than 16. There are no other sizes.
- Left-aligned everywhere. Centred only under icons, in the power menu, and for a single message on an empty screen.
- One line per item. Text that is too long ends in "…".
- Check every new screen with a Bengali name: its letters are taller and need the full line height (1.35).

## Layout

- Margin: 36 left and right for text, 24 at the top. Everything ends above 440, where the button strip starts. The selected row reaches 16 past the text.
- Spacing comes in steps of 8: 8, 16, 24, 32, 48.
- **Status bar** (Home only): time in `ink` bold on the left, date in `dim` in the middle, battery on the right. Apps show only their title and, on the right, the battery in `dim`.
- **Icon grid:** 4 columns, 3 rows, 148 by 126 per cell. More pages: small dots at the bottom.
- **List:** rows 56 high with a second line, 50 without. At most 5 or 6 rows are visible; the list scrolls by one.

## Shapes

- **Circle** for icons and the play button, 84 across.
- **Pill** for a selected row, fully round ends. A larger selected block, such as the book being read, has corners of 28.
- **Square corners** for covers and pictures. They are shown as they are.
- **Line** 3 high for progress and between groups, in `line`.

## Icons

- Outline only, drawn on a 24 by 24 grid with a 1.8 line, round ends and corners, 2 units of empty space at the edge. Shown at 44 pixels.
- No fills, except dots smaller than 2 units.
- One idea per icon: an open book, a gamepad, a note. No letters.
- Every icon on Home has its name below it. Without colours, the name is what tells apps apart.
- Icons are SVG text in `src/look.c`, drawn in the colour they are given.
- **Other people's apps:** `icon.png` is shown at 56 pixels in its own colours, inside the circle when selected. An app without one gets its first letter.

## Selection

| Where | Not selected | Selected |
|---|---|---|
| Icon grid | `icon` outline, name in `dim` | White circle, black icon, name in `ink` bold |
| List | Name in `ink`, details in `dim` | White pill, everything on it black |
| Choice with a value | Value in `dim` | White pill; Left and Right change the value |
| Now playing, not selected | | Small note in front of the name |

The white shape glides to its new place in about 60 ms. On a new screen, the item used last is selected.

## Buttons

The same button does the same kind of thing everywhere:

| Button | Always |
|---|---|
| D-pad | Move. Held down, it repeats |
| A | Open, or do it |
| B | Back one step. On an app's first screen: leave |
| L1 / R1 | Previous / next: page, tab or song |
| L2 / R2 | A bigger step: chapter |
| START | The app's main control: the menu in Books, play and pause in Music |
| SELECT | Shows or hides the button strip, in all apps |
| MENU | Save and go Home |
| X, Y | Extra actions of that app. Never the only way to do something |
| Volume | Volume |
| Power | Short: screen off or on. Hold: power menu |

## Shared parts

- **Button strip:** the bottom 40 pixels of every screen, under a `line`. Outlined buttons in `icon`, and after each what it does now, in one or two words, in `dim`. It follows the selection and the state: "Play" becomes "Pause". Only buttons that do something are shown, the most important first; what doesn't fit is left out. The small marks in the D-pad show the directions meant. On book pages it has the page theme's colours and the text ends above it. It isn't shown while the console works on something.
- **Progress:** a 3-pixel line, the done part in `ink`. No knob, no percentage beside it unless it is the only information.
- **Power menu:** `panel` across the full width at the bottom, over the dimmed app. The same circles as on Home, without colours.
- **Confirming:** a full screen with the question as title, one or two lines saying what happens, then the answers as a list. The safe answer is selected first.
- **Working:** title, what is happening now, progress line. Say so if the console must not be turned off.
- **Empty:** a large outline icon, one title, one line saying what to do.
- **Failure:** what went wrong, what state things are in now, what to do. No codes.
- **Short messages** (volume, shuffle): in place of the button strip, for 1.5 seconds or until the next button.
- **Covers:** as large as the screen allows, at the left, with the text beside or below, left-aligned. No cover: `panel` with the outline note or book.

## Words

- Sentence case: "Turn off", not "Turn Off". No full stop after labels, one after sentences.
- Say what happens: "Remove Clove", "Turn off". Not "OK", "Yes" or "Submit".
- Short, plain words. "Card", not "storage volume"; "song", not "track".
- Never blame the user. "This song can't be played", not "Invalid file".

## Movement

Only the selection moves. Screens change at once: no fades, slides or bouncing. Every button press shows its result within 100 ms; if the work takes longer, show the working screen.

## While charging, switched off

A large standing battery on black: outline and fill in white, with a lightning bolt that turns black where the fill reaches it. Low battery: the fill in `alert`. `tools/charging.py` draws it.

## Checklist for a new app

- [ ] Uses only the colours, sizes and shapes above, taken from `src/look.c`, with no values of its own
- [ ] Looks right in Ink and Paper
- [ ] One selected item on every screen, and B always leads back
- [ ] Buttons match the table, and the button strip says what they really do in every state
- [ ] Empty, working, failure and very long names are designed too
- [ ] Bengali names look right
- [ ] Outline icon on Home, with a name of 10 letters or fewer
- [ ] Checked in pictures on the computer, then on the console itself
