"""Independent check: check.py OLD NEW DIR   Everything in ramdisk.img except the eight pictures must be identical. Writes the new pictures to DIR."""
import sys, zlib, struct
def entries(p):
    d = open(p, 'rb').read(); h = bytearray(d[:64]); want = struct.unpack('>I', h[4:8])[0]; h[4:8] = bytes(4)
    assert zlib.crc32(h) == want and zlib.crc32(d[64:]) == struct.unpack('>I', d[24:28])[0] and struct.unpack('>I', d[12:16])[0] == len(d) - 64, 'checksum'
    c, o, r = d[64:], 0, []
    while True:
        f = [c[o + 6 + 8 * k:o + 14 + 8 * k] for k in range(13)]; n, m = int(f[6], 16), int(f[11], 16); name = c[o + 110:o + 109 + m].decode(); s = -(-(o + 110 + m) // 4) * 4
        r.append((name, c[o:s], c[s:s + n])); o = -(-(s + n) // 4) * 4
        if name == 'TRAILER!!!': return d, r, c[o:]
a, ea, ra = entries(sys.argv[1]); b, eb, rb = entries(sys.argv[2])
assert len(a) == len(b) and ra == rb and a[8:24] == b[8:24] and a[28:64] == b[28:64] and len(ea) == len(eb); changed = []
for (n, h, x), (m, g, y) in zip(ea, eb):
    assert n == m and h == g and len(x) == len(y)
    if x != y: changed.append(n); open(sys.argv[3] + '/' + n.split('/')[-1], 'wb').write(y)
assert len(changed) == 8 and all(n.startswith('res/images/charger/battery_') for n in changed), changed
print('ramdisk.img: same size, checksums right, only the 8 pictures differ')
