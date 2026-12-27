#!/usr/bin/env python3
"""Judges the measurements of ECHOFORM_LIBQA (Tests/LibraryQa.inc): one line per objection.

    python3 tools/library/check_library.py <EchoformTests> <factory.json | preset folder> [work dir] [--judge-only] [--drop]
--judge-only reads the measurements already in the work dir. --drop removes every sound with an objection from factory.json.
Exit code 1 when a sound has an objection. Writes findings.tsv into the work dir.
"""
import collections, json, os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

DRUM = {'Kick', 'Snare', 'Clap', 'Hi-Hat', 'Becken', 'Percussion'}
FREE = {'FX', 'Riser & Impact', 'Atmosphäre'}               # no fixed pitch, may swell
LONG = FREE | {'Pad', 'Strings', 'Stimmen & Chor', 'Rhythmisch'}
BUILT = {'Riser & Impact'}

def judge(cat, m):
    """list of (kind, text) objections to one sound"""
    o = []
    add = lambda k, t: o.append((k, t))
    if m.get('loadfail'): return [('load', 'does not load')]
    if max(m['pk'], m['hard'], m['rep']) > 50: return [('nan', 'not finite')]
    if m['pk'] > -0.3: add('clip', f"clips while held {m['pk']:.1f} dB")
    if m['hard'] > -0.3: add('clip', f"clips at full velocity {m['hard']:.1f} dB")
    if m.get('chord', -99) > 0: add('chord', f"chord clips {m['chord']:.1f} dB")
    if m['rep'] > 0: add('repeat', f"fast repeats clip {m['rep']:.1f} dB")
    if m['off'] > 12: add('click', f"click on release +{m['off']:.0f} dB")
    if m['stOff'] > 12: add('click', f"click on short release +{m['stOff']:.0f} dB")
    if m['repOff'] > 14: add('click', f"click in repeats +{m['repOff']:.0f} dB")
    if m['dc'] > -46: add('dc', f"DC offset {m['dc']:.0f} dB")
    held = [m[f'h{i}'] for i in range(8)]
    if cat not in LONG and max(held[2:]) > held[0] + 5: add('swell', f"grows while held +{max(held[2:]) - held[0]:.1f} dB")
    if cat in LONG - BUILT and max(held[4:]) > max(held[:3]) + 7: add('swell', f"grows while held +{max(held[4:]) - max(held[:3]):.1f} dB")
    if m['tail'] > -45: add('tail', f"still sounding 4.5 s after release {m['tail']:.0f} dB")
    # Bells and stabs contain several pitches and a Reese beats by design; below E1 the pitch detector itself is unsure.
    if cat not in FREE | DRUM | {'Glocken', 'Brass & Stab', 'Reese'}:
        for d in (-24, -12, 12, 24):
            if m['note'] + d < 40: continue
            c = m.get(f'c{d}')
            if c is None: continue
            e = (c + 50) % 100 - 50
            if abs(e) > 30: add('tune', f"{d:+d} st: {e:+.0f} ct off")
    # a sample is transposed exactly, and a recorded phrase has the dynamics it was played with
    if m.get('smp'): o = [x for x in o if x[0] != 'tune']
    if m.get('rec'): return [x for x in o if x[0] != 'swell'] + [('clip', f"{d:+d} st clips") for d in (-24, -12, 12, 24) if m.get(f'p{d}', -99) > -0.3]
    lim = {-24: 22, -12: 15, 12: 15, 24: 22}
    for d, l in lim.items():
        v = m.get(f'k{d}')
        if v is None: continue
        if v < m['k0'] - l: add('thin', f"{d:+d} st is {m['k0'] - v:.0f} dB quieter")
        if v > m['k0'] + 9: add('loudkey', f"{d:+d} st is {v - m['k0']:.0f} dB louder")
        if m[f'p{d}'] > -0.3: add('clip', f"{d:+d} st clips {m[f'p{d}']:.1f} dB")
    if m['soft'] < m['k0'] - 22: add('velocity', f"soft stroke {m['k0'] - m['soft']:.0f} dB quieter")
    if cat not in LONG and m['st'] < m['k0'] - 24: add('slow', 'short note barely audible')
    return o

def read(path):
    rows = []
    for l in open(path, encoding='utf-8'):
        c = l.rstrip('\n').split('\t')
        rows.append((int(c[0]), c[1], c[2], {k: float(v) for k, v in (x.split('=') for x in c[3:])}))
    return rows

def main():
    exe, src = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); work = sys.argv[3] if len(sys.argv) > 3 and not sys.argv[3].startswith('--') else '/tmp/cell-library-qa'
    os.makedirs(work, exist_ok=True); n = os.cpu_count()
    if '--judge-only' not in sys.argv:
        def run(i):
            with open(f'{work}/{i}.tsv', 'w') as f: subprocess.run([exe], env=dict(os.environ, ECHOFORM_LIBQA=src, ECHOFORM_LIBSHARD=f'{i}/{n}'), stdout=f, check=True)
        with ThreadPoolExecutor(n) as ex: list(ex.map(run, range(n)))
    rows = sorted(r for i in range(n) for r in read(f'{work}/{i}.tsv'))
    out, kinds = [], collections.Counter()
    for i, name, cat, m in rows:
        for k, t in judge(cat, m): out.append(f'{i}\t{cat}\t{name}\t{k}\t{t}'); kinds[k] += 1
    open(f'{work}/findings.tsv', 'w', encoding='utf-8').write('\n'.join(out) + '\n')
    bad = len({x.split(chr(9))[0] for x in out})
    print(f"{len(rows)} sounds played, {bad} with objections: " + ', '.join(f'{k} {v}' for k, v in kinds.most_common()))
    if out and '--drop' in sys.argv and src.endswith('.json'):
        d = json.load(open(src, encoding='utf-8')); gone = {(x.split('\t')[2], x.split('\t')[1]) for x in out}
        d['presets'] = [p for p in d['presets'] if (p['n'], p['c']) not in gone]
        with open(src, 'w', encoding='utf-8') as f:       # one sound per line, like make_library.py
            f.write('{"version":1,"presets":[\n' + ',\n'.join(json.dumps(p, ensure_ascii=False, separators=(',', ':')) for p in d['presets']) + '\n]}\n')
        print(f"{len(d['presets'])} sounds left in {os.path.basename(src)}")
    return 1 if out else 0

if __name__ == '__main__': sys.exit(main())
