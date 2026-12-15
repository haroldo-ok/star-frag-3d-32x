#!/usr/bin/env python3
"""Headless PicoDrive tests for Star Frag 3D (32X).

Each scenario drives a real ROM with scripted pads (tests/harness.c) and
checks both the pictures (lit, colourful, changing, the right layout) and
the game state read back from the g_beacon struct in SDRAM.  Most scenarios
set their options by writing a battery save (the game's own SaveData), which
also exercises save loading.

  python3 tests/run_tests.py [scenario ...]
"""
import json, os, re, subprocess, sys, struct

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
ROMS = {'main': 'starfrag32x', 'testwin': 'starfrag32x_testwin', 'testarms': 'starfrag32x_testarms', 'bench': 'starfrag32x_bench'}
OBJ = {'main': 'obj', 'testwin': 'obj_testwin', 'testarms': 'obj_testarms', 'bench': 'obj_bench'}
CORE = os.path.join(HERE, 'emu', 'picodrive_libretro.so')
HARNESS = os.path.join(HERE, 'harness')
OUT = os.path.join(HERE, 'out')

ST_TITLE, ST_MENU, ST_PLAY, ST_RESULTS, ST_PAUSED = range(5)
W_PISTOL, W_SHOTGUN, W_SSG, W_RIFLE, W_MINIGUN, W_GREN, W_ROCKET, W_PLASMA, W_FLAME, W_RAIL, W_BFG = range(11)
R_NORMAL, R_LMS, R_INSTAGIB, R_PISTOLS = range(4)

VIEW1 = (8, 0, 312, 128)                                     # one human vs the CPU
VIEW2 = [(0, 0, 152, 128), (168, 0, 320, 128)]
VIEW4 = [(0, 0, 152, 88), (168, 0, 320, 88), (0, 112, 152, 200), (168, 112, 320, 200)]

def beacon_addr(rom):
    for line in open(os.path.join(ROOT, OBJ[rom], 'output.map')):
        m = re.match(r'\s+0x([0-9a-f]+)\s+_g_beacon$', line)
        if m:
            return int(m.group(1), 16)
    raise SystemExit('g_beacon not in the link map')

# ------------------------------------------------------------------ save RAM
SAVE_FIELDS = ['skin0', 'skin1', 'skin2', 'skin3', 'cpu', 'players', 'skill', 'style', 'arena', 'lim_idx',
               'time_idx', 'rules', 'stay', 'detail', 'mode', 'campaign',
               'played_hi', 'played_lo', 'won_hi', 'won_lo', 'frags_hi', 'frags_lo']

def save_bytes(**kw):
    """src/save.h SaveData with its checksum"""
    v = dict(skin0=0, skin1=3, skin2=6, skin3=9, cpu=0x0E, players=2, skill=1, style=0, arena=0, lim_idx=1,
             time_idx=0, rules=0, stay=0, detail=0, mode=0, campaign=0,
             played_hi=0, played_lo=0, won_hi=0, won_lo=0, frags_hi=0, frags_lo=0)
    v.update(kw)
    b = bytes([ord('S'), ord('3')] + [v[k] for k in SAVE_FIELDS])
    s = 0x5A
    for x in b:
        s = (((s << 1) | (s >> 7)) & 0xFF) ^ x
    return b + bytes([s])

def write_sram(path, data):
    """PicoDrive keeps odd-byte save RAM at its addresses: data on odd offsets"""
    buf = bytearray(16384)
    for i, x in enumerate(data):
        buf[2 * i + 1] = x
    open(path, 'wb').write(buf)

def read_save(path):
    d = open(path, 'rb').read()
    b = bytes(d[2 * i + 1] for i in range(len(SAVE_FIELDS) + 3))
    r = dict(zip(['m0', 'm1'] + SAVE_FIELDS + ['sum'], b))
    r['ok'] = b == save_bytes(**{k: r[k] for k in SAVE_FIELDS})
    return r

# ------------------------------------------------------------------ pictures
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

# ------------------------------------------------------------------ scripts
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

def run(name, s, frames=None, audio=False, rom='main', save=None, sram=None):
    """save: a SaveData dict for a fresh save RAM; sram: an existing file to keep using"""
    d = os.path.join(OUT, name)
    os.makedirs(d, exist_ok=True)
    sp = os.path.join(d, 'script.txt')
    open(sp, 'w').write(s.text())
    env = dict(os.environ, SF_BEACON=hex(beacon_addr(rom)))
    if audio:
        env['SF_AUDIO'] = os.path.join(d, 'audio.raw')
    if sram is None:
        sram = os.path.join(d, 'sram.bin')
        if save is not None:
            write_sram(sram, save_bytes(**save))
        elif os.path.exists(sram):
            os.remove(sram)
    env['SF_SRAM'] = sram
    r = subprocess.run([HARNESS, CORE, os.path.join(ROOT, 'rom', ROMS[rom] + '.32x'), str(frames or s.f + 10), d, sp],
                       env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=1800)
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

def to_menu(s):
    s.wait(150)
    s.tap(0, 'start')
    s.wait(60)

def start_match(s):
    s.tap(0, 'start')
    s.wait(150)

def moved(b0, b1, p):
    return abs(b1['px'][p] - b0['px'][p]) + abs(b1['py'][p] - b0['py'][p])

def audio_rms(d, f0, f1):
    raw = open(os.path.join(d, 'audio.raw'), 'rb').read()
    seg = raw[f0 * 735 * 4:f1 * 735 * 4]           # s16 stereo, 44.1 kHz, 735 samples a frame
    v = struct.unpack('<%dh' % (len(seg) // 2), seg)[::2]
    return (sum(x * x for x in v) / max(1, len(v))) ** 0.5

# ------------------------------------------------------------------ scenarios
def t_boot_and_play():
    """fresh save: title -> setup -> player 1 against the CPU in one wide view"""
    s = Script()
    s.wait(40); s.snap('boot')
    s.wait(100); s.snap('title')
    s.wait(10); s.snap('title2')
    s.tap(0, 'start'); s.wait(60); s.snap('menu')
    s.tap(0, 'down'); s.wait(5); s.snap('menu_down')
    s.tap(0, 'up'); s.wait(5)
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
    p0 = b['play0']
    check(p0['state'] == ST_PLAY and p0['nplayers'] == 2 and p0['vmode'] == 1,
          'START begins player 1 vs CPU in the single wide view (vmode %d)' % p0['vmode'])
    lit, cols = stats(P('play0'), VIEW1)
    check(lit > 0.9 and cols > 25, 'the 304-px view is fully drawn and textured (%.2f, %d colours)' % (lit, cols))
    for half in ((8, 0, 160, 128), (160, 0, 312, 128)):
        lit, _ = stats(P('play0'), half)
        check(lit > 0.9, 'both CPUs drew their half of the view (%d..%d: %.2f)' % (half[0], half[2], lit))
    lit, cols = stats(P('play0'), (0, 128, 320, 224))
    check(lit > 0.5 and cols > 12, 'HUD drawn (%.2f, %d colours)' % (lit, cols))
    check(moved(p0, b['walked'], 0) > 200, 'UP walks player 1 (%d)' % moved(p0, b['walked'], 0))
    check(diff(P('walked'), P('turned'), VIEW1) > 0.3, 'RIGHT turns the view')
    check(b['fired']['snd_started'] > b['turned']['snd_started'], 'firing starts PWM sound effects')
    check(b['play_end']['frames_drawn'] > p0['frames_drawn'] + 60, 'the game keeps rendering')
    fps = 60.0 * (b['play_end']['frames_drawn'] - p0['frames_drawn']) / (b['play_end']['ticks'] - p0['ticks'])
    print('  [info] %.1f frames per second, one wide view (PicoDrive, relative only)' % fps)
    check(b['paused']['state'] == ST_PAUSED, 'START pauses')
    check(diff(P('paused'), P('paused2'), VIEW1) == 0, 'the game is frozen while paused')
    check(b['resumed']['state'] == ST_PLAY, 'START resumes')
    peak = 0
    raw = open(os.path.join(d, 'audio.raw'), 'rb').read()
    smp = struct.unpack('<%dh' % (len(raw) // 2), raw)
    peak = max(abs(x) for x in smp[len(smp) // 4:]) if smp else 0
    check(peak > 1000, 'audio output is not silent (peak %d)' % peak)
    pr = audio_rms(d, b['paused']['emu_frame'] + 5, b['paused2']['emu_frame'])
    rr = audio_rms(d, b['resumed']['emu_frame'] - 20, b['resumed']['emu_frame'])
    check(pr < rr / 10 and rr > 300, 'music pauses and resumes (rms %d -> %d)' % (pr, rr))
    sv = read_save(os.path.join(d, 'sram.bin'))
    check(sv['ok'] and sv['players'] == 2, 'the settings were saved to battery RAM (checksum ok)')

def t_two_humans():
    """pad 2 joins: split screen as before"""
    s = Script()
    to_menu(s)
    s.tap(1, 'right')
    start_match(s); s.snap('play')
    s.hold(1, 'up', 60); s.wait(70); s.snap('moved')
    d, b = run('two_humans', s)
    check(b['play']['vmode'] == 0 and b['play']['nplayers'] == 2, 'two humans get split screen')
    for i, v in enumerate(VIEW2):
        lit, cols = stats(os.path.join(d, 'play.ppm'), v)
        check(lit > 0.9 and cols > 20, 'split view %d drawn (%.2f, %d colours)' % (i, lit, cols))
    check(moved(b['play'], b['moved'], 1) > 100, 'pad 2 walks player 2')

def t_arena(a):
    s = Script()
    to_menu(s)
    start_match(s)
    s.hold(0, 'left', 25); s.wait(30)
    s.snap('view')
    s.hold(0, 'up', 60); s.wait(60)
    s.snap('view2')
    d, b = run('arena%d' % a, s, save=dict(arena=a, campaign=10))
    check(b['view']['level'] == a, 'arena %d selected (unlocked by a finished campaign)' % a)
    for name in ('view', 'view2'):
        lit, cols = stats(os.path.join(d, name + '.ppm'), VIEW1)
        check(lit > 0.75 and cols > 8, 'arena %d %s: lit %.2f, %d colours' % (a, name, lit, cols))
    _, ctop = stats(os.path.join(d, 'view.ppm'), (8, 0, 312, 20))
    _, cbot = stats(os.path.join(d, 'view.ppm'), (8, 108, 312, 128))
    check(ctop >= 4 and cbot >= 4, 'arena %d: sky/ceiling (%d) and floor (%d) are textured' % (a, ctop, cbot))

def t_locked():
    """arenas 5-10 stay locked until the campaign opens them"""
    s = Script()
    to_menu(s)
    start_match(s); s.snap('play')
    d, b = run('locked', s, save=dict(arena=7, campaign=2))
    check(b['play']['level'] == 0, 'a locked arena in the save falls back to arena 1 (%d)' % b['play']['level'])

def t_four_teamplayer():
    s = Script()
    s.option('picodrive_input1', 'team player')
    to_menu(s)
    s.snap('menu')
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
        dx = moved(b['play'], b['moved'], p)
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
    check(moved(b['play'], b['moved'], 3) > 100, 'pad 4 walks player 4 (%d)' % moved(b['play'], b['moved'], 3))

def t_three_cpu():
    """3 players without an adapter: two CPU opponents, scoreboard quadrant"""
    s = Script()
    to_menu(s)
    start_match(s); s.snap('play')
    s.wait(600); s.snap('later')
    d, b = run('three_cpu', s, save=dict(players=3))
    check(b['play']['nplayers'] == 3 and b['play']['vmode'] == 0, '3-player match from the saved setup (%d)' % b['play']['nplayers'])
    for i, v in enumerate(VIEW4[:3]):
        lit, cols = stats(os.path.join(d, 'play.ppm'), v)
        check(lit > 0.9, '3-way view %d drawn' % i)
    lit, cols = stats(os.path.join(d, 'play.ppm'), (168, 112, 320, 224))
    check(cols >= 4, 'scoreboard quadrant drawn (%d colours)' % cols)
    check(moved(b['play'], b['later'], 1) + moved(b['play'], b['later'], 2) > 300, 'both CPU players roam')

def t_bot_fight():
    """P1 stands still: the CPU should find and frag them"""
    s = Script()
    to_menu(s)
    start_match(s); s.snap('start')
    s.wait(3600); s.snap('later')
    d, b = run('bot_fight', s)
    hurt = b['later']['frags'][1] > 0 or b['later']['health'][0] < 100
    check(hurt, 'the CPU attacks player 1 (P2 frags %d, P1 health %d)' % (b['later']['frags'][1], b['later']['health'][0]))

def t_bot_styles():
    """every CPU personality plays (each against an idle player 1)"""
    for st, nm in enumerate(('balanced', 'camper', 'rusher', 'sniper')):
        s = Script()
        to_menu(s)
        start_match(s); s.snap('start')
        s.wait(2400); s.snap('later')
        d, b = run('style_%s' % nm, s, save=dict(style=st, skill=2))
        act = moved(b['start'], b['later'], 1) > 100 or b['later']['frags'][1] > 0
        check(act, '%s CPU plays (moved %d, frags %d)' % (nm, moved(b['start'], b['later'], 1), b['later']['frags'][1]))

def t_match_end():
    """3 minute time limit, P1 idle: the match ends and the results show"""
    s = Script()
    to_menu(s)
    start_match(s); s.snap('play')
    s.wait(3 * 3600 + 400); s.snap('results')
    s.wait(100); s.snap('results2')
    s.wait(900); s.snap('results3')          # the victory jingle (~9 s) has finished
    s.tap(0, 'start'); s.wait(60); s.snap('menu_again')
    d, b = run('match_end', s, audio=True, save=dict(time_idx=1))
    r = b['results']
    check(r['state'] == ST_RESULTS, 'the match ends on time and shows the results (state %d)' % r['state'])
    check(r['result'] >= 1, 'a winner is declared (P%d, frags %s)' % (r['result'], r['frags']))
    lit, cols = stats(os.path.join(d, 'results.ppm'))
    check(lit > 0.5 and cols > 8, 'results screen drawn')
    check(diff(os.path.join(d, 'results.ppm'), os.path.join(d, 'results2.ppm')) > 0.001, 'the winner animates')
    check(b['menu_again']['state'] == ST_MENU, 'START returns to the match setup')
    jr = audio_rms(d, r['emu_frame'], r['emu_frame'] + 240)
    after = audio_rms(d, b['results3']['emu_frame'] - 120, b['results3']['emu_frame'])
    check(jr > 500 and after < jr / 4, 'the victory jingle plays once, then stops (rms %d -> %d)' % (jr, after))
    back = audio_rms(d, b['menu_again']['emu_frame'] - 40, b['menu_again']['emu_frame'])
    check(back > 500, 'the title theme plays again on the way back to the setup (rms %d)' % back)
    sv = read_save(os.path.join(d, 'sram.bin'))
    played = sv['played_hi'] * 256 + sv['played_lo']
    check(sv['ok'] and played == 1, 'the lifetime record counts the match (played %d)' % played)

def t_detail():
    """low detail: 4-px columns, faster"""
    res = {}
    for det in (0, 1):
        s = Script()
        to_menu(s)
        start_match(s); s.snap('a')
        s.hold(0, 'right', 300); s.wait(300); s.snap('b')
        d, b = run('detail%d' % det, s, save=dict(detail=det, players=3))
        res[det] = (b, d)
        lit, cols = stats(os.path.join(d, 'b.ppm'), VIEW4[0])
        check(lit > 0.9 and cols > 15, 'detail %s: view drawn (%.2f, %d colours)' % (('HIGH', 'LOW')[det], lit, cols))
    check(res[0][0]['a']['cw'] == 2 and res[1][0]['a']['cw'] == 4, 'HIGH draws 2-px columns, LOW 4-px')
    f = [res[k][0]['b']['frames_drawn'] - res[k][0]['a']['frames_drawn'] for k in (0, 1)]
    check(f[1] > f[0], 'low detail renders more frames (%d vs %d in 5 s, turning, 3 views)' % (f[1], f[0]))

def t_rules():
    s = Script()
    to_menu(s)
    start_match(s); s.snap('a')
    s.wait(2400); s.snap('b')
    d, b = run('instagib', s, save=dict(players=3, rules=R_INSTAGIB))
    check(b['a']['rules'] == R_INSTAGIB and all(w == W_RAIL for w in b['b']['weapon'][:3]),
          'Instagib: everyone holds a railgun (%s)' % b['b']['weapon'][:3])
    check(sum(b['b']['frags'][:3]) > 0, 'Instagib: frags happen (%s)' % b['b']['frags'][:3])
    s = Script()
    to_menu(s)
    start_match(s); s.snap('a')
    s.wait(3000); s.snap('b')
    d, b = run('pistols', s, save=dict(players=3, rules=R_PISTOLS))
    check(all(w == W_PISTOL for w in b['b']['weapon'][:3]), 'Pistols only: nobody finds another weapon (%s)' % b['b']['weapon'][:3])
    s = Script()
    to_menu(s)
    start_match(s); s.snap('a')
    s.wait(16000); s.snap('b')
    d, b = run('lms', s, save=dict(players=3, rules=R_LMS, lim_idx=0))
    check(b['a']['lives'][:3] == [5, 5, 5], 'Last Man Standing: 5 lives each (%s)' % b['a']['lives'][:3])
    out = [l for l in b['b']['lives'][:3] if l <= 0]
    check(len(out) >= 2 and b['b']['result'] >= 1,
          'Last Man Standing ends when one player is left (lives %s, P%d wins)' % (b['b']['lives'][:3], b['b']['result']))

def t_six_button():
    """6-button X / Y / Z pick weapon groups (test ROM: everyone holds every weapon)"""
    s = Script()
    s.option('picodrive_input1', '6 button pad')
    to_menu(s)
    start_match(s); s.snap('a')
    s.tap(0, 'z', hold=4, gap=30); s.snap('z1')
    s.tap(0, 'z', hold=4, gap=30); s.snap('z2')
    s.tap(0, 'y', hold=4, gap=30); s.snap('y1')
    s.tap(0, 'x', hold=4, gap=30); s.snap('x1')
    d, b = run('six_button', s, rom='testarms')
    w = [b[k]['weapon'][0] for k in ('a', 'z1', 'z2', 'y1', 'x1')]
    heavy, auto, close = (W_GREN, W_ROCKET, W_RAIL, W_BFG), (W_RIFLE, W_MINIGUN, W_PLASMA), (W_PISTOL, W_SHOTGUN, W_SSG, W_FLAME)
    check(w[1] in heavy and w[2] in heavy and w[2] != w[1], 'Z cycles the heavy weapons (%s)' % w[1:3])
    check(w[3] in auto, 'Y picks an automatic weapon (%d)' % w[3])
    check(w[4] in close, 'X picks a close-range weapon (%d)' % w[4])

def t_campaign():
    """test ROM (player 1 wins at once): stages clear, progress is saved,
    and survives a power cycle"""
    s = Script()
    to_menu(s)
    s.snap('menu')
    start_match(s); s.wait(200); s.snap('res1')
    s.wait(80); s.tap(0, 'start'); s.wait(150); s.wait(200); s.snap('res2')
    s.wait(80); s.tap(0, 'c'); s.wait(60); s.snap('menu2')
    d, b = run('campaign', s, rom='testwin', save=dict(mode=1))
    check(b['menu']['mode'] == 1, 'campaign mode from the save')
    check(b['res1']['state'] == ST_RESULTS and b['res1']['level'] == 0 and b['res1']['campaign'] == 1,
          'stage 1 cleared (campaign %d)' % b['res1']['campaign'])
    check(b['res2']['level'] == 1 and b['res2']['campaign'] == 2, 'START plays stage 2 (level %d, campaign %d)' % (b['res2']['level'], b['res2']['campaign']))
    check(b['menu2']['state'] == ST_MENU, 'C returns to the menu')
    sram = os.path.join(d, 'sram.bin')
    sv = read_save(sram)
    check(sv['ok'] and sv['campaign'] == 2, 'progress saved to battery RAM (campaign %d)' % sv['campaign'])
    s = Script()
    s.wait(60); s.snap('boot')
    to_menu(s); s.snap('menu')
    d2, b2 = run('campaign_reboot', s, rom='testwin', sram=sram)
    check(b2['menu']['campaign'] == 2 and b2['menu']['stage'] == 2, 'after a power cycle the campaign resumes at stage 3 (%d)' % b2['menu']['stage'])

def t_pal():
    """50 Hz: 6 game ticks per 5 VBlanks keeps the 60 Hz speed"""
    sp = {}
    for reg in ('US', 'Europe'):
        s = Script()
        s.option('picodrive_region', reg)
        to_menu(s)
        start_match(s); s.snap('a')
        s.hold(0, 'up', 100); s.wait(100); s.snap('b')
        d, b = run('region_%s' % reg, s, save=dict(arena=2))
        hz = 50.0 if reg == 'Europe' else 60.0
        sp[reg] = moved(b['a'], b['b'], 0) / (100 / hz)
    r = sp['Europe'] / sp['US'] if sp['US'] else 0
    check(0.9 < r < 1.1, 'walking speed per second matches at 50 Hz and 60 Hz (ratio %.2f)' % r)

SCEN = {
    'boot': t_boot_and_play,
    'two': t_two_humans,
    'locked': t_locked,
    'four_team': t_four_teamplayer,
    'four_ea': t_four_eaway,
    'three': t_three_cpu,
    'bot': t_bot_fight,
    'styles': t_bot_styles,
    'match_end': t_match_end,
    'detail': t_detail,
    'rules': t_rules,
    'six': t_six_button,
    'campaign': t_campaign,
    'pal': t_pal,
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
