#!/bin/sh
# Usage: test/engine-test.sh   Checks decoding, tags, seeking, gapless play and pause on the Mac against ffmpeg.
set -e; cd "$(dirname "$0")/.."; T=build/test; rm -rf $T; mkdir -p $T
clang -g -O1 -fsanitize=address,undefined -Wall -Wextra -Wno-misleading-indentation -Wno-unused-value src/engine.c src/decode.c test/sound-fake.c test/engine-test.c -lm -o build/engine-test 2>&1 | grep -E 'src/(engine|decode).*(warning|error)|test/.*(warning|error)' || true
F="ffmpeg -hide_banner -loglevel error -y"; SRC="aevalsrc=0.3*sin(2*PI*(200+40*t)*t)|0.25*sin(2*PI*330*t)*(0.6+0.4*sin(3*t))"
$F -f lavfi -i testsrc=size=600x600:rate=1 -frames:v 1 $T/c.jpg
$F -f lavfi -i "$SRC:s=44100:d=20" -c:a pcm_s16le $T/a.wav; $F -f lavfi -i "$SRC:s=96000:d=6" -c:a pcm_s24le $T/hi.wav; $F -f lavfi -i "sine=440:sample_rate=22050:duration=5" -c:a pcm_s16le $T/mono.wav
lame --quiet -V2 --tt "Song One" --ta "Artist" --tl "Album" --tn 3/12 --ti $T/c.jpg $T/a.wav $T/vbr.mp3; lame --quiet -b 192 --id3v2-only $T/a.wav $T/cbr.mp3; lame --quiet -b 64 $T/mono.wav $T/m.mp3; $F -i $T/m.mp3 -c copy -id3v2_version 3 -metadata title="আমার গান" -metadata artist="শিল্পী" $T/mono.mp3
$F -i $T/a.wav -i $T/c.jpg -map 0 -map 1 -disposition:v attached_pic -metadata title="Flac & <b>" -metadata artist="A" -metadata album="B" -metadata album_artist="Various" -metadata track=7 -metadata disc=2 $T/a.flac; $F -i $T/hi.wav -sample_fmt s32 -bits_per_raw_sample 24 $T/hi.flac
$F -i $T/a.wav -af "pan=stereo|c0=c0|c1=c0" -c:a vorbis -strict -2 -metadata title="Ogg" $T/a.ogg     # ffmpeg's own Vorbis encoder spoils different channels
$F -i $T/a.wav -ss 0 -t 3 $T/g1.flac; $F -i $T/a.wav -ss 3 -t 3 $T/g2.flac
head -c 60000 $T/cbr.mp3 > $T/cut.mp3; head -c 150000 $T/a.flac > $T/cut.flac; head -c 30000 /dev/urandom > $T/noise.mp3; : > $T/empty.mp3; : > $T/empty.flac; head -c 50000 /dev/urandom > $T/noise.flac; cp $T/a.ogg $T/cut.ogg; truncate -s 20000 $T/cut.ogg; printf 'ID3\003\000\000\177\177\177\177TIT2\377\377\377\377' > $T/liar.mp3
E="env UBSAN_OPTIONS=print_stacktrace=1 build/engine-test"
for f in vbr.mp3 cbr.mp3 mono.mp3 a.flac hi.flac a.ogg cut.mp3 cut.flac cut.ogg noise.mp3 noise.flac empty.mp3 empty.flac liar.mp3; do printf '%-10s ' $f; $E decode $T/$f $T/$f.s32 2>&1 | head -5 || true; printf '%-10s tags ' ""; $E tags $T/$f 2>&1 | head -5 || true; done
for f in vbr.mp3 cbr.mp3 a.flac a.ogg; do $E seek $T/$f 12.5 $T/$f.seek.s32 > /dev/null; done
for f in vbr.mp3 cbr.mp3 mono.mp3 a.flac hi.flac a.ogg; do p="-ac 2"; [ $f = mono.mp3 ] && p="-af pan=stereo|c0=c0|c1=c0"; $F -i $T/$f -map 0:a $p -f s32le $T/$f.ref; done
SOUND_SPEED=4 SOUND_OUT=$T/gap.s32 $E play e $T/g1.flac $T/g2.flac; SOUND_SPEED=1 SOUND_OUT=$T/pause.s32 $E play 5p3r4p2re $T/g1.flac; SOUND_SPEED=8 $E play 2n2b2e $T/noise.mp3 $T/g1.flac $T/empty.flac $T/mono.mp3; $E play 3 $T/noise.mp3 $T/empty.flac
clang -O2 -Wall test/compare.c -o build/compare; build/compare $T
