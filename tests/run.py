#!/usr/bin/env python3
"""Runs the real program against pretend games (real processes) on Linux."""
import json, os, re, shutil, struct, subprocess, sys, tempfile, time, urllib.request
here = os.path.dirname(os.path.abspath(__file__)); src = here + '/../src'
tmp = tempfile.mkdtemp(); PORT = '18971'
san = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']
subprocess.check_call(['gcc', '-g', '-O1', '-Wall', '-Wextra', '-Wno-format-truncation', *san, '-I' + src, '-I' + src + '/../bar/include', '-D_GNU_SOURCE', '-o', tmp + '/vf',
    *[f'{src}/{f}.c' for f in ('main', 'watch', 'unity', 'icall', 'unreal', 'clock', 'update', 'bar', 'patch', 'fg5', 'room', 'frostbite', 'forms', 'sixty', 'titles', 'assets', 'notices')], here + '/plat_host.c', '-lpthread', '-lm'])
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

# a game that can freeze above 30: keeps its limit, and once its owner wants it without, its lists are kept in order
_log = lambda: open(c.root + '/log').read()
def _until(f, t):
    e = time.time() + t
    while time.time() < e and not f(): time.sleep(.1)
    return bool(f())
c = Con(games=[('CUSA08519', 'R', '01.32')]); c.set('open', 1); g = Game(c, 'CUSA08519', 'none', 'F!'); time.sleep(4); r = [int(x) for x in g.ask('!').split()]
check('a game that can freeze above 30: keeps its limit, its lists are left alone', c.game('CUSA08519')['slow'] == 2 and r[1] > 50 and r[2:] == [0, 1], (r, c.game('CUSA08519')))
c.set('on', 0, 'CUSA08519'); c.set('on', 1, 'CUSA08519'); ok = _until(lambda: 'kept in order' in _log(), 20); g.ask('!'); time.sleep(4); r = [int(x) for x in g.ask('!').split()]
check('... off and on: without its limit, and never too early any more', ok and r[0] > 100 and r[1] <= 1 and r[2:] == [0, 0], (r, _log()))
c.set('on', 0, 'CUSA08519'); time.sleep(1.5); g.ask('!'); time.sleep(1); r = [int(x) for x in g.ask('!').split()]; check('... off: its own way again', r[1] > 10 and r[2:] == [0, 1], r)
c.set('on', 1, 'CUSA08519'); time.sleep(1.5); g.ask('!'); time.sleep(1); r = [int(x) for x in g.ask('!').split()]; check('... on: in order again', r[0] > 20 and r[1] <= 1 and r[2:] == [0, 0], (r, _log())); c.stop()
r = [int(x) for x in g.ask('!').split()]; check('... the end of the program: its import is back', r[2:] == [0, 1], r); g.close()
c = Con(keep=c.root); c.set('open', 1); g = Game(c, 'CUSA08519', 'none', 'F!%'); ok = _until(lambda: 'given up on 3: off' in _log(), 30); g.ask('!'); time.sleep(1); r = [int(x) for x in g.ask('!').split()]
check('... lists of another kind: three times half a second, then no more waiting', ok and r[0] > 50, (r, _log())); g.close(); c.stop()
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
g = Game(c, 'CUSA10004', 'ue', 'm'); check('import in an engine module', g.first['rate'] == 0, (g.first, c.game('CUSA10004'))); g.close()
g = Game(c, 'PPSA10004', 'ue', 'm'); check('... in a PS5 game: memory around the game is not looked through, it keeps its limit', g.first['rate'] == 1, (g.first, c.game('PPSA10004'))); g.close()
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
old = c.p; c2 = Con(keep=root); check('a new copy replaces the old one', old.wait(5) == 0 and not time.sleep(2) and c2.p.poll() is None); c2.stop()
os.environ['VF_BOTH'] = '1'; c = Con(keep=root); old = c.p; c2 = Con(keep=root); time.sleep(2); check('... on a console, where both may listen on one port, as well', old.poll() == 0 and c2.p.poll() is None and 'earlier copies were running' in open(root + '/log').read(), open(root + '/log').read()[-600:]); c2.stop(); del os.environ['VF_BOTH']
# the app is kept by the browser, and its way in comes back when the console took it away
c = Con(); h = urllib.request.urlopen(f'http://127.0.0.1:{PORT}/?tile'); b = h.read().decode(); k = urllib.request.urlopen(f'http://127.0.0.1:{PORT}/cache.appcache'); mf = k.read().decode()
check('the page is kept by the browser', 'manifest="/cache.appcache"' in b and 'no-store' not in h.headers['Cache-Control'] and k.headers['Content-Type'] == 'text/cache-manifest' and mf.startswith('CACHE MANIFEST\n') and '\n/?tile\n' in mf and mf.endswith('NETWORK:\n*\n'), (mf, h.headers['Cache-Control']))
def gone(pid):                       # its listening socket stops working, as after the console slept
    for f in os.listdir(f'/proc/{pid}/fd'):
        try: n = os.readlink(f'/proc/{pid}/fd/{f}')
        except OSError: continue
        if n.startswith('socket:') and any(l.split()[9] == n[8:-1] and l.split()[3] == '0A' for l in open('/proc/net/tcp').read().split('\n')[1:-1]):
            import ctypes; L_ = ctypes.CDLL(None, use_errno=True); p_ = L_.syscall(434, pid, 0); s_ = L_.syscall(438, p_, int(f), 0)
            if s_ < 0: return False
            import socket; socket.socket(fileno=s_).shutdown(2); return True
ok = gone(c.p.pid); time.sleep(6); back = False
try: back = 'version' in c.state()
except OSError: pass
check('... its way in is taken away: it comes back by itself', ok and back and 'can be reached again' in open(c.root + '/log').read(), (ok, back, open(c.root + '/log').read()[-400:])); c.stop()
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
os.environ['VF_EDGE'] = '100010000'; c = Con(games=[('CUSA10030', 'Live', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10030', 'none', 'F'); l = lambda: open(c.root + '/log').read()
c.set('on', 0, 'CUSA10030'); check('heap right behind the data: a note in the last page of the data', rate(g, 1) is True and 'in front of its heap' in l() and 'no room for a note' not in l(), l()); c.set('on', 1, 'CUSA10030'); check('... and on again', rate(g, 0) is True, l()); g.close(); c.stop(); del os.environ['VF_EDGE']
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
# a film in the middle of a PS4 game: its pictures do not come by where they were counted
c = Con(games=[('CUSA10044', 'Film', '01.00')]); c.set('open', 1); time.sleep(1); g = Game(c, 'CUSA10044', 'none', 'F5>'); S = lambda: c.game('CUSA10044')
check('a PS4 game is counted', wait(lambda: S()['fps'] >= 20, 15), (S(), L())); g.ask('2'); time.sleep(3); check('... a film, shown in another way: counted by the video output', wait(lambda: S()['fps'] >= 20 and 'in another way for now' in L(), 12), (S(), L()))
time.sleep(5); check('... for as long as it goes on', S()['fps'] >= 20, (S(), L())); g.ask('2'); time.sleep(6); check('... and after it', S()['fps'] >= 20 and g.ask('b').split()[1] == '0', (S(), g.ask('b'), L())); g.close(); c.stop()
# PS5 games of the same engine: consoles went off while their memory was looked through
c = Con(games=[('PPSA10042', 'U5', '01.00')]); c.set('open', 1); time.sleep(1); g = Game(c, 'PPSA10042', 'ue', 'WF'); time.sleep(12)
check('Unreal, a PS5 game: its limit goes, its memory is not looked through', 'is called at every picture' not in L() and rate(g, 0) is True and c.game('PPSA10042')['engine'] == 1 and near(V(), base) and "looking for the engine's settings" not in L() and c.game('PPSA10042')['gcan'] == 0, (V(), c.game('PPSA10042'), L()))
note = c.root + '/data/VoidFPS/start.on'; check('... noted on the disk for its first minutes', open(note).read().startswith('PPSA10042 ')); c.p.kill(); c.p.wait(); g.close(); os.environ['VF_BOOT'] = '1000'
c = Con(keep=c.root); check('the console went off in the first minutes of a game: that game is left alone, and said', c.game('PPSA10042')['on'] == 0 and not os.path.exists(note) and 'left alone now' in L(), (c.game('PPSA10042'), L()))
c.set('open', 1); g = Game(c, 'PPSA10042', 'ue', 'WF'); time.sleep(3); time.sleep(3); l = open(c.root + '/log').read().split('starting')[-1]; check('... nothing is done to it, its memory is not even read', c.game('PPSA10042')['on'] == 0 and c.game('PPSA10042')['bad'] == 2 and rate(g, 1) is True and not os.path.exists(note) and 'started, process' in l and 'uses' not in l, (c.game('PPSA10042'), rate(g, 1), l)); g.close()
c.set('on', 1, 'PPSA10042'); check('... until it is turned on again', c.game('PPSA10042')['on'] == 1); c.stop()
c = Con(keep=c.root); c.set('open', 1); g = Game(c, 'PPSA10042', 'ue', 'WF'); wait(lambda: os.path.exists(note)); c.p.kill(); c.p.wait(); c = Con(keep=c.root); c.set('open', 1); check('only this program ended: nothing changes', c.game('PPSA10042')['on'] == 1 and 'left alone now' not in open(c.root + '/log').read().split('starting')[-1], L()); g.close(); time.sleep(2.5); c.stop(); check('... no note left', not os.path.exists(note)); os.environ.pop('VF_BOOT')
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
# pictures in between
subprocess.check_call(['gcc', '-O2', '-Wall', '-Wextra', '-o', tmp + '/fg', here + '/fg.c', '-lm'])
for way, least in (('0 0', 1), ('24 6', 8), ('-50 20', 5), ('10 4 h', 4), ('24 6 h', 4)):
    r = [float(x) for x in subprocess.check_output([tmp + '/fg', *way.split()]).split()]; check(f'picture in between, things move {way}: closer to the truth than mixing or repeating', r[0] > max(r[1], r[2]) + least and r[3] > 20, r)
Q = lambda: [int(x) for x in g.ask('Y').split()]
check('... another scene: seen as such, and only then', [subprocess.check_output([tmp + '/fg', *a.split()]).split()[4] for a in ('24 6 c', '24 6', '60 -40', '0 0')] == [b'1', b'0', b'0', b'0'])
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6h'); S = lambda: c.game('CUSA10070'); L = lambda: open(c.root + '/log').read()[-2600:]
check('... a game that names its pictures right at the start is held until we listen', wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 25, 60) and 'held for' in L(), (S(), L())); g.ask('Y'); time.sleep(1); r = [int(x) for x in g.ask('Y').split()]; check('... with little memory left, as in a real game: room for one picture of our own is enough', r[1] > 20 and r[2:] == [0, 0] and 'trying one' in L(), (r, L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6hj'); check('... two in two pieces', wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 25, 60) and (g.ask('Y'), time.sleep(1)) and [int(x) for x in g.ask('Y').split()][2:] == [0, 0] and '2 of our own' in L(), (S(), L()))
r = [S()['gen'] for _ in range(20) if not time.sleep(.13)]; check('... the number made is there all the time', min(r) >= 25, r); g.close(); c.stop()
for flags, what in (('FP6', 'the game has memory left'),):
    c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', flags); S = lambda: c.game('CUSA10070'); L = lambda: open(c.root + '/log').read()[-2600:]
    check(f'pictures in between, {what}: on', wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 25, 60), (S(), L())); Q(); time.sleep(2); r = Q(); check('... one before each of the game, right ones, in order', r[0] <= 1 and r[1] > 45 and r[2:] == [0, 0], r); check("... the game's own are counted apart", 27 <= S()['fps'] <= 33, S())
    c.set('fg', 0, 'CUSA10070'); time.sleep(1.5); Q(); time.sleep(1); r = Q(); check('... off, live', r[0] > 20 and r[1] == 0 and r[2:] == [0, 0] and S()['fgs'] == 0, (r, S()))
    c.set('fg', 1, 'CUSA10070'); c.set('gfx', 1, 'CUSA10070'); check('... on again; the sharper picture waits for the next start', wait(lambda: S()['fgs'] == 2, 14) and wait(lambda: S()['sh'] == 4, 4), S()); c.set('gfx', 0, 'CUSA10070')
    c.set('active', 0); check('... not while the game has its limit', wait(lambda: S()['fgs'] == 5, 6), S()); c.set('active', 1); check('... with it lifted again', wait(lambda: S()['fgs'] == 2, 14), S()); g.close(); time.sleep(.5); check('... kept in the settings', 'between CUSA10070' in open(c.root + '/data/VoidFPS/config.txt').read()); c.stop()
for fl, what in (('FP69', 'the system does not take our pictures'), ('FP6O', 'the game has left no memory')):
    c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', fl); check(f'... {what}: said, game untouched', wait(lambda: S()['fgs'] == 3, 60) and (Q(), time.sleep(1), Q())[2][1:] == [0, 0, 0] and ('O' not in fl or g.ask('7') == '1'), (S(), L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP'); check('... a game that has 60 by itself: ready, not used', wait(lambda: S()['fgs'] in (3, 5), 60) and S()['gen'] == 0, (S(), L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6m'); check('... a game that gets slower for them: noticed twice, then left alone and said', wait(lambda: S()['fgs'] == 2, 60) and wait(lambda: S()['fgs'] == 3, 80) and 'no time to spare' in L() and wait(lambda: S()['fps'] >= 28, 6), (S(), L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6z'); wait(lambda: S()['fgs'] == 2, 60); time.sleep(1.5); Q(); time.sleep(5); r = Q(); check('... pictures pile up: one of ours is left out now and then, never more than every 30', 3 <= r[0] <= 6 and r[1] > 110 and r[2:] == [0, 0], r); time.sleep(4); check('... said in the log, with the time it takes', 'to be quicker' in L() and 'waiting, then each step: 22.00 0.50' in L(), L()[-700:]); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6q'); check('... many wait for the TV already: none is added', wait(lambda: S()['fgs'] == 2, 60) and (Q(), time.sleep(2), Q())[2][1:] == [0, 0, 0] and Q()[1] == 0, (S(), L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6y'); wait(lambda: S()['fgs'] == 2, 60); time.sleep(1.5); Q(); time.sleep(5); r = Q(); check("... the TV takes one of the game's only at the third try: the game does not hear of it", r[0] <= 1 and r[1] > 110 and r[2:] == [0, 0], (r, L()[-600:])); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6x'); wait(lambda: S()['fgs'] == 2, 60); time.sleep(1.5); Q(); time.sleep(8); r = Q(); check("... the TV refuses one of the game's: the chip never waits for ours before another has taken it off", r[1] > 120 and r[2:] == [0, 0], (r, L()[-600:])); g.close(); c.stop()
# pictures of 3840 x 2160, as many PS4 games have them on this console: at the next start as on a normal PS4
c = Con(games=[('CUSA10073', 'Big', '01.00'), ('CUSA10074', 'Bigger', '01.00'), ('CUSA10075', 'Mute', '01.00'), ('CUSA10076', 'Full', '01.00'), ('CUSA10077', 'Frost', '01.00'), ('CUSA10078', 'Other', '01.00')]); c.set('open', 1); cfg = lambda: open(c.root + '/data/VoidFPS/config.txt').read(); W = lambda: g.ask('z').split()[3]
def big(tid, fl): global S; S = lambda: c.game(tid); return Game(c, tid, 'none', fl)
c.set('fg', 1, 'CUSA10073'); c.set('fg', 1, 'CUSA10074'); c.set('fg', 1, 'CUSA10075'); time.sleep(.6)
g = big('CUSA10073', 'FP6Xg'); check('pictures too big: nothing is taken from the game, at the next start', wait(lambda: S()['fgs'] == 4, 40) and W() == '1' and 'base CUSA10073 1' in cfg() and '3840 x 2160, too big' in L() and 'memory free' not in L() and (Q(), time.sleep(1), Q())[2][1:] == [0, 0, 0], (S(), L())); g.close(); time.sleep(1.5)
g = big('CUSA10073', 'FP6Xg'); check('... then it is told that this is a normal PS4, and they work', wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 25, 60) and W() == '0' and 'this is a normal PS4' in L(), (S(), W(), L())); Q(); time.sleep(2); r = Q(); check('... right ones, in order; the resolution has no word of its own about it', r[0] <= 1 and r[1] > 45 and r[2:] == [0, 0] and S()['rs'] == 0, (r, S())); g.close(); time.sleep(1.5)
c.set('fg', 0, 'CUSA10073'); time.sleep(.6); g = big('CUSA10073', 'FP6Xg'); time.sleep(1); check('... without them it is a PS4 Pro again', W() == '1', W()); g.close(); time.sleep(1.5)
g = big('CUSA10074', 'FP6Xgi'); wait(lambda: S()['fgs'] == 4, 40); g.close(); time.sleep(1.5); g = big('CUSA10074', 'FP6Xgi'); check('... one that has them big all the same: said, and not told that again', wait(lambda: S()['fgs'] == 3, 40) and W() == '0' and 'although it was told' in L() and 'base CUSA10074 2' in cfg(), (S(), L())); g.close(); time.sleep(1.5)
g = big('CUSA10074', 'FP6Xgi'); check('... nor at any later start', wait(lambda: S()['fgs'] == 3, 40) and W() == '1' and 'did not change that' in L(), (S(), L())); g.close(); time.sleep(1.5)
g = big('CUSA10075', 'FP6gi'); check('... one that does not ask which PS4 it runs on: said', wait(lambda: S()['fgs'] == 3, 40) and 'does not ask which PS4' in L(), (S(), L())); g.close(); time.sleep(1.5)
# no memory left for ours: a game that asks how much there is hears of less at its next start
def less(tid, fl): global S; S = lambda: c.game(tid); return Game(c, tid, 'none', fl)
c.set('fg', 1, 'CUSA10076'); time.sleep(.6); g = less('CUSA10076', 'FP6o'); check('PS4 game without memory for ours: at the next start', wait(lambda: S()['fgs'] == 4, 60) and 'asks how much memory there is' in L() and 'room CUSA10076 1 2' in cfg(), (S(), L())); g.close(); time.sleep(1.5)
g = less('CUSA10076', 'FP6o'); check('... then there is some', wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 25, 60) and 'is told that there are' in L() and 'room CUSA10076 2 2' in cfg(), (S(), L())); Q(); time.sleep(2); r = Q(); check('... right ones, in order', r[0] <= 1 and r[1] > 45 and r[2:] == [0, 0], r); g.close(); time.sleep(1.5)
# a limit in the game's own code: Frostbite has it in its settings, and only those that a variable of the game points to count
FB = '60 60 200 0 60 60 60 60'; F3 = '30 30 30 0 30 30 30 30'
g = less('CUSA10077', 'F4@'); check('a limit inside, a Frostbite game: found in the running game and at 60, its clocks too', wait(lambda: g.ask('j') == FB, 60) and 'MaxSimFps at 36 and ForceSimRate at 48' in L() and 'frost4 CUSA10077' in cfg() and '1 clocks and 2 times of the running game' in L(), (g.ask('j'), S(), L())); check('... not those of the file', g.ask('i') == '30 30'); g.close(); time.sleep(1.5)
g = less('CUSA10077', 'F4@'); check('... its next start: at 60 before its clocks are made', wait(lambda: g.ask('j') == FB, 3) and 'its settings were there' in L(), (g.ask('j'), S(), L())); check('... not those of the file', g.ask('i') == '30 30')
g.ask('J'); check('... a level is loaded: held', wait(lambda: g.ask('j') == FB, 3), g.ask('j')); time.sleep(25); check('... its waits are left alone', g.ask('b').split()[0] == '1' and 'made shorter' not in L(), (g.ask('b'), L()))
c.set('on', 0, 'CUSA10077'); time.sleep(1); g.ask('J'); check('... off: all at 30 again', wait(lambda: g.ask('j') == F3, 8), g.ask('j')); g.ask('J'); time.sleep(1); check('... and a level loaded then', g.ask('j') == F3, g.ask('j')); c.set('on', 1, 'CUSA10077'); check('... on again', wait(lambda: g.ask('j') == FB, 15), g.ask('j')); c.set('on', 0, 'CUSA10077'); time.sleep(5); g.close(); time.sleep(1.5)
g = less('CUSA10077', 'F4@'); time.sleep(3); check('... a start while it is off: left alone', g.ask('j') == F3, g.ask('j')); c.set('on', 1, 'CUSA10077'); check('... on in the running game: at 60, its clocks too', wait(lambda: g.ask('j') == FB, 15), (g.ask('j'), L())); g.close(); time.sleep(1.5)
c.set('fg', 0, 'CUSA10073'); g = less('CUSA10073', 'F4@~'); check('... one that does not force a rate: the same', wait(lambda: g.ask('j') == FB, 60), (g.ask('j'), L())); g.close(); time.sleep(1.5)
g = less('CUSA10078', 'F4@|'); check('... its clocks are not found: not before its next start', wait(lambda: 'no clocks found' in L(), 90) and not time.sleep(2) and g.ask('j') == F3, (g.ask('j'), L())); g.close(); time.sleep(1.5)
c.set('fg', 0, 'CUSA10074'); g = less('CUSA10074', 'F4$'); check('... not described as expected: nothing is changed', wait(lambda: 'not described as expected' in L(), 60) and not time.sleep(3) and g.ask('j') == F3, (g.ask('j'), S(), L())); g.close(); time.sleep(1.5)
g = less('CUSA10074', 'F4@=?'); check('... of different kinds: nothing is changed', wait(lambda: '1 of another kind' in L(), 60) and not time.sleep(14) and g.ask('j') == F3, (g.ask('j'), L())); g.close(); time.sleep(1.5)
c.set('fg', 0, 'CUSA10074'); g = less('CUSA10074', 'F4@='); check('... two of the same kind, as in a real game: both', wait(lambda: g.ask('j') == FB, 60) and '(2 of 2)' in L(), (g.ask('j'), L())); time.sleep(13); g.close(); time.sleep(1.5); g = less('CUSA10074', 'F4@='); check('... and from its next start on', wait(lambda: g.ask('j') == FB, 3), (g.ask('j'), L())); time.sleep(13); g.close(); time.sleep(1.5)
g = less('CUSA10078', 'F4&'); check('... another engine: no sign of it', wait(lambda: 'no sign of the Frostbite' in L(), 120), (S(), L())); ok = wait(lambda: 'forms of a limit' in L(), 20)
check('... how it holds itself back is looked for, for the log', ok and '1 times 30.0 written' not in L() and '2 times 30.0 written, 1 times 1/30 written, 1 times 30 / 1' in L() and 'an object at +0x28' in L() and 'an object at +0x144' in L() and 'there now: 0x41f00000' in L(), L()); g.close(); time.sleep(1.5)
# an engine with a 60 FPS mode of its own
Q = lambda: ' '.join(str(round(float(x))) for x in g.ask('*').split())
g = less('CUSA10078', 'F4;'); check('an engine with a 60 FPS mode: on, and its three steps with it', wait(lambda: Q() == '2 60 60 60', 60), (Q(), L())); check('... its blur does not end it any more', g.ask('+') == '65 3', g.ask('+')); check('... its waits are left alone', not time.sleep(12) and 'made shorter' not in L()[L().rindex('started'):], L())
c.set('on', 0, 'CUSA10078'); check('... off: all as it was', wait(lambda: Q() == '4 30 30 30', 25) and g.ask('+') == '72 61', (Q(), g.ask('+'))); c.set('on', 1, 'CUSA10078'); check('... on in the running game', wait(lambda: Q() == '2 60 60 60', 25), Q())
c.set('fg', 1, 'CUSA10078'); check('... pictures in between wanted: 60 of its own is tried first, and as it does not hold it they get their 30', wait(lambda: Q() == '4 30 30 30', 90), Q()); c.set('fg', 0, 'CUSA10078'); check('... and on again without', wait(lambda: Q() == '2 60 60 60', 25), Q()); g.close(); time.sleep(1.5)
check('... kept', 'sixty CUSA10078' in cfg()); g = less('CUSA10078', 'F4;'); check('... its next start: from the beginning', wait(lambda: Q() == '2 60 60 60', 3) and 'known from before' in L(), (Q(), L())); time.sleep(13); g.close(); time.sleep(1.5)
g = less('CUSA10078', 'F4;='); check('... an update of it, one step not found: nothing is changed', wait(lambda: 'not all of it is there once' in L(), 60) and not time.sleep(1) and g.ask('*').split()[0] == '4', (g.ask('*'), L())); g.close(); time.sleep(1.5)
c.set('fg', 0, 'CUSA10074'); g = less('CUSA10074', 'F4;~'); check('... its 1/30 used elsewhere: nothing is changed', wait(lambda: 'others use its 1/30' in L(), 60) and not time.sleep(1) and Q() == '4 30 30 30', (Q(), L())); g.close(); time.sleep(1.5)
# wanted, not there, and nothing else to say: why, within a minute
g = big('CUSA10075', 'FP60'); check('a game that has 60 by itself: said why there are none', wait(lambda: 'by itself, they are for 36 or less' in L(), 60), (S(), L())); g.close(); time.sleep(1.5); c.set('active', 0); c.set('on', 0, 'CUSA10075')
g = big('CUSA10075', 'FP6'); check('... one that has its limit: the same', wait(lambda: 'v0idFPS is off for this game' in L(), 60), (S(), L())); g.close(); c.stop()
c = Con(xom=True, games=[('CUSA10079','Prot','01.00')]); c.set('open',1); time.sleep(1); g=less('CUSA10079','F4@'); check('protected copy of a Frostbite game: where it makes its times cannot be changed, so nothing is', wait(lambda: 'or cannot be read: nothing is changed' in L(),90) and g.ask('j')==F3, (g.ask('j'),L())); g.close(); c.stop()
c = Con(games=[('CUSA10079','Prot','01.00')]); c.set('open',1); time.sleep(1); g=less('CUSA10079','F4@'); check('... at 60, and the program ends', wait(lambda: g.ask('j')==FB,60)); c.stop(); check('... it stays there', g.ask('j')==FB, g.ask('j')); c = Con(keep=c.root); c.set('open',1); g.ask('J'); check('... sent again while it runs, its settings at 30: at 60 again', wait(lambda: g.ask('j')==FB,15), (g.ask('j'),L())); g.close(); time.sleep(1.5)
g=less('CUSA10079','F4@#'); check('... an update of it, that place looks different: nothing is changed', wait(lambda: 'where it makes its times is not as expected' in L(),90) and g.ask('j').startswith('30 30 30 0 30'), (g.ask('j'),L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); S = lambda: c.game('CUSA10070'); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6'); wait(lambda: S()['fgs'] == 2, 60)
# the console goes off meanwhile (the program is killed, and the console was started at another time)
note = c.root + '/data/VoidFPS/between.on'; check('... noted on the disk while they are on', open(note).read().startswith('CUSA10070 ')); c.p.kill(); c.p.wait(); g.close(); os.environ['VF_BOOT'] = '1000'
n = open(c.root + '/log').read().count('Frame Gen'); c = Con(keep=c.root); check('the console went off with pictures in between: off for that game, and said', S()['fg'] == 0 and S()['fgx'] == 1 and not os.path.exists(note) and open(c.root + '/log').read().count('Frame Gen') > n, (S(), L())); c.stop()
c = Con(keep=c.root); check('... still said after the next start', S()['fg'] == 0 and S()['fgx'] == 1, S()); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); check('... until it is switched on again', S()['fg'] == 1 and S()['fgx'] == 0, S()); time.sleep(.6)
g = Game(c, 'CUSA10070', 'none', 'FP6'); check('... noted again', wait(lambda: os.path.exists(note), 60)); c.p.kill(); c.p.wait(); c = Con(keep=c.root); check('only this program ended, not the console: nothing changes', S()['fg'] == 1 and S()['fgx'] == 0, S()); g.close(); c.stop(); check('... no note left', not os.path.exists(note)); os.environ.pop('VF_BOOT')
c = Con(games=[]); check('the address for the QR code', re.fullmatch(r'(\d+\.){3}\d+|', c.state()['ip']) is not None, c.state()); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('on', 0, 'CUSA10070'); c.set('fg', 1, 'CUSA10070'); check('pictures in between switched on: the limit goes with it', S()['on'] == 1 and S()['fg'] == 1, S()); c.stop()
c = Con(games=[('PPSA38500', 'Known', '01.00'), ('PPSA10031', 'Five', '01.00')]); c.set('open', 1); check('pictures in between are off for every game at first', not any(x['fg'] for x in c.state()['games']))
G = lambda: c.game('PPSA38500'); g = Game(c, 'PPSA38500', 'none', 'F'); time.sleep(3); check('a game known to go too fast keeps its limit', G()['slow'] == 1 and g.ask('r').split()[0] == '1', (G(), g.ask('r'))); c.set('on', 1, 'PPSA38500'); check('... until its owner wants it otherwise', wait(lambda: g.ask('r').split()[0] == '0', 8) and G()['slow'] == 0, (G(), g.ask('r'))); g.close(); c.stop(); check('... which is kept', 'ran PPSA38500' in open(c.root + '/data/VoidFPS/config.txt').read())
# new versions
import hashlib, socket, threading
os.environ.update(VF_LOADER='18972', VF_GOOD='1', VF_TILE='2'); got = []
def loader():
    s = socket.create_server(('127.0.0.1', 18972))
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
# 120 Hz for all games, by one switch
c = Con(games=[('CUSA10080', 'Hz', '01.00'), ('PPSA10081', 'Hz5', '01.000.000')]); c.set('active', 1); c.set('hz', 1); H = lambda t: c.game(t)['hz']
g = Game(c, 'CUSA10080', 'none', 'G'); check('120 for all: a PS4 game asks for it as it starts', g.first['mode'] == 15 and g.first['rate'] == 0 and c.state()['hz'] == 1, g.first)
check('... and the system says that it does it', wait(lambda: H('CUSA10080') == 3, 14), (c.game('CUSA10080'), open(c.root + '/log').read()[-900:])); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10080')
g = Game(c, 'PPSA10081', 'none', 'G'); check('... a PS5 game as well', g.first['mode'] == 15); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10081')
c.set('hz120', 0, 'PPSA10081'); g = Game(c, 'PPSA10081', 'none', 'G'); check('... but not the one that is left out', g.first['mode'] == 0 and H('PPSA10081') == 0, g.first); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10081')
g = Game(c, 'CUSA10080', 'none', 'Gt'); check('... a TV without it: said, and the game goes on', wait(lambda: H('CUSA10080') == 2, 14) and g.first['mode'] == 0, (g.first, c.game('CUSA10080')))
g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10080')
c.set('hz', 0); g = Game(c, 'CUSA10080', 'none', 'G'); check('... off: 60 as ever', g.first['mode'] == 0 and H('CUSA10080') == 0); time.sleep(7); c.set('hz', 1); check('... turned on in the running game', wait(lambda: H('CUSA10080') == 3, 10) and '120 Hz is asked for now' in open(c.root + '/log').read() and '120 Hz accepted (0x0)' in open(c.root + '/log').read(), (c.game('CUSA10080'), open(c.root + '/log').read()[-900:]))
c2 = Con(keep=c.root); c2.set('active', 1); time.sleep(1.5); g.close(); time.sleep(.5); c2.set('on', 1, 'CUSA10080'); c = c2; g = Game(c, 'CUSA10080', 'none', 'G'); check('... a new copy sent while the game runs: asked for at its next start as well', g.first['mode'] == 15 and wait(lambda: H('CUSA10080') == 3, 14), (g.first, c.game('CUSA10080'), open(c.root + '/log').read()[-1200:]))
c.set('hz', 0); check('... turned off again: from the next start', wait(lambda: H('CUSA10080') == 4, 3)); c.set('hz', 1); g.close(); root = c.root; c.stop(); c = Con(keep=root); check('... settings survive', c.state()['hz'] == 1); c.stop()
# patches of others, from a folder
def xml(ver, lines, name='60 FPS (With Deltatime)'): return '<Patch><!-- <ID>CUSA99999</ID> --><TitleID><ID>CUSA10090</ID></TitleID><Metadata Title="x" Name="Other" AppVer="%s" AppElf="eboot.bin"><PatchList><Line Type="bytes" Address="0x00400000" Value="00"/></PatchList></Metadata><Metadata Title="x"\n Name="%s"\n AppVer="%s"\n AppElf="eboot.bin"><PatchList>%s</PatchList></Metadata></Patch>' % (ver, name, ver, lines)
def ln(t, at, v): return f'<Line Type="{t}" Address="0x{at:08x}" Value="{v}"/>'
c = Con(games=[('CUSA10090', 'Parche', '01.09')]); c.set('open', 1); pd = c.root + '/data/VoidFPS/patches'; os.makedirs(pd)
g = Game(c, 'CUSA10090', 'none', 'F'); pid = g.p.pid; b0 = 0x100000000; off = 0x2100
def rd(p, at, n):
    with open(f'/proc/{p}/mem', 'rb') as f: f.seek(at); return f.read(n)
orig = rd(pid, b0 + off, 16); check('patch: none in the folder, none applied', c.game('CUSA10090')['pt'] == 0); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10090')
def again(): g = Game(c, 'CUSA10090', 'none', 'F'); time.sleep(.8); r = c.game('CUSA10090'), rd(g.p.pid, b0 + off, 16); fps = wait(lambda: c.game('CUSA10090')['fps'] >= 55, 12); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10090'); return (*r, fps)
A = 0x400000 + off; good = ln('bytes', A, '90eb1d') + ln('bytes32', A + 3, '0x11223344') + ln('float32', A + 8, '0.5')
open(pd + '/a.xml', 'w').write(xml('01.09', good)); r = again(); check('... for this version: all of it is applied, the game goes on', r[0]['pt'] == 1 and r[1] == bytes.fromhex('90eb1d44332211') + orig[7:8] + bytes.fromhex('0000003f') + orig[12:] and r[2], r)
open(pd + '/a.xml', 'w').write(xml('01.05', good)); r = again(); check('... for another version: not touched, and said', r[0]['pt'] == 2 and r[0]['ptv'] == '01.05' and r[1] == orig, r)
open(pd + '/a.xml', 'w').write(xml('01.09', good + ln('mask', A, '90 ??'))); r = again(); check('... one line not understood: none of it', r[0]['pt'] == 3 and r[1] == orig and r[2], r)
open(pd + '/a.xml', 'w').write(xml('01.09', good + ln('bytes', 0x3f000000, '90'))); r = again(); check('... one place that is not there: none of it', r[0]['pt'] == 3 and r[1] == orig and r[2], r)
open(pd + '/a.xml', 'w').write(xml('01.09', good, 'Resolution 720p')); r = again(); check('... only those for 60', r[0]['pt'] == 0 and r[1] == orig, r)
open(pd + '/a.xml', 'w').write('<Patch><ID>CUSA10090</ID><Metadata Name="60 FPS" AppVer='); r = again(); check('... a broken file', r[0]['pt'] == 0 and r[2], r); c.stop()
# counter on top of the game
subprocess.check_call(['g++', '-std=gnu++20', '-Wall', '-I' + src + '/../bar/include', '-o', tmp + '/bar', here + '/bar.cpp']); q = subprocess.run([tmp + '/bar'], capture_output=True, text=True); print(q.stdout, end=''); bad += q.returncode != 0
import fcntl, socket
def udp(): u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(('127.0.0.1', 0)); u.settimeout(3); return u
def pkt(u, fresh=True):
    try:
        if fresh:
            u.settimeout(0)
            try:
                while True: u.recv(4096)
            except OSError: pass
            u.settimeout(3)
        b = u.recv(4096)
    except OSError: return None
    f = struct.unpack('<IHHQ7BH6f', b[:49]); return dict(ok=len(b) == 1507 and f[0] == 0x42463076 and f[1] == 8, corner=f[4], on=bool(f[6] & 4), back=f[7], size=f[11], rgb=[round(x, 2) for x in f[14:17]], text=' / '.join(b[49 + i * 96:145 + i * 96].split(b'\0')[0].decode() for i in range(f[5])), size2=struct.unpack('<H', b[1489:1491])[0], rgb2=[round(x, 2) for x in struct.unpack('<3f', b[1491:1503])], combo=struct.unpack('<I', b[1503:])[0])
u = udp(); ld = socket.socket(); ld.bind(('127.0.0.1', 0)); ld.listen(4); ld.settimeout(4)
os.environ.update(VF_BAR=str(u.getsockname()[1]), VF_LOADER=str(ld.getsockname()[1]), VF_GOOD='1', VF_MENU='39777')
c = Con(games=[('CUSA10070', 'Contador', '01.00')]); os.makedirs(c.root + '/system_tmp', exist_ok=True); open(c.root + '/temp', 'w').write('58'); c.set('open', 1); time.sleep(.3)
g = Game(c, 'CUSA10070', 'none', 'F'); time.sleep(1.5); ld.settimeout(1)
def loaded():
    try: q = ld.accept()[0]
    except OSError: return b''
    b = b''
    while (x := q.recv(1 << 16)): b += x
    return b
check('counter: off until it is asked for', c.state()['bar']['on'] == 0 and not loaded() and pkt(u) is None, c.state()['bar'])
c.set('bar', 1); ld.settimeout(5); b = loaded(); check('... on: its drawing part is started, whole', b == open(here + '/../bar/bar.elf', 'rb').read() and c.state()['bar']['st'] == 1, (len(b), c.state()['bar']))
open(c.root + '/system_tmp/v0idfps_bar2.pid', 'w').write(str(os.getpid())); check('... then shown, with the FPS and both temperatures', wait(lambda: c.state()['bar']['st'] == 2, 4) and wait(lambda: re.fullmatch(r'\d+ FPS / CPU 58C  GPU 54C', (pkt(u) or {}).get('text', '')), 8) and pkt(u)['ok'] and pkt(u)['on'], (pkt(u), c.state()['bar']))
for k, v in (('btemp', 2), ('bpos', 3), ('bcol', 1), ('bsize', 3), ('bback', 0), ('fcol', 2), ('fsize', 2)): c.set(k, v)
q = pkt(u); q = pkt(u); check('... place, background, which temperature; colour and size of the FPS and of the rest', q['corner'] == 3 and q['rgb'] == [1, .83, .25] and q['size'] == 44 and q['rgb2'] == [.36, .88, .65] and q['size2'] == 60 and q['back'] == 0 and q['text'].endswith('FPS / GPU 54C'), q)
c.set('ffps', 0); q = pkt(u); q = pkt(u); check('... only the temperature', q['text'] == 'GPU 54C' and q['size'] == 60 and q['rgb'] == [.36, .88, .65], q); c.set('btemp', 0); q = pkt(u); q = pkt(u); check('... neither: nothing shown', q['on'] is False and q['ok'], q); c.set('ffps', 1); c.set('btemp', 2)
fd = open(c.root + '/system_tmp/prefbar.lock', 'w'); fcntl.flock(fd, fcntl.LOCK_EX); check('... PrefBar itself is open: keeps quiet', wait(lambda: c.state()['bar']['st'] == 4, 4) and pkt(u) is None, c.state()['bar']); fcntl.flock(fd, fcntl.LOCK_UN); check('... and back', wait(lambda: c.state()['bar']['st'] == 2, 4))
c.set('menu', 1); q = pkt(u); q = pkt(u); check('menu with buttons: L3 + R3 to begin with', q['combo'] == 6 and c.state()['bar']['combo'] == 6, q); c.set('combo', 0x408); q = pkt(u); q = pkt(u); check('... changed to others', q['combo'] == 0x408, q); c.set('combo', 8); check('... one button alone is refused', c.state()['bar']['combo'] == 0x408)
x = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); x.sendto(b'menu', ('127.0.0.1', 39777)); O = lambda: len(open(c.root + '/opened').read()) if os.path.exists(c.root + '/opened') else 0; check('... held: the page opens', wait(lambda: O() == 1, 3)); x.sendto(b'menu', ('127.0.0.1', 39777)); x.sendto(b'nonsense', ('127.0.0.1', 39777)); time.sleep(.6); check('... not twice in a row', O() == 1)
c.set('bar', 0); q = pkt(u); q = pkt(u); check('... works without the counter', q['on'] is False and q['combo'] == 0x408, q); c.set('bar', 1)
g.close(); check('... no game: hidden', wait(lambda: (pkt(u) or {'on': 1})['on'] is False, 5) and pkt(u) is not None or pkt(u) is None)
root = c.root; c.stop(); os.remove(root + '/system_tmp/v0idfps_bar2.pid'); c = Con(keep=root); s = c.state()['bar']; check('... buttons survive', s['menu'] == 1 and s['combo'] == 0x408, s); c.set('menu', 0); check('... settings survive', [s[k] for k in ('on', 'temp', 'pos', 'color', 'size', 'back', 'fps', 'fcolor', 'fsize')] == [1, 2, 3, 1, 3, 0, 1, 2, 2], s)
c.set('open', 1); c.set('on', 1, 'CUSA10070'); g = Game(c, 'CUSA10070', 'none', 'F'); n = bool(loaded()); t0 = time.time(); open(c.root + '/system_tmp/v0idfps_bar2.log', 'w').write('x\nrenderer parked stage=runtime\n'); check('... gives up: said at once', wait(lambda: c.state()['bar']['st'] == 3, 3) and time.time() - t0 < 1.5); c.set('bar', 0); time.sleep(.7); c.set('bar', 1)
n = n and bool(loaded()); check('... tried again after switching it off and on', n and not os.path.exists(c.root + '/system_tmp/v0idfps_bar2.log')); ld.settimeout(4); check('... never appears: one try, then it says so', n and wait(lambda: c.state()['bar']['st'] == 3, 6) and not loaded(), (n, c.state()['bar']))
c.set('bar', 0); check('... off', c.state()['bar']['on'] == 0 and wait(lambda: c.state()['bar']['st'] == 0, 3))
z = subprocess.Popen(['sleep', '60']); open(c.root + '/system_tmp/v0idfps_bar2.pid', 'w').write(str(z.pid)); c.set('bar', 1); y = wait(lambda: c.state()['bar']['st'] == 2, 4); z.kill(); z.wait(); check('... the screen of the system goes down: off by itself, not started again', y and wait(lambda: c.state()['bar']['on'] == 0, 4) and not loaded() and 'counter 0' in open(c.root + '/data/VoidFPS/config.txt').read(), (y, c.state()['bar']))
g.close(); c.stop()
c = Con(games=[('CUSA10071', 'Fg', '01.00')]); os.makedirs(c.root + '/system_tmp', exist_ok=True); open(c.root + '/system_tmp/v0idfps_bar2.pid', 'w').write(str(os.getpid())); c.set('open', 1); c.set('fg', 1, 'CUSA10071'); c.set('bar', 1); time.sleep(.6); g = Game(c, 'CUSA10071', 'none', 'FP6')
def sums(): m = re.match(r'(\d+) FPS \((\d+) \+ (\d+) FG\)', (pkt(u) or {}).get('text', '')); return bool(m) and int(m[1]) == int(m[2]) + int(m[3]) and 27 <= int(m[2]) <= 33 and int(m[3]) >= 25
check('counter: pictures in between are counted too, and apart', wait(sums, 60), (pkt(u), c.game('CUSA10071'))); g.close(); c.stop(); [os.environ.pop(k) for k in ('VF_MENU', 'VF_BAR', 'VF_LOADER', 'VF_GOOD')]; ld.close(); u.close()
# games that were missed up to 0.15
c = Con(); c.set('open', 1); r = []
for _ in range(3): g = Game(c, 'CUSA20001', 'none', 'Q'); r.append((g.first['rate'], c.game('CUSA20001')['state'])); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA20001')
check('import in several places, started three times: always lifted', r == [(0, 2)] * 3, (r, open(c.root + '/log').read()[-1200:]))
g = Game(c, 'CUSA20002', 'none', 'mZF'); L = lambda: open(c.root + '/log').read()[-1500:]; check('import filled long after the other one', g.first['rate'] == 0 or wait(lambda: rate(g, 0, .1) is True, 14), (g.first, L())); g.close(); time.sleep(.4)
g = Game(c, 'CUSA20003', 'none', 'nF1'); check('never asks for a rate, sleeps by itself: 30, then 60', wait(lambda: 25 <= c.game('CUSA20003')['fps'] <= 33, 30) and wait(lambda: c.game('CUSA20003')['fps'] >= 55, 25), (c.game('CUSA20003'), L()))
c.set('active', 0); check('... turned off: all put back', wait(lambda: g.ask('b') == '1 0', 3) and wait(lambda: c.game('CUSA20003')['fps'] <= 33, 6), (g.ask('b'), L())); c.set('active', 1); g.close(); time.sleep(.4)
g = Game(c, 'CUSA20004', 'none', 'nF'); check('never asks and is at 60 already: only measured', wait(lambda: c.game('CUSA20004')['fps'] >= 55, 30) and (time.sleep(9) or 'CUSA20004: shows 30' not in L()), L()); g.close(); time.sleep(.4)
g = Game(c, 'CUSA20005', 'none', 'FJ1'); check('its first function for pictures is never called: counts with the next, 60', wait(lambda: c.game('CUSA20005')['fps'] >= 55, 30) and g.ask('b') == '0 0', (c.game('CUSA20005'), g.ask('b'), L())); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA20005'); c.set('gfx', 1, 'CUSA20005'); g = Game(c, 'CUSA20005', 'none', 'FJ1'); check('... with the sharper picture on as well', wait(lambda: c.game('CUSA20005')['fps'] >= 55, 30), (c.game('CUSA20005'), L()))
g.close(); c.stop()
for flags, what in (('FA1', 'no function for pictures'), ('FAJ1', 'one that is never called')):
    c = Con(games=[('PPSA20012', 'Agc', '01.00')]); c.set('open', 1); g = Game(c, 'PPSA20012', 'none', flags); S = lambda: c.game('PPSA20012'); L = lambda: open(c.root + '/log').read()[-1800:]
    check(f'PS5 game, {what}: counted by the video output, 30, then 60', wait(lambda: 25 <= S()['fps'] <= 33, 30) and wait(lambda: S()['fps'] >= 55, 25), (S(), L()))
    c.set('active', 0); check('... turned off: all put back', wait(lambda: S()['fps'] and S()['fps'] <= 33, 9) and g.ask('b') == '1 0', (S(), g.ask('b'), L())); c.set('active', 1); g.close(); c.stop()
for flags, what, want, word in (('FK', 'smallest step of 1/30', '200%', True), ('FAK', 'a PS5 game whose pictures cannot be counted', '200%', True), ('FK8', 'one that cannot be changed', '200%', True), ('Fk', 'step as long as the picture', '100%', False)):
    c = Con(games=[('CUSA20010', 'Clock', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA20010', 'none', flags); L = lambda: open(c.root + '/log').read()
    near2 = lambda: any(abs(int(l.split(' goes at ')[1].split('%')[0]) - int(want[:-1])) <= 6 for l in L().split('\n') if ' goes at ' in l)
    check(f'clock of its own, {what}: goes at {want}', wait(near2, 45) and ('TOO FAST' in L()) == word and ('two steps of 1/30' in L()) == word, L()[-1500:]); G = lambda: c.game('CUSA20010')
    if not word: time.sleep(9); check('... nothing written', g.ask('k') == 'untouched' and not G()['fix'] and not G()['slow'], (G(), L()[-900:]))
    elif '8' in flags: check('... cannot be helped: its limit is back, and stays so', wait(lambda: G()['slow'] == 1, 40) and g.ask('k') == 'untouched' and 'slow CUSA20010' in open(c.root + '/data/VoidFPS/config.txt').read() and ('A' in flags or wait(lambda: g.ask('r').split()[0] == '1', 5)), (G(), L()[-1500:])); c.set('on', 1, 'CUSA20010'); check('... until its owner wants to see it again', G()['slow'] == 0)
    else: check('... its smallest step made shorter: right speed, still no limit', wait(lambda: G()['fix'] == 1, 40) and g.ask('k') == 'changed' and not G()['slow'], (G(), L()[-1500:])); c.set('active', 0); check('... turned off: put back', wait(lambda: g.ask('k') == 'untouched', 12), L()[-900:])
    g.close(); c.stop()
c = Con(games=[('CUSA20011', 'Odd', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA20011', 'none', 'FK7'); check('clock laid out in an unknown way: too fast by its step and the pictures, put right', wait(lambda: c.game('CUSA20011')['fix'] == 1, 75) and g.ask('k') == 'changed', open(c.root + '/log').read()[-1500:]); g.close(); c.stop()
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
for fw, ok in (('0.90', 0), ('1.00', 1), ('12.40', 1), ('13.60', 1), ('14.00', 1), ('14.42', 1), ('15.00', 0)):
    os.environ['VF_FW'] = fw; r = tempfile.mkdtemp(dir=tmp); p = subprocess.Popen([tmp + '/vf'], env=dict(os.environ, VF_ROOT=r, VF_PORT=PORT), stderr=subprocess.DEVNULL); time.sleep(.8)
    check(f'system software {fw}: ' + ('runs' if ok else 'refuses'), (p.poll() is None) == bool(ok)); p.kill(); p.wait()
print(LOG2[-2600:]); print(*[l for l in open(LOG) if 'clock' in l or 'Unity 2' in l or '  at' in l], sep=''); shutil.rmtree(tmp); print('all good' if not bad else f'{bad} FAILED'); sys.exit(bool(bad))
