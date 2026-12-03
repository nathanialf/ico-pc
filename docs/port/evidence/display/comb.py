"""Column comb measure (issue 203): rows 80-700 of a 1080-high picture (scaled
to the picture's height), luma, each row high-passed by subtracting a 17-px
box mean (scaled to the width / 1920), the columns averaged over the rows,
then the normalised autocorrelation of that column profile at lags 2..140
(scaled). Prints the profile's std (8-bit levels), the top peaks with their
lag in GS texels (frame width GS / picture width), and the comb score: the
mean autocorrelation at lags within 1 px of k * 8 GS texels (k=1..5) minus
the mean at the other lags.
usage: python3 -I comb.py PNG [gsWidth=688] [x0 x1 as fractions]"""
import sys
from PIL import Image
p = sys.argv[1]
gsw = float(sys.argv[2]) if len(sys.argv) > 2 else 688.0
fx0 = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0
fx1 = float(sys.argv[4]) if len(sys.argv) > 4 else 1.0
im = Image.open(p).convert('L')
W, H = im.size
px = im.load()
s = W / 1920.0
r0, r1 = int(80 * H / 1080), int(700 * H / 1080)
x0, x1 = int(fx0 * W), int(fx1 * W)
half = int(round(8 * s))
n = x1 - x0
prof = [0.0] * n
for y in range(r0, r1):
    row = [px[x, y] for x in range(x0, x1)]
    pre = [0]
    for v in row:
        pre.append(pre[-1] + v)
    for i in range(n):
        a, b = max(0, i - half), min(n, i + half + 1)
        prof[i] += row[i] - (pre[b] - pre[a]) / (b - a)
rows = r1 - r0
prof = [v / rows for v in prof]
m = sum(prof) / n
prof = [v - m for v in prof]
var = sum(v * v for v in prof) / n
std = var ** 0.5
lmax = int(round(140 * s))
ac = {}
for L in range(2, lmax + 1):
    ac[L] = sum(prof[i] * prof[i + L] for i in range(n - L)) / ((n - L) * var) if var > 0 else 0.0
pxt = W / gsw  # picture px a GS texel
peaks = [L for L in range(3, lmax) if ac[L] > ac[L - 1] and ac[L] >= ac[L + 1] and ac[L] > 0.05]
peaks.sort(key=lambda L: -ac[L])
on = [L for L in ac if any(abs(L - k * 8 * pxt) <= 1.0 for k in range(1, 6))]
off = [L for L in ac if L not in on and L > 4]
score = sum(ac[L] for L in on) / max(1, len(on)) - sum(ac[L] for L in off) / max(1, len(off))
print('%s %dx%d cols %d..%d: column high-pass std %.3f levels; 8 GS texels = %.1f px; comb score %.3f' % (p.split('/')[-1], W, H, x0, x1, std, 8 * pxt, score))
print('  peaks (lag px / GS texels / r): ' + ', '.join('%d/%.1f/%.2f' % (L, L / pxt, ac[L]) for L in sorted(peaks[:8])))
