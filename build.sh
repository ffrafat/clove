#!/bin/sh
# Usage: ./build.sh   Builds build/clove for the console and build/clove-preview, a test version with memory checks, for this computer.
# Needs the Android NDK 27 (set NDK, or ANDROID_HOME), clang and Python 3. The first run fetches and builds MuPDF, which takes a few minutes.
set -e
cd "$(dirname "$0")"; mkdir -p build
M=build/mupdf-1.28.7-source; [ -f $M/build/arm/libmupdf.a ] && [ -f $M/build/mac/libmupdf.a ] || tools/build-engine.sh
NDK="${NDK:-$(ls -d "${ANDROID_HOME:-$HOME/Library/Android/sdk}"/ndk/27.* | tail -1)}"; BIN=$(echo "$NDK"/toolchains/llvm/prebuilt/*/bin)
FLAGS="-Wall -Wextra -Wno-misleading-indentation -I$M/include -I$M/thirdparty/zlib -Isrc -DCLOVE_VERSION=\"$(cat VERSION)\""
MAC="-g -O1 -fsanitize=address,undefined"; ARM="-O2 -mcpu=cortex-a9 -mfpu=neon -fno-emulated-tls"
rm -rf build/mac build/arm; mkdir -p build/mac build/arm
one() {   # file, extra flags: the apps share one interface, so each gets its own prefix
  n=$(basename $1 .c); P=; case $n in home|reader|music|setup) for f in new key idle save exit_code free; do P="$P -Dapp_$f=${n}_app_$f"; done ;; esac
  [ $n = main_rg35xx ] || [ $n = sound ] || clang $MAC $FLAGS $P -c $1 -o build/mac/$n.o
  [ $n = main_preview ] || [ $n = sound-fake ] || "$BIN/armv7a-linux-androideabi24-clang" $ARM $FLAGS $P -c $1 -o build/arm/$n.o
}
PIDS=; for f in src/*.c test/sound-fake.c; do one $f & PIDS="$PIDS $!"; done; for p in $PIDS; do wait $p; done
clang++ -fsanitize=address,undefined build/mac/*.o $M/build/mac/libmupdf.a $M/build/mac/libmupdf-third.a -o build/clove-preview
"$BIN/armv7a-linux-androideabi24-clang++" -static -s build/arm/*.o $M/build/arm/libmupdf.a $M/build/arm/libmupdf-third.a -o build/clove
ls -l build/clove
