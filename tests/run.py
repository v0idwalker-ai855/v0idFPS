#!/usr/bin/env python3
"""Runs the real program against pretend games (real processes) on Linux."""
import http.server, json, os, re, shutil, struct, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request
here = os.path.dirname(os.path.abspath(__file__)); src = here + '/../src'
tmp = tempfile.mkdtemp(); PORT = os.environ.get('VF_TEST_PORT', '18971')
san = ['-fsanitize=address,undefined', '-fno-sanitize-recover=all']
SELF = b'\x7fELF' + bytes(range(256)) * 300; open(tmp + '/self', 'wb').write(SELF)
subprocess.check_call(['gcc', '-g', '-O1', '-Wall', '-Wextra', '-Wno-format-truncation', *san, '-DSELF="' + tmp + '/self"', '-I' + src, '-I' + src + '/../bar/include', '-D_GNU_SOURCE', *(['-DLAB'] if os.environ.get('VF_LAB') else []), '-o', tmp + '/vf',
    *[f'{src}/{f}.c' for f in ('main', 'watch', 'unity', 'icall', 'unreal', 'clock', 'update', 'bar', 'patch', 'fg5', 'room', 'frostbite', 'forms', 'sixty', 'named', 'tempo', 'boot', 'vrr', 'sum', 'hz', 'safe', 'titles', 'assets', 'notices')], here + '/plat_host.c', '-lpthread', '-lm'])
subprocess.check_call(['gcc', '-g', '-D_GNU_SOURCE', '-Wno-format-truncation', *san, '-o', tmp + '/safe', here + '/safe.c', src + '/safe.c', here + '/plat_host.c']); assert not subprocess.call([tmp + '/safe']), 'safe.c'
subprocess.check_call(['gcc', '-O0', '-w', '-no-pie', '-o', tmp + '/game', here + '/fake_game.c', '-lm'])
bad = 0; os.environ['VF_NEXT'] = '0'; os.environ['VF_USUAL'] = '1'
def check(name, ok, info=''):
    global bad; bad += not ok; print(('ok    ' if ok else 'FAIL  ') + name, '' if ok else info)
def sfo(title, ver):
    kv = [(b'APP_VER', ver.encode() + b'\0'), (b'TITLE', title.encode() + b'\0')]
    keys = b''; data = b''; idx = b''
    for k, v in kv: idx += struct.pack('<HHIII', len(keys), 0x204, len(v), len(v), len(data)); keys += k + b'\0'; data += v
    ko = 20 + len(idx); return b'\0PSF' + struct.pack('<IIII', 0x101, ko, ko + len(keys), len(kv)) + idx + keys + data
class Con:
    def __init__(s, xom=False, keep=None, games=(), plain=False):
        s.root = keep or tempfile.mkdtemp(dir=tmp)
        for d in ('run', 'data/VoidFPS', 'user/appmeta'): os.makedirs(f'{s.root}/{d}', exist_ok=True)
        for tid, name, ver in games:
            d = f'{s.root}/user/appmeta/{tid}'; os.makedirs(d, exist_ok=True)
            if tid[0] == 'C': open(d + '/param.sfo', 'wb').write(sfo(name, ver))
            else: json.dump({'attribute3': 0 if tid != 'PPSA10087' else 0x44, 'contentVersion': ver, 'localizedParameters': {'defaultLanguage': 'en-US', 'en-US': {'titleName': name}}, 'titleId': tid}, open(d + '/param.json', 'w'))
        s.env = dict(os.environ, VF_ROOT=s.root, VF_PORT=PORT, ASAN_OPTIONS='detect_leaks=1'); s.env.pop('VF_XOM', None); s.env.setdefault('VF_MANAGER', '1')
        if xom: s.env['VF_XOM'] = '1'
        up = lambda: open(s.root + '/log').read().count('] listening on '); s.err = open(s.root + '/log', 'a'); n = up(); s.p = subprocess.Popen([tmp + '/vf'], env=s.env, stderr=s.err)
        for _ in range(1200):
            try:
                if up() > n or s.p.poll() is not None: s.state(); break          # this one, not the one before it, which answers until it is gone
                time.sleep(.05)
            except OSError: time.sleep(.05)
        if not keep and not plain and s.p.poll() is None: s.set('loose', 1)          # most of what follows is about all a game can draw; how it is to begin with has its own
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
ok = _until(lambda: 'kept in order' in _log(), 20); time.sleep(1.5); g.ask('!'); time.sleep(4); r = [int(x) for x in g.ask('!').split()]
check('a game that can freeze above 30: its lists are kept in order first, then its limit goes, by itself', ok and _log().index('kept in order') < _log().index('turned on in the running game') and c.game('CUSA08519')['slow'] == 0 and c.game('CUSA08519')['state'] == 2 and r[0] > 100 and r[1] <= 1 and r[2:] == [0, 0], (r, c.game('CUSA08519'), _log()))
c.set('on', 0, 'CUSA08519'); time.sleep(1.5); g.ask('!'); time.sleep(1); r = [int(x) for x in g.ask('!').split()]; check('... off: its own way again', r[1] > 10 and r[2:] == [0, 1], r)
c.set('on', 1, 'CUSA08519'); time.sleep(1.5); g.ask('!'); time.sleep(1); r = [int(x) for x in g.ask('!').split()]; check('... on: in order again', r[0] > 20 and r[1] <= 1 and r[2:] == [0, 0], (r, _log())); c.stop()
r = [int(x) for x in g.ask('!').split()]; check('... the end of the program: its import is back', r[2:] == [0, 1], r); g.close()
c = Con(keep=c.root); c.set('open', 1); g = Game(c, 'CUSA08519', 'none', 'F!%'); ok = _until(lambda: 'given up on 3: off' in _log(), 30); g.ask('!'); time.sleep(1); r = [int(x) for x in g.ask('!').split()]
check('... lists of another kind: three times half a second, then no more waiting', ok and r[0] > 50, (r, _log())); g.close(); c.stop()
for tail, gap, what in ((3000, 0, 'little room at the end of its code'), (1500, 1, 'hardly any, but a row of nothing further in front'), (1500, 0, 'none at all')):
    c = Con(games=[('CUSA08519', 'R', '01.32')]); c.set('open', 1); os.environ['VF_TAIL'] = str(tail); gap and os.environ.__setitem__('VF_GAP', '1')
    g = Game(c, 'CUSA08519', 'none', 'F!'); [os.environ.pop(k, 0) for k in ('VF_TAIL', 'VF_GAP')]; ok = _until(lambda: 'kept in order' in _log() or 'nothing can be done' in _log(), 20); time.sleep(1.5); g.ask('!'); time.sleep(3); r = [int(x) for x in g.ask('!').split()]
    check('... ' + what, ok and ((r[0] > 80 and r[1] <= 1 and r[2:] == [0, 0] and 'kept in order' in _log()) if tail > 2000 or gap else 'bytes free in front of ours' in _log() and c.game('CUSA08519')['slow'] == 2 and c.game('CUSA08519')['state'] != 2), (r, _log())); g.close(); c.stop()
c = Con(games=[('CUSA08519', 'R', '01.32')]); c.set('open', 1); c.set('on', 0, 'CUSA08519'); c.set('on', 1, 'CUSA08519'); os.environ['VF_TAIL'] = '1500'; g = Game(c, 'CUSA08519', 'none', 'F!'); os.environ.pop('VF_TAIL'); ok = _until(lambda: 'nothing can be done' in _log(), 20); time.sleep(4); s = c.game('CUSA08519'); check('... turned on by hand, and nothing can keep it from freezing: its limit stays', ok and s['slow'] == 2 and s['state'] != 2 and g.ask('r').split()[0] == '1', (s, g.ask('r'), _log())); c.stop()
c = Con(keep=c.root); c.set('open', 1); ok = _until(lambda: c.game('CUSA08519')['running'], 8); time.sleep(6); s = c.game('CUSA08519'); check('... and sent again while it is open', ok and s['slow'] == 2 and s['state'] != 2 and g.ask('r').split()[0] == '1', (s, g.ask('r'), _log())); g.close(); c.stop()
c = Con(games=[('CUSA08519', 'R', '01.32')]); c.set('open', 1); os.environ.update(VF_TAIL='0', VF_LIB='1'); g = Game(c, 'CUSA08519', 'none', 'F!'); [os.environ.pop(k) for k in ('VF_TAIL', 'VF_LIB')]; ok = _until(lambda: 'kept in order' in _log() or 'nothing can be done' in _log(), 20); time.sleep(1.5); g.ask('!'); time.sleep(6); r = [int(x) for x in g.ask('!').split()]; s = c.game('CUSA08519')
check('... no room at all in its code, but in its own library: kept in order, and its pictures are counted', ok and 'there is some in its libc.prx' in _log() and r[0] > 100 and r[1] <= 1 and r[2:] == [0, 0] and s['fps'] > 40 and s['state'] == 2, (r, s, _log())); g.close(); c.stop()
c = Con(games=[('PPSA10001', 'Jeu "é" \\ 1', '01.000.000')])
g = Game(c, 'PPSA10001', 'ue'); check('nothing is touched before the app is opened', g.first['rate'] == 1, g.first); g.close()
base_text = g.first['text']
c.set('active', 1)
check('name with quotes', c.game('PPSA10001')['name'] == 'Jeu "é" \\ 1', c.game('PPSA10001'))
for e in ('ue', 'ue16', 'ueown', 'unity'):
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
g = Game(c, 'PPSA10006', 'ue'); check('120 Hz asked for', g.first['mode'] == 15 and g.first['handle'] == 0x1234567 and g.first['rate'] == 0 and c.game('PPSA10006')['hz'] in (1, 3), (g.first, c.game('PPSA10006'))); g.close()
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
os.environ['VF_LANG'] = '3'; os.environ['VF_TILE'] = '1'; c = Con(); del os.environ['VF_TILE']; s = c.state(); time.sleep(.3); l = open(c.root + '/log', encoding='utf-8').read(); check('says that it is installed, its version and who made it', f'[banner] v0idFPS {s["version"]}\n' in l and re.fullmatch(r'\d+\.\d+(\.\d+)?', s['version']) and '\nInstalado\nCreated by v0idwalker-ai855\n' in l, l); c.set('open', 1); check('language: as the console', s['lang'] == '' and s['sys'] == 'es' and 'Todos los juegos' in open(c.root + '/log').read(), s)
check('... chosen, wrong, and back', c.set('lang', 'ja')['lang'] == 'ja' and c.set('lang', 'xx')['lang'] == '' and c.set('lang', 'fr')['lang'] == 'fr'); c.stop(); c = Con(keep=c.root); check('... remembered', c.state()['lang'] == 'fr'); check('... auto', c.set('lang', 'auto')['lang'] == ''); c.stop(); del os.environ['VF_LANG']
c = Con(games=[('CUSA10040', 'Un', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10040', 'ue', 'WF'); L = lambda: open(c.root + '/log').read()[-2500:]
V = lambda: [float(x) for x in g.ask('w').split()]; near = lambda a, b: all(abs(x - y) < .01 for x, y in zip(a, b))
def wait(f, t=12):
    for _ in range(int(t / .1)):
        if f(): return True
        time.sleep(.1)
    return False
base = [30, 2, 0, 66.7, 0, 1, 4, 0, 0, 3, 1]
check('Unreal: its own limits go, the picture stays', wait(lambda: near(V(), [62, 1] + base[2:])), (V(), L()))
c.set('res', 125, 'CUSA10040'); c.set('gfx', 13, 'CUSA10040'); check('... all picture switches on, resolution at 125 %: never under the full one', wait(lambda: near(V(), [62, 1, 1, 100, 0, 0, 16, -.5, 0, 0, 0]), 3) and c.game('CUSA10040')['gcan'] == 15, (V(), L()))
g.ask('W'); check('... the game sets one again: held', wait(lambda: V()[3] == 100, 3), V())
sp = lambda n, x: (c.set('res', n, 'CUSA10040'), check(f'... resolution at {n} % of 50', wait(lambda: abs(V()[3] - x) < .1, 3) and c.game('CUSA10040')['res'] == n, (V(), L())))
sp(72, 66.67); sp(75, 40); check('... which leaves what the game does to save power', near(V()[4:6], [0, 1]), V()); sp(150, 100); sp(100, 50); c.set('res', 30, 'CUSA10040'); check('... not under 50', c.game('CUSA10040')['res'] == 100)
c.set('gfx', 1, 'CUSA10040'); check('... all but sharpness off: as the game had them last', wait(lambda: near(V(), [62, 1, 1, 50, 0, 1, 4, 0, 0, 3, 1]), 3), (V(), L()))
c.set('active', 0); c.set('gfx', 0, 'CUSA10040'); check('... everything off', wait(lambda: near(V(), base[:3] + [50] + base[4:]), 3), V()); check('... pictures are counted', wait(lambda: 55 <= c.game('CUSA10040')['fps'] <= 66, 8) and rate(g, 1) is not None, c.game('CUSA10040')); g.close(); c.stop()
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
# any engine: its speed, and what holds it at 30, told by what the game does
def tempod(kind, tid='CUSA10070', on=1, keep=None, flags='F'):
    os.environ['VF_PACE'] = kind; c = Con(keep=keep, games=[(tid, 'Pa', '01.00')]); c.set('open', 1)
    if on and not keep: Game(c, tid, 'none', 'c'); time.sleep(1); c.set('on', 1, tid); c.set('tempo', 1, tid)
    g = Game(c, tid, 'none', flags); return c, g, (lambda: c.game(tid)), (lambda: open(c.root + '/log').read())
def named(kind, eng): os.environ['VF_PACE'] = kind; c = Con(games=[('CUSA10070', 'Pa', '01.00')]); c.set('open', 1); Game(c, 'CUSA10070', eng, 'c'); time.sleep(1); c.set('on', 1, 'CUSA10070'); c.set('tempo', 1, 'CUSA10070'); g = Game(c, 'CUSA10070', eng, 'F'); return c, g, (lambda: c.game('CUSA10070')), (lambda: open(c.root + '/log').read())
def speed(g): return float(g.ask('S'))
for kind, what, now in (('a', '33.3 ms and 30.0', [16.6667]), ('b', '1/30 in an object, as double', [None, .0166667]), ('c', '33333 us', [None, None, 16666]), ('v', 'a setting in two forms', [60, None, None, 60]), ('d', '33333 us and a step of 1/30 elsewhere', [None, None, 16666, None, None, .0166667])):
    c, g, S, L = tempod(kind); as_now = lambda: all(n is None or abs(float(x) - n) < n * .001 for x, n in zip(g.ask('P').split(), now))
    ok = wait(lambda: S()['pst'] == 5, 240); check(f'any engine, held at 30 by {what}: found, 60', ok and as_now() and wait(lambda: S()['fps'] >= 55, 8), (S(), g.ask('P'), L()[-3500:]))
    check('... at its own speed, and what is said elsewhere is as it was', abs(speed(g) - 1) < .04 and abs(float(g.ask('P').split()[4]) - 33.3) < .01, (speed(g), g.ask('P')))
    c.set('on', 0, 'CUSA10070'); time.sleep(1.5); check('... off: its own numbers are back', not as_now(), g.ask('P')); g.close(); c.stop()
    if kind in 'bd':
        c, g, S, L = tempod(kind, keep=c.root); c.set('on', 1, 'CUSA10070'); check('... its next start: at once', wait(lambda: as_now(), 12) and abs(speed(g) - 1) < .04 and S()['pst'] == 5, (S(), g.ask('P'), L()[-1500:])); c.stop(); check('... the end of the program: back', not as_now(), g.ask('P')); g.close()
c, g, S, L = named('u', 'ueown'); check('Unreal under a name of its own, between 22 and 30 a second: found, 60', S()['engine'] == 1 and wait(lambda: S()['pst'] == 5, 240) and '+0xa10' in L() and abs(speed(g) - 1) < .04, (S(), L()[-3000:])); g.close(); c.stop()
for kind, what, word in (('e', 'its step cannot be found', 'its step is not found'), ('f', 'nothing that can be told', 'none of them holds it at 30'), ('l', 'no clock to measure it by', 'cannot be measured')):
    c, g, S, L = tempod(kind); was = g.ask('P'); check(f'any engine, {what}: nothing stays changed', wait(lambda: S()['pst'] == 4, 240) and word in L() and g.ask('P') == was and wait(lambda: S()['fps'] <= 33, 8), (S(), was, g.ask('P'), L()[-3000:])); g.close(); c.stop()
c, g, S, L = tempod('c', on=0); was = g.ask('P'); time.sleep(75); check('not asked for: nothing is tried', g.ask('P') == was and S()['pst'] == 0 and 'tried:' not in L(), (S(), L()[-1500:])); g.close(); c.stop()
c, g, S, L = tempod('c', tid='PPSA10070', on=0); c.set('tempo', 1, 'PPSA10070'); check('a PS5 game: the same in its own data', wait(lambda: S()['pst'] == 5, 240), (S(), L()[-2500:])); g.close(); c.stop()
c, g, S, L = tempod('b', tid='PPSA10070', on=0); c.set('tempo', 1, 'PPSA10070'); was = g.ask('P'); check('... and nothing outside of it is looked at', wait(lambda: S()['pst'] == 4, 240) and g.ask('P') == was, (S(), L()[-2500:])); g.close(); c.stop()
c, g, S, L = tempod('k'); check('it closes while it is tried: noted', wait(lambda: (g.p.poll(), S()['pst'] == 3)[1], 240) and 'tempo CUSA10070 3' in open(c.root + '/data/VoidFPS/config.txt').read(), (S(), L()[-2500:])); g.p.stdin.close(); g.p.wait(); g = Game(c, 'CUSA10070', 'none', 'F'); n = L().count('tried:'); time.sleep(75); check('... not done again', L().count('tried:') == n and S()['pst'] == 3, (S(), L()[-1500:])); g.close(); c.stop()
for kind, what, slow in (('g', 'a step that goes by the picture', 1), ('m', 'the same among many that go by the time', 1), ('h', 'a step as long as the picture', 0), ('j', 'one small thing that goes by the picture', 0)):
    c, g, S, L = tempod(kind, on=0); ok = wait(lambda: S()['slow'] == 1, 130); time.sleep(3); check(f'speed of any engine, {what}: ' + ('its limit is back' if slow else 'keeps its 60'), ok == bool(slow) and (abs(speed(g) - 1) < .04) and wait(lambda: S()['fps'] <= 33 if slow else S()['fps'] >= 55, 8), (S(), speed(g), L()[-2500:])); g.close(); c.stop()
c, g, S, L = tempod('i'); check('... its step is in its data and may be tried: 60 at its own speed', wait(lambda: S()['pst'] == 5, 240) and abs(speed(g) - 1) < .04 and S()['fps'] >= 55 and not S()['slow'], (S(), L()[-3000:])); g.close(); c.stop()
del os.environ['VF_PACE']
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
c = Con(games=[('CUSA10073', 'Big', '01.00'), ('CUSA10074', 'Bigger', '01.00'), ('CUSA10075', 'Mute', '01.00'), ('CUSA10076', 'Full', '01.00'), ('CUSA10077', 'Frost', '01.00'), ('CUSA10078', 'Other', '01.00'), ('CUSA10072', 'Un', '01.00')]); c.set('open', 1); cfg = lambda: open(c.root + '/data/VoidFPS/config.txt').read(); W = lambda: g.ask('z').split()[3]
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
os.environ['VF_WORLD'] = '1'; g = less('CUSA10078', 'F4;'); check('... another version of it, the step of its world looks different: found, and all three go along', wait(lambda: Q() == '2 60 60 60', 60) and 'looks different in this version: 1 like it' in L(), (Q(), L())); time.sleep(13); g.close(); time.sleep(1.5)
g = less('CUSA10078', 'F4;'); check('... its next start: from the beginning as well', wait(lambda: Q() == '2 60 60 60', 4) and 'known from before' in L(), (Q(), L())); g.close(); time.sleep(1.5)
os.environ['VF_WORLD'] = '2'; c.set('fg', 0, 'CUSA10074'); g = less('CUSA10074', 'F4;'); check('... two places like that: nothing is changed', wait(lambda: 'not all of it is there once' in L(), 60) and not time.sleep(1) and Q() == '4 30 30 30', (Q(), L())); g.close(); os.environ.pop('VF_WORLD'); time.sleep(1.5)
c.set('fg', 0, 'CUSA10074'); g = less('CUSA10074', 'F4;~'); check('... its 1/30 used elsewhere: nothing is changed', wait(lambda: 'others use its 1/30' in L(), 60) and not time.sleep(1) and Q() == '4 30 30 30', (Q(), L())); g.close(); time.sleep(1.5)
# an engine that names its settings, the most frames a second among them, and goes by the time that was measured
M_ = lambda: g.ask('/')
g = less('CUSA10078', '^/'); check('an engine that names its settings: its own limit goes', wait(lambda: M_() == '62.5', 60), (M_(), L())); check('... and it shows 60', wait(lambda: S()['fps'] >= 57, 15), (S(), L())); check('... its waits are left alone', not time.sleep(12) and 'made shorter' not in L()[L().rindex('started'):], L())
c.set('on', 0, 'CUSA10078'); check('... off: what it had', wait(lambda: M_() == '30', 25), (M_(), L())); c.set('on', 1, 'CUSA10078'); check('... on in the running game', wait(lambda: M_() == '62.5', 25), (M_(), L())); g.ask(':'); check('... set again by the game: once more', wait(lambda: M_() == '62.5', 5), (M_(), L())); time.sleep(4); g.close(); check('... what it had is kept for the page', wait(lambda: 50 <= S()['usual'] <= 64, 5) and 'usual CUSA10078 ' in open(c.root + '/data/VoidFPS/config.txt').read(), S()); time.sleep(1.5)
g = less('CUSA10078', '^/='); check('... two such objects: nothing is changed', wait(lambda: 'not one of them' in L(), 90) and M_() == '30', (M_(), L())); g.close(); time.sleep(1.5)
# one that draws 45 without its limit, neither 60 nor few enough for pictures in between: its engine keeps it at 30, and they make 60 of that
for tid, eng, fl in (('CUSA10078', 'none', 'FP6ha/'), ('CUSA10072', 'ue', 'FP6haW`')):
    c.set('fg', 1, tid); g = Game(c, tid, eng, fl); S = lambda: c.game(tid); ok = wait(lambda: S()['fps'] >= 42, 20); two = wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 25 and 28 <= S()['fps'] <= 32, 120); r = [int(x) for x in g.ask('6').split()]
    check('pictures in between, a game that draws 45: at 30 by its own engine, and 60 with ours, ' + eng, ok and two and r[2] == 0 and 'made shorter' not in open(c.root + '/log').read().rsplit(': started, process', 1)[1], (ok, r, S(), L()[-2200:])); c.set('fg', 0, tid); check('... not wanted any more: as fast as it can', wait(lambda: S()['fps'] >= 42, 25), (S(), L()[-700:])); g.close(); time.sleep(1.5)
# wanted, not there, and nothing else to say: why, within a minute
g = big('CUSA10075', 'FP60'); check('a game that has 60 by itself: said why there are none', wait(lambda: 'by itself, they are for 36 or less' in L(), 60), (S(), L())); g.close(); time.sleep(1.5); c.set('active', 0); c.set('on', 0, 'CUSA10075')
g = big('CUSA10075', 'FP6'); check('... one that has its limit: the same', wait(lambda: 'v0idFPS is off for this game' in L(), 60), (S(), L())); g.close(); c.stop()
c = Con(xom=True, games=[('CUSA10079','Prot','01.00')]); c.set('open',1); time.sleep(1); g=less('CUSA10079','F4@'); check('protected copy of a Frostbite game: where it makes its times cannot be changed, so nothing is', wait(lambda: 'or cannot be read: nothing is changed' in L(),90) and g.ask('j')==F3, (g.ask('j'),L())); g.close(); c.stop()
c = Con(games=[('CUSA10079','Prot','01.00')]); c.set('open',1); time.sleep(1); g=less('CUSA10079','F4@'); check('... at 60, and the program ends', wait(lambda: g.ask('j')==FB,60)); c.stop(); check('... it stays there', g.ask('j')==FB, g.ask('j')); c = Con(keep=c.root); c.set('open',1); g.ask('J'); check('... sent again while it runs, its settings at 30: at 60 again', wait(lambda: g.ask('j')==FB,15), (g.ask('j'),L())); g.close(); time.sleep(1.5)
g=less('CUSA10079','F4@#'); check('... an update of it, that place looks different: nothing is changed', wait(lambda: 'where it makes its times is not as expected' in L(),90) and g.ask('j').startswith('30 30 30 0 30'), (g.ask('j'),L())); g.close(); c.stop()
c = Con(games=[('CUSA10070', 'Fg', '01.00'), ('CUSA10071', 'Fg2', '01.00'), ('PPSA10071', 'Fg5', '01.00')]); S = lambda: c.game('CUSA10070'); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); c.set('fg', 1, 'CUSA10071'); c.set('fg', 1, 'PPSA10071'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6'); wait(lambda: S()['fgs'] == 2, 60)
ALL = lambda: open(c.root + '/log').read()
check('what is about to be done is said before', all('next: ' + x in ALL() for x in ('its import table is looked for', 'it is held for a moment', 'it is asked how much memory', 'it takes memory for us', 'our part is written', 'it sets the page', 'its page of our code', 'pictures in between go on')) and ALL().index('next: pictures in between go on') < ALL().index('pictures in between on,'), ALL())
# the console goes off meanwhile (the program is killed, and the console was started at another time)
note = c.root + '/data/VoidFPS/between.on'; check('... noted on the disk while they are on', open(note).read().startswith('CUSA10070 ')); c.p.kill(); c.p.wait(); g.close(); os.environ['VF_BOOT'] = '1000'
n = open(c.root + '/log').read().count('Frame Gen'); c = Con(keep=c.root); check('the console went off with pictures in between: off for that game, and said', S()['fg'] == 0 and S()['fgx'] == 1 and not os.path.exists(note) and open(c.root + '/log').read().count('Frame Gen') > n, (S(), ALL()))
check('... that game is left alone as well, it was in its first minutes', S()['on'] == 0 and S()['bad'] == 2, S()); check('... and every other PS4 game goes without them, not those for the PS5', c.game('CUSA10071')['fg'] == 0 and c.game('CUSA10071')['on'] == 0 and c.game('PPSA10071')['fg'] == 1, c.state()['games']); c.stop()
c = Con(keep=c.root); check('... still said after the next start', S()['fg'] == 0 and S()['fgx'] == 1, S()); c.set('open', 1); check('... the app is opened: still left alone', S()['on'] == 0 and c.game('CUSA10071')['on'] == 1, S()); c.set('active', 1); check('... all games are switched on: still', S()['on'] == 0 and S()['fg'] == 0, S())
c.set('fg', 1, 'CUSA10070'); check('... pictures in between alone do not bring it back', S()['on'] == 0 and S()['fg'] == 0 and 'no pictures in between, the console went off' in ALL(), S()); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6'); time.sleep(4); l = ALL()[ALL().rindex('started, process'):]; check('... and nothing is done to it', 'next:' not in l and rate(g, 1) is True and S()['fgs'] != 2 and not os.path.exists(note), (S(), l)); g.close(); time.sleep(1.5)
c.set('fg', 0, 'CUSA10070'); c.set('on', 1, 'CUSA10070'); check('... turned on: without them', S()['on'] == 1 and S()['fg'] == 0, S()); c.set('fg', 1, 'CUSA10070'); c.set('gfx', 5, 'CUSA10070'); check('... and they stay off for this game, the sharper picture too', S()['fg'] == 0 and S()['fgx'] == 1 and S()['gfx'] == 4, S())
S = lambda: c.game('CUSA10071'); c.set('fg', 1, 'CUSA10071'); check('... another one: until they are switched on again', S()['fg'] == 1 and S()['fgx'] == 0, S()); time.sleep(.6)
g = Game(c, 'CUSA10071', 'none', 'FP6'); check('... noted again', wait(lambda: os.path.exists(note), 60)); c.p.kill(); c.p.wait(); c = Con(keep=c.root); check('only this program ended, not the console: nothing changes', S()['fg'] == 1 and S()['fgx'] == 0, S()); g.close(); c.stop(); check('... no note left', not os.path.exists(note)); os.environ.pop('VF_BOOT')
# the sharper picture goes the same way; and choices of earlier versions
S = lambda: c.game('CUSA10070'); c = Con(games=[('CUSA10070', 'Sh', '01.00')]); note = c.root + '/data/VoidFPS/between.on'; c.set('open', 1); c.set('gfx', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP'); check('the sharper picture: noted as well', wait(lambda: os.path.exists(note), 60) and 'it takes memory for us' not in ALL().split('it is asked how much')[0], ALL()); c.p.kill(); c.p.wait(); g.close()
os.environ['VF_BOOT'] = '1000'; c = Con(keep=c.root); check('... the console went off with it: off, and it stays off', S()['gfx'] == 0 and S()['fgx'] == 1 and c.set('gfx', 1, 'CUSA10070') and S()['gfx'] == 0, S()); c.stop(); os.environ.pop('VF_BOOT')
c = Con(); f = c.root + '/data/VoidFPS/config.txt'; c.stop(); open(f, 'w').write('all 1\nbetween CUSA10081\ngfx CUSA10082 13\ngfx CUSA10083 13\ngame CUSA10083 0 0 0 0 1 0\nbetween PPSA10084\n'); c = Con(keep=c.root); A = lambda: [(c.game(t)['fg'], c.game(t)['gfx']) for t in ('CUSA10081', 'CUSA10082', 'CUSA10083', 'PPSA10084')]
check('choices of an earlier version: taken back once, only where our own code is needed', A() == [(0, 0), (0, 12), (0, 13), (1, 0)] and ALL().count('switched off by this version') == 2, (A(), ALL())); c.set('fg', 1, 'CUSA10081'); c.set('gfx', 13, 'CUSA10082'); c.stop(); c = Con(keep=c.root); check('... made again: they stay', A() == [(1, 0), (0, 13), (0, 13), (1, 0)], A()); c.stop()
# before they are ready: the game was only caught at its start
os.environ.pop('VF_BOOT', None); c = Con(games=[('CUSA10070', 'Fg', '01.00')]); c.set('open', 1); c.set('fg', 1, 'CUSA10070'); time.sleep(.6); g = Game(c, 'CUSA10070', 'none', 'FP6'); wait(lambda: 'listening for its pictures' in ALL()); c.p.kill(); c.p.wait(); g.close(); D = c.root + '/data/VoidFPS/'
check('... the console goes off before they are ready: only the note of its start', not os.path.exists(D + 'between.on') and os.path.exists(D + 'start.on') and os.path.exists(D + 'run.on')); os.environ['VF_BOOT'] = '1000'
open(D + 'log.txt', 'w').write('[    1.00] first\n[    2.00] next: the last thing\n' + '\0' * 40); c = Con(keep=c.root); check('... left alone, and without them', S()['on'] == 0 and S()['bad'] == 2 and S()['fg'] == 0 and S()['fgx'] == 1, S())
lost = lambda: c.req('/log/lost', False).decode(); check('the log of before is kept, and its last line said', 'Its last line: [    2.00] next: the last thing' in ALL() and 'start.on CUSA10070' in lost() and lost().endswith('first\n[    2.00] next: the last thing\n') and not os.path.exists(D + 'run.on'), (lost(), ALL())); c.stop()
open(D + 'log.txt', 'w').write('[    1.00] another\n'); c = Con(keep=c.root); check('... started again: still there', 'the last thing' in lost() and 'another' not in lost(), lost()); check('... without a game nothing is noted', not any(os.path.exists(D + x + '.on') for x in ('run', 'start', 'between'))); c.stop()
open(D + 'run.on', 'w').write('CUSA10070 500000\n'); c = Con(keep=c.root); check('... a copy that had kept it already in this start of the console: once is enough', 'another' not in lost(), lost()); c.stop()
open(D + 'run.on', 'w').write('CUSA10070 1000\n'); os.environ['VF_BOOT'] = '900000'; c = Con(keep=c.root); check('... the next time: both are there', lost().index('another') < lost().index('the last thing') and S()['bad'] == 2, lost()); c.stop(); os.environ.pop('VF_BOOT')
c = Con(games=[]); r = 200
try: c.req('/log/lost', False)
except urllib.error.HTTPError as e: r = e.code
check('... never went off: there is none', r == 404); c.stop()
# another program at work in the same game
import signal
c = Con(games=[('PPSA10046', 'Two', '01.00')]); c.set('open', 1); time.sleep(.5); p = subprocess.Popen([tmp + '/game', c.root, 'PPSA10046', 'none', 'l'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); f = f'{c.root}/run/{p.pid}'
while not os.path.exists(f): pass
os.kill(p.pid, signal.SIGSTOP); ok = wait(lambda: 'somebody else has stopped it' in ALL(), 3); time.sleep(3); l = ALL(); check('a game that somebody else has stopped as it starts: waited for', ok and 'lifted' not in l and open(f'/proc/{p.pid}/stat').read().split()[2] == 'T', l)
os.kill(p.pid, signal.SIGCONT); check('... it goes on: as always', json.loads(p.stdout.readline())['rate'] == 0 and 'goes on' in ALL(), ALL()); p.stdin.close(); p.wait(); time.sleep(1.5)
def held(pid, v):                    # where its memory has this number
    r = []
    for l in open(f'/proc/{pid}/maps'):
        a, b = (int(x, 16) for x in l.split()[0].split('-'))
        if 'rw' in l.split()[1] and '[' not in l:
            m = open(f'/proc/{pid}/mem', 'rb'); m.seek(a); m = m.read(b - a); r += [a + k for k in range(0, len(m), 8) if m[k:k + 8] == struct.pack('<Q', v)]
    return r
c.set('on', 0, 'PPSA10046'); c.set('on', 1, 'PPSA10046'); g = Game(c, 'PPSA10046', 'none'); sym = dict((l.split()[1], int(l.split()[2], 16)) for l in open(f'{c.root}/run/{g.p.pid}') if l.startswith('sym'))
base_ = [int(l.split()[2], 16) for l in open(f'{c.root}/run/{g.p.pid}') if l.startswith('mod eboot')][0]; check('... lifted', g.first['rate'] == 0)
c.set('on', 0, 'PPSA10046'); time.sleep(.5); q = open(f'/proc/{g.p.pid}/mem', 'r+b', 0); maps = [tuple(int(x, 16) for x in l.split()[0].split('-')) for l in open(f'/proc/{g.p.pid}/maps') if 'x' in l.split()[1] and '[' not in l]
rx = [e for a, e in maps if a >= base_]; slot = [k for e in rx for k in held(g.p.pid, e - 320 + 48)]; check('... off: its import goes to our own way through', len(slot) == 1, (slot, ALL()))
other = sym['sceVideoOutIsOutputSupported']; put_ = lambda: (q.seek(slot[0]), q.write(struct.pack('<Q', other))); there = lambda: slot[0] in held(g.p.pid, other); put_(); c.set('on', 1, 'PPSA10046')
check('another program puts itself there: ours takes the place, and says so', wait(lambda: not there(), 4) and 'another program stands where it asks for its frame rate' in ALL() and c.game('PPSA10046')['state'] == 2, ALL())
c.set('on', 0, 'PPSA10046'); check('... switched off: given back to it', wait(there, 3), ALL()); c.set('on', 1, 'PPSA10046'); time.sleep(1); put_(); check('... it comes back a moment later: once more', wait(lambda: not there(), 5), ALL())
put_(); time.sleep(6); check('... again and again: left to it, no two that take turns', there() and ALL().count('keeps taking the place') == 1, ALL()); c.stop(); check('... at the end as well', there()); g.close()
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
c.stop(); k_ = c.root; open(k_ + '/log', 'w').close(); c = Con(keep=k_); time.sleep(.5); l = open(k_ + '/log').read(); check('... the same version again: only loaded', '\nLoaded\n' in l and 'Updated' not in l, l[-500:])
c.stop(); p_ = k_ + '/data/VoidFPS/config.txt'; o = open(p_).read(); open(p_, 'w').write(re.sub(r'(?m)^version .*$', 'version 9.9', o)); open(k_ + '/log', 'w').close(); c = Con(keep=k_); time.sleep(.5); check('... an earlier one in place of a newer: updated', '\nUpdated\n' in open(k_ + '/log').read(), open(k_ + '/log').read()[-500:])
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
c.set('res', 72, 'CUSA10043'); check('... 720p', wait(lambda: Z()[:3] == ['1280', '720', '0'], 8) and wait(lambda: S()['rs'] == 2, 6), (Z(), S(), L()))
c.set('res', 100, 'CUSA10043'); check('... and back', wait(lambda: Z()[:3] == ['1920', '1080', '0'], 8) and g.ask('r').split()[1] == '0', (Z(), g.ask('r'), L())); g.close(); time.sleep(.4)
c.set('on', 1, 'CUSA10043'); c.set('res', 75, 'CUSA10043'); g = Game(c, 'CUSA10043', 'unity', 'VCGI'); check('... a game that does not let it be changed: says so', wait(lambda: S()['rs'] == 3, 30) and Z()[0] == '1920', (Z(), S(), L())); g.close(); c.stop()
c = Con(games=[('CUSA10044', 'Pro', '01.00')]); c.set('open', 1); S = lambda: c.game('CUSA10044'); L = lambda: open(c.root + '/log').read()[-1500:]
g = Game(c, 'CUSA10044', 'none', 'FX'); check('PS4 game: left alone it is told the truth', Z()[3] == '1', Z()); c.set('res', 75, 'CUSA10044'); check('... for the next start', wait(lambda: S()['rs'] == 4, 6), S()); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10044')
g = Game(c, 'CUSA10044', 'none', 'FX'); check('... then: a normal PS4, and it did ask', Z()[3] == '0' and g.first['rate'] == 0 and wait(lambda: S()['rs'] == 2, 6), (Z(), S(), L())); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10044')
g = Game(c, 'PPSA10045', 'none', 'FY'); check('PS5 game: left alone it knows the TV', Z()[4:] == ['3840', '2160', '3840'], Z()); c.set('res', 75, 'PPSA10045'); time.sleep(.3); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10045')
g = Game(c, 'PPSA10045', 'none', 'FY'); check('... then: a TV of 1080 lines', Z()[4:] == ['1920', '1080', '1920'] and g.first['rate'] == 0 and wait(lambda: c.game('PPSA10045')['rs'] == 2, 6) and rate(g, 0) is True, (Z(), c.game('PPSA10045'), L())); g.close(); time.sleep(.4)
c.set('res', 72, 'PPSA10045'); g = Game(c, 'PPSA10045', 'none', 'FY'); check('... 720p: a TV of 720 lines', Z()[4:] == ['1280', '720', '1280'] and wait(lambda: c.game('PPSA10045')['rs'] == 2, 6), (Z(), c.game('PPSA10045'), L())); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10044')
g = Game(c, 'CUSA10044', 'none', 'F'); check('... one that never asks: nothing breaks', g.first['rate'] == 0 and rate(g, 0) is True, (g.first, L())); g.close(); c.stop()
# started by itself after the jailbreak, by way of Payload Manager
class Manager(http.server.BaseHTTPRequestHandler):
    on, lst, files, posts, refuse = True, '', {}, [], False
    def log_message(s, *a): pass
    def out(s, code, b): b = b if isinstance(b, bytes) else b.encode(); s.send_response(code); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s):
        M = Manager
        if s.path == '/get_config': s.out(200, '{"AUTOLOAD_ENABLED":%s,"AUTOLOAD_LIST":"%s","LAST_REPOSITORY_UPDATE":1,"FAVORITES":"local/x"}' % (str(M.on).lower(), M.lst))
        elif s.path == '/list_payloads': s.out(200, '{\n  "self":{"id":"pldmgr"},\n  "items": [\n' + ',\n'.join('    {\n      "slot": "%s",\n      "path": "/data/pldmgr/%s",\n      "kind": "local",\n      "filename": "%s"\n    }' % (k, k, v[0]) for k, v in M.files.items()) + ']}')
        else: s.out(404, '')
    def do_POST(s):
        M = Manager; b = s.rfile.read(int(s.headers['Content-Length'])); u = urllib.parse.urlparse(s.path); q = dict(urllib.parse.parse_qsl(u.query)); M.posts.append(u.path)
        if s.headers.get('X-PLDMGR-Request') != '1' or s.headers.get('Origin') or M.refuse: return s.out(403, 'no')
        if u.path == '/manage:upload' and q['mode'] == 'replace': M.files['local/' + q['filename'].lower()[:-4]] = (q['filename'], b); return s.out(200, 'OK')
        if u.path == '/set_config':
            j = json.loads(b); M.lst = j['AUTOLOAD_LIST']; M.on = j.get('AUTOLOAD_ENABLED', M.on); return s.out(200, 'OK')
        s.out(404, '')
M = Manager; srv = http.server.ThreadingHTTPServer(('127.0.0.1', 0), M); threading.Thread(target=srv.serve_forever, daemon=True).start()
os.environ['VF_MANAGER'] = str(srv.server_port); os.environ['VF_GOOD'] = '1'; ST = lambda: (c.state()['boot'], c.state()['bootst'])
M.files = {'local/kstuff': ('kstuff.elf', b''), 'local/other': ('other.elf', b'')}; M.lst = 'local/kstuff,!3000,local/other'
c = Con(); check('starts by itself: in the list of the manager, at its end, without being asked', wait(lambda: ST() == (1, 1), 9) and M.lst == 'local/kstuff,!3000,local/other,!3000,local/v0idfps' and M.files['local/v0idfps'] == ('v0idFPS.elf', SELF), (ST(), M.lst, open(c.root + '/log').read()))
root = c.root; c.stop(); M.posts.clear(); c = Con(keep=root); check('... the next start changes nothing there', wait(lambda: ST() == (1, 1), 9) and not M.posts, (ST(), M.posts)); c.stop()
open(root + '/data/VoidFPS/boot.txt', 'w').write('0' * 64 + ' local/v0idfps\n'); M.files['local/v0idfps'] = ('v0idFPS.elf', b'old'); c = Con(keep=root); check('... another version: only the file is new', wait(lambda: M.files['local/v0idfps'][1] == SELF, 9) and wait(lambda: ST() == (1, 1), 5) and M.posts == ['/manage:upload'], (ST(), M.posts))
c.set('boot', 0); check('... switched off: out of the list, the rest as it was', wait(lambda: ST() == (0, 0), 5) and M.lst == 'local/kstuff,!3000,local/other', (ST(), M.lst))
c.set('boot', 1); check('... on again', wait(lambda: ST() == (1, 1), 5) and M.lst.endswith(',!3000,local/v0idfps'), (ST(), M.lst)); c.stop()
M.lst = 'local/kstuff'; c = Con(keep=root); check('... its owner took it out over there: it stays out', wait(lambda: ST() == (0, 0), 9) and M.lst == 'local/kstuff', (ST(), M.lst)); c.stop()
M.posts.clear(); c = Con(keep=root); time.sleep(1.5); check('... also at the next start', ST() == (0, 0) and not M.posts, (ST(), M.posts)); c.stop()
M.on = False; M.posts.clear(); c = Con(); check('... a list its owner turned off is left alone', wait(lambda: ST() == (1, 3), 9) and not M.posts and not M.on, (ST(), M.posts)); c.stop()
M.lst = ''; c = Con(); check('... an empty one that is off: turned on with this alone', wait(lambda: ST() == (1, 1), 9) and M.on and M.lst == 'local/v0idfps', (ST(), M.lst)); c.set('boot', 0); check('... and out again', wait(lambda: M.lst == '', 5)); c.stop()
M.lst = 'local/kstuff,!4000,local/elfldr'; c = Con(); check('... in front of a loader', wait(lambda: ST() == (1, 1), 9) and M.lst == 'local/kstuff,!4000,local/v0idfps,!3000,local/elfldr', M.lst); c.set('boot', 0); check('... and out again', wait(lambda: M.lst == 'local/kstuff,!4000,local/elfldr', 5), M.lst); c.stop()
M.lst = 'local/VoidFPS-1'; M.posts.clear(); c = Con(); check('... there already, by hand: not twice', wait(lambda: ST() == (1, 1), 9) and not M.posts, (ST(), M.posts)); c.stop()
M.lst = 'local/kstuff'; M.refuse = True; c = Con(); check('... the manager says no: said, nothing changed', wait(lambda: ST() == (1, 4), 9) and M.lst == 'local/kstuff', (ST(), M.lst)); c.stop(); M.refuse = False
os.environ['VF_MANAGER'] = '1'; c = Con(); check('... no manager: said, and all goes on', wait(lambda: ST() == (1, 2), 9), ST()); c.stop(); del os.environ['VF_GOOD']
# 120 Hz for all games, by one switch
c = Con(games=[('CUSA10080', 'Hz', '01.00'), ('PPSA10081', 'Hz5', '01.000.000'), ('PPSA10083', 'Hz6', '01.000.000')]); c.set('active', 1); c.set('hz', 1); time.sleep(.5); H = lambda t: c.game(t)['hz']
g = Game(c, 'CUSA10080', 'none', 'G'); check('120 for all: a PS4 game asks for it as it starts', g.first['mode'] == 15 and g.first['rate'] == 0 and c.state()['hz'] == 1, g.first)
check('... and the system says that it does it', wait(lambda: H('CUSA10080') == 3, 14), (c.game('CUSA10080'), open(c.root + '/log').read()[-900:])); check('... and the output is measured', wait(lambda: 'CUSA10080: the video output runs at 120 Hz\n' in open(c.root + '/log').read(), 14), open(c.root + '/log').read()[-900:]); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10080')
g = Game(c, 'CUSA10080', 'none', 'GW'); check('... accepted but not given: said', wait(lambda: 'runs at 60 Hz: 120 were accepted' in open(c.root + '/log').read(), 24), open(c.root + '/log').read()[-900:]); g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10080')
g = Game(c, 'PPSA10081', 'none', 'G'); check('... a PS5 game as well', g.first['mode'] == 15); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10081')
g = Game(c, 'PPSA10083', 'none', 'G@'); check('... a game that chooses its output after that', g.first['mode'] == 15 and wait(lambda: 'as it set it up: yes (0x0)' in open(c.root + '/log').read(), 14) and wait(lambda: 'PPSA10083: the video output runs at 120 Hz' in open(c.root + '/log').read(), 14) and H('PPSA10083') == 3, (g.first, open(c.root + '/log').read()[-900:])); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10083')
g = Game(c, 'PPSA10083', 'none', 'Gt@'); check('... with a TV without it: its own choice', g.first['mode'] == 1 and wait(lambda: 'its own choice is mode 1: yes (0x0)' in open(c.root + '/log').read(), 14) and H('PPSA10083') == 2, (g.first, open(c.root + '/log').read()[-900:])); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10083')
c.set('hz120', 0, 'PPSA10081'); g = Game(c, 'PPSA10081', 'none', 'G'); check('... but not the one that is left out; it is allowed to, for when that changes', not time.sleep(1.5) and open(c.root + '/log').read().count('PPSA10081: allowed to') == 2 and g.first['mode'] == 0 and H('PPSA10081') == 0, g.first); g.close(); time.sleep(.4); c.set('on', 1, 'PPSA10081')
g = Game(c, 'CUSA10080', 'none', 'Gt'); check('... refused for one game, where the TV had them before: said for the game, not of the TV, and it goes on', wait(lambda: H('CUSA10080') == 2, 14) and c.state()['hztv'] == 1 and g.first['mode'] == 0, (g.first, c.game('CUSA10080')))
g.close(); time.sleep(.4); c.set('on', 1, 'CUSA10080')
c.set('hz', 0); g = Game(c, 'CUSA10080', 'none', 'G'); q = open(c.root + '/log').read().rindex('CUSA10080: started'); check('... off: 60 as ever, only allowed to', g.first['mode'] == 0 and H('CUSA10080') == 0 and 'allowed to' in open(c.root + '/log').read()[q:]); time.sleep(7); c.set('hz', 1); check('... turned on in the running game', wait(lambda: H('CUSA10080') == 3, 10) and '120 Hz is asked for now' in open(c.root + '/log').read() and '120 Hz in the running game: accepted (0x0)' in open(c.root + '/log').read(), (c.game('CUSA10080'), open(c.root + '/log').read()[-900:]))
c2 = Con(keep=c.root); c2.set('active', 1); time.sleep(1.5); g.close(); time.sleep(.5); c2.set('on', 1, 'CUSA10080'); c = c2; g = Game(c, 'CUSA10080', 'none', 'G'); check('... a new copy sent while the game runs: asked for at its next start as well', g.first['mode'] == 15 and wait(lambda: H('CUSA10080') == 3, 14), (g.first, c.game('CUSA10080'), open(c.root + '/log').read()[-1200:]))
c.set('hz', 0); check('... turned off again: from the next start', wait(lambda: H('CUSA10080') == 4, 3)); c.set('hz', 1); g.close(); root = c.root; c.stop(); c = Con(keep=root); check('... settings survive', c.state()['hz'] == 1); c.stop()
# ... wanted only after the game has started: nothing is said about the TV, but that the game has to be started again. One whose own switch is off has the permission already
def late(own, tid='CUSA10080', flags='G'):
    global c, g
    c = Con(games=[(tid, 'Hz', '01.00')]); c.set('active', 1); c.set('hz', int(own)); own or c.set('on', 1, tid); own and c.set('on', 0, tid); time.sleep(.5); g = Game(c, tid, 'none', flags); time.sleep(11)
    n = open(c.root + '/log').read().count(tid + ': allowed to'); c.set('hz', 1); c.set('on', 1, tid); return n
n = late(False, flags='Gt'); check('120 wanted 11 s after the start, it was allowed to from the beginning, and refused: that is the TV', wait(lambda: H('CUSA10080') == 2 and c.game('CUSA10080')['hzw'] != 14, 14) and not time.sleep(3) and n == 1 and c.state()['hztv'] == 2, (n, c.state()['hztv'], c.game('CUSA10080'))); g.close(); c.stop()
n = late(True); check('... one that was off, 120 for all: allowed at its start, switched on later it has them', n == 1 and g.first['mode'] == 0 and wait(lambda: H('CUSA10080') == 3, 14) and c.game('CUSA10080')['hzw'] != 14, (n, g.first, c.game('CUSA10080'))); g.close(); c.stop()
c = Con(games=[('CUSA10080', 'Hz', '01.00')]); c.set('active', 1); c.set('hz', 1); g = Game(c, 'CUSA10080', 'none', 'Gt'); g.close(); c.stop(); open(c.root + '/data/VoidFPS/config.txt', 'a').write('game CUSA10080 0 0 0 2 0 0\n'); open(c.root + '/log', 'w'); c = Con(keep=c.root); c.set('open', 1); g = Game(c, 'CUSA10080', 'none', 'G'); time.sleep(3)
check('... one that is left alone: not even that', c.game('CUSA10080')['bad'] == 2 and 'allowed to' not in open(c.root + '/log').read() and g.first['mode'] == 0, c.game('CUSA10080')); g.close(); c.stop()
# the sharper picture wanted in a game where it cannot work and that has no other room: how fast the output runs is asked once that is given up
c = Con(games=[('CUSA08519', 'R', '01.32')]); c.set('open', 1); c.set('hz', 1); c.set('loose', 1); c.set('gfx', 1, 'CUSA08519'); os.environ.update(VF_TAIL='0', VF_LIB='1'); g = Game(c, 'CUSA08519', 'none', 'F!^'); [os.environ.pop(k) for k in ('VF_TAIL', 'VF_LIB')]
ok = wait(lambda: c.game('CUSA08519')['hzo'] == 120 and c.game('CUSA08519')['hzl'] == 2, 100); check('a sharper picture that cannot work does not keep a game at 60', ok, (c.game('CUSA08519'), open(c.root + '/log').read()[-4500:])); g.close(); c.stop()
# 120 Hz, once more: games that set up their output and name their pictures, and what the output really does
# ... and one that can freeze: the permission at once, all the rest only with what keeps it from freezing
A = lambda t: open(c.root + '/log').read().count(t + ': allowed to have 120 Hz'); TV = lambda: c.state()['hztv']
def frozen(flags, tail=None):
    global c, g
    c = Con(games=[('CUSA08519', 'R', '01.32')]); c.set('active', 1); c.set('hz', 1); time.sleep(.5)          # it has looked once before the game starts
    if tail is not None: os.environ['VF_TAIL'] = str(tail)
    g = Game(c, 'CUSA08519', 'none', flags); os.environ.pop('VF_TAIL', 0)
R_ = lambda: (c.game('CUSA08519'), open(c.root + '/log').read()[-2500:])
frozen('!^'); ok = wait(lambda: c.game('CUSA08519')['hzl'] == 2, 40); l = open(c.root + '/log').read(); check('120 Hz, one that can freeze: allowed at once, more than 60 only once its lists are kept in order', ok and A('CUSA08519') == 1 and l.index('allowed to have 120 Hz') < l.index('kept in order') < l.index('every refresh, up to 120') and TV() == 1, R_())
r = [int(x) for x in g.ask('!').split()]; time.sleep(2); r = [int(x) for x in g.ask('!').split()]; check('... and they are', r[0] > 60 and r[1] <= 1 and r[2:] == [0, 0], r)
c.set('on', 0, 'CUSA08519'); check('... off: not above 60 any more', wait(lambda: c.game('CUSA08519')['hzl'] != 2, 5), R_()); c.set('on', 1, 'CUSA08519'); check('... on again', wait(lambda: c.game('CUSA08519')['hzl'] == 2, 20), R_())
g.p.kill(); g.p.wait(); time.sleep(2); check('... closed: what is left in its memory is not taken for an answer', 'given up on' not in ''.join(l for l in open(c.root + '/log') if 'given up on 0' not in l) and 'has its limit back' not in open(c.root + '/log').read(), R_()); c.stop()
frozen('%^'); ok = wait(lambda: 'given up on 3: off' in open(c.root + '/log').read(), 40); time.sleep(3); check('... lists of another kind: its limit back, and not above 60', ok and c.game('CUSA08519')['hzl'] != 2 and c.game('CUSA08519')['state'] != 2, R_()); g.close(); c.stop()
frozen('!^', 1500); ok = wait(lambda: 'nothing can be done' in open(c.root + '/log').read(), 40); time.sleep(3); s = c.game('CUSA08519'); check('... no room for that: no 120 Hz, said why, and its limit stays', ok and s['hzl'] == 0 and s['hz'] == 2 and s['hzw'] == 7 and s['state'] != 2 and 'every refresh, up to 120' not in open(c.root + '/log').read(), R_()); g.close(); c.stop()
c = Con(games=[(t, 'Hz' + t[-1], '01.000.000') for t in ('PPSA10084', 'PPSA10085', 'PPSA10086', 'PPSA10087', 'PPSA10089')] + [('CUSA10088', 'Hu', '01.00')]); open(c.root + '/f120', 'w').write('1'); c.set('active', 1); c.set('hz', 1); time.sleep(.5); L = lambda: open(c.root + '/log').read(); J = lambda t: {k: c.game(t)[k] for k in ('hz', 'hzo', 'hzl', 'hzw', 'hza', 'fps', 'live')}
def now(g, t=2): g.ask('h'); time.sleep(t); return [int(x) for x in g.ask('h').split()]
def again(g, t): g.close(); time.sleep(.4); c.set('on', 1, t)
g = Game(c, 'PPSA10084', 'none', '^'); check('120 Hz: in place of its own choice', g.first['mode'] == 15 and wait(lambda: J('PPSA10084')['hz'] == 3, 3), (g.first, L()[-1500:]))
r = now(g); check('... an engine nobody knows: 60 until the output is measured', r[1] == 1 and 50 < r[3] < 66, (r, J('PPSA10084'), L()[-1500:])); ok = wait(lambda: J('PPSA10084')['hzl'] == 2, 20); time.sleep(3); r = now(g)
check('... it was allowed to, once, and the TV can', A('PPSA10084') == 1 and TV() == 1, (A('PPSA10084'), TV())); check('... then as many as it can', ok and r[1:3] == [0, 0] and r[3] > 105 and J('PPSA10084')['hzo'] == 120 and J('PPSA10084')['hzw'] == 0, (r, J('PPSA10084'), L()[-1500:]))
check('... the log has the answers, the size and what the system says', all(x in L() for x in ('as it set it up: yes (0x0)', 'its own choice is mode 1: not needed', 'modes 1, 13, 14 and 15: 1 0 0 1', 'pictures of 2560 x 1440, format 0x8000000000000001, named with sceVideoOutRegisterBuffers2. Resolution: f00 870', 'Output: abc 78', 'does not say that it may have 120 Hz, ps5-force-120hz is running. The system knows about it')), L()[-2500:])
r = [int(x) for x in g.ask('H').split()]; check('... chooses its output again and again while other things are asked: nothing goes astray', r == [15, 0], (r, L()[-900:]))
time.sleep(8); check('... stays there', J('PPSA10084')['hzl'] == 2 and now(g)[3] > 105, (J('PPSA10084'), L()[-900:])); check('... the other program is seen', c.state()['f120'] == 1, c.state()['f120'])
open(c.root + '/temp', 'w').write('91'); ok = wait(lambda: J('PPSA10084')['hzl'] == 1, 12); time.sleep(2); r = now(g); check('... 90 degrees: a steady 60', ok and r[1] == 1 and 50 < r[3] < 66 and J('PPSA10084')['hzw'] == 11, (r, J('PPSA10084'))); os.unlink(c.root + '/temp')
c.set('on', 0, 'PPSA10084'); time.sleep(3); r = now(g); check('... with its limit again: not twice as fast as with 60 Hz', r[1] == 2 and r[3] < 45, (r, J('PPSA10084'), L()[-900:])); c.set('on', 1, 'PPSA10084'); again(g, 'PPSA10084')
c.set('loose', 0); g = Game(c, 'PPSA10085', 'none', '_'); ok = wait(lambda: J('PPSA10085')['hzw'] == 8, 60); time.sleep(3); a = [now(g, 3) for _ in range(4)]; check('... stable is chosen, one that cannot do more than 60: a steady 60, not back and forth', ok and all(x[1] == 1 and 50 < x[3] < 66 for x in a) and L().count('PPSA10085: every refresh') == 1, (a, J('PPSA10085'), L()[-1500:])); again(g, 'PPSA10085'); c.set('loose', 1)
g = Game(c, 'PPSA10086', 'none', '^{'); ok = wait(lambda: J('PPSA10086')['hzo'] == 60, 25); r = now(g); check('... not allowed: its own choice, 60 as ever, and why', ok and r[0] == 1 and r[1] == 0 and 50 < r[3] < 66 and J('PPSA10086')['hzw'] == 3 and J('PPSA10086')['hz'] == 2 and J('PPSA10086')['hza'] == '0x80290016' and 'before it named its pictures: unsupported output mode (0x80290016). Now not in use' in L(), (r, J('PPSA10086'), L()[-1500:])); again(g, 'PPSA10086')
g = Game(c, 'PPSA10087', 'none', '^}'); ok = wait(lambda: J('PPSA10087')['hzl'] == 2, 25); check('... only right before it names its pictures: that is tried as well', ok and c.game('PPSA10087')['hfr'] == 1 and c.game('PPSA10086')['hfr'] == 2 and g.first['mode'] == 15 and 'as it set it up: unsupported output mode (0x80290016), before it named its pictures: yes' in L(), (g.first, J('PPSA10087'), L()[-1500:])); again(g, 'PPSA10087')
g = Game(c, 'PPSA10089', 'none', '^W'); ok = wait(lambda: J('PPSA10089')['hzw'] == 5, 25); time.sleep(3); r = now(g); check('... accepted, but the TV stays at 60: 60, not 30, and nothing said against a TV that had them before', ok and TV() != 2 and r[1] == 0 and 50 < r[3] < 66 and J('PPSA10089')['hzl'] == 0, (r, J('PPSA10089'), L()[-1500:])); again(g, 'PPSA10089')
g = Game(c, 'CUSA10088', 'unity', 'VC^'); ok = wait(lambda: now(g, .5)[5:7] == [120, 1], 40); time.sleep(5); s1 = float(g.ask('v').split()[0]); r = now(g); check('... Unity: its own limits and its movement go along', ok and abs(s1 - 119.88) < .2 and r[2] == 0 and r[3] > 105, (s1, r, J('CUSA10088'), L()[-2500:]))
c.set('on', 0, 'CUSA10088'); ok = wait(lambda: now(g, .5)[5:7] == [30, 2], 10); check('... turned off: as they were', ok, (now(g), L()[-1500:])); c.set('on', 1, 'CUSA10088'); wait(lambda: J('CUSA10088')['hzl'] == 2, 20)
c.set('hz120', 0, 'CUSA10088'); time.sleep(4); r = now(g); s1 = float(g.ask('v').split()[0]); check('... no 120 Hz any more: 60 at once, the output from the next start', r[1] == 1 and 50 < r[3] < 66 and abs(s1 - 59.94) < .1 and J('CUSA10088')['hz'] == 4, (r, s1, J('CUSA10088'), L()[-1500:]))
c.stop(); r = now(g); check('... the end of the program: all its imports are back', r[4] == 1 and r[2] == 0, r); g.close()
c = Con(games=[('CUSA10093', 'He', '01.00'), ('PPSA10094', 'Hf', '01.000.000')]); c.set('active', 1); c.set('hz', 1)
g = Game(c, 'CUSA10093', 'ue', 'W^<'); ok = wait(lambda: float(g.ask('w').split()[0]) == 125, 40); r = now(g); check('... Unreal: its own limit goes above 120', ok and r[3] > 105 and r[2] == 0, (r, g.ask('w'), J('CUSA10093'), L()[-1500:]))
c.set('hz120', 0, 'CUSA10093'); check('... and to 62 when 120 Hz are not wanted any more', wait(lambda: float(g.ask('w').split()[0]) == 62, 9) and now(g)[1] == 1, (g.ask('w'), now(g), L()[-900:])); g.close()
g = Game(c, 'CUSA10093', 'ue', 'W^<`b'); ok = wait(lambda: c.game('CUSA10093')['fps'] >= 57, 15); check('... one with a fixed 40 of its own, and no number in t.MaxFPS: 60, and soon', ok and float(g.ask('w').split()[0]) == 62, (g.ask('w'), c.game('CUSA10093')['fps'], L()[-1500:])); g.close()
c.set('hz120', 1, 'CUSA10093'); g = Game(c, 'CUSA10093', 'ue', 'W^<`b'); ok = wait(lambda: c.game('CUSA10093')['fps'] >= 112, 40); check('... and 120 with 120 Hz', ok and float(g.ask('w').split()[0]) == 125, (g.ask('w'), c.game('CUSA10093')['fps'], L()[-1500:])); g.close(); c.set('hz120', 0, 'CUSA10093')
g = Game(c, 'CUSA10093', 'ue', 'W^<`'); ok = wait(lambda: float(g.ask('w').split()[0]) == 62, 25); check('... found by its code alone, without going through its memory', ok and 'found by the code alone' in L() and "looking for the engine's settings" not in L()[L().rindex('started'):], (g.ask('w'), L()[-1500:]))
c.set('gfx', 1, 'CUSA10093'); ok = wait(lambda: float(g.ask('w').split()[2]) == 1, 40); check('... more than that is wanted: then the long way', ok and float(g.ask('w').split()[0]) == 62, (g.ask('w'), L()[-1500:])); c.set('gfx', 0, 'CUSA10093'); g.close()
c.set('fg', 1, 'PPSA10094'); g = Game(c, 'PPSA10094', 'none', '^'); time.sleep(12); r = now(g); check('... with pictures in between wanted: no 120 Hz for it, they are for 60', r[3] < 66 and not J('PPSA10094')['hz'] and not c.game('PPSA10094')['hz120'], (r, J('PPSA10094'), L()[-2500:])); g.close()
c.set('hz120', 1, 'PPSA10094'); check('... and the other way round: who turns 120 Hz on in it has them as well', c.game('PPSA10094')['hz120']); c.stop()
c = Con(games=[('PPSA10103', 'Hw', '01.00'), ('PPSA10104', 'Hx', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(1)
g = Game(c, 'PPSA10103', 'none', '^W'); wait(lambda: J('PPSA10103')['hzw'] == 5, 25); time.sleep(34); a = TV(); g.close(); time.sleep(.5); g = Game(c, 'PPSA10104', 'none', '^W'); check("accepted and not given: in one game that says nothing about the TV, in two it does", wait(lambda: TV() == 2, 50) and a == 0, (a, L())); g.close(); c.stop()
c = Con(games=[('CUSA10105', 'Hm', '01.00')]); c.set('active', 1); c.set('hz', 1)
g = Game(c, 'CUSA10105', 'none', '^/'); check('120 Hz, an engine that names its settings: 120 pictures, the TV leads', wait(lambda: g.ask('/') == '125', 60) and wait(lambda: J('CUSA10105')['fps'] >= 114, 15), (g.ask('/'), J('CUSA10105'), L()[-2000:])); c.set('hz120', 0, 'CUSA10105'); check('... not any more: 60', wait(lambda: g.ask('/') == '62.5', 15), (g.ask('/'), L()[-900:])); g.close(); c.stop()
# 120 Hz from the start: an answer of the system that takes its time was missed, the output was asked for again half a minute later, and it was not noticed for as long
def soon(tid, kind, flags, test, most, **env):
    os.environ.update({k: str(v) for k, v in env.items()}); t = time.time(); g = Game(c, tid, kind, flags); [os.environ.pop(k) for k in env]; ok = wait(test, most + 20); return g, ok and time.time() - t <= most, round(time.time() - t, 1)
c = Con(games=[('CUSA10106', 'Hn', '01.00'), ('CUSA10107', 'Ho', '01.00'), ('CUSA10108', 'Hp', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(1)
full = lambda t: J(t)['hzl'] == 2 and J(t)['hzo'] >= 115
g, ok, t = soon('CUSA10106', 'none', '^', lambda: full('CUSA10106'), 8, VF_SLOW120=900); check('120 Hz, the system takes its time to answer: the answer is heard, 120 a few seconds after the start', ok and 'as it set it up: yes (0x0)' in L(), (t, J('CUSA10106'), L()[-1500:]))
time.sleep(4); r = now(g); check('... and as many pictures as it can', r[1:3] == [0, 0] and r[3] > 105, (r, L()[-900:])); g.close()
g, ok, t = soon('CUSA10107', 'none', '^', lambda: full('CUSA10107'), 11, VF_REOPEN=1); check('... a game that closes its output and opens it again: 120 for the new one', ok and g.first['handle'] == 0x1234568, (t, g.first, J('CUSA10107'), L()[-1500:])); g.close(); c.stop()
os.environ['VF_VMAS'] = '700'; c = Con(games=[('CUSA10093', 'He', '01.00')]); os.environ.pop('VF_VMAS'); c.set('active', 1); c.set('hz', 1); time.sleep(1)
t = time.time(); g = Game(c, 'CUSA10093', 'ue', 'W^<'); ok = wait(lambda: full('CUSA10093') and float(g.ask('w').split()[0]) == 125, 40); t = round(time.time() - t, 1); check('... an engine whose settings are looked for while the system is slow to say what memory there is: soon as well', ok and t <= 14, (t, J('CUSA10093'), g.ask('w'), L()[-1800:])); g.close(); c.stop()
# accepted, and the screen stays at 60 until it has been at 60 and 120 once more: seen on a console, done by itself
c = Con(games=[('CUSA10119', 'Hq', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(1); os.environ['VF_LIVE'] = os.environ['VF_KICK'] = '1'; g = Game(c, 'CUSA10119', 'none', '^W'); os.environ.pop('VF_LIVE'); os.environ.pop('VF_KICK')
check('120 Hz accepted and not given: asked for once more in the running game, and there they are', wait(lambda: now(g, .6)[3] > 105, 40) and ALL().count('asked for once more') == 1, (now(g), J('CUSA10119'), ALL()[-3000:])); g.close(); c.stop()
# a Frostbite game at 120 Hz: once it holds 60 more is tried, and only kept where it gets there, as its steps are as long as they say whatever the pictures take
FQ = lambda n: f'{n} {n} 200 0 {n} {n} {n} {n}'
c = Con(games=[('CUSA10117', 'Fast', '01.00'), ('CUSA10118', 'Slow', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(1); g = Game(c, 'CUSA10117', 'none', '^@'); ok = wait(lambda: g.ask('j') == FQ(60), 60); check('a Frostbite game at 120 Hz: 60 first', ok and 50 < now(g, 1)[3] < 66, (g.ask('j'), now(g), ALL()[-2500:]))
ok = wait(lambda: g.ask('j') == FQ(120), 60); time.sleep(26); r = now(g, 1); check('... and 120, all of its clocks too, kept', ok and g.ask('j') == FQ(120) and r[3] > 105 and '60 again' not in ALL(), (g.ask('j'), r, ALL()[-2500:]))
check('... its figures are moved as often as it has pictures', g.ask('{') == '0101 0.00250 0.01500 150', g.ask('{')); g.ask('J'); check('... a level is loaded: held', wait(lambda: g.ask('j') == FQ(120), 20), g.ask('j')); c.set('hz120', 0, 'CUSA10117'); check('... 120 off: at 60, its clocks too', wait(lambda: g.ask('j') == FQ(60), 10), g.ask('j')); check('... and its figures', g.ask('{') == '0101 0.00500 0.03000 150', g.ask('{')); c.set('on', 0, 'CUSA10117'); check('... off: at 30', wait(lambda: g.ask('j') == '30 30 30 0 30 30 30 30', 10), g.ask('j')); check('... and its figures as they were', wait(lambda: g.ask('{') == '0000 0.02000 0.12000 150', 5), g.ask('{')); g.close(); time.sleep(1)
c.set('on', 1, 'CUSA10117'); c.set('hz120', 1, 'CUSA10117'); g = Game(c, 'CUSA10117', 'none', '^@'); ok = wait(lambda: g.ask('j') == FQ(120), 4); time.sleep(20); r = now(g, 1); check('... its next start: 120 from the beginning', ok and g.ask('j') == FQ(120) and r[3] > 105, (g.ask('j'), r, L()[-2500:])); g.close(); time.sleep(1)
g = Game(c, 'CUSA10118', 'none', '_@'); ok = wait(lambda: 'more than 60 are tried' in ALL() and g.ask('j') == FQ(60), 110); time.sleep(8); check('... one that does not get near 120: 60 again, not slower as a whole', ok and g.ask('j') in (FQ(60), FQ(70)), (g.ask('j'), now(g), ALL()[-3500:])); g.close(); time.sleep(1)
os.environ['VF_DRAWS'] = '10'; c.set('loose', 1); g = Game(c, 'CUSA10118', 'none', '^@`'); os.environ.pop('VF_DRAWS'); ok = wait(lambda: 'more than 60 are tried' in ALL()[-4000:] and g.ask('j') in (FQ(80), FQ(90)), 90); time.sleep(25); q = [(time.sleep(1), g.ask('j').split()[1])[1] for _ in range(12)]; r = now(g, 2); check('... one that draws 90 or so: its steps as long as its pictures, neither 60 nor slower', ok and sum(x in ('80', '90', '100') for x in q) >= 9 and '60' not in q and r[3] >= 78, (q, r, ALL()[-3500:])); g.close(); c.stop()
# a PS4 game at 120 Hz with pictures in between, both wanted for it: 60 of its own and 60 of ours.
c = Con(games=[('CUSA10116', 'Bo', '01.00')]); c.set('active', 1); c.set('fg', 1, 'CUSA10116'); c.set('hz120', 1, 'CUSA10116'); time.sleep(.6); S = lambda: c.game('CUSA10116'); check('a PS4 game: 120 Hz and pictures in between are both on', S()['fg'] == 1 and S()['hz120'] == 1, S())
os.environ['VF_BEAT'] = '1'; g = Game(c, 'CUSA10116', 'none', 'FP60'); os.environ.pop('VF_BEAT'); ok = wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 50, 90); time.sleep(3); q = lambda: [int(x) for x in g.ask('Y').split()]; q(); time.sleep(3); r = q(); check('... 60 of its own, 60 in between, each in its place', ok and S()['hzo'] == 120 and 54 < S()['fps'] < 66 and r[1] > 150 and r[2] == 0, (r, S(), ALL()[-3500:]))
c.set('hz120', 0, 'CUSA10116'); check('... 120 Hz off: they stop, it has 60 by itself', wait(lambda: S()['fgs'] != 2, 15), S()); c.set('hz120', 1, 'CUSA10116'); ok = wait(lambda: 'from its next start on they begin at once' in ALL(), 110); g.close(); time.sleep(3); os.environ['VF_BEAT'] = '1'; t_ = time.time(); g = Game(c, 'CUSA10116', 'none', 'FP60'); os.environ.pop('VF_BEAT'); ok2 = wait(lambda: S()['fgs'] == 2 and S()['gen'] >= 50, 40); t_ = time.time() - t_; check('... its next start: pictures in between within seconds', ok and ok2 and t_ < 16, (round(t_, 1), S(), ALL()[-3000:])); g.close(); check('... closed soon after that: the next time they wait as before', wait(lambda: 'wait as before' in ALL(), 8), ALL()[-900:]); c.stop()
# from one frame rate to another in the running game, begun at 60, in every engine; one of them only after its first minute. VF_LIVE: the system takes 120 Hz
# after the pictures were named as well, as it was seen to do on consoles
def change(tid, kind, flags, name, rest=14):
    global c, g
    c = Con(games=[(tid, 'Hq', '01.00')]); c.set('active', 1); c.set('hz', 0); time.sleep(1); os.environ['VF_LIVE'] = '1'; g = Game(c, tid, kind, flags); os.environ.pop('VF_LIVE'); ok = wait(lambda: 54 < c.game(tid)['fps'] < 66, 90); a = now(g); time.sleep(rest); said = {}
    for what, to, lo, hi in (('120', (('hz', 1, ''),), 105, 130), ('60', (('hz', 0, ''),), 50, 66), ('30', (('on', 0, tid),), 20, 36), ('60 again', (('on', 1, tid),), 50, 66), ('120 again', (('hz', 1, ''),), 105, 130)):
        [c.set(*x) for x in to]; t = time.time(); there = wait(lambda: lo < now(g, .6)[3] < hi and lo < now(g, 1.5)[3] < hi, 2.5); said[what] = (there, round(time.time() - t, 1))
    check(f'changed in the running game, {name}: 60, 120, 60, 30, 60, 120', ok and a[0] != 15 and all(x[0] and x[1] < 25 for x in said.values()), (a, said, now(g), J(tid), ALL()[-5000:])); print('   ', said, flush=True); g.close(); c.stop()
change('CUSA10120', 'none', '^', 'a PS4 game', 14); change('PPSA10121', 'none', '^', 'a PS5 game'); change('CUSA10122', 'unity', 'VC^', 'Unity'); change('CUSA10123', 'ue', 'W^<', 'Unreal'); change('CUSA10124', 'none', '^;', 'an engine with a 60 FPS mode'); change('CUSA10125', 'none', '^', 'only after its first minute', 62)
# a game that closes as soon as it has 120 Hz: that is taken as the reason, once, and said
c = Con(games=[('CUSA10101', 'Hz', '01.00'), ('CUSA10102', 'Ha', '01.00')]); c.set('active', 1); c.set('hz', 1); had = lambda t: wait(lambda: '%s: allowed to have 120 Hz' % t in L(), 9)
g = Game(c, 'CUSA10101', 'none', '^'); had('CUSA10101'); time.sleep(3); g.close(); time.sleep(1); check('closes soon after it has 120 Hz, once: that may be its owner', c.game('CUSA10101')['hz120'] == 1 and 'without them from now on' not in L(), L()[-900:])
g = Game(c, 'CUSA10101', 'none', '^'); time.sleep(4); g.close(); check('closes right after 120 Hz: without them from then on, and it is said', wait(lambda: not c.game('CUSA10101')['hz120'], 4) and c.game('CUSA10101')['on'] and 'without them from now on' in L() and 'Closed right after going to 120 Hz' in L(), (c.game('CUSA10101'), L()[-900:]))
c.set('hz120', 1, 'CUSA10101'); g = Game(c, 'CUSA10101', 'none', '^'); time.sleep(3); g.close(); time.sleep(1); check('... turned on again by its owner: stays on', c.game('CUSA10101')['hz120'] == 1, L()[-900:]); c.stop()
# a menu that hands over to the game itself: it did not close because of us
os.environ['VF_NEXT'] = '1500'; c = Con(games=[('CUSA10102', 'Ha', '01.00')]); c.set('active', 1); c.set('hz', 1)
g = Game(c, 'CUSA10102', 'none', '^'); had('CUSA10102'); time.sleep(3); g.close(); time.sleep(.5); g = Game(c, 'CUSA10102', 'none', '^'); ok = wait(lambda: ALL().count('CUSA10102: started, process') == 2 and J('CUSA10102')['hzl'] == 2, 25); check('a menu, and then the game as another process: 120 Hz in that as well, nothing held against it', ok and 'takes over' in ALL() and 'without them from now on' not in ALL(), L()[-1500:])
p_ = f'{c.root}/run/{g.p.pid}'; open(p_, 'a').write('sym run 7\n'); check('... and as another program in the same process: looked at from the beginning', wait(lambda: ALL().count('takes over') == 2 and ALL().count('CUSA10102: started, process') == 3, 5), L()[-900:]); g.close(); time.sleep(2); c.stop(); os.environ['VF_NEXT'] = '0'
# ... and an engine with steps of a fixed length: at 120 Hz its limiter gets a little less than one refresh, and what the game goes by follows its pictures
c = Con(games=[('CUSA10098', 'Hg', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(.5); st_ = lambda: [round(float(x)) for x in g.ask('*').split()]; lim_ = lambda: round(float(g.ask('#'))); near_ = lambda f: (lambda q: q[0] == 2 and all(abs(x - f) <= f * .07 for x in q[1:]))(st_()); all_ = lambda: (st_(), lim_(), J('CUSA10098'), L()[-2500:])
g = Game(c, 'CUSA10098', 'none', '^;'); ok = wait(lambda: near_(120) and lim_() == 125, 90); time.sleep(2); r = now(g); check('120 Hz, an engine with a 60 FPS mode: its limiter at 1/125, its steps as long as its pictures', ok and lim_() == 125 and near_(120) and r[3] > 105 and r[2] == 0, (r, all_()))
c.set('hz120', 0, 'CUSA10098'); ok = wait(lambda: lim_() == 60 and st_() == [2, 60, 60, 60], 10); time.sleep(2); r = now(g); check('... no 120 Hz any more: all of it at 1/60 again', ok and lim_() == 60 and st_() == [2, 60, 60, 60] and 50 < r[3] < 66, (r, all_())); c.set('hz120', 1, 'CUSA10098'); check('... and back', wait(lambda: near_(120) and lim_() == 125, 25), all_())
c.set('on', 0, 'CUSA10098'); ok = wait(lambda: st_() == [4, 30, 30, 30], 25); time.sleep(3); check('... off: everything is back', ok and st_() == [4, 30, 30, 30] and lim_() == 60, all_()); c.set('on', 1, 'CUSA10098'); check('... on in the running game', wait(lambda: near_(120) and lim_() == 125, 40), all_())
c.stop(); check('... the end of the program: everything is back', wait(lambda: st_() == [4, 30, 30, 30] and lim_() == 60, 5), (st_(), lim_())); g.close()
c = Con(games=[('CUSA10098', 'Hg', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(.5); g = Game(c, 'CUSA10098', 'none', '_;'); ok = wait(lambda: lim_() == 125, 90); time.sleep(4); r = now(g); check('... one that cannot draw more: its steps stay as long as its pictures, only the limiter is out of the way', ok and lim_() == 125 and r[3] < 75 and near_(r[3]), (r, all_())); g.close(); c.stop()
c = Con(games=[('CUSA10098', 'Hg', '01.00')]); c.set('active', 1); time.sleep(.5); g = Game(c, 'CUSA10098', 'none', '^;'); ok = wait(lambda: st_() == [2, 60, 60, 60], 90); time.sleep(4); r = now(g); check('... without 120 Hz: a fixed 1/60 as ever, the limiter too', ok and st_() == [2, 60, 60, 60] and lim_() == 60 and 50 < r[3] < 66, (r, all_())); g.close(); c.stop()
# ... one that does not reach 120: each picture is shown as soon as it is ready, and with the TV again once it does. Not where a steady one is chosen, nor without 120 Hz
how_ = lambda: g.ask(':').split(); log_ = lambda: L()[-2500:]
c = Con(games=[('CUSA10099', 'Hh', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(.5); g = Game(c, 'CUSA10099', 'none', '^`'); ok = wait(lambda: J('CUSA10099')['hzl'] == 2, 40); time.sleep(3); r = now(g); check('120 Hz, reached: every picture waits for the TV', ok and how_()[0] == '1' and r[3] > 105 and r[2] == 0, (r, how_(), log_()))
g.ask('<'); ok = wait(lambda: how_()[0] == '2', 6); time.sleep(2); r = now(g); check('... a heavier place: shown as soon as they are ready, not 60', ok and 75 < r[3] < 105 and r[2] == 0, (r, how_(), log_()))
c.set('loose', 0); check('... a steady one is chosen: with the TV again', wait(lambda: how_()[0] == '1', 4) and not time.sleep(3) and how_()[0] == '1', (how_(), log_())); c.set('loose', 1); check('... and back', wait(lambda: how_()[0] == '2', 6), (how_(), log_()))
c.set('loose', 0); ok = wait(lambda: 54 < now(g, 1)[3] < 66, 30); c.set('loose', 1); ok2 = wait(lambda: now(g, 1)[3] > 75, 6); check('... a steady one where it draws 90: 60, and all it can again at once when that is chosen', ok and ok2, (now(g, 1), log_())); g.ask('<'); check('... reached again: with the TV', wait(lambda: how_()[0] == '1', 6), (how_(), log_())); g.ask('<'); wait(lambda: how_()[0] == '2', 6)
c.stop(); time.sleep(.5); check('... the end of the program: as the game does it, all is back', how_() == ['1', '1'] and g.ask('h').split()[4] == '1', (how_(), g.ask('h'))); g.close()
c = Con(games=[('CUSA10099', 'Hh', '01.00')]); c.set('active', 1); time.sleep(.5); g = Game(c, 'CUSA10099', 'none', '^`'); g.ask('<'); q = [(time.sleep(.5), how_()[0])[1] for _ in range(24)]; check('... without 120 Hz: never', set(q) == {'1'}, (q, log_())); g.close(); c.stop()
c = Con(games=[('CUSA10099', 'Hh', '01.00')]); c.set('active', 1); c.set('hz', 1); time.sleep(.5); g = Game(c, 'CUSA10099', 'none', '^`W'); g.ask('<'); q = [(time.sleep(.5), how_()[0])[1] for _ in range(40)]; check('... nor where the TV stays at 60', set(q) == {'1'}, (q, log_()))
# ... and a new copy in place of one that runs, with the game open
c2 = Con(keep=c.root); check('a new copy while a game runs: the one before is really gone first, and all is as the game had it', c.p.wait(5) == 0 and g.ask('h').split()[4] == '1' and how_()[1] == '1' and L().rindex('] stopped') < L().rindex('listening on'), (how_(), L()[-1500:])); c = c2; g.close(); c.stop()
# together with ps5-force-120hz (dsancalm, Apache-2.0): its own code, built from its source if that is here, put into the game as its server does it. F120=folder of its source
F120 = os.environ.get('F120', '')
if F120:
    cpp = F120 + '/host/shellcode/user_videoout_120hz.cpp'; gen = open(F120 + '/host/shellcode_gen.cpp').read(); stubs = re.search(r'build_videoout\(.*?R"\((.*?)\)"', gen, re.S)[1]
    open(tmp + '/s.s', 'w').write('.intel_syntax noprefix\n.text\n' + re.sub(r'(?m)^(\w+):', r'.globl \1\n.hidden \1\n\1:', stubs))
    subprocess.check_call(['clang-18', '-c', tmp + '/s.s', '-o', tmp + '/s.o'])
    subprocess.check_call(['clang++-18', '-O2', '-w', '-DFORCE120HZ_RELEASE', '-fPIC', '-fplt', '-fno-jump-tables', '-fno-stack-protector', '-fno-exceptions', '-fno-asynchronous-unwind-tables', '-fvisibility=hidden', '-fms-extensions', '-Wno-c++11-narrowing', '-c', cpp, '-o', tmp + '/v.o'])
    open(tmp + '/v.ld', 'w').write('SECTIONS { . = 0; .text : { *s.o(.text*) *(.text*) *(.rodata*) *(.data*) *(.bss*) *(COMMON) } /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) } }')
    subprocess.check_call(['ld.lld-18', '-shared', '-Bsymbolic', '-T', tmp + '/v.ld', '-o', tmp + '/v.so', tmp + '/s.o', tmp + '/v.o'])
    subprocess.check_call(['llvm-objcopy-18', '-O', 'binary', '--only-section=.text', tmp + '/v.so', tmp + '/v.bin']); BLOB = open(tmp + '/v.bin', 'rb').read()
    AT = {w[-1]: int(w[1], 16) for w in map(str.split, subprocess.check_output(['llvm-readelf-18', '-s', tmp + '/v.so'], text=True).splitlines()) if len(w) == 8 and w[0] != 'Num:'}
    BLOB = bytes(AT['sceVideoOutOpen']) + BLOB                # the linker's own tables come first
    assert 'R_X86' not in subprocess.check_output(['llvm-readelf-18', '-r', tmp + '/v.so'], text=True)
def theirs(pid):
    """What patch-server does to a new game: stop it, its code into the room, its two hooks where the system's own function still stands, go on. Which slots it got"""
    sym = {w[1]: int(w[2], 16) for w in map(str.split, open(f'{c.root}/run/{pid}')) if w[0] == 'sym'}; b = bytearray(BLOB)
    for n in re.findall(r'(?m)^(\w+):\nmovabs', stubs): b[AT[n] + 2:AT[n] + 10] = struct.pack('<Q', sym.get(n, 2 ** 64 - 1))
    os.kill(pid, 19); time.sleep(.01); got = []
    with open(f'/proc/{pid}/mem', 'r+b', 0) as m:
        m.seek(sym['room']); m.write(b)
        for slot, n in (('slot_open', 'sceVideoOutOpen'), ('slot_reg', 'sceVideoOutRegisterBuffers')):
            m.seek(sym[slot]); v = struct.unpack('<Q', m.read(8))[0]
            if v == sym[n]: m.seek(sym[slot]); m.write(struct.pack('<Q', sym['room'] + AT[f'__export_{n}_hook'])); got.append(n[11:])
    os.kill(pid, 18); return got
def both(tid, after, known, flags='^,', hold=True):
    open(c.root + '/f120', 'w').write('1' if known else '0'); c.set('on', 1, tid)
    if not after: c.p.send_signal(19)                    # ours comes second
    p = subprocess.Popen([tmp + '/game', c.root, tid, 'none', flags], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); f = f'{c.root}/run/{p.pid}'; t = time.time()
    while not os.path.exists(f) and time.time() < t + 9: time.sleep(.01)
    time.sleep(.9 if after else .05); r = theirs(p.pid); c.p.send_signal(18); g = Game.__new__(Game); g.p = p; g.first = json.loads(p.stdout.readline()); return g, r
if F120:
    c = Con(games=[(f'PPSA1010{i}', 'Fo', '01.000.000') for i in range(7)]); c.set('active', 1); c.set('hz', 1)
    for i, (after, known, what) in enumerate(((0, 1, 'it comes first'), (1, 1, 'it comes second'), (1, 0, 'it comes second, and was not seen'))):
        t = f'PPSA1010{i}'; g, r = both(t, after, known); ok = wait(lambda: J(t)['hzl'] == 2, 25); time.sleep(3); n = now(g)
        check(f'with ps5-force-120hz, {what}: 120, also after the game has chosen its own', r == ([] if not known else ['Open', 'RegisterBuffers']) and g.first['mode'] == 15 and ok and n[:3] == [15, 0, 0] and n[3] > 105, (r, g.first, n, J(t), L()[-2500:]))
        h = [int(x) for x in g.ask('H').split()]; check('... and again and again', h == [15, 0], h)
        if i == 1: c.stop(); n = now(g); check('... ours ends: its hooks stay, the game goes on', n[0] == 15 and n[2] == 0 and n[3] > 105, n); g.ask('a'); g.close(); c = Con(keep=c.root); c.set('active', 1)
        else: g.close(); time.sleep(.4)
    c.set('hz', 0); g, r = both('PPSA10104', 0, 1); check('... 120 Hz off in ours: it does it alone where the game uses the older function, and the pace follows', g.first['mode'] == 15 and r == ['Open', 'RegisterBuffers'] and wait(lambda: J('PPSA10104')['hzl'] == 2, 25), (g.first, r, J('PPSA10104'))); g.close(); time.sleep(.4)
    g, r = both('PPSA10103', 0, 1, '^,.'); check('... and the newer one: alone it is taken back by the choice of the game', g.first['mode'] == 1 and r == ['Open'], (g.first, r)); g.close(); time.sleep(.4)
    c.set('hz', 1); g, r = both('PPSA10103', 0, 1, '^,.'); ok = wait(lambda: J('PPSA10103')['hzl'] == 2, 25); time.sleep(3); n = now(g); check('... together it is not', g.first['mode'] == 15 and r == ['Open'] and ok and n[2] == 0 and n[3] > 105, (g.first, r, n, L()[-1500:])); g.close(); time.sleep(.4)
    g, r = both('PPSA10105', 0, 1, '^,{'); check('... refused all the same: 60 as ever', wait(lambda: J('PPSA10105')['hzo'] == 60, 25) and J('PPSA10105')['hzw'] == 3 and now(g)[1:3] == [0, 0], (J('PPSA10105'), now(g))); g.close(); c.stop()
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
root = c.root; c.stop(); os.remove(root + '/system_tmp/v0idfps_bar2.pid'); c = Con(keep=root); s = c.state()['bar']; check('... the app has no switch for the buttons any more: they are off after a restart', s['menu'] == 0, s); c.set('menu', 0); check('... settings survive', [s[k] for k in ('on', 'temp', 'pos', 'color', 'size', 'back', 'fps', 'fcolor', 'fsize')] == [1, 2, 3, 1, 3, 0, 1, 2, 2], s)
c.set('open', 1); c.set('on', 1, 'CUSA10070'); g = Game(c, 'CUSA10070', 'none', 'F'); n = bool(loaded()); t0 = time.time(); open(c.root + '/system_tmp/v0idfps_bar2.log', 'w').write('x\nrenderer parked stage=runtime\n'); check('... gives up: said at once', wait(lambda: c.state()['bar']['st'] == 3, 3) and time.time() - t0 < 1.5); c.set('bar', 0); time.sleep(.7); c.set('bar', 1)
n = n and bool(loaded()); check('... tried again after switching it off and on', n and not os.path.exists(c.root + '/system_tmp/v0idfps_bar2.log')); ld.settimeout(4); check('... never appears: one try, then it says so', n and wait(lambda: c.state()['bar']['st'] == 3, 6) and not loaded(), (n, c.state()['bar']))
c.set('bar', 0); check('... off', c.state()['bar']['on'] == 0 and wait(lambda: c.state()['bar']['st'] == 0, 3))
z = subprocess.Popen(['sleep', '60']); open(c.root + '/system_tmp/v0idfps_bar2.pid', 'w').write(str(z.pid)); c.set('bar', 1); y = wait(lambda: c.state()['bar']['st'] == 2, 4); z.kill(); z.wait(); B = lambda: c.state()['bar']; K = lambda: open(c.root + '/data/VoidFPS/config.txt').read(); down = lambda: (lambda z: (open(c.root + '/system_tmp/v0idfps_bar2.pid', 'w').write(str(z.pid)), wait(lambda: B()['st'] == 2, 4), z.kill(), z.wait())[1])(subprocess.Popen(['sleep', '60']))
check('... the screen of the system goes down: stays chosen, and is started once more', y and bool(loaded()) and B()['on'] == 1 and 'counter 1' in K(), (y, B()))
y = down(); check('... again: left alone until the next start, still chosen', y and wait(lambda: B()['st'] == 3, 4) and not loaded() and B()['on'] == 1 and 'counter 1' in K(), (y, B()))
g.close(); root = c.root; c.stop(); os.remove(root + '/system_tmp/v0idfps_bar2.pid'); c = Con(keep=root); c.set('open', 1); c.set('on', 1, 'CUSA10070'); g = Game(c, 'CUSA10070', 'none', 'F'); check('... after a restart it is there without being asked for', B()['on'] == 1 and bool(loaded()), B())
c2 = Con(keep=c.root); c2.set('open', 1); c = c2; ld.settimeout(1.5); q = loaded(); ld.settimeout(4); check('... a new copy right then: the one on its way is waited for, not a second one next to it', not q and bool(loaded()), B())
g.close(); c.stop()
c = Con(games=[('CUSA10071', 'Fg', '01.00')]); os.makedirs(c.root + '/system_tmp', exist_ok=True); open(c.root + '/system_tmp/v0idfps_bar2.pid', 'w').write(str(os.getpid())); c.set('open', 1); c.set('fg', 1, 'CUSA10071'); c.set('bar', 1); time.sleep(.6); g = Game(c, 'CUSA10071', 'none', 'FP6')
def sums(): m = re.match(r'(\d+) FPS \((\d+) \+ (\d+) FG\)', (pkt(u) or {}).get('text', '')); return bool(m) and int(m[1]) == int(m[2]) + int(m[3]) and 27 <= int(m[2]) <= 33 and int(m[3]) >= 25
check('counter: pictures in between are counted too, and apart', wait(sums, 60), (pkt(u), c.game('CUSA10071'))); g.close(); c.stop(); [os.environ.pop(k) for k in ('VF_MENU', 'VF_BAR', 'VF_LOADER', 'VF_GOOD')]; ld.close(); u.close()
# all settings are there again after a restart, the two switches of the first page too
c = Con(games=[('PPSA10096', 'S', '01.00'), ('CUSA10097', 'T', '01.00')], plain=True); s = c.state(); check('to begin with: 120 off, counter off', s['hz'] == 0 and s['bar']['on'] == 0 and s['loose'] == 0 and s['media'] == 0, s)
s = c.set('fps', 120) or c.state(); s = c.state(); check('the switch for 120: all games on, 120 Hz', s['active'] == 1 and s['hz'] == 1, s); c.set('on', 0, 'PPSA10096'); c.set('fps', 60); s = c.state(); check('... for 60: no 120 Hz, and one that is off stays off', s['active'] == 1 and s['hz'] == 0 and c.game('PPSA10096')['on'] == 0, s); c.set('fps', 0); check('... off', c.state()['active'] == 0); c.set('fps', 120)
for k, v, t in (('autostart', 1, ''), ('notices', 0, ''), ('boot', 0, ''), ('loose', 1, ''), ('media', 1, ''), ('lang', 'de', ''), ('bar', 1, ''), ('btemp', 1, ''), ('bpos', 2, ''), ('bcol', 3, ''), ('bsize', 0, ''), ('bback', 0, ''), ('ffps', 0, ''), ('fcol', 4, ''), ('fsize', 3, ''), ('on', 0, 'PPSA10096'), ('hz120', 0, 'CUSA10097'), ('smooth', 0, 'CUSA10097'), ('gfx', 8, 'CUSA10097'), ('res', 75, 'CUSA10097'), ('fg', 1, 'CUSA10097')): c.set(k, v, t)
keys = ('autostart', 'notices', 'boot', 'loose', 'media', 'hz', 'active', 'lang'); pick = lambda s: ([s[k] for k in keys], {k: v for k, v in s['bar'].items() if k != 'st'}, [[g_[k] for k in ('id', 'on', 'hz120', 'smooth', 'gfx', 'res', 'fg')] for g_ in s['games']]); a = pick(c.state()); c.p.kill(); c.p.wait(); c = Con(keep=c.root); b = pick(c.state()); check('every setting survives, even if the console just goes off', a == b and a[0] == [1, 0, 0, 1, 1, 1, 1, 'de'], (a, b)); c.stop()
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
os.environ.pop('VF_FW')
# a changing refresh rate: one call in the system's shell goes through a few instructions of ours
subprocess.check_call(['gcc', '-Wall', '-Wextra', '-o', tmp + '/shell', here + '/shell.c'])
class Shell:
    def __init__(s, con, kind): s.p = subprocess.Popen([tmp + '/shell', con.root, kind], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True); s.p.stdout.readline()
    def ask(s, t): s.p.stdin.write(t + '\n'); s.p.stdin.flush(); return s.p.stdout.readline().strip()
    def close(s): s.p.stdin.close(); s.p.wait()
for kind, fw, what in (('4', '14230000', 'four arguments'), ('3', '07000000', 'three arguments, 7.00')):
    os.environ['VF_SHELL_FW'] = fw; c = Con(games=[('CUSA10010', 'V', '01.00')]); s = Shell(c, kind); c.set('active', 1); c.set('hz', 1); time.sleep(2)
    check('VRR, ' + what + ': nothing is changed before it is wanted', s.ask('CUSA10010') == '0 0x14' and 'VRR' not in open(c.root + '/log').read(), s.ask('CUSA10010'))
    c.set('vrr', 1); ok = wait(lambda: c.state()['vrrst'] == 1, 10); r = [s.ask(x) for x in ('CUSA10010', 'PPSA10010', 'NPXS40087', '-CUSA10010')]
    check('... wanted: games get both, the system and a failed answer nothing', ok and r == ['0 0x40054', '0 0x40054', '0 0x14', '-1 0x14'] and c.state()['loose'] == 1, (r, open(c.root + '/log').read()[-900:]))
    c.set('vrr', 0); check('... switched off: as it was', wait(lambda: s.ask('CUSA10010') == '0 0x14', 5)); c.set('vrr', 1); wait(lambda: s.ask('CUSA10010') == '0 0x40054', 5); c.set('hz', 0); check('... 120 FPS off: as it was', wait(lambda: s.ask('CUSA10010') == '0 0x14', 5)); c.set('hz', 1); wait(lambda: s.ask('CUSA10010') == '0 0x40054', 5)
    c.stop(); check('... the end of the program: as it was', s.ask('CUSA10010') == '0 0x14'); c = Con(keep=c.root); ok = wait(lambda: 'an earlier copy' in open(c.root + '/log').read(), 10)
    c.set('active', 1); check('... another start: the same place, not a second one', wait(lambda: 'an earlier copy' in open(c.root + '/log').read() and s.ask('CUSA10010') == '0 0x40054', 10), open(c.root + '/log').read()[-900:]); c.stop(); s.close()
os.environ.pop('VF_SHELL_FW')
for kind, what in (('42', 'two places look like it'), ('4f', 'no room behind its code')):
    c = Con(games=[('CUSA10010', 'V', '01.00')]); s = Shell(c, kind); c.set('active', 1); c.set('hz', 1); c.set('vrr', 1); check('VRR, ' + what + ': nothing is changed', wait(lambda: c.state()['vrrst'] == 2, 10) and s.ask('CUSA10010') == '0 0x14', (c.state()['vrrst'], open(c.root + '/log').read()[-600:])); c.stop(); s.close()
c = Con(games=[('CUSA10010', 'V', '01.00')]); s = Shell(c, '4'); open(c.root + '/f120', 'w').write('1'); c.set('active', 1); c.set('hz', 1); c.set('vrr', 1); check('VRR, another program does it: left to that one', wait(lambda: c.state()['vrrst'] == 3, 10) and s.ask('CUSA10010') == '0 0x14', c.state()['vrrst']); c.stop()
open(c.root + '/data/VoidFPS/vrr.on', 'w').write('VRR 1000\n'); os.unlink(c.root + '/f120'); c = Con(keep=c.root); check('... the console went off as it was switched on: off at the next start', c.state()['vrr'] == 0 and c.state()['vrrst'] == 4 and s.ask('CUSA10010') == '0 0x14', c.state()['vrrst']); c.stop(); s.close()
# PS5 games with Unreal Engine: no pictures in between, a console went off with them
c = Con(games=[('PPSA10114', 'Ue5', '01.000.000'), ('PPSA10115', 'No5', '01.000.000')]); c.set('active', 1); c.set('fg', 1, 'PPSA10114'); c.set('fg', 1, 'PPSA10115'); g = Game(c, 'PPSA10114', 'ue', 'WF'); time.sleep(6)
check('PS5, Unreal Engine: pictures in between are wanted and do not start, said, its limit goes all the same', c.game('PPSA10114')['fgs'] == 3 and 'no pictures in between in PS5 games with Unreal' in ALL() and 'listen for its pictures' not in ALL() and g.first['rate'] == 0, (c.game('PPSA10114'), ALL()[-1500:])); g.close()
g = Game(c, 'PPSA10115', 'none', 'F'); time.sleep(4); check('... another engine: as before', 'PPSA10115: no pictures in between' not in ALL(), ALL()[-1200:]); g.close(); c.stop()
# the end of the log says what matters of the last games, also of one that was closed
c = Con(games=[('CUSA10110', 'Sum one', '01.02'), ('PPSA10111', 'Sum two', '01.000.000'), ('CUSA10112', 'Sum three', '01.00'), ('CUSA10113', 'Sum four', '01.00')]); c.set('active', 1); c.set('hz', 1); open(c.root + '/data/VoidFPS/log.txt', 'a').write('first line\n'); SUM = lambda: c.req('/log', False).decode().split('===== SUMMARY =====')[-1]
check('summary: before any game', 'No game has run' in SUM() and 'system software 14.23' in SUM(), SUM()); g = Game(c, 'CUSA10110', 'none', '^'); wait(lambda: 'on average' in SUM() and J('CUSA10110')['hzl'] == 2, 30); q = SUM()
check('... a running one: name, version, engine, FPS, 120 Hz, and nothing holds it', all(x in q for x in ('CUSA10110 01.02 Sum one (running)', 'Engine: its own. PS4 game', 'What holds it: nothing, its limit is off', '120 Hz: on')) and 100 < int(q.split('FPS: ')[1].split()[0]) < 130, q); g.close(); time.sleep(6); q = SUM()
check('... closed: still there', 'CUSA10110 01.02 Sum one\n' in q and '120 Hz: on' in q, q); c.set('hz', 0); c.set('on', 0, 'PPSA10111'); g = Game(c, 'PPSA10111', 'none', 'F'); time.sleep(8); q = SUM()
check('... the latest comes first, and one that is switched off says so', q.index('PPSA10111') < q.index('CUSA10110') and 'What holds it: switched off for this game' in q and '120 Hz: not wanted' in q, q); g.close()
g = Game(c, 'CUSA10112', 'none', 'F1'); ok = wait(lambda: 'it stays at 30' in SUM(), 30); check('... one that holds itself at 30 inside', ok, SUM()); g.close(); g = Game(c, 'CUSA10113', 'none', '^'); wait(lambda: 'CUSA10113' in SUM(), 9); q = SUM(); check('... no more than three', q.count('What holds it') == 3 and 'CUSA10110' not in q, q); g.close(); c.stop()
# LAB only: what engines call the size they draw at
if os.environ.get('VF_LAB'): c = Con(games=[('CUSA10060', 'N', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10060', 'none', 'F'); ok = wait(lambda: 'names that have to do with' in open(c.root + '/log').read(), 90); check('LAB: the names an engine has for its resolution', ok and 'Render.ResolutionScale' in open(c.root + '/log').read(), open(c.root + '/log').read()[-900:]); g.close(); c.stop()
# loading screens drawn as fast as it goes: slowed down, and nothing in the way once that is over
c = Con(games=[('CUSA10060', 'Rush', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10060', 'none', 'F('); L = lambda: open(c.root + '/log').read()
ok = wait(lambda: 'slowed down until' in L(), 15); a = [int(x) for x in g.ask('f').split()]; check('a loading screen of thousands of pictures a second: some 300 at most, the game gets all it was given', ok and 60 < a[0] < 340 and not a[1], (a, L()[-900:]))
g.ask('('); check('... over: nothing in the way', wait(lambda: 'usual speed again' in L(), 5), L()[-500:]); time.sleep(.5); a = [int(x) for x in g.ask('f').split()]; check('... 60 as before', 50 < a[0] < 66 and not a[1], a)
g.ask('('); check('... again', wait(lambda: L().count('slowed down until') == 2, 5) and int(g.ask('f').split()[0]) < 340, L()[-500:]); c.set('on', 0, 'CUSA10060'); time.sleep(1); check('... off: as it is', int(g.ask('f').split()[0]) > 700); c.set('on', 1, 'CUSA10060'); wait(lambda: L().count('slowed down until') == 3, 6)
c.stop(); a = g.ask('f').split(); r = g.ask('r').split(); check('... the end of the program: its import is back', int(a[0]) > 700 and r[1:] == ['0', '1'], (a, r)); g.close()
# Unity: an engine that keeps its step in a way of its own is asked to set it itself
for fl, what in (('V)G', 'a list with only the functions of the clock'),):
    c = Con(games=[('CUSA10061', 'Whole', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10061', 'unity', fl); L = lambda: open(c.root + '/log').read()
    ok = wait(lambda: 'set by the engine itself' in L(), 25); r = g.ask('v').split(); check('Unity, the step is in no place that can be written: the engine sets it, ' + what, ok and abs(float(r[0]) - 59.94) < .1 and 'looking for the movement clock' not in L() and 'can no longer set' in L(), (r, L()[-1800:]))
    c.set('smooth', 0, 'CUSA10061'); time.sleep(1.5); r = g.ask('v').split(); check('... off: its own again', abs(float(r[0]) - 30) < .1, (r, L()[-900:])); c.set('smooth', 1, 'CUSA10061'); check('... on', wait(lambda: L().count('set by the engine itself') == 2, 20), L()[-900:])
    c.stop(); r = g.ask('v').split(); check('... the end of the program: its own again', abs(float(r[0]) - 30) < .1, r); g.close()
c = Con(games=[('CUSA10062', 'Cmp', '01.00')]); c.set('open', 1); g = Game(c, 'CUSA10062', 'unity', 'V[N'); time.sleep(6); r = g.ask('v').split(); L = lambda: open(c.root + '/log').read()
check('Unity, a function that looks first whether it is a number: held as well', abs(float(r[0]) - 59.94) < .1 and 'can no longer set' in L() and 'not of a known kind' not in L(), (r, L()[-1200:])); c.stop(); r = [g.ask('v').split() for _ in range(1)][0]; check('... undone at the end', abs(float(r[0]) - 30) < .1, r); g.close()
# the page's server: slow ones and silent ones keep nobody waiting, a long list
c = Con(games=[('CUSA3%04d' % i, 'Titel "%d" \u00e9' % i, '01.00') for i in range(400)]); import socket
slow = []
for i in range(5): q = socket.create_connection(('127.0.0.1', int(PORT))); q.sendall(b'GET /api/st'); slow.append(q)
q = socket.create_connection(('127.0.0.1', int(PORT))); q.sendall(b'GET / HTTP/1.1\r\n\r\n'); slow.append(q)          # reads nothing
t0 = time.time(); n = [len(c.state()['games']) for _ in range(10)]; check('server: ten answers of 400 games while six others are slow', n == [400] * 10 and time.time() - t0 < 2, (n, time.time() - t0))
def drip():
    try:
        for x in b'ate HTTP/1.1' * 20: slow[0].sendall(bytes([x])); time.sleep(.5)
        return False
    except OSError: return True
check('server: one letter at a time is not for ever', drip()); [q.close() for q in slow]
res = []; th = [threading.Thread(target=lambda: res.append(len(c.state()['games']))) for _ in range(40)]; [x.start() for x in th]; [x.join() for x in th]; check('server: forty at once', res == [400] * 40, res); c.stop()
print(LOG2[-2600:]); print(*[l for l in open(LOG) if 'clock' in l or 'Unity 2' in l or '  at' in l], sep=''); shutil.rmtree(tmp); print('all good' if not bad else f'{bad} FAILED'); sys.exit(bool(bad))
