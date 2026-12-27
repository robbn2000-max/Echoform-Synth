#!/usr/bin/env python3
"""Builds Resources/Library/factory.json from recipes.py.

    python3 tools/library/make_library.py <path to EchoformTests> [work dir]

1. draw candidates from every recipe (more than needed, evenly spread over its ranges)
2. render each one through the plug-in and measure it (Tests/LibraryCheck.inc)
3. set the level, render again, drop broken / silent / swelling / out-of-tune sounds
4. keep the candidates that differ most from each other, name them, write the library
"""
import json, math, os, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import R, L, finish
from names import WORDS, CLUSTER
from taxonomy import place, WORLDS, CLASSICS

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
OUT = os.path.join(ROOT, 'Resources', 'Library', 'factory.json')
OVERSAMPLE = 1.7
PRIMES = [2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79]

# loudness target (loudest 50 ms, dB) and highest peak at full velocity (dB) per category
DRUM = {'Kick', 'Snare', 'Clap', 'Hi-Hat', 'Becken', 'Percussion'}
LOUD = {'Kick': -11, 'Snare': -13, 'Clap': -14, 'Hi-Hat': -20, 'Becken': -20, 'Percussion': -15, '808': -11, 'Bass': -13, 'Reese': -13,
        'Lead': -16, 'Pluck': -17, 'Keys': -18, 'Glocken': -18, 'Pad': -21, 'Strings': -20, 'Stimmen & Chor': -20, 'Orgel': -19, 'Gitarre': -17, 'Brass & Stab': -17, 'Rhythmisch': -18,
        'FX': -16, 'Riser & Impact': -14, 'Atmosphäre': -21}
PEAK = {'Kick': -3, 'Snare': -3.5, 'Clap': -3.5, '808': -3, 'Bass': -4, 'Reese': -4, 'Riser & Impact': -4, 'Percussion': -4, 'FX': -4.5, 'Hi-Hat': -5, 'Becken': -5}
TONAL = {'808', 'Bass', 'Reese', 'Lead', 'Pluck', 'Keys', 'Pad', 'Strings', 'Orgel', 'Gitarre'}

def halton(i, b):
    f, r = 1.0, 0.0
    while i > 0:
        f /= b; r += f * (i % b); i //= b
    return r

def draw(rec, ri, i):
    p, d = {}, 0
    for k, v in rec['p'].items():
        if isinstance(v, tuple) and v and v[0] == 'mul': continue
        if isinstance(v, (tuple, list)):
            seed = zlib.crc32(f"{ri}{k}".encode()) / 2**32
            u = (halton(i + 1, PRIMES[d % len(PRIMES)]) + seed) % 1.0; d += 1
            if isinstance(v, L): x = v[0] * (v[1] / v[0]) ** u
            elif isinstance(v, tuple): x = v[0] + (v[1] - v[0]) * u
            else: x = v[min(len(v) - 1, int(u * len(v)))]
        else: x = v
        p[k] = x
    for k, v in rec['p'].items():
        if isinstance(v, tuple) and v and v[0] == 'mul': p[k] = p[v[1]] * v[2]
    return {k: (float(f'{x:.4g}') if isinstance(x, float) else x) for k, x in p.items()}

def write(path, items):
    with open(path, 'w', encoding='utf-8') as f:
        f.write('{"version":1,"presets":[\n' + ',\n'.join(json.dumps(x, ensure_ascii=False, separators=(',', ':')) for x in items) + '\n]}\n')

def measure(exe, path, n=os.cpu_count()):
    def run(i):
        env = dict(os.environ, ECHOFORM_LIBCHECK=path, ECHOFORM_LIBSHARD=f'{i}/{n}')
        return subprocess.run([exe], env=env, capture_output=True, text=True).stdout
    rows = {}
    with ThreadPoolExecutor(n) as ex:
        for out in ex.map(run, range(n)):
            for l in out.splitlines():
                c = l.split('\t')
                if len(c) < 14: raise RuntimeError(l)
                rows[int(c[0])] = dict(zip(['finite', 'peak', 'loud', 'holdRms', 'holdPeak', 'length', 'centroid', 'side', 'cents', 'tail'], map(float, c[3:13])),
                                       feat=np.array([float(x) for x in c[13].strip(',').split(',')]))
    return rows

def shape(f):
    """level-independent fingerprint: spectrum over time relative to the loudest cell"""
    return np.maximum(f - f.max(), -60)

def main():
    """--only GENRE: make just the sounds of one genre and append them; everything else in the library stays as it is"""
    only = sys.argv[sys.argv.index('--only') + 1] if '--only' in sys.argv else None
    exe = os.path.abspath(sys.argv[1]); work = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith('--') else '/tmp/cell-library'
    os.makedirs(work, exist_ok=True)
    kept = [p for p in json.load(open(OUT, encoding='utf-8'))['presets'] if only not in p['g'].split('|')] if only else []
    if only: R[:] = [r for r in R if only in r['genres']]
    cand = []
    for ri, r in enumerate(R):
        w, s = place(r['noun'], r['genres'])
        for i in range(math.ceil(r['n'] * OVERSAMPLE)):
            p = draw(r, ri, i); p.setdefault('synthLevel', -14.0); finish(r['cat'], r['noun'], r['tags'], p)
            cand.append(dict(ri=ri, j=dict(n=f"{r['noun']} {ri}-{i}", c=r['cat'], g='|'.join(r['genres']), w=w, s=s, t=r['tags'], k=r['note'], h=r['hold'], b=0, l=0, p=p)))
    raw = os.path.join(work, 'raw.json')
    log = []
    for step in range(3):
        write(raw, [c['j'] for c in cand]); m = measure(exe, raw)
        for i, c in enumerate(cand):
            c['m'] = x = m[i]; cat = c['j']['c']
            if step == 2 or not x['finite']: continue
            # behind an amplifier the level of the string decides how much it distorts, so the amplifier's own output is set
            knob, lo, hi = ('drvLevel', -24, 12) if c['j']['p'].get('drvOn') else ('synthLevel', -40, 18)
            gain = min(LOUD[cat] - x['loud'], PEAK.get(cat, -9) - max(x['peak'], x['holdPeak']))
            c['j']['p'][knob] = round(max(lo, min(hi, c['j']['p'].get(knob, 0) + gain)), 1)
    chosen = []
    for ri, r in enumerate(R):
        ok = []
        for c in [c for c in cand if c['ri'] == ri]:
            x, why = c['m'], None
            if not x['finite']: why = 'not finite'
            elif x['loud'] < LOUD[r['cat']] - (14 if r['cat'] in DRUM else 9): why = f"too quiet {x['loud']:.1f}"
            elif x['holdPeak'] > -0.5: why = f"clips {x['holdPeak']:.1f}"
            elif x['holdPeak'] > x['peak'] + 6 and r['cat'] not in ('Pad', 'Riser & Impact', 'Atmosphäre', 'Strings', 'Stimmen & Chor', 'Rhythmisch', 'FX'): why = 'swells while held'
            elif r['cat'] in TONAL and x['cents'] < 9000 and 'oscBSemi' in c['j']['p'] and not (c['j']['p'].get('drvOn') and c['j']['p'].get('oscMix', 0) > .3):
                e = x['cents'] % 100; e = min(e, 100 - e)
                if e > 28: why = f"out of tune {x['cents']:.0f} ct"
            if why: log.append(f"{r['cat']}\t{c['j']['n']}\t{why}")
            else: ok.append(c)
        # farthest-point selection against everything already chosen in this category
        base = [shape(c['m']['feat']) for c in chosen if c['j']['c'] == r['cat']]
        picked = []
        while ok and len(picked) < r['n']:
            ref = base + [shape(c['m']['feat']) for c in picked]
            d = [min((float(np.sqrt(np.mean((shape(c['m']['feat']) - q) ** 2))) for q in ref), default=99) for c in ok]
            b = int(np.argmax(d))
            if d[b] < 2.0: log.append(f"{r['cat']}\t{r['noun']} {ri}\t{len(ok)} variants too similar ({d[b]:.1f} dB)"); break
            picked.append(ok.pop(b))
        chosen += picked
    # names: one evocative word per sound, never twice for the same kind of sound
    used, out = {}, []
    for c in chosen:
        r = R[c['ri']]; pool = WORDS[CLUSTER[r['genres'][0]]] ; key = r['noun']
        rest = [w for w in pool if w not in used.setdefault(key, set())] or [w for ws in WORDS.values() for w in ws if w not in used[key]]
        w = rest[zlib.crc32((c['j']['n']).encode()) % len(rest)]; used[key].add(w)
        c['j']['n'] = f'{w} {key}'
        c['j']['b'] = round(c['m']['centroid']); c['j']['l'] = round(c['m']['length'], 2)
        out.append(c['j'])
    out = kept + out
    write(OUT, out)
    open(os.path.join(work, 'log.tsv'), 'w').write('\n'.join(log))
    print(f"{len(cand)} candidates, {len(out)} presets, {len(log)} log entries -> {OUT}")
    for title, key, names in (('Klangwelten', 'w', WORLDS), ('Klassisch', 's', CLASSICS)):
        print(title + ': ' + ', '.join(f"{x} {sum(x in p[key].split('|') for p in out)}" for x in names))
    for cat in dict.fromkeys(r['cat'] for r in R):
        s = [c for c in chosen if c['j']['c'] == cat]
        print(f"{cat:16s} {len(s):4d}  loud {np.median([c['m']['loud'] for c in s]):6.1f}  spread {np.ptp([c['m']['loud'] for c in s]):5.1f}  max peak {max(c['m']['holdPeak'] for c in s):5.1f}")

if __name__ == '__main__': main()
