#!/bin/sh
# Usage: ./build-engine.sh   Fetches MuPDF once and builds it for the Mac preview and the console.
set -e
cd "$(dirname "$0")"; HERE=$(pwd); mkdir -p ../build; cd ../build
V=1.28.7; SUM=4052527c5064dc15033f8c2d842665afd409be520c9f52945ef703e5dec9d3ea
[ -f mupdf.tar.gz ] || curl -fL -o mupdf.tar.gz "https://mupdf.com/downloads/archive/mupdf-$V-source.tar.gz"
echo "$SUM  mupdf.tar.gz" | shasum -a 256 -c -
[ -d "mupdf-$V-source" ] || tar xzf mupdf.tar.gz
cd "mupdf-$V-source"
python3 "$HERE/patch-engine.py"
NDK="${NDK:-$(ls -d "${ANDROID_HOME:-$HOME/Library/Android/sdk}"/ndk/27.* | tail -1)}"; BIN=$(echo "$NDK"/toolchains/llvm/prebuilt/*/bin)
OFF="-DFZ_ENABLE_PDF=0 -DFZ_ENABLE_XPS=0 -DFZ_ENABLE_CBZ=0 -DFZ_ENABLE_OFFICE=0 -DFZ_ENABLE_OCR_OUTPUT=0 -DFZ_ENABLE_DOCX_OUTPUT=0 -DFZ_ENABLE_ODT_OUTPUT=0 -DFZ_ENABLE_ICC=0 -DFZ_ENABLE_JPX=0 -DFZ_ENABLE_JS=0 -DFZ_ENABLE_BARCODE=0 -DTOFU_CJK_EXT -DTOFU_CJK_LANG -DTOFU_HISTORIC"
COMMON="build=release brotli=no mujs=no extract=no HAVE_OBJCOPY=no HAVE_X11=no HAVE_GLUT=no HAVE_CURL=no HAVE_LIBCRYPTO=no verbose=no"
make -j8 $COMMON OUT=build/mac generate > ../generate.log 2>&1 || { tail -20 ../generate.log; exit 1; } # shared by both builds
# ARM has unsigned chars, and MuPDF loses Bengali titles without them, so match that on the Mac.
make -j4 $COMMON OUT=build/mac XCFLAGS="$OFF -funsigned-char" libs > ../mac.log 2>&1 & A=$!
make -j5 $COMMON OS=Linux OUT=build/arm CC="$BIN/armv7a-linux-androideabi24-clang" CXX="$BIN/armv7a-linux-androideabi24-clang++" \
  AR="$BIN/llvm-ar" RANLIB="$BIN/llvm-ranlib" LD="$BIN/ld.lld" \
  XCFLAGS="$OFF -mcpu=cortex-a9 -mfpu=neon -fno-emulated-tls" XCXXFLAGS="-mcpu=cortex-a9 -mfpu=neon" libs > ../arm.log 2>&1 & B=$!
wait $A && echo "Mac engine ready" || { tail -20 ../mac.log; exit 1; }
wait $B && echo "Console engine ready" || { tail -20 ../arm.log; exit 1; }
ls -l build/mac/*.a build/arm/*.a
