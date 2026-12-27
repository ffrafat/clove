#!/bin/sh
# Usage: tools/send.sh   Sends the built program to a console connected over USB, as if the zip had been copied. Then open Clove on the console.
set -e; cd "$(dirname "$0")/.."; ./package.sh; T=build/send; rm -rf $T; mkdir -p $T; unzip -q "dist/Clove-$(cat VERSION).zip" -d $T; A=/mnt/mmc/Roms/APPS
adb shell "/system/bin/busybox mkdir -p $A/clove"; adb push $T/clove/clove $A/clove/clove; adb push $T/clove/clove.md5 $A/clove/clove.md5; adb push $T/Clove.sh $A/Clove.sh; adb shell /system/bin/busybox sync
echo "Now open Clove on the console and choose Install, or Update or repair."
