"""Checks the colours in DESIGN.md: contrast, and greys that stay neutral on the console's 16-bit screen. Usage: test/check-colors.py"""
import pathlib, re, sys
doc = (pathlib.Path(__file__).resolve().parent.parent / 'DESIGN.md').read_text(); bad = 0
rows = re.findall(r'^\| `(\w+)` \| `#(\w{6})` \| `#(\w{6})` \|', doc, re.M); assert len(rows) == 8, rows
rgb = lambda h: [int(h[i:i + 2], 16) for i in (0, 2, 4)]
def lum(h): return sum(k * (c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4) for k, c in zip((.2126, .7152, .0722), (v / 255 for v in rgb(h))))
def contrast(a, b): a, b = sorted((lum(a), lum(b))); return (b + .05) / (a + .05)
for n, theme in enumerate(('Ink', 'Paper')):
    c = {r[0]: r[1 + n] for r in rows}
    for a, b, least in (('ink', 'ground', 12), ('dim', 'ground', 5.5), ('dim', 'panel', 4.5), ('ink', 'panel', 10), ('on', 'ink', 12), ('alert', 'ground', 4.5), ('icon', 'ground', 9), ('line', 'ground', 1.3)):
        k = contrast(c[a], c[b]); ok = k >= least; bad += not ok; print('ok  ' if ok else 'FAIL', theme, f'{a} on {b}: {k:.1f} (needs {least})')
    for name, h in c.items():
        r, g, b = rgb(h)
        if r == g == b and r not in (0, 255) and r & 4: bad += 1; print('FAIL', theme, name, 'turns greenish in 16-bit colour')
sys.exit(bad)
