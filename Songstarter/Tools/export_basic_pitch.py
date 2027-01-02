"""Writes the weights of Spotify's Basic Pitch (Apache 2.0, ICASSP 2022 model) as one flat float32 file for Transcriber.cpp.
usage: export_basic_pitch.py nmp.onnx basicpitch.bin"""
import sys, numpy as np, onnx
from onnx import numpy_helper as nh
g = onnx.load(sys.argv[1]).graph
I = {t.name: nh.to_array(t) for t in g.initializer}
conv = [n for n in g.node if n.op_type == 'Conv']
def one(shape): return next(n for n in conv if I[n.input[1]].shape == shape)
neg = {n.input[0] for n in g.node if n.op_type == 'Neg'}
cq = [n for n in conv if I[n.input[1]].shape == (36, 1, 1, 256)]
re = next(n for n in cq if n.output[0] not in neg); im = next(n for n in cq if n.output[0] in neg)
assert all(abs(I[n.input[2]]).max() == 0 for n in cq)
parts = [I[re.input[1]], I[im.input[1]], I[one((1, 1, 1, 256)).input[1]]]
parts.append(next(I[x] for n in g.node if n.op_type == 'Mul' for x in n.input if x in I and I[x].shape == (309, 1, 1)))
parts.append(np.array([next(I[x] for x in n.input if x in I).ravel()[0] for n in g.node if n.op_type in ('Mul', 'Add') and 'FusedBatchNorm' in n.output[0]], 'f4'))
for s in [(8, 8, 3, 39), (1, 8, 5, 5), (32, 1, 7, 7), (1, 32, 7, 3), (32, 8, 5, 5), (1, 33, 3, 3)]:
    n = one(s); parts += [I[n.input[1]], I[n.input[2]]]
for p in parts: print(p.shape)
np.concatenate([p.astype('<f4').ravel() for p in parts]).tofile(sys.argv[2])
