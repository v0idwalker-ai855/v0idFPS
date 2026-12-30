#!/usr/bin/env python3
"""Runs the real program against pretend games (real processes) on Linux."""
import json, os, shutil, struct, subprocess, sys, tempfile, time, urllib.request
here = os.path.dirname(os.path.abspath(__file__)); src = here + '/../src'
tmp = tempfile.mkdtemp(); PORT = '18614'
san = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']
subprocess.check_call(['gcc', '-g', '-O1', '-Wall', '-Wextra', '-Wno-format-truncation', *san, '-I' + src, '-D_GNU_SOURCE', '-o', tmp + '/vf',
    *[f'{src}/{f}.c' for f in ('main', 'watch', 'unity', 'icall', 'unreal', 'clock', 'update', 'titles', 'assets', 'notices')], here + '/plat_host.c', '-lpthread', '-lm'])
subprocess.check_call(['gcc', '-O0', '-w', '-no-pie', '-o', tmp + '/game', here + '/fake_game.c', '-lm'])
bad = 0
def check(name, ok, info=''):
    global bad; bad += not ok; print(('ok    ' if ok else 'FAIL  ') + name, '' if ok else info)
def sfo(title, ver):
    kv = [(b'APP_VER', ver.encode() + b'\0'), (b'TITLE', title.encode() + b'\0')]
    keys = b''; data = b''; idx = b''
    for k, v in kv: idx += struct.pack('<HHIII', len(keys), 0x204, len(v), len(v), len(data)); keys += k + b'\0'; data += v
    ko = 20 + len(idx); return b'\0PSF' + struct.pack('<IIII', 0x101, ko, ko + len(keys), len(kv)) + idx + keys + data
class Con:
    def __init__(s, xom=False, keep=None, games=()):
        s.root = keep or tempfile.mkdtemp(dir=tmp)
        for d in ('run', 'data/VoidFPS', 'user/appmeta'): os.makedirs(f'{s.root}/{d}', exist_ok=True)
        for tid, name, ver in games:
            d = f'{s.root}/user/appmeta/{tid}'; os.makedirs(d, exist_ok=True)
            if tid[0] == 'C': open(d + '/param.sfo', 'wb').write(sfo(name, ver))
            else: json.dump({'contentVersion': ver, 'localizedParameters': {'defaultLanguage': 'en-US', 'en-US': {'titleName': name}}, 'titleId': tid}, open(d + '/param.json', 'w'))
        s.env = dict(os.environ, VF_ROOT=s.root, VF_PORT=PORT, ASAN_OPTIONS='detect_leaks=1'); s.env.pop('VF_XOM', None)
        if xom: s.env['VF_XOM'] = '1'
        s.err = open(s.root + '/log', 'a'); s.p = subprocess.Popen([tmp + '/vf'], env=s.env, stderr=s.err)
        for _ in range(100):
            try: s.state(); break
            except OSError: time.sleep(.05)
    def req(s, path, post=True, h={'X-VoidFPS': '1'}):
        return urllib.request.urlopen(urllib.request.Request(f'http://127.0.0.1:{PORT}{path}', method='POST' if post else 'GET', headers=h), timeout=5).read()
    def state(s): return json.loads(s.req('/api/state', False))
    def set(s, k, v, t=''): return json.loads(s.req(f'/api/set?k={k}&v={v}&t={t}'))
    def game(s, tid): return next((g for g in s.state()['games'] if g['id'] == tid), None)
    def stop(s): s.req('/api/quit'); rc = s.p.wait(10); check('  clean exit', rc == 0, open(s.root + '/log').read()[-1500:])
class Game:
    def __init__(s, con, tid, eng, flags='-'):
        s.p = subprocess.Popen([tmp + '/game', con.root, tid, eng, flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); s.first = json.loads(s.p.stdout.readline())
    def ask(s, c): s.p.stdin.write(c + '\n'); s.p.stdin.flush(); return s.p.stdout.readline().strip()
    def close(s): s.p.stdin.close(); s.p.wait()

c = Con(games=[('PPSA10001', 'Jeu "é" \\ 1', '01.000.000')])
g = Game(c, 'PPSA10001', 'ue'); check('nothing is touched before the app is opened', g.first['rate'] == 1, g.first); g.close()
base_text = g.first['text']
c.set('active', 1)
check('name with quotes', c.game('PPSA10001')['name'] == 'Jeu "é" \\ 1', c.game('PPSA10001'))
for e in ('ue', 'ue16', 'unity'):
    g = Game(c, 'PPSA10001', e); check(f'{e}: 30 becomes every refresh', g.first['rate'] == 0 and g.first['ret'] == 0 and g.first['handle'] == 0x1234567 and c.game('PPSA10001')['state'] == 2, (g.first, c.game('PPSA10001'))); g.close(); time.sleep(.3)
    c.set('on', 1, 'PPSA10001')
c.stop()
c = Con(); c.set('active', 1)
g = Game(c, 'PPSA10002', 'none'); s = c.game('PPSA10002'); check('an engine of its own: lifted as well', g.first['rate'] == 0 and s['state'] == 2, (g.first, s))
c.set('on', 0, 'PPSA10002'); time.sleep(.4); check('turned off in the running game', json.loads(g.ask('a'))['rate'] == 1); g.close(); time.sleep(.3)
g = Game(c, 'PPSA10002', 'none'); s = c.game('PPSA10002'); check('... and from the start', g.first['rate'] == 1 and s['state'] == 5 and s['on'] == 0, (g.first, s)); g.close()
g = Game(c, 'PPSA10003', 'ue', 'l'); check('import table filled late', g.first['rate'] == 0, g.first); g.close()
g = Game(c, 'PPSA10004', 'ue', 'm'); check('import in an engine module', g.first['rate'] == 0, (g.first, c.game('PPSA10004'))); g.close()
g = Game(c, 'PPSA10003', 'ue'); check('second start, from the remembered place', g.first['rate'] == 0, g.first); g.close()
g = Game(c, 'PPSA10005', 'ue', 'c'); time.sleep(1.4); check('closes soon after, once: still on', c.game('PPSA10005')['bad'] == 1)
g = Game(c, 'PPSA10005', 'ue', 'c'); time.sleep(1.4); check('... twice: off for that game', g.first['rate'] == 0 and c.game('PPSA10005')['bad'] == 2, c.game('PPSA10005'))
g = Game(c, 'PPSA10005', 'ue'); check('... and stays off', g.first['rate'] == 1 and c.game('PPSA10005')['state'] == 5, g.first); g.close()
g = Game(c, 'CUSA10008', 'ps4'); check('PS4 game: engine name next to the code', g.first['rate'] == 0 and c.game('CUSA10008')['engine'] == 1, (g.first, c.game('CUSA10008'))); g.close()
Game(c, 'PPSA10009', 'ue').close(); time.sleep(.2); c.set('hz120', 1, 'PPSA10009'); g = Game(c, 'PPSA10009', 'ue', 'E'); check('PS5 game, execute-only code that can be read', g.first['rate'] == 0 and g.first['mode'] == 15, (g.first, c.game('PPSA10009'))); g.close()
g = Game(c, 'PPSA91988', 'ue'); check('own ports are not touched', g.first['rate'] == 1 and not c.game('PPSA91988')); g.close()
Game(c, 'PPSA10006', 'ue').close(); time.sleep(.2); c.set('hz120', 1, 'PPSA10006'); c.set('on', 1, 'PPSA10006')
g = Game(c, 'PPSA10006', 'ue'); check('120 Hz asked for', g.first['mode'] == 15 and g.first['handle'] == 0x1234567 and g.first['rate'] == 0 and c.game('PPSA10006')['hz'] == 1, (g.first, c.game('PPSA10006'))); g.close()
time.sleep(.4); c.set('on', 1, 'PPSA10006'); g = Game(c, 'PPSA10006', 'ue', 't'); check('TV without 120 Hz: stays as it is', g.first['mode'] == 0 and g.first['handle'] == 0x1234567, g.first); g.close()
root = c.root; c.stop()
c = Con(keep=root); s = c.game('PPSA10006'); check('settings survive', s and s['hz120'] == 1 and c.game('PPSA10002')['on'] == 0 and c.game('PPSA10005')['bad'] == 2 and c.state()['active'] == 0, s)
old = c.p; c2 = Con(keep=root); check('a new copy replaces the old one', old.wait(5) == 0 and c2.p.poll() is None); c2.stop()
#LIVE
def rate(g, want, t=3):
    for _ in range(int(t / .05)):
        r = g.ask('r').split()
        if r == [str(want), '0', '1']: return True
        time.sleep(.05)
    return r
for flags, what in (('F', 'at each picture'), ('G', 'at each look at the pad')):
    c = Con(games=[('CUSA10030', 'Live', '01.00'), ('CUSA10031', 'Other', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10030', 'none', flags); L = lambda: (rate(g, 0, .1), c.game('CUSA10030'), open(c.root + '/log').read()[-1200:])
    check(f'live, {what}: starts lifted', g.first['rate'] == 0, g.first)
    c.set('on', 0, 'CUSA10030'); check('... its switch off: 30 again without asking', rate(g, 1) is True, L())
    c.set('on', 1, 'CUSA10030'); check('... on: 60 again', rate(g, 0) is True and c.game('CUSA10030')['live'] == 1, L())
    c.set('active', 0); check('... the big switch off: all off', rate(g, 1) is True and not any(x['on'] for x in c.state()['games']), L())
    c.set('on', 1, 'CUSA10030'); check('... only this game on', rate(g, 0) is True and [x['on'] for x in c.state()['games']].count(1) == 1, L())
    c.set('open', 1); check('... opening the app again moves nothing', c.state()['active'] == 0 and rate(g, 0) is True)
    c.set('active', 1); c.set('active', 0); c.set('active', 1); check('... three times in a row', rate(g, 0) is True, L())
    c.set('active', 0); rate(g, 1); c.stop(); c = Con(keep=c.root); c.set('open', 1); time.sleep(1.5); c.set('active', 0); time.sleep(.5); c.set('active', 1)
    check('... with a new copy of the program', rate(g, 0) is True, L()); g.close(); c.stop()
c = Con(games=[('CUSA10030', 'Live', '01.00')]); c.set('active', 0); g = Game(c, 'CUSA10030', 'none', 'F'); check('live, started while off', g.first['rate'] == 1, g.first)
c.set('active', 1); check('... then on, without starting it again', rate(g, 0) is True); g.close(); c.stop()
g = Game(c0 := Con(games=[('CUSA10030', 'Live', '01.00')]), 'CUSA10030', 'none', 'F'); c0.set('open', 1); check('opened while a game runs: 60 at once', rate(g, 0) is True); g.close(); c0.stop()
c = Con(xom=True, games=[('CUSA10030', 'Live', '01.00')]); c.set('active', 0); g = Game(c, 'CUSA10030', 'none', 'F'); c.set('active', 1); time.sleep(.5); check('protected: says it needs a new start', c.game('CUSA10030')['live'] == 2 and rate(g, 1, .1) is True, c.game('CUSA10030')); g.close(); c.stop()
c = Con(games=[('CUSA10488', 'Demo game', '01.05')]); c.set('open', 1); g = Game(c, 'CUSA10488', 'unity', 'VCF'); time.sleep(5); c.set('active', 0); time.sleep(1); r = g.ask('v').split(); off = rate(g, 1)
check('Unity, off while it runs: rate and movement back at 30', off is True and abs(float(r[0]) - 30) < .1, (off, r)); c.set('on', 1, 'CUSA10488'); time.sleep(5); r = g.ask('v').split()
check('... on again: rate and movement at 60', rate(g, 0) is True and abs(float(r[0]) - 60) < .1 and int(r[1]) <= 2, (r, open(c.root + '/log').read()[-2500:])); g.close(); c.stop()
c = Con(games=[('CUSA10030', 'Live', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10030', 'none', 'FH'); check('its function for pictures is never called: starts lifted', g.first['rate'] == 0)
c.set('active', 0); time.sleep(.5); c.set('active', 1); time.sleep(.3); c.set('active', 0); time.sleep(.3); check('... and switches still move', c.game('CUSA10030')['state'] == 5 and json.loads(g.ask('a'))['rate'] == 1, c.game('CUSA10030')); g.close(); c.stop()
c = Con(games=[('CUSA10030', 'Live', '01.00')]); c.set('open', 1)
for _ in range(2): Game(c, 'CUSA10030', 'none', 'c'); time.sleep(1.5)
g = Game(c, 'CUSA10030', 'none', 'F'); check('closed twice: off', c.game('CUSA10030')['on'] == 0 and g.first['rate'] == 1); c.set('on', 1, 'CUSA10030'); check('... and its owner can turn it on in the running game', rate(g, 0) is True, c.game('CUSA10030')); g.close(); c.stop()
os.environ['VF_LANG'] = '3'; c = Con(); s = c.state(); time.sleep(.3); l = open(c.root + '/log', encoding='utf-8').read(); check('says that it is installed, its version and who made it', '[banner] v0idFPS 0.' in l and '\nInstalado\nCreated by v0idwalker-ai855\n' in l, l); c.set('open', 1); check('language: as the console', s['lang'] == '' and s['sys'] == 'es' and 'Todos los juegos' in open(c.root + '/log').read(), s)
check('... chosen, wrong, and back', c.set('lang', 'ja')['lang'] == 'ja' and c.set('lang', 'xx')['lang'] == '' and c.set('lang', 'fr')['lang'] == 'fr'); c.stop(); c = Con(keep=c.root); check('... remembered', c.state()['lang'] == 'fr'); check('... auto', c.set('lang', 'auto')['lang'] == ''); c.stop(); del os.environ['VF_LANG']
c = Con(games=[('CUSA10040', 'Un', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10040', 'ue', 'WF'); L = lambda: open(c.root + '/log').read()[-2500:]
V = lambda: [float(x) for x in g.ask('w').split()]; near = lambda a, b: all(abs(x - y) < .01 for x, y in zip(a, b))
def wait(f, t=12):
    for _ in range(int(t / .1)):
        if f(): return True
        time.sleep(.1)
    return False
base = [30, 2, 0, 66.7, 0, 1, 4, 0, 0, 3, 1]
check('Unreal: its own limits go, the picture stays', wait(lambda: near(V(), [0, 1] + base[2:])), (V(), L()))
c.set('res', 125, 'CUSA10040'); c.set('gfx', 13, 'CUSA10040'); check('... all picture switches on, resolution at 125 %: never under the full one', wait(lambda: near(V(), [0, 1, 1, 100, 0, 0, 16, -.5, 0, 0, 0]), 3) and c.game('CUSA10040')['gcan'] == 15, (V(), L()))
g.ask('W'); check('... the game sets one again: held', wait(lambda: V()[3] == 100, 3), V())
sp = lambda n, x: (c.set('res', n, 'CUSA10040'), check(f'... resolution at {n} % of 50', wait(lambda: abs(V()[3] - x) < .1, 3) and c.game('CUSA10040')['res'] == n, (V(), L())))
sp(75, 40); check('... which leaves what the game does to save power', near(V()[4:6], [0, 1]), V()); sp(150, 100); sp(100, 50); c.set('res', 30, 'CUSA10040'); check('... not under 50', c.game('CUSA10040')['res'] == 100)
c.set('gfx', 1, 'CUSA10040'); check('... all but sharpness off: as the game had them last', wait(lambda: near(V(), [0, 1, 1, 50, 0, 1, 4, 0, 0, 3, 1]), 3), (V(), L()))
c.set('active', 0); c.set('gfx', 0, 'CUSA10040'); check('... everything off', wait(lambda: near(V(), base[:3] + [50] + base[4:]), 3), V()); check('... pictures are counted', 55 <= c.game('CUSA10040')['fps'] <= 66 and rate(g, 1) is not None, c.game('CUSA10040')); g.close(); c.stop()
c = Con(games=[('CUSA10041', 'Uy', '01.00')]); c.set('open', 1); c.set('gfx', 4, 'CUSA10041'); g = Game(c, 'CUSA10041', 'unity', 'VCG'); check('Unity: sharp textures, asked on the thread of the game', wait(lambda: g.ask('y') == '16 16 2 0 0', 16), (g.ask('y'), L()))
c.set('gfx', 0, 'CUSA10041'); check('... and back', wait(lambda: g.ask('y') == '-1 -1 1 0 0', 4), (g.ask('y'), L())); check('... nothing else was touched', wait(lambda: g.ask('r').split()[1:] == ['0', '1'], 3), g.ask('r')); g.close(); c.stop()
for kind, what, ok in ((1, 'sleeps the rest of 33 ms', 1), (2, 'the same, with nanosleep', 1), (3, 'waits for the TV twice', 1), (4, 'watches the clock itself', 0), (5, 'needs 30 ms to draw', 0)):
    c = Con(games=[('CUSA10050', 'Own', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10050', 'none', f'F{kind}'); S = lambda: c.game('CUSA10050'); L = lambda: open(c.root + '/log').read()[-1500:]
    wait(lambda: 25 <= S()['fps'] <= 33, 9); first = S()['fps']
    if ok:
        check(f'no known engine, {what}: 30, then 60', 25 <= first <= 33 and wait(lambda: S()['fps'] >= 55, 16), (first, S(), L()))
        time.sleep(10); check('... and stays', S()['fps'] >= 55 and S()['own'] == 0, (S(), L()))
        c.set('active', 0); check('... turned off: all put back', wait(lambda: g.ask('b') == '1 0', 3) and wait(lambda: S()['fps'] <= 33, 6), (g.ask('b'), S()))
    else: check(f'no known engine, {what}: tried, put back, and said', wait(lambda: S()['own'] == 1, 26) and g.ask('b') == '1 0', (S(), g.ask('b'), L()))
    g.close(); c.stop()
c = Con(games=[('CUSA10042', 'Ut', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10042', 'unity', 'VCF4'); check('Unity with a limit of its own: asked, though without a look at the pad it says so', wait(lambda: 'no look at the pad' in open(c.root + '/log').read(), 25), open(c.root + '/log').read()[-900:]); g.close(); c.stop()
c = Con(games=[('CUSA10060', 'Sh', '01.00')]); c.set('open', 1); c.set('gfx', 1, 'CUSA10060'); time.sleep(.6); g = Game(c, 'CUSA10060', 'none', 'FP'); L = lambda: open(c.root + '/log').read()[-2200:]; P = lambda: [int(x) for x in g.ask('p').split()]
check('PS4 game of no known engine: its pictures are made sharper', wait(lambda: c.game('CUSA10060')['sh'] == 2, 45), (c.game('CUSA10060'), L())); P(); time.sleep(1); r = P(); check('... one more list in each, nothing else changed', r[0] == 0 and r[1] > 40 and r[2:] == [0, 0], r)
c.set('gfx', 0, 'CUSA10060'); time.sleep(1.2); P(); time.sleep(.5); r = P(); check('... off, live', r[0] > 20 and r[1] == 0 and r[2:] == [0, 0], r); c.set('gfx', 1, 'CUSA10060'); time.sleep(1.2); P(); time.sleep(.5); check('... on, live', P()[1] > 20)
c.set('active', 0); check('... FPS off and on work as well', rate(g, 1) is not None and wait(lambda: g.ask('r').split()[0] == '1', 3), g.ask('r')); c.set('active', 1); check('... on', wait(lambda: g.ask('r').split()[0] == '0', 3), (g.ask('r'), L())); check('... pictures still counted', 55 <= c.game('CUSA10060')['fps'] <= 66, c.game('CUSA10060')); g.ask('q'); P(); time.sleep(.5); r = P(); check('... the game changes its pictures: they are left alone', r[0] > 20 and r[1] == 0 and r[2:] == [0, 0], r); g.close(); c.stop()
c = Con(games=[('CUSA10060', 'Sh', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10060', 'none', 'FP'); time.sleep(3); c.set('gfx', 1, 'CUSA10060'); check('... switched on too late: says so, touches nothing', wait(lambda: c.game('CUSA10060')['sh'] == 4, 3) and P()[1:] == [0, 0, 0], c.game('CUSA10060')); g.close(); c.stop()
# new versions
import hashlib, socket, threading
os.environ.update(VF_LOADER='18699', VF_GOOD='1', VF_TILE='2'); got = []
def loader():
    s = socket.create_server(('127.0.0.1', 18699))
    while True:
        k, _ = s.accept(); b = b''
        while d := k.recv(65536): b += d
        got.append(b); k.close()
threading.Thread(target=loader, daemon=True).start()
def send(c, b, v, h=None, hd={'X-VoidFPS': '1'}):
    try: return urllib.request.urlopen(urllib.request.Request(f'http://127.0.0.1:{PORT}/api/update?v={v}&h={h or hashlib.sha256(b).hexdigest()}', data=b, headers=hd), timeout=9).read().decode()
    except urllib.error.HTTPError as e: return e.read().decode()
c = Con(); time.sleep(.3); check('says that it was updated', '\nUpdated\nCreated by v0idwalker-ai855\n' in open(c.root + '/log').read())
now = c.state()['version']; elf = b'\x7fELF\x02\x01' + bytes(12) + b'\x3e\0' + os.urandom(400000 - 20)
check('update: refuses what is not newer, damaged, no payload, too big or from other pages', [send(c, elf, now), send(c, elf, '0.2'), send(c, elf, '9.1', 'a' * 64), send(c, b'x' * 40000, '9.1'), send(c, elf[:900], '9.1', hd={})] == ['not newer', 'not newer', 'damaged on the way', 'not a payload', 'not found'] and not got)
check('update: checked, kept and given to the loader', send(c, elf, '9.1') == 'ok' and wait(lambda: got == [elf], 3) and open(c.root + '/data/VoidFPS/update.elf', 'rb').read() == elf); c.stop()
c = Con(keep=c.root); check('... not started by itself before it has run well once', len(got) == 1 and c.p.poll() is None); c.stop()
t = c.root + '/data/VoidFPS/update.txt'; w = open(t).read().split(); open(t, 'w').write(f'{w[0]} {w[1]} 1\n')
p = subprocess.Popen([tmp + '/vf'], env=c.env, stderr=subprocess.DEVNULL); check('... then an older file starts it instead', p.wait(5) == 0 and wait(lambda: got == [elf, elf], 3))
open(c.root + '/data/VoidFPS/update.elf', 'ab').write(b'x'); c = Con(keep=c.root); check('... unless it was damaged', len(got) == 2 and c.p.poll() is None); c.stop()
open(t, 'w').write(f'{now} {w[1]} 0\n'); c = Con(keep=c.root); check('... marked as good after a while', wait(lambda: open(t).read().split()[2] == '1', 4)); c.stop()
for k in ('VF_LOADER', 'VF_GOOD', 'VF_TILE'): del os.environ[k]
os.environ['VF_GOOD'] = '1'; c = Con(games=[('CUSA10030', 'Live', '01.00')]); c.set('open', 1); T = lambda t: open(c.root + '/temp', 'w').write(str(t)); T(91); g = Game(c, 'CUSA10030', 'none', 'F'); time.sleep(6)
check('91 degrees: shown, nothing else', c.state()['temp'] == 91 and c.state()['hot'] == 0 and rate(g, 0) is True, c.state()); T(96)
check('96 for a while: the limit comes back', wait(lambda: c.state()['hot'] == 1, 25) and rate(g, 1) is True, (c.state(), open(c.root + '/log').read()[-600:])); T(86)
check('... and goes again when it is cooler', wait(lambda: c.state()['hot'] == 0, 9) and rate(g, 0) is True, c.state()); g.close(); c.stop(); del os.environ['VF_GOOD']
# resolution outside Unreal
Z = lambda: g.ask('z').split()
c = Con(games=[('CUSA10043', 'Ur', '01.00')]); c.set('open', 1); c.set('res', 75, 'CUSA10043'); g = Game(c, 'CUSA10043', 'unity', 'VCG'); L = lambda: open(c.root + '/log').read()[-1800:]; S = lambda: c.game('CUSA10043')
check('Unity: resolution at 75 %', wait(lambda: Z()[:3] == ['1440', '808', '0'], 25) and wait(lambda: S()['rs'] == 2, 6), (Z(), S(), L()))
c.set('res', 150, 'CUSA10043'); check('... at 150 % of its own, not of the last one', wait(lambda: Z()[:3] == ['2880', '1616', '0'], 8) and wait(lambda: S()['rs'] == 2, 6), (Z(), S(), L()))
c.set('res', 100, 'CUSA10043'); check('... and back', wait(lambda: Z()[:3] == ['1920', '1080', '0'], 8) and g.ask('r').split()[1] == '0', (Z(), g.ask('r'), L())); g.close(); time.sleep(.4)
c.set('on', 1, 'CUSA10043'); c.set('res', 75, 'CUSA10043'); g = Game(c, 'CUSA10043', 'unity', 'VCGI'); check('... a game that does not let it be changed: says so', wait(lambda: S()['rs'] == 3, 30) and Z()[0] == '1920', (Z(), S(), L())); g.close(); c.stop()
c = Con(games=[('CUSA10044', 'Pro', '01.00')]); c.set('open', 1); S = lambda: c.game('CUSA10044'); L = lambda: open(c.root + '/log').read()[-1500:]
g = Game(c, 'CUSA10044', 'none', 'FX'); check('PS4 game: left alone it is told the truth', Z()[3] == '1', Z()); c.set('res', 75, 'CUSA10044'); check('... for the next start', wait(lambda: S()['rs'] == 4, 6), S()); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10044')
g = Game(c, 'CUSA10044', 'none', 'FX'); check('... then: a normal PS4, and it did ask', Z()[3] == '0' and g.first['rate'] == 0 and wait(lambda: S()['rs'] == 2, 6), (Z(), S(), L())); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10044')
g = Game(c, 'PPSA10045', 'none', 'FY'); check('PS5 game: left alone it knows the TV', Z()[4:] == ['3840', '2160', '3840'], Z()); c.set('res', 75, 'PPSA10045'); time.sleep(.3); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10045')
g = Game(c, 'PPSA10045', 'none', 'FY'); check('... then: a TV of 1080 lines', Z()[4:] == ['1920', '1080', '1920'] and g.first['rate'] == 0 and wait(lambda: c.game('PPSA10045')['rs'] == 2, 6) and rate(g, 0) is True, (Z(), c.game('PPSA10045'), L())); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10044')
g = Game(c, 'CUSA10044', 'none', 'F'); check('... one that never asks: nothing breaks', g.first['rate'] == 0 and rate(g, 0) is True, (g.first, L())); g.close(); c.stop()
# games that were missed up to 0.15
c = Con(); c.set('open', 1); r = []
for _ in range(3): g = Game(c, 'CUSA20001', 'none', 'Q'); r.append((g.first['rate'], c.game('CUSA20001')['state'])); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA20001')
check('import in several places, started three times: always lifted', r == [(0, 2)] * 3, (r, open(c.root + '/log').read()[-1200:]))
g = Game(c, 'CUSA20002', 'none', 'mZF'); L = lambda: open(c.root + '/log').read()[-1500:]; check('import filled long after the other one', g.first['rate'] == 0 or wait(lambda: rate(g, 0, .1) is True, 14), (g.first, L())); g.close(); time.sleep(.4)
g = Game(c, 'CUSA20003', 'none', 'nF1'); check('never asks for a rate, sleeps by itself: 30, then 60', wait(lambda: 25 <= c.game('CUSA20003')['fps'] <= 33, 30) and wait(lambda: c.game('CUSA20003')['fps'] >= 55, 25), (c.game('CUSA20003'), L()))
c.set('active', 0); check('... turned off: all put back', wait(lambda: g.ask('b') == '1 0', 3) and wait(lambda: c.game('CUSA20003')['fps'] <= 33, 6), (g.ask('b'), L())); c.set('active', 1); g.close(); time.sleep(.4)
g = Game(c, 'CUSA20004', 'none', 'nF'); check('never asks and is at 60 already: only measured', wait(lambda: c.game('CUSA20004')['fps'] >= 55, 30) and (time.sleep(9) or 'CUSA20004: shows 30' not in L()), L()); g.close(); time.sleep(.4)
g = Game(c, 'CUSA20005', 'none', 'FJ1'); check('its first function for pictures is never called: counts with the next, 60', wait(lambda: c.game('CUSA20005')['fps'] >= 55, 30) and g.ask('b') == '0 0', (c.game('CUSA20005'), g.ask('b'), L())); g.close(); c.stop()
for flags, what in (('FA1', 'no function for pictures'), ('FAJ1', 'one that is never called')):
    c = Con(games=[('PPSA20012', 'Agc', '01.00')]); c.set('open', 1); g = Game(c, 'PPSA20012', 'none', flags); S = lambda: c.game('PPSA20012'); L = lambda: open(c.root + '/log').read()[-1800:]
    check(f'PS5 game, {what}: counted by the video output, 30, then 60', wait(lambda: 25 <= S()['fps'] <= 33, 30) and wait(lambda: S()['fps'] >= 55, 25), (S(), L()))
    c.set('active', 0); check('... turned off: all put back', wait(lambda: S()['fps'] and S()['fps'] <= 33, 9) and g.ask('b') == '1 0', (S(), g.ask('b'), L())); c.set('active', 1); g.close(); c.stop()
for flags, what, want, word in (('FK', 'smallest step of 1/30', '200%', True), ('FAK', 'a PS5 game whose pictures cannot be counted', '200%', True), ('Fk', 'step as long as the picture', '100%', False)):
    c = Con(games=[('CUSA20010', 'Clock', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA20010', 'none', flags); L = lambda: open(c.root + '/log').read()
    near2 = lambda: any(abs(int(l.split(' goes at ')[1].split('%')[0]) - int(want[:-1])) <= 6 for l in L().split('\n') if ' goes at ' in l)
    check(f'clock of its own, {what}: goes at {want}', wait(near2, 45) and ('TOO FAST' in L()) == word and ('two steps of 1/30' in L()) == word and g.ask('k') == 'untouched', L()[-1500:]); g.close(); c.stop()
c = Con(games=[('CUSA10061', 'Po', '01.00')]); c.set('open', 1); c.set('gfx', 1, 'CUSA10061'); time.sleep(.6); g = Game(c, 'CUSA10061', 'none', 'FPO'); check('... little memory left: nothing is taken from the game', wait(lambda: c.game('CUSA10061')['sh'] == 3, 45) and 'too little memory' in open(c.root + '/log').read() and P()[1:] == [0, 0, 0], open(c.root + '/log').read()[-900:]); g.close(); c.stop()
#END
c = Con(xom=True); c.set('active', 1)
g = Game(c, 'PPSA10007', 'ue'); check('protected copy: limit lifted, code never written', g.first['neo'] == 1 and g.first['rate'] == -1 and g.first['ret'] == 0 and g.first['text'] == base_text, g.first); g.close()
c.set('hz120', 1, 'PPSA10007'); c.set('on', 1, 'PPSA10007'); g = Game(c, 'PPSA10007', 'ue'); check('protected copy: 120 Hz says no', g.first['mode'] == 0 and g.first['text'] == base_text and c.game('PPSA10007')['hz'] == 2, g.first); g.close(); c.stop()
c = Con(games=[('CUSA10020', 'Clock', '01.00')]); c.set('active', 1)
LOG = c.root + '/log'
g = Game(c, 'CUSA10020', 'unity', 'U'); s0 = float(g.ask('t')); time.sleep(6.5); s1 = float(g.ask('t')); st = c.game('CUSA10020')
check('Unity: movement clock from 30 to 60 by itself', abs(s0 - 30) < .1 and abs(s1 - 60) < .1 and st['sm'] == 2 and g.ask('x') == 'decoys fine', (s0, s1, st))
c.set('smooth', 0, 'CUSA10020'); time.sleep(.4); check('... and back, live', abs(float(g.ask('t')) - 30) < .1); g.close(); c.stop()
for flags, what in (('UT', 'list and table'), ('UL', 'code'), ('UR', 'table, and the manager through a list of managers')):
    c = Con(games=[('CUSA10020', 'Clock', '01.00')]); c.set('active', 1); g = Game(c, 'CUSA10020', 'unity', flags); time.sleep(4.2); s1 = float(g.ask('t')); l = open(c.root + '/log').read()
    check('Unity asked, ' + what, abs(s1 - 60) < .1 and 'the step is at' in l, l[-1500:]); g.close(); check('  log page', b'the step is at' in c.req('/log', False) if os.path.exists(c.root + '/data/VoidFPS/log.txt') else True); c.stop()
c = Con(games=[('CUSA10021', 'Stubborn', '01.00')]); c.set('active', 1); g = Game(c, 'CUSA10021', 'unity', 'UTS'); time.sleep(10); r = [float(g.ask('t')) for _ in range(40)]; l = open(c.root + '/log').read(); LOG2 = l
check('Unity, a game that sets 30 at every picture: stays at 60', min(r) > 59.9 and 'can no longer' in l, (min(r), l[-1500:]))
check('... it may still ask for more', float(g.ask('s')) > 200)
c.set('smooth', 0, 'CUSA10021'); time.sleep(.5); check('... and turned off, 30 again', abs(float(g.ask('t')) - 30) < .1); g.close(); c.stop()
for flags, what in (('VCB', 'code, name first (his console), as big as a game'), ('VP', 'protected code, found by its looks'), ('VDN', 'code, function first, asks again and again'), ('V', 'lists')):
    c = Con(xom=flags == 'VP', games=[('CUSA10488', 'Demo game', '01.05')]); c.set('active', 1); g = Game(c, 'CUSA10488', 'unity', flags); time.sleep(10); r = g.ask('v').split(); LOG2 = open(c.root + '/log').read(); st = c.game('CUSA10488')
    check('names registered by code, ' + what + ': 60 steps, one in each picture', abs(float(r[0]) - 60) < .1 and int(r[1]) <= 6 and int(r[2]) > 300 and '/0/0. Picture' in LOG2, (r, LOG2[-2500:])); print('      ', r)
    check('... and the app says what it measured', 58 <= st.get('smhz', 0) <= 62 and 58 <= st.get('fps', 0) <= 62, st)
    print('      ', *[l for l in LOG2.split('\n') if 'steps: ' in l])
    c.set('smooth', 0, 'CUSA10488'); time.sleep(.3); r = g.ask('v').split(); check('... without it, trembling', int(r[1]) > 200, r); g.close(); c.stop()
c = Con()
try: c.req('/api/set?k=active&v=1', True, {}); r = 200
except urllib.error.HTTPError as e: r = e.code
check('other web pages cannot press buttons', r == 404 and c.state()['active'] == 0)
for u in ('/icon/../../etc', '/icon/PPSA99999', '/' + 'a' * 240, '/api/set'):
    try: c.req(u, False)
    except urllib.error.HTTPError as e: r = e.code
check('strange addresses', r == 404 and c.p.poll() is None); c.stop()
for fw, ok in (('13.60', 0), ('14.00', 1), ('14.42', 1), ('15.00', 0)):
    os.environ['VF_FW'] = fw; r = tempfile.mkdtemp(dir=tmp); p = subprocess.Popen([tmp + '/vf'], env=dict(os.environ, VF_ROOT=r, VF_PORT=PORT), stderr=subprocess.DEVNULL); time.sleep(.8)
    check(f'system software {fw}: ' + ('runs' if ok else 'refuses'), (p.poll() is None) == bool(ok)); p.kill(); p.wait()
print(LOG2[-2600:]); print(*[l for l in open(LOG) if 'clock' in l or 'Unity 2' in l or '  at' in l], sep=''); shutil.rmtree(tmp); print('all good' if not bad else f'{bad} FAILED'); sys.exit(bool(bad))
