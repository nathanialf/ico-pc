"""Are the lines screen-vertical? Column high-pass profiles of row bands,
cross-correlated window by window: the shift (px) that best aligns band k's
profile with the band before. usage: slant.py PNG"""
import sys
from PIL import Image
im = Image.open(sys.argv[1]).convert('L'); W, H = im.size; px = im.load()
def prof(y0, y1):
    p = [0.0] * W
    for y in range(y0, y1):
        row = [px[x, y] for x in range(W)]
        pre = [0]
        for v in row: pre.append(pre[-1] + v)
        for i in range(W):
            a, b = max(0, i - 8), min(W, i + 9)
            p[i] += row[i] - (pre[b] - pre[a]) / (b - a)
    return [v / (y1 - y0) for v in p]
bands = [(y, y + 60) for y in range(int(sys.argv[2]) if len(sys.argv) > 2 else 100, int(sys.argv[3]) if len(sys.argv) > 3 else 700, 60)]
P = [prof(a, b) for a, b in bands]
for x0 in range(0, W - 160, 160):
    out = []
    for k in range(1, len(P)):
        best = None
        for s in range(-6, 7):
            c = sum(P[k][x] * P[k - 1][x + s] for x in range(x0 + 8, x0 + 152))
            if best is None or c > best[0]: best = (c, s)
        n0 = sum(P[k][x] ** 2 for x in range(x0 + 8, x0 + 152)) ** .5
        n1 = sum(P[k - 1][x] ** 2 for x in range(x0 + 8, x0 + 152)) ** .5
        out.append('%+d(%.2f)' % (best[1], best[0] / (n0 * n1 + 1e-9)))
    print('x %4d..%4d: ' % (x0, x0 + 160) + ' '.join(out))
