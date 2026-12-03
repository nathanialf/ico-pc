# PACE4: rc11's stage-6 load (the v0.9.8-rc11 test log (not in the repo): ico-pc.log
# :636-:804) as per-picture sequences.  The 10 s blocks' means: reads about
# 9.5-10.5 ms (interp 3.3-4.0, wait 0.6-0.9, acquire 0.1, upload 0.8-1.0,
# walk 3.7-4.3), the submit thread 7.4-8.6 ms a picture, GPU spans 24-26 ms,
# the step 4.8-5.3 ms over both kinds (the closing step about 9, the step
# between about 1), the slow step lines 8.0-10.7 ms with 14.4 and 15.3 ms
# among them; the recent maxima the clause planned by: reads 10.2-17.7 ms,
# interp 5.0-8.7 ms, the submit thread 8.0-12.6 ms, the closing step
# 9.9-12.0 ms.
MS = 1000000
# the pictures: 61 of them (a prime against the frame's two pictures and
# the closing step's 16 frames), pseudo-random (seeds.py table(1): an LCG,
# three uniforms summed, the mean taken off, scaled to a deviation of 1),
# in tenths of a ms as pace_loop_test.c keeps them
import math


def _table(seed, n=61):
    x = seed
    z = []
    for i in range(n):
        s = 0
        for _ in range(3):
            x = (x * 1103515245 + 12345) & 0x7fffffff
            s += x >> 15
        z.append(s / 65536.0 - 1.5)
    m = sum(z) / n
    z = [v - m for v in z]
    sd = math.sqrt(sum(v * v for v in z) / n)
    return [v / sd for v in z]


_Z = _table(1)
# reads: mean 10 ms, deviation 2.5 ms
READS_T = [100 + int(round(v * 25)) for v in _Z]
READS = [t * MS // 10 for t in READS_T]
# the interpolation: 3.6 ms and 0.6 of the reads' deviation
INTERP = [36 * MS // 10 + (r - 10 * MS) * 6 // 10 for r in READS]
# the submit thread's job: 8 ms, another picture's deviation times 1.5 ms
REST_T = [80 + int(round(_Z[(i + 23) % 61] * 15)) for i in range(61)]
REST = [t * MS // 10 for t in REST_T]
# the closing step: mean 9 ms (the slow step lines' 8.0-10.7, 14.4)
W = [x * MS // 10 for x in (85, 93, 78, 98, 84, 93, 75, 98, 80, 83, 93, 144, 84, 82, 76, 94)]
# the step between: mean 1 ms
F = [x * MS // 10 for x in (6, 14, 8, 12)]


def stats(v):
    m = sum(v) / len(v)
    return m / 1e6, (sum((x - m) ** 2 for x in v) / len(v)) ** 0.5 / 1e6, max(v) / 1e6


if __name__ == '__main__':
    for n, v in (('reads', READS), ('interp', INTERP), ('submit', REST), ('closing', W), ('between', F)):
        m, d, x = stats(v)
        print(f'{n:8s} mean {m:.2f} ms, deviation {d:.2f} ms, longest {x:.2f} ms: ' + ' '.join(f'{y / 1e6:.4g}' for y in v))
    print('C tables (tenths of a ms): reads', ', '.join(map(str, READS_T)))
    print('                            submit', ', '.join(map(str, REST_T)))
