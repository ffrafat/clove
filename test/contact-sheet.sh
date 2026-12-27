#!/bin/sh
# Usage: test/contact-sheet.sh FOLDER   Turns the test pictures into one contact sheet (sheet.png).
python3 - "$1" <<'P'
import sys,glob,struct,zlib
f=sorted(glob.glob(sys.argv[1]+'/*.ppm'));W,H=640,480;C=2;im=[open(x,'rb').read()[-W*H*3:] for x in f];n=-(-len(im)//C)
rows=[]
for r in range(n):
    g=im[r*C:r*C+C]+[b'\x60'*(W*H*3)]*(C-len(im[r*C:r*C+C]))
    for y in range(H): rows.append(b'\0'+b'\x60\x60\x60'.join(i[y*W*3:(y+1)*W*3] for i in g))
c=lambda t,b:struct.pack('>I',len(b))+t+b+struct.pack('>I',zlib.crc32(t+b))
open(sys.argv[1]+'/sheet.png','wb').write(b'\x89PNG\r\n\x1a\n'+c(b'IHDR',struct.pack('>2I5B',W*C+C-1,len(rows),8,2,0,0,0))+c(b'IDAT',zlib.compress(b''.join(rows)))+c(b'IEND',b''))
P
