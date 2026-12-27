#!/usr/bin/env python3
"""Applies the finishing rules of recipes.py to the sounds already in factory.json (names, order and everything else stay).

    python3 tools/library/refinish.py <path to EchoformTests>

Changed sounds are rendered again: their level is matched to what it was, brightness and length are measured anew."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recipes import R, finish
from make_library import OUT, measure, write, DRUM

exe = os.path.abspath(sys.argv[1])
lib = json.load(open(OUT, encoding='utf-8'))['presets']
write('/tmp/before.json', lib); before = measure(exe, '/tmp/before.json')
nouns = {}
for r in R: nouns.setdefault(r['cat'], {}).setdefault(r['noun'], r)
changed = []
for i, p in enumerate(lib):
    n = max((x for x in nouns.get(p['c'], {}) if p['n'].endswith(' ' + x)), key=len, default=None)
    old = json.dumps(p['p'], sort_keys=True)
    db = finish(p['c'], n, p['t'], p['p'])
    if db: p['p']['synthLevel'] = round(min(18, p['p']['synthLevel'] + db), 1)
    if json.dumps(p['p'], sort_keys=True) != old and p['c'] in DRUM: changed.append(i)
for step in range(3):
    write('/tmp/after.json', [lib[i] for i in changed]); m = measure(exe, '/tmp/after.json')
    for j, i in enumerate(changed):
        p = lib[i]
        if step < 2: p['p']['synthLevel'] = round(max(-40, min(18, p['p']['synthLevel'] + min(before[i]['loud'] - m[j]['loud'], max(-1.5, before[i]['holdPeak']) - m[j]['holdPeak']))), 1)
        else: p['b'] = round(m[j]['centroid']); p['l'] = round(m[j]['length'], 2)
worst = sorted((m[j]['loud'] - before[i]['loud'], lib[i]['n'], m[j]['holdPeak']) for j, i in enumerate(changed))
print(len(changed), 'drums changed; level difference', worst[0], worst[-1]); print('highest peak', max(m[j]['holdPeak'] for j in range(len(changed))))
write(OUT, lib)
