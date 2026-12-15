#!/usr/bin/env python3
"""Frame-rate benchmark in headless PicoDrive.

For each view layout and detail level, start a match from a save, let player 1
walk and turn for 20 seconds, and report frames drawn per second (from the
g_beacon counters).  PicoDrive models neither the SH-2 caches nor SDRAM wait
states: read the figures as relative, not as real-hardware speeds.

  python3 tests/bench.py [arena ...]
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import run_tests as T

SECONDS = 20

def bench(name, save, join=(), option=None, arena=0, rom='main'):
    s = T.Script()
    if option:
        s.option(*option)
    T.to_menu(s)
    for p in join:
        s.tap(p, 'right')
    T.start_match(s)
    s.snap('a')
    # walk and turn: forward 2 s, turn right 1 s, repeat
    f0 = s.f
    while s.f < f0 + SECONDS * 60:
        s.hold(0, 'up', 120); s.wait(120)
        s.hold(0, 'right', 60); s.wait(60)
    s.snap('b')
    sv = dict(save, arena=arena, campaign=10)
    d, b = T.run('bench_%s_%s_a%d' % (rom, name, arena), s, save=sv, rom=rom)
    a, z = b['a'], b['b']
    fps = 60.0 * (z['frames_drawn'] - a['frames_drawn']) / (z['ticks'] - a['ticks'])
    return fps, z['nplayers'], z['vmode'], z['cw']

CASES = [
    ('1p_vs_cpu', dict(), (), None, 'Player 1 vs CPU (one 304-px view)'),
    ('2p_split', dict(), (1,), None, '2 humans (two 152-px views)'),
    ('3p', dict(players=3), (), None, '3 players (three views)'),
    ('4p', dict(players=4), (1, 2, 3), ('picodrive_input1', 'team player'), '4 players (four views)'),
]

if __name__ == '__main__':
    # the bench ROM (make bench) renders each frame 4 times per flip: its rate,
    # unlike the game's, is not rounded to 60 / 30 / 20 by the VBlank
    arenas = [int(a) for a in sys.argv[1:]] or [0, 1]
    print('%-36s %-5s %9s %9s %11s %11s' % ('layout', 'arena', 'game HIGH', 'game LOW', 'render HIGH', 'render LOW'))
    for arena in arenas:
        for key, save, join, opt, label in CASES:
            r = []
            for rom in ('main', 'bench'):
                for det in (0, 1):
                    fps, n, vm, cw = bench('%s_d%d' % (key, det), dict(save, detail=det), join, opt, arena, rom)
                    r.append(fps)
            print('%-36s %-5d %9.1f %9.1f %11.1f %11.1f' % (label, arena, r[0], r[1], r[2], r[3]))
