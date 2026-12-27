#!/bin/sh
# Usage: ./package.sh   Makes dist/Clove-VERSION.zip from build/clove. Run ./build.sh and the tests first.
set -e; cd "$(dirname "$0")"; mkdir -p dist; python3 - <<'P'
import glob, hashlib, zipfile
v = open('VERSION').read().strip(); b = open('build/clove', 'rb').read(); assert ('Clove ' + v).encode() in b, 'build/clove is another version: run ./build.sh'
files = {'Clove.sh': open('assets/Clove.sh', 'rb').read(), 'clove/clove': b, 'clove/clove.md5': (hashlib.md5(b).hexdigest() + '  clove\n').encode(),
         'README.txt': open('assets/README.txt').read().replace('@VERSION@', v).replace('\n', '\r\n').encode(), 'LICENSE.txt': open('LICENSE', 'rb').read(), 'THIRD-PARTY.txt': open('THIRD-PARTY.md', 'rb').read(), **{f: open(f, 'rb').read() for f in sorted(glob.glob('licenses/*.txt'))}}
out = f'dist/Clove-{v}.zip'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for n, d in files.items(): i = zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0)); i.external_attr = (0o755 if n.endswith(('.sh', '/clove')) else 0o644) << 16; i.compress_type = zipfile.ZIP_DEFLATED; z.writestr(i, d)
d = open(out, 'rb').read(); print(f'{out}  {len(d) / 1e6:.1f} MB  sha256 {hashlib.sha256(d).hexdigest()}')
P
