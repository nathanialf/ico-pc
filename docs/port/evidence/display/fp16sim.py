"""fp16 model: u = (i + 0.5) / W rounded to half precision (struct 'e'); the
error in pixels e_i = (half(u) - u) * W; for each octave of u, the period of
e's pattern (the autocorrelation's first peak), in display px and in the
1920-wide capture's px (x 0.75 of 2560). usage: fp16sim.py W [Wcap]"""
import struct, sys
W = int(sys.argv[1]); scale = 1920.0 / W
h = lambda v: struct.unpack('<e', struct.pack('<e', v))[0]
e = [(h((i + 0.5) / W) - (i + 0.5) / W) * W for i in range(W)]
bounds = [0.0, 1/32, 1/16, 1/8, 1/4, 1/2, 1.0]
for a, b in zip(bounds, bounds[1:]):
    i0, i1 = int(a * W) + 2, int(b * W) - 2
    q = e[i0:i1]; n = len(q)
    if n < 20: continue
    m = sum(q) / n; q = [v - m for v in q]; var = sum(v * v for v in q) / n + 1e-18
    ac = [sum(q[i] * q[i + L] for i in range(n - L)) / ((n - L) * var) for L in range(min(200, n // 2))]
    pk = [L for L in range(2, len(ac) - 1) if ac[L] > ac[L - 1] and ac[L] >= ac[L + 1] and ac[L] > 0.5]
    print('u %.4f..%.4f: err range %.3f..%.3f px; periods (px here / capture px) %s' % (a, b, min(e[i0:i1]), max(e[i0:i1]),
          ' '.join('%d/%.1f' % (L, L * scale) for L in pk[:4])))
