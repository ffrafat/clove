# Third-party parts

Clove's own code is under the GNU AGPL 3 (`LICENSE`), because it is built with MuPDF. The full licence texts are in `licenses/`.

| Part | Used for | Licence |
|---|---|---|
| MuPDF 1.28.7 (Artifex), with the changes in `tools/patch-engine.py` | EPUB pages, drawing, text | AGPL 3 (`LICENSE`) |
| FreeType, HarfBuzz | Fonts, text shaping | FreeType License, MIT |
| zlib, libjpeg, OpenJPEG, jbig2dec, lcms2 | Compression, pictures, colour | zlib, IJG, BSD, AGPL 3, MIT |
| gumbo-parser, cmark-gfm | HTML, Markdown | Apache 2.0, BSD and MIT |
| dr_mp3, dr_flac (mackron/dr_libs `dfbebc36`) | MP3, FLAC | Public domain or MIT-0, text at the end of each file |
| stb_vorbis (nothings/stb `21866938`) | Ogg Vorbis | Public domain or MIT, text at the end of the file |
| Plus Jakarta Sans, Anek Bangla | Interface | SIL OFL 1.1 |
| Noto, Source Han, Charis SIL, URW fonts (inside MuPDF) | Books | SIL OFL 1.1 |
| Droid Sans Fallback (inside MuPDF) | Books | Apache 2.0 |

Portions of this software are copyright The FreeType Project (https://freetype.org). This software is based in part on the work of the Independent JPEG Group.

**Not included:** GarlicOS, RetroArch, games, BIOS files, books and music. The console program is linked with Android's C and C++ libraries; their notices are in `licenses/android-ndk.txt`.
