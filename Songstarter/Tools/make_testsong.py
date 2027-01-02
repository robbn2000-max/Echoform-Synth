"""Songs for SongRender (CELL plays them): material with known notes, tempo, key and stems. usage: make_testsong.py outDir"""
import json, sys, random
out = sys.argv[1]; random.seed(3)
def grid(pat, note, g=.25, vel=.9, ln=.2): return [[i * g + 16 * b, ln, note, vel if c == 'x' else vel * .55] for b in range(2) for i, c in enumerate(pat) if c != '.']
def chords(seq, ln=3.8, vel=.7): return [[4 * i + 16 * b, ln, p, vel] for b in range(2) for i, c in enumerate(seq) for p in c]
def line(seq, vel=.8): return [[s + 16 * b, l, p, vel] for b in range(2) for s, l, p in seq]
K = 'x......o..x.....' + 'x..x......x....o' ; S = '....x.......x...' * 2; H = 'x.o.x.o.x.o.x.oo' * 2
def t(name, preset, notes, db=-6, pan=0): return dict(name=name, preset=preset, notes=notes, db=db, pan=pan, category='')
boom = dict(tempo=90, beats=32, tracks=[
  t('Kick', 'Graffiti Kick', grid(K * 2, 36), -4), t('Snare', 'Räuber Snare', grid(S * 2, 38), -5), t('Hat', 'Hochhaus Hat', grid(H * 2, 42, vel=.7), -12, .15),
  t('Bass', 'Nachtbus Subbass', line([(0, 1.4, 33), (1.75, .7, 33), (2.5, 1, 36), (4, 1.4, 29), (6.5, 1, 33), (8, 1.4, 31), (9.75, .7, 31), (10.5, 1, 35), (12, 1.4, 28), (14.5, 1, 32)]), -6),
  t('Keys', 'Tonkrug E-Piano', chords([(57, 60, 64, 67), (53, 57, 60, 64), (55, 59, 62), (52, 56, 59, 62)]), -9, -.2),
  t('Strings', 'Mondlicht Streicher', chords([(69, 72), (69, 65), (67, 71), (68, 71)], 4, .6), -14, .2),
  t('Lead', 'Frequenz Pluck', line([(0, .5, 76), (.75, .5, 74), (1.5, 1, 72), (3, .5, 69), (4, .5, 77), (4.75, .5, 76), (5.5, 1, 72), (8, .5, 74), (8.75, .5, 71), (9.5, 1, 67), (12, .5, 76), (12.75, .5, 74), (13.5, 1.2, 71)]), -10, .1)])
json.dump(boom, open(out + '/boombap.json', 'w'))
