# Clove

A home screen, an EPUB reader and a music player that go **on top of GarlicOS** on the original Anbernic RG35XX. GarlicOS stays underneath and still runs your games.

| | |
|---|---|
| ![Home screen](docs/images/home.png) | ![Book with Bengali text](docs/images/books.png) |
| ![Music player](docs/images/music.png) | ![Installer](docs/images/install.png) |

> **Early version.** Tested on one console and one card. Keep a copy of your card.

## What you get

- **Home**: a grid of app icons, with clock, battery, brightness and two themes, black and white. Every script in `Roms/APPS` gets an icon.
- **Books**: EPUB reader with proper Bengali text, covers, contents, footnotes, four page themes and saved positions.
- **Music**: MP3, FLAC and Ogg with albums, artists, covers, gapless play, shuffle, repeat and resume. It plays on with the screen off.
- **New charging pictures** (optional): a flat battery while the console charges switched off.
- **Power menu**: hold the power button to turn off, restart or switch the screen off.
- **An installer on the console**: no USB cable or commands needed. It can also remove Clove and put GarlicOS back.

## What you need

- The **original RG35XX from 2022**. Not the Plus, H, SP, 2024 or other models.
- **GarlicOS 1.4.9** for it, from [its developer's page](https://www.patreon.com/posts/76561333). Clove doesn't include GarlicOS.

## Install

1. Install GarlicOS and check that it starts.
2. Download `Clove-….zip` from [Releases](https://github.com/ffrafat/clove/releases) and unpack it.
3. Turn the console off and put its card in your computer. Copy **`Clove.sh`** and the folder **`clove`** into **`Roms/APPS`** on the card.
4. Put the card back and turn the console on. Open **Consoles > APPS > Clove** and choose **Install**.
5. Turn the console off and on.

Put books in `Books` and songs in `Music` on the card.

**Something wrong?** Hold **START** while the console starts to open GarlicOS instead. More help: [docs/INSTALL.md](docs/INSTALL.md).

## More

- [Installing, updating, removing, repairing](docs/INSTALL.md)
- [Buttons and settings](docs/USING.md)
- [What Clove changes on the card](docs/HOW-IT-WORKS.md)
- [Building, testing and releasing](docs/DEVELOPING.md)
- [Notes on the hardware](docs/DEVICE.md)

## Licence

Clove is free software under the [GNU AGPL 3](LICENSE). Other people's parts are listed in [THIRD-PARTY.md](THIRD-PARTY.md). There is no warranty.

Clove is not an official part of GarlicOS and not connected with Anbernic. GarlicOS is by Black Seraph; Clove contains none of its files.
