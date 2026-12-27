"""Tests the installer on copies of a plain GarlicOS card. Usage: test/install-test.py GARLIC [TEST_CARD]
GARLIC is the unpacked official "CopyPasteOnTopOfStock" download (folders misc and roms); its files are not in this repo.
TEST_CARD, if given, is a folder with the same layout from Clove's early test version, to check updating it."""
import concurrent.futures as cf, hashlib, os, pathlib, shutil, subprocess, sys, tempfile
ROOT = pathlib.Path(__file__).resolve().parent.parent; GARLIC = pathlib.Path(sys.argv[1]).resolve(); EARLY = pathlib.Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
md5 = lambda b: hashlib.md5(b).hexdigest()
def tree(p): return {str(f.relative_to(p)): md5(f.read_bytes()) for f in p.rglob('*') if f.is_file()}
class Card:
    def __init__(s, src=GARLIC, unpack=True):
        s.dir = pathlib.Path(tempfile.mkdtemp(prefix='clove-')); s.sd, s.misc = s.dir / 'sd', s.dir / 'misc'
        skip = lambda d, names: [n for n in names if n in ('rootfs.img', 'retroarch', 'modules', 'dtbs', 'uImage', 'BIOS', 'font') or n.startswith('._')]
        shutil.copytree(src / 'roms', s.sd, ignore=skip); shutil.copytree(src / 'misc', s.misc, ignore=skip); (s.sd / 'Roms/APPS').mkdir(parents=True, exist_ok=True); (s.sd / 'CFW/retroarch').mkdir(exist_ok=True)
        s.before, s.misc_before = tree(s.sd), tree(s.misc)
        if unpack: s.unpack()
    def unpack(s):
        c = s.sd / 'Roms/APPS/clove'; c.mkdir(exist_ok=True); b = (ROOT / 'build/clove').read_bytes(); subprocess.run(['cp', '-c', ROOT / 'build/clove', c / 'clove'], stderr=subprocess.DEVNULL).returncode and (c / 'clove').write_bytes(b); (c / 'clove.md5').write_text(md5(b) + '  clove\n'); shutil.copy(ROOT / 'assets/Clove.sh', s.sd / 'Roms/APPS/Clove.sh')
    def run(s, keys):
        p = s.sd / 'Roms/APPS/clove/clove'; p = p if p.exists() else s.sd / 'CFW/clove/clove'
        r = subprocess.run([ROOT / 'build/clove-preview', 'setup', s.sd, s.misc, 'fonts', keys, s.dir], env={**os.environ, 'CLOVE_SELF': str(p)}, capture_output=True, text=True, timeout=100)
        assert 'closed' in r.stdout and 'ERROR' not in r.stderr and 'runtime error' not in r.stderr, r.stdout[-600:] + r.stderr[-1500:]; return r.stdout + r.stderr
    def start(s): return (s.sd / 'CFW/start').read_bytes()
    def runs(s):   # the console can start: GarlicOS's own start file, or ours with everything it needs
        t = s.start(); return b'CFW/clove/home.sh' not in t or (s.sd / 'CFW/clove/clove').read_bytes() == (ROOT / 'build/clove').read_bytes() and (s.sd / 'CFW/clove/home.sh').exists()
    def end(s): shutil.rmtree(s.dir)
OURS, OLDER, RAM = '603d7573f88470b82a1935fc35423ba5', '6fc67680b4313945892d0aa6f671992b', '9ab21d30851813aab3a13225ea76d6f5'
def check_installed(c, pictures):
    assert (c.sd / 'CFW/clove/clove').read_bytes() == (ROOT / 'build/clove').read_bytes(); assert not (c.sd / 'Roms/APPS/clove').exists()
    for n in ('Reader', 'Music', 'RetroArch', 'Clove'): assert (c.sd / f'Roms/APPS/{n}.sh').exists(), n
    r = subprocess.run([sys.executable, ROOT / 'test/test_startup.py', c.sd / 'CFW/start'], capture_output=True, text=True); assert r.returncode == 0 and r.stdout.count('ok ') == 11, r.stdout + r.stderr
    j = list((c.sd / 'CFW/lang').glob('*.json')) + [c.sd / 'CFW/skin/settings.json']; assert len(j) == 20 and all('"retroarch-label": "Home"' in f.read_text() for f in j)
    assert md5((c.misc / 'ramdisk.img').read_bytes()) == (OURS if pictures else RAM); assert not list(c.dir.rglob('*.new')), 'left-over .new file'
def check_removed(c):
    now = tree(c.sd); lost = {k for k, v in c.before.items() if now.get(k) != v}; assert not lost, lost
    extra = {k for k in now if k not in c.before and not k.startswith('CFW/garlic-backup/')}; assert extra <= {'CFW/start.garlic'}, extra
    m = tree(c.misc); assert all(m[k] == v for k, v in c.misc_before.items()) and set(m) - set(c.misc_before) <= {'ramdisk.old'}
def plain():
    c = Card(); c.run('!aw!'); check_installed(c, False); assert tree(c.misc) == c.misc_before; assert 'step' in c.run('aw'); check_installed(c, False); c.run('dd!a!daw!'); check_removed(c); return c
def pictures():
    c = Card(); c.run('da!ua!daw!'); check_installed(c, True)
    r = subprocess.run([sys.executable, ROOT / 'test/check-ramdisk.py', c.misc / 'ramdisk.old', c.misc / 'ramdisk.img', c.dir], capture_output=True, text=True); assert r.returncode == 0, r.stderr
    c.run('dauaw'); check_installed(c, False); c.run('dauadaw'); check_installed(c, True); c.run('ddadaw'); check_removed(c); return c
def refuses(change, words):
    def f():
        c = Card(); change(c); a, b = tree(c.sd), tree(c.misc); out = c.run('aw!'); assert words in out, out[-500:]; assert tree(c.sd) == a and tree(c.misc) == b; return c
    return f
def interrupted():   # stopped after every step, then finished; the same for removing
    for k in range(1, 7):
        c = Card(); c.run('dauada' + str(k) + 'i'); assert c.runs(), k
        if not (c.sd / 'Roms/APPS/Clove.sh').exists(): c.unpack()
        c.run('aw' if md5((c.misc / 'ramdisk.img').read_bytes()) == OURS else 'dauadaw'); check_installed(c, True)
        if k < 5: c.run('ddada' + str(k) + 'i'); assert c.runs(), -k
        if k < 4: c.unpack(); c.run('aw'); assert c.runs()
        c.end()
    return Card(unpack=False)
def cannot_write():
    c = Card(); d = c.sd / 'CFW/lang'; os.chmod(d, 0o555); out = c.run('aw!'); os.chmod(d, 0o755); assert 'Could not write' in out and c.runs(); return c
def early():
    c = Card(EARLY); pic = md5((c.misc / 'ramdisk.img').read_bytes()) == OLDER; st = {k: v for k, v in c.before.items() if '/state/' in k}; c.run('adaw!' if pic else 'aw!'); check_installed(c, pic); now = tree(c.sd)
    assert all(now.get(k) == v for k, v in st.items()) and not (c.sd / 'CFW/home').exists() and not (c.sd / 'Roms/APPS/reader/reader').exists(); c.run('ddadaw')
    g = tree(GARLIC / 'roms'); now = tree(c.sd); assert all(now[k] == g[k] for k in ('CFW/start', 'CFW/lang/English.json', 'CFW/skin/settings.json', 'CFW/skin/ic-retroarch-n.png', 'CFW/skin/ic-retroarch-f.png')); return c
def w(p, b): return lambda c: ((c.sd / p).parent.mkdir(parents=True, exist_ok=True), (c.sd / p).write_bytes(b))
T = {'install, repeat, remove': plain, 'with charging pictures, off, on, remove': pictures, 'interrupted after every step': interrupted, 'card refuses a write': cannot_write,
     'other GarlicOS version': refuses(w('CFW/start', b'#!/bin/sh\n./main\n'), 'different GarlicOS'), 'no GarlicOS': refuses(lambda c: (c.sd / 'CFW/start').unlink(), 'was not found'),
     'damaged download': refuses(w('Roms/APPS/clove/clove', b'x' * 1000), 'was damaged'), "somebody else's Music.sh": refuses(w('Roms/APPS/Music.sh', b'#!/bin/sh\necho mine\n'), 'another app')}
if EARLY: T['update from the early test version'] = early
def go(n):
    try: c = T[n](); c.end(); return n, None
    except Exception as e: return n, f'{type(e).__name__}: {e}'
bad = 0
with cf.ThreadPoolExecutor(5) as ex:
    for n, e in ex.map(go, T): print('ok  ' if not e else 'FAIL', n, e or ''); bad += bool(e)
sys.exit(bad)
