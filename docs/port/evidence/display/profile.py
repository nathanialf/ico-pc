"""The column profile (high-passed, rows y0..y1) printed as text, and the
period by a fine search: for a trial period T (0.05 px steps), the profile
folded at T, the fold's variance (a comb gives a large variance at its
period). usage: profile.py PNG y0 y1 x0 x1 [print]"""
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('L'); W, H = im.size; px = im.load()
y0, y1, x0, x1 = map(int, sys.argv[2:6])
p = [0.0] * W
for y in range(y0, y1):
    row = [px[x, y] for x in range(W)]
    pre = [0]
    for v in row: pre.append(pre[-1] + v)
    for i in range(W):
        a, b = max(0, i - 8), min(W, i + 9)
        p[i] += row[i] - (pre[b] - pre[a]) / (b - a)
p = [v / (y1 - y0) for v in p][x0:x1]
if len(sys.argv) > 6:
    for i in range(0, len(p)):
        print('%5d %+6.2f %s' % (x0 + i, p[i], '#' * int(max(0, -p[i]) * 10)))
res = []
T = 4.0
while T < 70:
    nb = max(4, int(T))
    s = [0.0] * nb; c = [0] * nb
    for i, v in enumerate(p):
        k = int(((i % T) / T) * nb) % nb
        s[k] += v; c[k] += 1
    m = [s[k] / c[k] for k in range(nb) if c[k]]
    mu = sum(m) / len(m)
    res.append((sum((v - mu) ** 2 for v in m) / len(m), T))
    T += 0.05
res.sort(reverse=True)
print('best periods (fold variance, T px):', ', '.join('%.3f/%.2f' % r for r in res[:12]))
