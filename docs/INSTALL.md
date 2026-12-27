# Installing, updating, removing

## Install

Follow the [README](../README.md#install). Good to know:

- The card has several partitions. The right one contains `BIOS`, `CFW` and `Roms`. If the computer offers to format or initialise the card, choose **Ignore** or **Cancel**.
- `Clove.sh` and the folder `clove` go into `Roms/APPS`, next to each other. Don't replace `Roms` or `APPS` themselves.
- The card needs 40 MB of free space and the battery at least 20%.
- Installing takes about 10 seconds. Don't turn the console off while it works.

**New charging pictures** is off unless you turn it on. It changes `ramdisk.img`, a file the console needs to start. The installer only does this if the file is exactly the one it knows, keeps the original, and checks the new copy before using it. Leave it off if you can't put the card in a computer.

## Update

Copy the new `Clove.sh` and `clove` folder into `Roms/APPS` again, open **Clove** on the home screen, choose **Update or repair**, then turn the console off and on. Your reading positions, music position and settings stay.

## Remove

Open **Clove** and choose **Remove Clove**. GarlicOS goes back to how it was. These stay on the card: `Books`, `Music`, the saved positions in `Roms/APPS/reader` and `Roms/APPS/music`, and the originals in `CFW/garlic-backup`.

## Repair

| Problem | What to do |
|---|---|
| Home doesn't work | Hold **START** or **MENU** while the console starts. GarlicOS opens. Then Consoles > APPS > Clove > Update or repair |
| Neither Home nor GarlicOS opens | Put the card in a computer. In `CFW`, delete `start` and rename `start.garlic` to `start` |
| The console doesn't start after installing the charging pictures | Put the card in a computer. In the small first partition, which contains `uImage`, delete `ramdisk.img` and rename `ramdisk.old` to `ramdisk.img` |
| "The Clove download was damaged" | Copy the folder `clove` to the card again and eject the card before removing it |
| "This is a different GarlicOS version" | Clove knows only GarlicOS 1.4.9 for the original RG35XX. Nothing was changed |
| "… belongs to another app" | You already have a `Reader.sh`, `Music.sh` or `RetroArch.sh` in `Roms/APPS`. Rename it and try again |

When you report a problem, add `CFW/clove/log.txt` and, if it exists, `CFW/clove/setup.txt` or `Roms/APPS/clove/log.txt`.
