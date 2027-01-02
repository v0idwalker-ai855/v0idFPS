#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Pictures in between for PS5 games: src/fg5.c, gpu/hook5.c, gpu/blob5.c and gpu/fg5.c against a pretend game (tests/fg5_game.c)."""
import json, os, shutil, subprocess, sys, tempfile, threading, time
here = os.path.dirname(os.path.abspath(__file__)); tmp = tempfile.mkdtemp(); bad = 0; out = threading.Lock()
strict = ['-Wall', '-Wextra', '-Wno-format-truncation', '-Werror']
subprocess.check_call(['gcc', '-O2', *strict, '-o', tmp + '/game', here + '/fg5_game.c', '-lm', '-lpthread'])
subprocess.check_call(['gcc', '-g', '-O1', *strict, '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DFG5_SETTLED=3000', '-DSILENT=20000', '-DFINE5=6', *(['-DLAB'] if os.environ.get('VF_LAB') else []), '-I' + here + '/../src', '-o', tmp + '/host', *[here + f for f in ('/fg5_main.c', '/../src/fg5.c', '/../src/safe.c', '/plat_host.c')]])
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
    if db: check(f'... the packets, run: {p["db"]} dB from the true one, only mixed {p["mix"]}', p['runs'] == 4 and p['words'] == 300 and p['db'] > p['mix'] + 6, p)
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
def lighter():
    r = Run('v'); on = wait(lambda: r.st and r.st[-1][0] == 2 and r.text().count('made lighter') >= 1 and r.st[-1][1] >= 28, 60); time.sleep(4); p = r.ask()
    check('only the lightest way leaves the game its time: found by itself, while it runs, nothing lost', on and 'paused' not in r.text() and p['level'] == 1 and r.st[-1][1] >= 28 and fine(p), (r.st[-3:], p, r.text()))
    time.sleep(14); check('... and stays there, after one more try at most', r.ask()['level'] == 1 and r.text().count('ours made better') <= 1 and r.text().count('made lighter') >= 1 and r.st[-1][0] == 2); r.end()
def early():
    r = works('a game that waits until it hears that its picture shows', 'J'); time.sleep(6); check('... keeps its 30, does not lose a place on the TV each time', 'paused' not in r.text() and 'lighter' not in r.text() and all(x[1] >= 27 for x in r.st[-3:]), (r.st[-5:], r.text())); r.end()
    r = Run('JM'); on = r.state(2, 30); time.sleep(8); p = r.ask(); check('... the same with one picture of ours', on and fine(dict(p, twice=0)) and p['made'] > 80 and 'paused' not in r.text() and all(x[1] >= 27 for x in r.st[-3:]), (r.st[-5:], p, r.text())); r.end()
def ends(r): r.end()
def fast120():
    r = Run('TS', want='b'); r.say('B'); ok = wait(lambda: 'in between on' in r.text(), 40); time.sleep(6); p = r.ask(); fps = [x[1] for x in r.st[-1:]]; made = [x[2] for x in r.st[-1:]]
    check('a TV at 120 Hz and a game that holds 60, both wanted: 60 of its own and 60 in between', ok and p['wrong'] == 0 and p['badargs'] == 0 and p['torn'] == 0 and p['order'] <= 2 and all(54 < x < 64 for x in fps) and all(x > 50 for x in made), (p, fps, made, r.text()[-900:]))
    r.say('b'); check('... and when the TV goes back to 60 Hz they stop', wait(lambda: 'the TV goes to 60 Hz' in r.text(), 5) and wait(lambda: r.st[-1][2] == 0, 5), r.text()[-500:]); ends(r)
    r = Run('T'); r.say('B'); time.sleep(14); p = r.ask(); check('... one that draws 30 gets none at 120 Hz', 'in between on' not in r.text() and p['lists'] == 0 and p['wrong'] == 0, (p, r.text()[-500:])); ends(r)
jobs = [fast120, plain, renamed, frozen, late, off, fast, slower, lighter, early, lambda: ends(works('3840 x 2160, looked through at a quarter of its size, the lighter way from the start', 'H')), lambda: ends(works('flip events, but the chip itself waits', 'EW')), lambda: ends(works('its library comes late', 'Z')),
  lambda: ends(refused('compressed pictures', 'D', 'compressed', [0, 0, 0])), lambda: ends(refused('pictures in lines', 'L', 'in lines', [0, 0, 0])), lambda: ends(refused('an option nobody knows', 'X', 'several kinds', [0, 0, 0])),
  lambda: ends(refused('little memory for pictures', 'Y', 'too little memory', [0, 0, 0])), lambda: ends(refused('the system takes no more pictures', 'R', 'does not take more pictures', [1, 1, 1])),
  lambda: ends(refused('the system does not take our flip', 'N', 'did not take ours', [1, 0, 0])), lambda: ends(refused('lists nearly full', 'F', 'no room in its lists')), lambda: ends(refused('lists that go on in another way', 'U', 'in an unknown way')),
  lambda: ends(refused('a TV at 120 Hz', 'T', 'not run at 60')), lambda: ends(refused('goes by flip events alone', 'E', "TV's word", [0, 0, 0])), lambda: ends(refused('flips from the processor', 'P', 'in another way', [0, 0, 0])),
  lambda: ends(refused('code that is not free', '-', 'no room at the end of its code', code='100000100'))]
def chip():
    r = Run('B'); no = r.state(3, 60); p = r.ask(); check('a chip that never reports: four lists, then nothing more', no and p['lists'] == 4 and 'chip is behind' in r.text() and p['badargs'] == 0 and p['imports'] == 1, (p, r.text())); r.end()
jobs.append(chip)
def whole(tid='PPSA10001', port='18973', flags='A', again=False, extra={}):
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
    g = subprocess.Popen([tmp + '/game', root, tid, flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=dict(os.environ, **extra)); g.stdout.readline(); L = lambda: open(root + '/log').read()[-2500:]
    if again:                                 # 3840 x 2160 does not fit: at the next start it is told of a TV with 1080 lines
        no = wait(lambda: G() and G()['fgs'] == 4, 40); check('3840 x 2160 with 18 MB free: at the next start', no and '18 MB are free' in L() and 'base ' + tid + ' 1' in open(root + '/data/VoidFPS/config.txt').read(), (G(), L())); g.kill(); g.wait(); time.sleep(1.5)
        g = subprocess.Popen([tmp + '/game', root, tid, flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); g.stdout.readline(); on = wait(lambda: G()['fgs'] == 2, 40); time.sleep(5); g.stdin.write('p'); g.stdin.flush(); q = json.loads(g.stdout.readline())
        check('... then 1920 x 1080: 14 MB for one of ours would leave it 4, so none, and it is left alone', not on and '1920 x 1080' in L() and q['made'] == 0 and all(q[k] == 0 for k in ('wrong', 'badargs', 'order', 'lost', 'odd_cur', 'torn')), (q, G(), L())); req('/api/quit'); p.wait(10); g.kill(); g.wait(); return
    def ask(): g.stdin.write('p'); g.stdin.flush(); return json.loads(g.stdout.readline())
    on = wait(lambda: 'in between on' in L(), 40); time.sleep(6); q = ask(); s = G(); check(tid + (', in a hurry' if extra else '') + ', the whole program: limit lifted, then ours in between, base counted without ours', on and q['rate'] == 0 and q['made'] > 90 and fine(q) and 26 <= s['fps'] <= 33, (q, s, L()))
    if tid == 'PPSA38500':
        check('... goes too fast without its limit: it is off only for them, that is said', G()['slow'] == 1 and 'its limit is off only while' in open(root + '/log').read(), (G(), L()))
        g.stdin.write('r'); g.stdin.flush(); time.sleep(.6); a = ask(); time.sleep(2); b = ask(); check('... asks for its 30 again meanwhile, as menus do: goes on', b['rate'] == 0 and b['lists'] > a['lists'] + 45 and fine(b), (a, b))
    req('/api/set?k=fg&v=0&t=' + tid); time.sleep(1); a = ask(); time.sleep(1); b = ask(); check('... switched off on its page', a['lists'] == b['lists'] and fine(b), (a, b))
    if tid == 'PPSA38500': check('... one that goes too fast: has its limit back then', wait(lambda: ask()['rate'] == 1, 6) and G()['slow'] == 1, (ask(), G()))
    req('/api/set?k=fg&v=1&t=' + tid); wait(lambda: ask()['lists'] > b['lists'] + 20, 15)
    req('/api/quit'); rc = p.wait(10); time.sleep(1); a = ask(); time.sleep(1); b = ask(); check('... ends: all imports are back', rc == 0 and b['imports'] == 1 and a['lists'] == b['lists'] and b['untouched'] > a['untouched'] + 15 and fine(b), (rc, a, b, L())); g.kill(); g.wait()
jobs.insert(0, whole)
jobs.append(lambda: whole('PPSA10004', '18981', 'A', extra={'VF_HURRY': '200', 'VF_VMAS': '150'}))          # names its pictures right at its start: held until they are listened to
def smaller(tid='PPSA10002', port='18976'): whole(tid, port, 'AG', True)
jobs.append(smaller)
def room(name, flags, port, first, then, tid='PPSA10003'):
    """No memory left for ours: what is done about it at the next start, what then happens, and what is kept."""
    import re, urllib.request
    src = here + '/../src'; root = tempfile.mkdtemp(dir=tmp); names = re.search(r'^SRC := (.*)', open(here + '/../Makefile').read(), re.M)[1].split()
    subprocess.check_call(['gcc', '-g', '-O1', '-Wall', '-Wextra', '-Wno-format-truncation', '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-DFG5_SETTLED=3000', *(['-DROOM_EARLY=6000'] if then in ('hangs', 'lost') else []), '-I' + src, '-I' + src + '/../bar/include', '-D_GNU_SOURCE', '-o', tmp + '/vf' + port, *[here + '/../' + f for f in names], here + '/plat_host.c', '-lpthread', '-lm'])
    for d in ('run', 'data/VoidFPS', 'user/appmeta/' + tid): os.makedirs(f'{root}/{d}')
    json.dump({'contentVersion': '01.000.000', 'localizedParameters': {'defaultLanguage': 'en-US', 'en-US': {'titleName': 'x'}}, 'titleId': tid}, open(root + '/user/appmeta/' + tid + '/param.json', 'w'))
    req = lambda path, post=True: urllib.request.urlopen(urllib.request.Request(f'http://127.0.0.1:{port}{path}', method='POST' if post else 'GET', headers={'X-VoidFPS': '1'}), timeout=5).read()
    def G():
        try: return next((g for g in json.loads(req('/api/state', False))['games'] if g['id'] == tid), {'fgs': -1})
        except OSError: return None
    def program():
        q = subprocess.Popen([tmp + '/vf' + port], env=dict(os.environ, VF_ROOT=root, VF_PORT=port), stderr=open(root + '/log', 'a')); wait(G, 10); req('/api/set?k=active&v=1&t='); time.sleep(1.5); return q
    def start():
        q = subprocess.Popen([tmp + '/game', root, tid, flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); q.stdout.readline(); return q
    def stop(q): q.kill(); q.wait(); time.sleep(1.6)
    L = lambda: open(root + '/log').read()[-3000:]; cfg = lambda: open(root + '/data/VoidFPS/config.txt').read()
    p = program(); g = start(); time.sleep(14); quiet = 'big sizes' not in L(); stop(g); req('/api/set?k=fg&v=1&t=' + tid); time.sleep(.5)
    g = start(); no = wait(lambda: G()['fgs'] in (3, 4), 40); check(name + ': ' + first, no and quiet and first in L() and (G()['fgs'] == 4) == (then != 'never') and ('room ' + tid + ' 1' in cfg()) == (then != 'never'), (G(), L())); stop(g)
    if then != 'never':
        req('/api/quit'); p.wait(10); p = program(); g = start()            # kept over a start of the program as well
        if then == 'works':
            on = wait(lambda: G()['fgs'] == 2, 40); time.sleep(5); g.stdin.write('p'); g.stdin.flush(); q = json.loads(g.stdout.readline())
            check('... then there is room, all places changed alike', on and q['made'] > 80 and all(q[k] == 0 for k in ('wrong', 'badargs', 'order', 'lost', 'odd_cur', 'torn')) and 'room ' + tid + ' 2' in cfg(), (q, G(), L()))
            open(root + '/unlisted', 'w').close(); time.sleep(2); os.remove(root + '/unlisted'); time.sleep(2); ok = 'room ' + tid + ' 2' in cfg() and L().count('started, process ' + str(g.pid)) == 1; stop(g)
            g = start(); check('... it leaves the list as it closes and is in it once more: no start, what is known stays', ok and wait(lambda: G()['fgs'] == 2, 40), (ok, G(), L())); stop(g)
            req('/api/set?k=fg&v=0&t=' + tid); n = L().count('less memory') + L().count('instead of'); g = start(); time.sleep(3); check('... without them it has all of it', L().count('less memory') + L().count('instead of') == n, L()); stop(g)
        elif then == 'hangs':
            time.sleep(12); still = g.poll() is None; stop(g); check('... it shows nothing and is closed by hand: said, never again', still and 'showed nothing and closed' in L() and 'room ' + tid + ' 3' in cfg(), (L(), cfg()))
        elif then == 'lost':
            wait(lambda: 'room ' + tid + ' 4' in cfg(), 10); p.kill(); p.wait(); stop(g); p = program(); check('... everything goes down with it: said at the next start, never again', 'ended is not known' in L() and 'room ' + tid + ' 3' in open(root + '/data/VoidFPS/config.txt').read(), (L(), cfg()))
            n = L().count('instead of'); g = start(); time.sleep(3); check('... it has all of its memory', L().count('instead of') == n, L()); stop(g)
        else:
            gone = wait(lambda: g.poll() is not None, 10); time.sleep(1.6); check('... it closes early: said, never again', gone and 'gets all of it again' in L() and 'room ' + tid + ' 3' in cfg(), (L(), cfg()))
            g = start(); no = wait(lambda: G()['fgs'] == 3, 40); check('... it runs as before, and that is all', no and g.poll() is None and 'not done again' in L(), (G(), L())); stop(g)
    req('/api/quit'); p.wait(10)
jobs += [lambda: room('a block of a fixed size', 'Ap', '18977', '5 times in its code', 'works'), lambda: room('... in a game that keeps its limit', 'Ap', '18963', '5 times in its code', 'works', 'PPSA38500'), lambda: room('... and the system does not say what is free', 'Ape', '18978', '5 times in its code', 'works'),
  lambda: room('... a game that cannot live with less', 'Aq', '18979', '5 times in its code', 'closes'), lambda: room('... one that hangs', 'Aph', '18966', '5 times in its code', 'hangs'), lambda: room('... one that takes the console with it', 'Aph', '18965', '5 times in its code', 'lost'), lambda: room('a block that is there ten times, and its number of pages as well', 'Apx', '18964', '10 times in its code', 'works'), lambda: room('two such sizes', 'Apm', '18970', 'more than one size', 'never'),
  lambda: room('a size that is a constant as well', 'Apc', '18969', 'among its constants', 'never'), lambda: room('a game that asks how much there is', 'As', '18968', 'asks how much memory there is', 'works')]
jobs.append(lambda: ends(works('the system does not say how much is free, there is enough', 'e')))
jobs.append(lambda: ends(refused('has the function for its lists and never calls it', 'Q', 'never calls it', [0, 0, 0])))
jobs.append(lambda: whole('PPSA38500', '18974', 'AS'))
jobs.append(lambda: whole('PPSA38500', '18975', 'A'))
def alone(name, flags, text='', db=0):
    """Memory for one picture of ours only: the chip waits until it has left the TV, after it was seen that it can."""
    r = Run(flags); on = r.state(2, 30); time.sleep(6); p = r.ask(); check(name + ': one picture of ours, before each of the game\'s, never drawn into while it shows', on and p['made'] > 80 and all(p[k] == 0 for k in ('wrong', 'badargs', 'order', 'lost', 'odd_cur', 'torn')) and p['ours'] == 1 and p['unmaps'] == 0 and text in r.text(), (r.st[-3:], p, r.text()))
    if db: check(f'... {p["words"]} words, {p["db"]} dB from the true one, only mixed {p["mix"]}', p['words'] == 300 + 32 and p['db'] > p['mix'] + 6, p)
    check('... it was looked whether the chip would be let go', 'the chip would wait at' in r.text(), r.text()); return r
def tight():
    os.environ['FG5_ROOM'] = '130'; r = Run('H'); os.environ.pop('FG5_ROOM'); on = r.state(2, 30); time.sleep(4); p = r.ask(); check('3840 x 2160 with 130 MB free, as one big game has with less of its own: two of ours fit', on and p['made'] > 60 and fine(p) and 'one picture of ours' not in r.text(), (p, r.text())); r.end()
def never():
    r = Run('MI'); no = r.state(3, 60); time.sleep(1); p = r.ask(); check('a TV that never says when ours is gone: found out with one picture, the chip is never told to wait, said', no and 'would wait for ever' in r.text() and p['made'] == 1 and p['lists'] == 1 and p['words'] == 300 and p['wrong'] == p['badargs'] == p['lost'] == 0 and p['imports'] == 1, (p, r.text())); r.end()
jobs += [lambda: ends(alone('60 MB free', 'M', 'one picture of ours', 1)), lambda: ends(alone('3840 x 2160 with 76 MB free, as one big game leaves on one console', 'HM')), lambda: ends(works('hardly any ordinary memory: our code in the other kind', 'O')),
  lambda: ends(refused('18 MB free, 3840 x 2160', 'G', '18 MB are free', [0, 0, 0])), never, tight]
for k, how in (('full', 0), ('half', 0), ('full', 1), ('half', 1), ('quarter', 1)):
    for l in subprocess.run([tmp + '/game', 'pictures', k, str(how)], capture_output=True, text=True).stdout.splitlines():
        x, y, a, b, w = map(float, l.split()); check(f'{k} size, made {how} lighter, another scene: the new picture as it is' if x > 1000 else f'{k} size, made {how} lighter, moved by {x:.0f}, {y:.0f}: {a} dB, only mixed {b}', w == 0 and (x > 1000 or a > b + 6 or a > 90 or (x > 60 and k == 'full')), l)
left = list(jobs)[int(os.environ.get('FROM', '0')):]; pick = threading.Lock()
def worker():
    while True:
        with pick: j = left.pop(0) if left else None
        if not j: return
        try: j()
        except Exception as e: check(f'a test broke: {e!r}', False)
ts = [threading.Thread(target=worker) for _ in range(int(os.environ.get('JOBS', '2')))]
[t.start() for t in ts]; [t.join() for t in ts]
shutil.rmtree(tmp); print('all good' if not bad else f'{bad} FAILED'); sys.exit(bool(bad))
