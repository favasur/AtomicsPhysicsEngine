"""Runs the game's own tests, one at a time and never beside a game that is being played.

Usage: python tools/test.py [--exe NAME] WHAT
  look SECONDS WORDS...   one test, such as: look 200 terrain survival curios stones. Tells its log (docs/terrain.txt, powers.txt) and
                          makes half-size copies of its pictures in docs/small. Stops after SECONDS
  menu                    every control of the start menu
  speed [vulkan dx12 opengl]   frames a second at every quality; without a name all three, one after the other
  switch                  bin/AtomicsNext.exe becomes the game that Play.bat starts. The one before stays as AtomicsEngine.old.exe
NAME is AtomicsDev for look and AtomicsNext for the others unless you say otherwise (native/build_fast.bat dev, next).
"""
import filecmp, glob, msvcrt, os, shutil, subprocess, sys, tempfile, time
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
BIN, DOCS = os.path.join(ROOT, 'native', 'bin'), os.path.join(ROOT, 'docs')
GAME = 'AtomicsEngine.exe'


def playing():
    now = subprocess.run(['tasklist'], capture_output=True, text=True, errors='replace').stdout.lower()
    return any(n.lower() in now for n in (GAME, 'AtomicsVoxelEngine.exe'))  # the second is its name up to 1.14


def not_beside_the_player():
    if playing(): sys.exit('The game is being played: nothing was tested. Try again later.')


def card():
    """the graphics card for one test at a time, over all copies of the project. Windows lets go of it when this ends"""
    f = open(os.path.join(tempfile.gettempdir(), 'atomics_test.lock'), 'a+b')
    while True:
        try:
            f.seek(0)
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
            return f
        except OSError: time.sleep(1)


def text(name):
    try: return open(os.path.join(DOCS, name), encoding='utf-8', errors='replace').read()
    except OSError: return ''


def run(exe, seconds, report, *args):
    """whether it came to its end by itself"""
    not_beside_the_player()
    path = os.path.join(BIN, exe + '.exe')
    if not os.path.exists(path): sys.exit(f'{path} is not there. Build it first: native\\build_fast.bat {"dev" if exe == "AtomicsDev" else "next"}')
    os.makedirs(os.path.join(ROOT, 'saves'), exist_ok=True)
    if os.path.exists(os.path.join(DOCS, report)): os.remove(os.path.join(DOCS, report))
    t = time.time()
    try: code = subprocess.run([path, *args], cwd=BIN, timeout=seconds).returncode
    except subprocess.TimeoutExpired: code = f'stopped after {seconds} s'
    print(f'exit {code}, {time.time() - t:.0f} s', flush=True)
    return code == 0


def look(exe, seconds, *words):
    since = time.time()
    report = next((w + '.txt' for w in ('powers', 'menu') if w in words), 'terrain.txt')
    good = run(exe, int(seconds), report, '--beach-shot', *words)
    log = text(report)
    print(log)
    try: from PIL import Image
    except ImportError: Image = None
    small = os.path.join(DOCS, 'small')
    for f in sorted(glob.glob(os.path.join(DOCS, '*.png'))):
        if os.path.getmtime(f) < since: continue
        if not Image: print(f); continue
        os.makedirs(small, exist_ok=True)
        to = os.path.join(small, os.path.basename(f)[:-4] + '.jpg')
        Image.open(f).convert('RGB').resize((960, 540)).save(to, quality=88)
        print(to)
    return good and bool(log) and 'FAILED' not in log


def menu(exe):
    good = run(exe, 100, 'menu_nav.txt', '--shot')
    lines = text('menu_nav.txt').splitlines()
    bad = [l for l in lines if ' ok' not in l]
    print(f'{len(lines) - len(bad)} of {len(lines)} ok', *bad, sep='\n')
    return good and bool(lines) and not bad


def speed(exe, *apis):
    good = True
    for api in apis or ('vulkan', 'dx12', 'opengl'):
        print(f'== {api}')
        good &= run(exe, 420, 'speed.txt', f'--{api}', '--beach-shot', 'speed', 'short') and ' fps' in text('speed.txt')
        print(*(l[:96] for l in text('speed.txt').splitlines() if 'fps' in l or 'error' in l.lower()), sep='\n')
    return good


def switch():
    not_beside_the_player()
    new, now = os.path.join(BIN, 'AtomicsNext.exe'), os.path.join(BIN, GAME)
    if not os.path.exists(new): sys.exit('There is no AtomicsNext.exe. Build it first: native\\build.bat next')
    if os.path.exists(now):
        if filecmp.cmp(new, now, False): return print('Play.bat already starts this build.') or True
        shutil.copy2(now, now[:-4] + '.old.exe')
    shutil.copy2(new, now)
    print('Play.bat now starts the new build.')
    return True


if __name__ == '__main__':
    a = sys.argv[1:]
    exe = None
    if a[:1] == ['--exe']: exe, a = a[1].removesuffix('.exe'), a[2:]
    if not a or a[0] not in ('look', 'menu', 'speed', 'switch') or a[0] == 'look' and len(a) < 3: sys.exit(__doc__)
    if a[0] == 'switch': sys.exit(not switch())
    lock = card()
    if a[0] == 'look': good = look(exe or 'AtomicsDev', *a[1:])
    elif a[0] == 'menu': good = menu(exe or 'AtomicsNext')
    else: good = speed(exe or 'AtomicsNext', *a[1:])
    print('PASSED' if good else 'NOT PASSED')
    sys.exit(not good)
