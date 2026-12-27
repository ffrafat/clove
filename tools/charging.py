"""Draws Clove's charging pictures into assets/charging. Usage: tools/charging.py   (needs only Python)
GarlicOS shows two sets, all 120x186: the .bmp.gz files, stored upside down, probably come from the bootloader; the battery_*.png inside
ramdisk.img are the animation. A PNG must have exactly the size of the one it replaces, so that nothing else in ramdisk.img moves."""
import gzip, math, os, struct, zlib
W, H = 120, 186
BLACK, WHITE, RED = (0, 0, 0), (255, 255, 255), (0xFF, 0x5A, 0x4A)     # Ink, see DESIGN.md
BOLT = [(66, 60), (39, 103), (57, 103), (54, 137), (81, 92), (63, 92)]

def rounded(x, y, x0, y0, w, h, r):                       # how much of the pixel at x, y is covered
    r = min(r, w / 2, h / 2); dx, dy = max(x0 + r - x, x - (x0 + w - r), 0), max(y0 + r - y, y - (y0 + h - r), 0)
    d = r - math.hypot(dx, dy) if dx and dy else min(x - x0, x0 + w - x, y - y0, y0 + h - y)
    return min(max(d + .5, 0), 1)
def polygon(x, y, p, r):                                  # the same for a polygon with corners rounded by r
    inside, near = False, 1e9
    for (ax, ay), (bx, by) in zip(p, p[1:] + p[:1]):
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax: inside = not inside
        t = min(max(((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2), 0), 1); near = min(near, math.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay)))
    return min(max((near if inside else -near) + r + .5, 0), 1)
def question(x, y):                                       # the "?" sign: most of a ring, a stem and a dot
    a = math.degrees(math.atan2(y - 82, x - 60)) % 360; ring = 5 - abs(math.hypot(x - 60, y - 82) - 15) if a >= 180 or a <= 90 else -9
    return min(max(max(ring, 5 - math.hypot(x - 45, y - 82)) + .5, 0), 1)
def picture(level, colour, sign):                         # level 0..1
    rows = []
    for j in range(H):
        row = []
        for i in range(W):
            x, y, c = i + .5, j + .5, (0, 0, 0)
            def over(k, v, c): return tuple(a + (b - a) * k for a, b in zip(c, v))
            c = over(rounded(x, y, 44, 5, 32, 8, 3), WHITE, c); c = over(rounded(x, y, 14, 17, 92, 164, 22), WHITE, c); c = over(rounded(x, y, 20, 23, 80, 152, 16), BLACK, c)      # an outline
            h = 140 * level; full = rounded(x, y, 26, 169 - h, 68, h, 10) if level else 0; c = over(full, colour, c)
            if sign == 'bolt': k = polygon(x, y, BOLT, 2.5); c = over(k, tuple(v * (1 - full) for v in WHITE), c)       # black where the battery is full
            elif sign == '?': c = over(max(question(x, y), rounded(x, y, 55, 92, 10, 20, 5), rounded(x, y, 55, 121, 10, 10, 5)), WHITE, c)
            else: c = over(max(rounded(x, y, 55, 56, 10, 48, 5), rounded(x, y, 55, 113, 10, 10, 5)), WHITE, c)
            row.append(tuple(int(v + .5) for v in c))
        rows.append(row)
    return rows
def bmp(rows, bits, new):                                 # a BMP starts with its bottom row, and upside down that is the picture's top row
    palette = b''
    if bits == 24: body = b''.join(bytes(v for r, g, b in row for v in (b, g, r)) for row in rows)
    else:
        near = lambda c, s: tuple(v // s * s for v in c); s = 1
        while len({near(c, s) for row in rows for c in row}) > 256: s *= 2
        colours = sorted({near(c, s) for row in rows for c in row}); at = {c: i for i, c in enumerate(colours)}
        palette = b''.join(bytes((b, g, r, 0)) for r, g, b in colours + [(0, 0, 0)] * (256 - len(colours))); body = b''.join(bytes(at[near(c, s)] for c in row) for row in rows)
    n = 256 if palette else 0; off = 54 + len(palette)
    head = struct.pack('<2sIIIIiiHHIIiiII', b'BM', off + len(body), 0, off, 40, W, H, 1, bits, 0, len(body), 0, 0, n, n)
    with open(new, 'wb') as f: gzip.GzipFile('', 'wb', 9, f, mtime=0).write(head + palette + body)
def png(rows, size):                                          # 8-bit RGBA, not interlaced, like the originals
    part = lambda k, d: struct.pack('>I', len(d)) + k + d + struct.pack('>I', zlib.crc32(k + d))
    image = zlib.compress(b''.join(b'\0' + b''.join(bytes(c) + b'\xff' for c in row) for row in rows), 9); fill = size - 57 - len(image) - 20
    assert fill >= 0, 'picture too large'           # 57: signature, IHDR, two empty chunks; 20: an empty comment, which fills the file up to its old size
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 6, 0, 0, 0)) + part(b'IDAT', image) + part(b'tEXt', b'Comment\0' + b' ' * fill) + part(b'IEND', b'')
SIZES = {'0': 26872, '1': 28276, '2': 29287, '3': 28476, '4': 25648, '5': 22866, 'charge': 26996, 'fail': 26511}      # of GarlicOS's own pictures
if __name__ == '__main__':
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../assets/charging'); os.makedirs(out, exist_ok=True); p = {str(i): picture(i / 5, WHITE, 'bolt') for i in range(6)}
    for i in range(6): bmp(p[str(i)], 24, f'{out}/{i}_charger_frame.bmp.gz')
    p['charge'] = picture(.12, RED, '!'); p['fail'] = picture(0, WHITE, '?'); bmp(p['charge'], 8, f'{out}/battery_low.bmp.gz')
    for k, n in SIZES.items(): open(f'{out}/battery_{k}.png', 'wb').write(png(p[k], n))
