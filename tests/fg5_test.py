#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pictures in between for PS5 games: src/fg5.c, gpu/hook5.c, gpu/blob5.c and gpu/fg5.c against a pretend game (tests/fg5_game.c)."""
import json, os, shutil, subprocess, sys, tempfile, threading, time
here = os.path.dirname(os.path.abspath(__file__)); tmp = tempfile.mkdtemp(); bad = 0; out = threading.Lock()
strict = ['-Wall', '-Wextra', '-Wno-format-truncation', '-Werror']
subprocess.check_call(['gcc', '-O2', *strict, '-o', tmp + '/game', here + '/fg5_game.c', '-lm', '-lpthread'])
subprocess.check_call(['gcc', '-g', '-O1', *strict, '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DFG5_SETTLED=3000', '-DSILENT=20000', '-I' + here + '/../src', '-o', tmp + '/host', *[here + f for f in ('/fg5_main.c', '/../src/fg5.c', '/plat_host.c')]])
def check(name, ok, info=''):
    global bad
    with out: bad += not ok; print(('ok    ' if ok else 'FAIL  ') + name, '' if ok else info, flush=True)
class Run:
    def __init__(s, flags, old=0, code=None, want='', keep=None):
        s.root = tempfile.mkdtemp(dir=tmp); os.makedirs(s.root + '/run'); s.log = s.root + '/log'
        s.g = subprocess.Popen([tmp + '/game', s.root, 'PPSA10001', flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); s.a = s.g.stdout.readline().split(); s.host(old, code, want)
    def host(s, old=0, code=None, want=''):
        a = s.a; s.h = subprocess.Popen([tmp + '/host', a[0], 'PPSA10001', code or a[1], a[2], a[3], str(old)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open(s.log, 'a'), text=True, env=dict(os.environ, VF_ROOT=s.root)); s.st = []
        threading.Thread(target=lambda p=s.h, l=s.st: [l.append(tuple(map(int, x.split()))) for x in p.stdout], daemon=True).start(); s.say(want)
    def say(s, c):
        if c: s.h.stdin.write(c); s.h.stdin.flush()
    def state(s, k, t): return wait(lambda: s.st and s.st[-1][0] == k, t)
    def ask(s): s.g.stdin.write('p'); s.g.stdin.flush(); return json.loads(s.g.stdout.readline())
    def text(s): return open(s.log).read()
    def quit(s): s.say('q'); return s.h.wait(5)
    def end(s): r = s.quit() if s.h.poll() is None else s.h.returncode; s.g.kill(); s.g.wait(); return r
def wait(f, t):
    e = time.time() + t
    while time.time() < e:
        if f(): return True
        time.sleep(.05)
    return False
def fine(p): return p['wrong'] == p['badargs'] == p['order'] == p['twice'] == p['lost'] == p['odd_cur'] == p['torn'] == 0
def works(name, flags, db=0):
    r = Run(flags); on = r.state(2, 25); time.sleep(6); p = r.ask(); check(name + ': works, ours before each of the game\'s, by turns, none lost', on and p['made'] > 90 and fine(p) and p['ours'] == 1, (r.st[-3:], p, r.text()))
    if db: check(f'... the packets, run: {p["db"]} dB from the true one, only mixed {p["mix"]}', p['runs'] == 4 and p['words'] == 226 and p['db'] > p['mix'] + 6, p)
    check('... base and made counted apart', 26 <= r.st[-1][1] <= 32 and abs(r.st[-1][2] - r.st[-1][1]) <= 3, r.st[-3:]); return r
def refused(name, flags, why, mapped=None, **k):
    r = Run(flags, **k); no = r.state(3, 60); time.sleep(1); p = r.ask(); check(name + ': not possible, says why, game untouched', no and why in r.text() and p['made'] == 0 and p['lists'] == 0 and p['imports'] == 1 and fine(p) and (mapped is None or [p['allocs'], p['unmaps'], p['releases']] == mapped), (r.st[-3:], p, r.text())); return r

def plain():
    r = works('a game at 30', '-', 1); r.say('m'); time.sleep(.6); a = r.ask(); time.sleep(1); b = r.ask(); check('... too hot: off, at once', a['lists'] == b['lists'] and b['untouched'] > a['untouched'] and r.st[-1][0] == 1, (a, b, r.st[-3:]))
    r.say('M'); check('... and on again', r.state(2, 12) and fine(r.ask())); r.say('w'); time.sleep(.6); a = r.ask(); time.sleep(1); b = r.ask(); check('... switched off: off', a['lists'] == b['lists'] and r.st[-1][0] == 0); r.say('W'); r.state(2, 12)
    time.sleep(1); ok = r.quit() == 0; time.sleep(1); a = r.ask(); time.sleep(1); b = r.ask(); check('... the end of the program: its imports are back, it goes on', ok and b['imports'] == 1 and a['lists'] == b['lists'] and b['untouched'] > a['untouched'] + 20 and fine(b), (a, b, r.text())); r.end()
def renamed():
    r = works('a game that names its pictures again', 'C'); r.g.stdin.write('g'); r.g.stdin.flush(); time.sleep(1.5); a = r.ask(); time.sleep(1); b = r.ask(); check('... left alone from then on, ours taken back', a['lists'] == b['lists'] and b['unregs'] == 1 and b['wrong'] == b['badargs'] == 0, (a, b)); check('... says so', r.state(3, 30) and 'its pictures changed' in r.text(), r.text()); r.end()
def frozen():
    r = works('10 bit colours', 'K', 1); r.g.send_signal(19); time.sleep(.3); r.say('q'); ok = wait(lambda: r.h.poll() == 0, 5); r.g.send_signal(18); time.sleep(1.5); p = r.ask(); check('... the program ends while the game stands still', ok and fine(p) and p['queue'] < 4, (p, r.text())); r.end()
def late():
    r = Run('-', old=1); check('it was there before: at the next start', r.state(4, 3)); p = r.ask(); check('... untouched', p['imports'] == 1, p); r.end()
def off(): r = Run('-', want='w'); time.sleep(6); p = r.ask(); check('switched off: nothing is touched', r.st[-1][0] == 0 and p['imports'] == 1 and p['allocs'] == 0 and p['maps'] == 0, (p, r.st)); r.end()
def fast(): r = Run('S'); time.sleep(12); p = r.ask(); check('a game at 60: listens only, takes nothing', r.st[-1][0] == 1 and any(50 < x[1] < 65 for x in r.st) and p['maps'] == p['allocs'] == 0 and p['lists'] == 0 and fine(p), (p, r.st[-3:])); r.end()
def slower(): r = Run('V'); no = r.state(3, 90); p = r.ask(); check('it makes the game slower: off, and says so', no and 'slower by it' in r.text() and p['imports'] == 1 and p['wrong'] == p['order'] == p['badargs'] == 0, (p, r.text())); r.end()
def ends(r): r.end()
jobs = [plain, renamed, frozen, late, off, fast, slower, lambda: ends(works('3840 x 2160, looked through at half its size', 'H')), lambda: ends(works('flip events, but the chip itself waits', 'EW')), lambda: ends(works('its library comes late', 'Z')),
  lambda: ends(refused('compressed pictures', 'D', 'compressed', [0, 0, 0])), lambda: ends(refused('pictures in lines', 'L', 'in lines', [0, 0, 0])), lambda: ends(refused('an option nobody knows', 'X', 'several kinds', [0, 0, 0])),
  lambda: ends(refused('little memory for pictures', 'M', 'too little memory', [0, 0, 0])), lambda: ends(refused('little ordinary memory', 'O', 'too little ordinary memory', [0, 0, 0])), lambda: ends(refused('the system takes no more pictures', 'R', 'does not take more pictures', [1, 1, 1])),
  lambda: ends(refused('the system does not take our flip', 'N', 'did not take ours', [1, 0, 0])), lambda: ends(refused('lists nearly full', 'F', 'no room in its lists')), lambda: ends(refused('lists that go on in another way', 'U', 'in an unknown way')),
  lambda: ends(refused('a TV at 120 Hz', 'T', 'not run at 60')), lambda: ends(refused('goes by flip events alone', 'E', "TV's word", [0, 0, 0])), lambda: ends(refused('flips from the processor', 'P', 'in another way', [0, 0, 0])),
  lambda: ends(refused('code that is not free', '-', 'no room at the end of its code', code='100000100'))]
def chip():
    r = Run('B'); no = r.state(3, 60); p = r.ask(); check('a chip that never reports: four lists, then nothing more', no and p['lists'] == 4 and 'chip is behind' in r.text() and p['badargs'] == 0 and p['imports'] == 1, (p, r.text())); r.end()
jobs.append(chip)
def whole(tid='PPSA10001', port='18962'):
    """The program as it is, with its page: asks for 30 a second, lifted, then pictures in between."""
    import re, urllib.request
    src = here + '/../src'; root = tempfile.mkdtemp(dir=tmp); names = re.search(r'^SRC := (.*)', open(here + '/../Makefile').read(), re.M)[1].split()
    subprocess.check_call(['gcc', '-g', '-O1', '-Wall', '-Wextra', '-Wno-format-truncation', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DFG5_SETTLED=3000', '-I' + src, '-I' + src + '/../bar/include', '-D_GNU_SOURCE', '-o', tmp + '/vf' + port, *[here + '/../' + f for f in names], here + '/plat_host.c', '-lpthread', '-lm'])
    for d in ('run', 'data/VoidFPS', 'user/appmeta/' + tid): os.makedirs(f'{root}/{d}')
    json.dump({'contentVersion': '01.000.000', 'localizedParameters': {'defaultLanguage': 'en-US', 'en-US': {'titleName': 'x'}}, 'titleId': tid}, open(root + '/user/appmeta/' + tid + '/param.json', 'w'))
    p = subprocess.Popen([tmp + '/vf' + port], env=dict(os.environ, VF_ROOT=root, VF_PORT=port), stderr=open(root + '/log', 'w'))
    req = lambda path, post=True: urllib.request.urlopen(urllib.request.Request(f'http://127.0.0.1:{port}{path}', method='POST' if post else 'GET', headers={'X-VoidFPS': '1'}), timeout=5).read()
    def G():
        try: return next((g for g in json.loads(req('/api/state', False))['games'] if g['id'] == tid), None)
        except OSError: return None
    wait(G, 10); req('/api/set?k=active&v=1&t='); req('/api/set?k=fg&v=1&t=' + tid); time.sleep(.5)
    g = subprocess.Popen([tmp + '/game', root, tid, 'A'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); g.stdout.readline(); L = lambda: open(root + '/log').read()[-2500:]
    def ask(): g.stdin.write('p'); g.stdin.flush(); return json.loads(g.stdout.readline())
    on = wait(lambda: 'in between on' in L(), 40); time.sleep(6); q = ask(); s = G(); check(tid + ', the whole program: limit lifted, then ours in between, base counted without ours', on and q['rate'] == 0 and q['made'] > 90 and fine(q) and 26 <= s['fps'] <= 33, (q, s, L()))
    req('/api/set?k=fg&v=0&t=' + tid); time.sleep(1); a = ask(); time.sleep(1); b = ask(); check('... switched off on its page', a['lists'] == b['lists'] and fine(b), (a, b))
    if tid != 'PPSA10001': check('... one that goes too fast: has its limit back then', wait(lambda: ask()['rate'] == 1, 6) and G()['slow'] == 1, (ask(), G()))
    req('/api/set?k=fg&v=1&t=' + tid); wait(lambda: ask()['lists'] > b['lists'] + 20, 15)
    req('/api/quit'); rc = p.wait(10); time.sleep(1); a = ask(); time.sleep(1); b = ask(); check('... ends: all imports are back', rc == 0 and b['imports'] == 1 and a['lists'] == b['lists'] and b['untouched'] > a['untouched'] + 15 and fine(b), (rc, a, b, L())); g.kill(); g.wait()
jobs.insert(0, whole)
jobs.append(lambda: ends(refused('has the function for its lists and never calls it', 'Q', 'never calls it', [0, 0, 0])))
def known(tid='PPSA38500', port='18964'):
    """One that has its limit back because it goes too fast: wanted all the same, that must not be passed over in silence."""
    import re, urllib.request
    src = here + '/../src'; root = tempfile.mkdtemp(dir=tmp); names = re.search(r'^SRC := (.*)', open(here + '/../Makefile').read(), re.M)[1].split()
    subprocess.check_call(['gcc', '-g', '-O1', '-w', '-DFG5_SETTLED=3000', '-I' + src, '-I' + src + '/../bar/include', '-D_GNU_SOURCE', '-o', tmp + '/vf' + port, *[here + '/../' + x for x in names], here + '/plat_host.c', '-lpthread', '-lm'])
    for d in ('run', 'data/VoidFPS', 'user/appmeta/' + tid): os.makedirs(f'{root}/{d}')
    json.dump({'contentVersion': '01.000.000', 'localizedParameters': {'defaultLanguage': 'en-US', 'en-US': {'titleName': 'x'}}, 'titleId': tid}, open(root + '/user/appmeta/' + tid + '/param.json', 'w'))
    p = subprocess.Popen([tmp + '/vf' + port], env=dict(os.environ, VF_ROOT=root, VF_PORT=port), stderr=open(root + '/log', 'w')); L = lambda: open(root + '/log').read()[-2500:]
    req = lambda path, post=True: urllib.request.urlopen(urllib.request.Request(f'http://127.0.0.1:{port}{path}', method='POST' if post else 'GET', headers={'X-VoidFPS': '1'}), timeout=5).read()
    def up():
        try: return req('/api/state', False)
        except OSError: return None
    wait(up, 10); req('/api/set?k=active&v=1&t='); req('/api/set?k=fg&v=1&t=' + tid); time.sleep(.5)
    g = subprocess.Popen([tmp + '/game', root, tid, 'A'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); g.stdout.readline()
    check(tid + ', keeps its limit: said why there are no pictures in between', wait(lambda: 'goes too fast without its limit' in L(), 60), L()); req('/api/set?k=on&v=1&t=' + tid); check('... and with the limit off they are there', wait(lambda: 'in between on' in L(), 40), L())
    req('/api/quit'); p.wait(10); g.kill(); g.wait()
jobs.append(known)
for k in ('full', 'half'):
    for l in subprocess.run([tmp + '/game', 'pictures', k], capture_output=True, text=True).stdout.splitlines():
        x, y, a, b, w = map(float, l.split()); check(f'{k} size, another scene: the new picture as it is' if x > 1000 else f'{k} size, moved by {x:.0f}, {y:.0f}: {a} dB, only mixed {b}', w == 0 and (x > 1000 or a > b + 6 or a > 90 or (x > 60 and k == 'full')), l)
left = list(jobs); pick = threading.Lock()
def worker():
    while True:
        with pick: j = left.pop(0) if left else None
        if not j: return
        try: j()
        except Exception as e: check(f'a test broke: {e!r}', False)
ts = [threading.Thread(target=worker) for _ in range(int(os.environ.get('JOBS', '2')))]
[t.start() for t in ts]; [t.join() for t in ts]
shutil.rmtree(tmp); print('all good' if not bad else f'{bad} FAILED'); sys.exit(bool(bad))
