#!/usr/bin/env python3
"""Headless PicoDrive tests for Star Frag 3D (32X).

Each scenario drives the real ROM with scripted pads (tests/harness.c) and
checks both the pictures (lit, colourful, changing, the right layout) and
the game state read back from the g_beacon struct in SDRAM.

  python3 tests/run_tests.py [scenario ...]
"""
import json, os, re, subprocess, sys, struct

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
ROM = os.path.join(ROOT, 'rom', 'starfrag32x.32x')
CORE = os.path.join(HERE, 'emu', 'picodrive_libretro.so')
HARNESS = os.path.join(HERE, 'harness')
OUT = os.path.join(HERE, 'out')

def beacon_addr():
    for line in open(os.path.join(ROOT, 'obj', 'output.map')):
        m = re.match(r'\s+0x([0-9a-f]+)\s+_g_beacon$', line)
        if m:
            return int(m.group(1), 16)
    raise SystemExit('g_beacon not in the link map')

def read_ppm(path):
    d = open(path, 'rb').read()
    parts = d.split(b'\n', 3)
    w, h = map(int, parts[1].split())
    return w, h, parts[3]

def stats(path, box=None):
    w, h, px = read_ppm(path)
    x0, y0, x1, y1 = box or (0, 0, w, h)
    lit = 0
    cols = set()
    for y in range(y0, y1):
        row = px[(y * w + x0) * 3:(y * w + x1) * 3]
        for i in range(0, len(row), 3):
            c = row[i:i + 3]
            if c[0] > 8 or c[1] > 8 or c[2] > 8:
                lit += 1
            cols.add(c)
    n = (x1 - x0) * (y1 - y0)
    return lit / n, len(cols)

def diff(a, b, box=None):
    w, h, pa = read_ppm(a)
    _, _, pb = read_ppm(b)
    x0, y0, x1, y1 = box or (0, 0, w, h)
    n = d = 0
    for y in range(y0, y1):
        o = (y * w + x0) * 3
        e = (y * w + x1) * 3
        for i in range(o, e, 3):
            n += 1
            if pa[i:i + 3] != pb[i:i + 3]:
                d += 1
    return d / n

class Script:
    def __init__(self):
        self.lines = []
        self.f = 0
    def option(self, k, v):
        self.lines.append('option %s %s' % (k, v))
    def wait(self, n):
        self.f += n
    def tap(self, port, btn, n=1, hold=4, gap=8):
        for _ in range(n):
            self.lines.append('at %d hold %d %d %s' % (self.f, port, hold, btn))
            self.f += hold + gap
    def hold(self, port, btn, n):
        self.lines.append('at %d hold %d %d %s' % (self.f, port, n, btn))
    def snap(self, name):
        self.lines.append('at %d snap %s' % (self.f, name))
        self.f += 1
    def text(self):
        return '\n'.join(self.lines) + '\n'

def run(name, s, frames=None, audio=False):
    d = os.path.join(OUT, name)
    os.makedirs(d, exist_ok=True)
    sp = os.path.join(d, 'script.txt')
    open(sp, 'w').write(s.text())
    env = dict(os.environ, SF_BEACON=hex(beacon_addr()))
    if audio:
        env['SF_AUDIO'] = os.path.join(d, 'audio.raw')
    r = subprocess.run([HARNESS, CORE, ROM, str(frames or s.f + 10), d, sp], env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=1800)
    if r.returncode:
        raise SystemExit('harness failed: %s' % r.stderr.decode()[-500:])
    b = {}
    for line in open(os.path.join(d, 'beacons.jsonl')):
        j = json.loads(line)
        b[j['name']] = j
    return d, b

FAILS = []
def check(cond, msg):
    print('  [%s] %s' % ('ok' if cond else 'FAIL', msg))
    if not cond:
        FAILS.append(msg)

ST_TITLE, ST_MENU, ST_PLAY, ST_RESULTS, ST_PAUSED = range(5)
VIEW2 = [(0, 0, 152, 128), (168, 0, 320, 128)]
VIEW4 = [(0, 0, 152, 88), (168, 0, 320, 88), (0, 112, 152, 200), (168, 112, 320, 200)]

def to_menu(s):
    s.wait(150)
    s.tap(0, 'start')
    s.wait(60)

def start_match(s):
    s.tap(0, 'start')
    s.wait(150)

# ------------------------------------------------------------------ scenarios
def t_boot_and_play():
    s = Script()
    s.wait(40); s.snap('boot')
    s.wait(100); s.snap('title')
    s.wait(10); s.snap('title2')
    s.tap(0, 'start'); s.wait(60); s.snap('menu')
    s.tap(0, 'down'); s.wait(5); s.snap('menu_down')
    s.tap(0, 'up'); s.wait(5); s.snap('menu_up')
    start_match(s); s.snap('play0')
    s.hold(0, 'up', 90); s.wait(90); s.snap('walked')
    s.hold(0, 'right', 40); s.wait(40); s.snap('turned')
    s.hold(0, 'b', 30); s.wait(30); s.snap('fired')
    s.wait(10); s.snap('play_end')
    s.tap(0, 'start'); s.wait(20); s.snap('paused')
    s.wait(30); s.snap('paused2')
    s.tap(0, 'start'); s.wait(30); s.snap('resumed')
    d, b = run('boot_and_play', s, audio=True)
    P = lambda n: os.path.join(d, n + '.ppm')
    check(b['boot']['magic'] == 0x53463344, 'beacon is live (SF3D)')
    lit, cols = stats(P('title'))
    check(lit > 0.4 and cols >= 12, 'title is lit and colourful (%.2f, %d colours)' % (lit, cols))
    check(diff(P('title'), P('title2')) > 0.0005, 'title animates (palette sheen / blink)')
    check(b['menu']['state'] == ST_MENU, 'START on the title opens the match setup')
    dd = diff(P('menu'), P('menu_down'))
    check(0.0005 < dd < 0.1, 'DOWN moves the menu cursor only (%.4f)' % dd)
    check(b['play0']['state'] == ST_PLAY and b['play0']['nplayers'] == 2, 'START begins a 2-player match')
    for i, v in enumerate(VIEW2):
        lit, cols = stats(P('play0'), v)
        check(lit > 0.9 and cols > 25, 'view %d is fully drawn and textured (%.2f, %d colours)' % (i, lit, cols))
    lit, cols = stats(P('play0'), (0, 128, 320, 224))
    check(lit > 0.5 and cols > 12, 'HUD drawn (%.2f, %d colours)' % (lit, cols))
    moved = abs(b['walked']['px'][0] - b['play0']['px'][0]) + abs(b['walked']['py'][0] - b['play0']['py'][0])
    check(moved > 200, 'UP walks player 1 (%d)' % moved)
    check(diff(P('walked'), P('turned'), VIEW2[0]) > 0.3, 'RIGHT turns the view')
    check(b['fired']['snd_started'] > b['turned']['snd_started'], 'firing starts PWM sound effects')
    check(b['play_end']['frames_drawn'] > b['play0']['frames_drawn'] + 60, 'the game keeps rendering')
    fps = 60.0 * (b['play_end']['frames_drawn'] - b['play0']['frames_drawn']) / (b['play_end']['ticks'] - b['play0']['ticks'])
    print('  [info] %.1f frames per second (PicoDrive, relative only)' % fps)
    check(b['paused']['state'] == ST_PAUSED, 'START pauses')
    check(diff(P('paused'), P('paused2'), VIEW2[1]) == 0, 'the CPU player is frozen while paused')
    check(b['resumed']['state'] == ST_PLAY, 'START resumes')
    raw = open(os.path.join(d, 'audio.raw'), 'rb').read()
    smp = struct.unpack('<%dh' % (len(raw) // 2), raw)
    peak = max(abs(x) for x in smp[len(smp) // 4:]) if smp else 0
    check(peak > 1000, 'audio output is not silent (peak %d)' % peak)

def t_arena(a):
    s = Script()
    to_menu(s)
    s.tap(0, 'up', 3)
    s.tap(0, 'right', a)
    start_match(s)
    s.hold(0, 'left', 25); s.wait(30)
    s.snap('view')
    s.hold(0, 'up', 60); s.wait(60)
    s.snap('view2')
    d, b = run('arena%d' % a, s)
    check(b['view']['level'] == a, 'arena %d selected' % a)
    for name in ('view', 'view2'):
        lit, cols = stats(os.path.join(d, name + '.ppm'), VIEW2[0])
        check(lit > 0.75 and cols > 8, 'arena %d %s: lit %.2f, %d colours' % (a, name, lit, cols))
    # the ceiling / sky band and the floor band both have texture detail
    _, ctop = stats(os.path.join(d, 'view.ppm'), (0, 0, 152, 20))
    _, cbot = stats(os.path.join(d, 'view.ppm'), (0, 108, 152, 128))
    check(ctop >= 4 and cbot >= 4, 'arena %d: sky/ceiling (%d) and floor (%d) are textured' % (a, ctop, cbot))

def t_four_teamplayer():
    s = Script()
    s.option('picodrive_input1', 'team player')
    to_menu(s)
    s.snap('menu')
    # pads 2-4 join by pressing right
    s.tap(1, 'right'); s.tap(2, 'right'); s.tap(3, 'right')
    s.wait(10); s.snap('menu4')
    start_match(s); s.snap('play')
    s.hold(2, 'up', 80); s.hold(3, 'right', 60); s.hold(1, 'left', 60); s.hold(0, 'up', 80)
    s.wait(90); s.snap('moved')
    s.hold(2, 'b', 20); s.wait(30); s.snap('p3fire')
    d, b = run('four_teamplayer', s)
    P = lambda n: os.path.join(d, n + '.ppm')
    check(b['menu']['input'] & 3 == 1, 'Team Player detected (input info %d)' % b['menu']['input'])
    check(b['play']['nplayers'] == 4, '4 players joined from pads 2-4 (%d)' % b['play']['nplayers'])
    for i, v in enumerate(VIEW4):
        lit, cols = stats(P('play'), v)
        check(lit > 0.9 and cols > 20, '4-way view %d drawn (%.2f, %d colours)' % (i, lit, cols))
    for p in range(4):
        dx = abs(b['moved']['px'][p] - b['play']['px'][p]) + abs(b['moved']['py'][p] - b['play']['py'][p])
        dv = diff(P('play'), P('moved'), VIEW4[p])
        check(dx > 0 or dv > 0.3, 'pad %d drives player %d (moved %d, view change %.2f)' % (p + 1, p + 1, dx, dv))
    check(b['p3fire']['snd_started'] > b['moved']['snd_started'], 'player 3 fires')
    fps = 60.0 * (b['p3fire']['frames_drawn'] - b['play']['frames_drawn']) / (b['p3fire']['ticks'] - b['play']['ticks'])
    print('  [info] %.1f frames per second with 4 views (PicoDrive, relative only)' % fps)

def t_four_eaway():
    s = Script()
    s.option('picodrive_input1', '4way play')
    to_menu(s)
    s.snap('menu')
    s.tap(1, 'right'); s.tap(2, 'right'); s.tap(3, 'right')
    start_match(s); s.snap('play')
    s.hold(3, 'up', 80); s.wait(90); s.snap('moved')
    d, b = run('four_eaway', s)
    check(b['menu']['input'] & 3 == 2, 'EA 4-Way Play detected (input info %d)' % b['menu']['input'])
    check(b['play']['nplayers'] == 4, '4 players joined (%d)' % b['play']['nplayers'])
    dx = abs(b['moved']['px'][3] - b['play']['px'][3]) + abs(b['moved']['py'][3] - b['play']['py'][3])
    check(dx > 100, 'pad 4 walks player 4 (%d)' % dx)

def t_three_cpu():
    """3 players without an adapter: two CPU opponents, scoreboard quadrant"""
    s = Script()
    to_menu(s)
    s.tap(0, 'up', 7)              # START->TIME->LIMIT->ARENA->SKILL->CPU2->SKIN2->SKIN1
    s.tap(0, 'up', 1)              # ->PLAYERS
    s.tap(0, 'right', 1)           # 3 players
    s.snap('menu3')
    s.tap(0, 'start'); s.wait(150); s.snap('play')
    s.wait(600); s.snap('later')
    d, b = run('three_cpu', s)
    check(b['play']['nplayers'] == 3, '3-player match (%d)' % b['play']['nplayers'])
    for i, v in enumerate(VIEW4[:3]):
        lit, cols = stats(os.path.join(d, 'play.ppm'), v)
        check(lit > 0.9, '3-way view %d drawn' % i)
    lit, cols = stats(os.path.join(d, 'play.ppm'), (168, 112, 320, 224))
    check(cols >= 4, 'scoreboard quadrant drawn (%d colours)' % cols)
    moved = sum(abs(b['later']['px'][p] - b['play']['px'][p]) for p in (1, 2))
    check(moved > 300, 'both CPU players roam (%d)' % moved)

def t_bot_fight():
    """P1 stands still: the CPU should find and frag them"""
    s = Script()
    to_menu(s)
    start_match(s); s.snap('start')
    s.wait(3600); s.snap('later')
    d, b = run('bot_fight', s)
    hurt = b['later']['frags'][1] > 0 or b['later']['health'][0] < 100
    check(hurt, 'the CPU attacks player 1 (P2 frags %d, P1 health %d)' % (b['later']['frags'][1], b['later']['health'][0]))

def t_match_end():
    """3 minute time limit, P1 idle: the match ends and the results show"""
    s = Script()
    to_menu(s)
    s.tap(0, 'up', 1)              # START -> TIME LIMIT
    s.tap(0, 'right', 1)           # 3 MIN
    s.wait(10)
    start_match(s); s.snap('play')
    s.wait(3 * 3600 + 400); s.snap('results')
    s.wait(100); s.snap('results2')
    s.wait(900); s.snap('results3')          # the victory jingle (~9 s) has finished
    s.tap(0, 'start'); s.wait(60); s.snap('menu_again')
    d, b = run('match_end', s, audio=True)
    r = b['results']
    check(r['state'] == ST_RESULTS, 'the match ends on time and shows the results (state %d)' % r['state'])
    check(r['result'] >= 1, 'a winner is declared (P%d, frags %s)' % (r['result'], r['frags']))
    lit, cols = stats(os.path.join(d, 'results.ppm'))
    check(lit > 0.5 and cols > 8, 'results screen drawn')
    check(diff(os.path.join(d, 'results.ppm'), os.path.join(d, 'results2.ppm')) > 0.001, 'the winner animates')
    check(b['menu_again']['state'] == ST_MENU, 'START returns to the match setup')
    # audio is s16 stereo at 44.1 kHz with 735 samples per emulated frame
    raw = open(os.path.join(d, 'audio.raw'), 'rb').read()
    def rms(f0, f1):
        seg = raw[f0 * 735 * 4:f1 * 735 * 4]
        v = struct.unpack('<%dh' % (len(seg) // 2), seg)[::2]
        return (sum(x * x for x in v) / max(1, len(v))) ** 0.5
    jr, after = rms(b['results']['emu_frame'], b['results']['emu_frame'] + 240), rms(b['results3']['emu_frame'] - 120, b['results3']['emu_frame'])
    check(jr > 500 and after < jr / 4, 'the victory jingle plays once, then stops (rms %d -> %d)' % (jr, after))
    back = rms(b['menu_again']['emu_frame'] - 40, b['menu_again']['emu_frame'])
    check(back > 500, 'the title theme plays again on the way back to the setup (rms %d)' % back)

SCEN = {
    'match_end': t_match_end,
    'boot': t_boot_and_play,
    'four_team': t_four_teamplayer,
    'four_ea': t_four_eaway,
    'three': t_three_cpu,
    'bot': t_bot_fight,
}
for a in range(10):
    SCEN['arena%d' % a] = (lambda a=a: t_arena(a))

if __name__ == '__main__':
    names = sys.argv[1:] or list(SCEN)
    for n in names:
        print('== %s' % n)
        SCEN[n]()
    print('\n%d failure(s)' % len(FAILS))
    for f in FAILS:
        print('  - ' + f)
    sys.exit(1 if FAILS else 0)
