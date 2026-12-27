# Notes on the hardware

Measured on one original RG35XX with GarlicOS 1.4.9 in December 2026, unless noted.

## Hardware

| Part | Detail | Source |
|---|---|---|
| Chip | Actions ATM7039S family; kernel says `gs705a`, device tree says `actions,atm7059a` | Measured |
| CPU | 4x Cortex-A9 (ARMv7, NEON, VFPv3), up to 1488 MHz. The device tree lists only 2 cores, but 4 are online | Measured |
| GPU | PowerVR SGX544 | Device tree |
| RAM | 237,624 kB usable, about 150 MB free at the menu | Measured |
| Screen | 640x480; 16-bit RGB565 or 32-bit; 3 pages for flipping | Measured |
| Battery | 2600 mAh | Device tree / measured |
| Vibration | write `100` / `0` to `/sys/class/power_supply/battery/moto` | Confirmed |
| Brightness | `/sys/class/backlight/backlight.2/brightness`, 0-1024; GarlicOS was at 100 | Measured |
| Clock chip | `/dev/rtc0` keeps time over a restart | Measured |
| HDMI out | Enabled, untested | Device tree |
| Missing | Wi-Fi, Bluetooth, touch, motion sensor, camera | |

The battery `temp` file reads -10000 (not real). The CPU temperature is in `/sys/class/thermal`, about 40 °C.

## Software

- Linux 3.10.37 (built 2023-04-06), with a stripped-down Android 4.4.2 base.
- GarlicOS runs on top, as a Buildroot 2018.02 / uClibc system in a chroot at `/cfw` (from `CFW/rootfs.img`).
- It can't install APKs. An app is a script plus its files in `Roms/APPS`.
- Available inside `/cfw`: SDL 1.2, SDL2, SDL_ttf, SDL_mixer, freetype, libpng, libmad, ALSA, `lua`, `gdb`, `strace`, `aplay`. No Python.
- `/usr/lib/libjson-c.so` and `libintl.so` give I/O errors. Harmless: the same broken entries are in the GarlicOS download.

## Buttons

Input device "RG35XX Gamepad" (`/dev/input/event1`, find it by name). Power is on `event0`.

| Button | Code | | Button | Code |
|---|---|---|---|---|
| A | 304 | | L1 | 310 |
| B | 305 | | R1 | 311 |
| X | 307 | | SELECT | 314 |
| Y | 308 | | START | 315 |
| D-pad | ABS_HAT0X / ABS_HAT0Y | | MENU | 316 |
| L2 | ABS_Z | | R2 | ABS_RZ |

X, Y, L/R and SELECT come from RetroArch's settings.

Volume buttons are on the gamepad device: up sends 317, down sends 318.

Lights: power (GPIO 18/80), charging (22/78), low battery (21/79).

## USB

- One USB-C port: charging, ADB, or USB accessories, one role at a time.
- `10d6:0c02` "ToyCloud" = running with ADB on.
- `10d6:10d6` = Actions recovery mode (ADFU). This is what appears when there's no bootable card; the screen and charge light stay off.
- Kernel drivers present: `cdc_acm`, `option`, `usbhid`, `usb-storage`, `xpad`, `cdc_ether`, `cdc_ncm`, `r8152`, `asix`. Not present: CP210x, CH340, FTDI.

## Sound from our own programs

- No `/dev/dsp` and no sound library on GarlicOS. Programs talk to ALSA directly: `/dev/snd/pcmC0D0p` (speaker and headphones), `pcmC0D1p` (HDMI). See `src/sound.c`.
- The driver takes **only 32-bit samples (S32_LE)**; 16-bit is refused with "Invalid argument". Tested in stereo at 8, 22.05, 32, 44.1, 48, 88.2, 96 and 192 kHz.
- Limits: period 8 to 8192 frames, 2 to 16 periods, buffer up to 65536 frames or 256 KB (0.74 s of stereo at 44.1 kHz).
- Only one program can play at a time. Home leaves the device free.
