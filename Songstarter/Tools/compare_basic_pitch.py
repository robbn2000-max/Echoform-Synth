"""Checks Transcriber::runWindow against the original network. usage: compare_basic_pitch.py nmp.onnx CoreTests"""
import sys, subprocess, numpy as np, onnxruntime as ort
t = np.arange(43844) / 22050; x = sum(np.sin(2 * np.pi * f * t * k) / k * np.exp(-((t * 2) % 1) * 3) for f in (110, 164.8, 277.2) for k in (1, 2, 3, 4)).astype('f4') * .2 + np.random.default_rng(1).normal(0, .01, 43844).astype('f4')
x.tofile('/tmp/bp_in.f32'); print(subprocess.run([sys.argv[2], 'run', 'window', '/tmp/bp_in.f32', '/tmp/bp_out.f32'], capture_output=True, text=True).stdout)
o = np.fromfile('/tmp/bp_out.f32', 'f4'); n, on, c = o[:172 * 88], o[172 * 88:2 * 172 * 88], o[2 * 172 * 88:]
s = ort.InferenceSession(sys.argv[1]); c0, n0, on0 = s.run(['StatefulPartitionedCall:0', 'StatefulPartitionedCall:1', 'StatefulPartitionedCall:2'], {'serving_default_input_2:0': x[None, :, None]})
for name, a, b in (('note', n, n0), ('onset', on, on0), ('contour', c, c0)): print(name, 'max error', np.abs(a - b.ravel()).max(), 'range', b.min(), b.max())
