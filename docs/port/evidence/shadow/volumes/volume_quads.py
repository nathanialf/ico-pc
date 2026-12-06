#!/usr/bin/env python3
"""volume_quads.py <dir>: of the side quads left in the last replay's strips (volume_account.c's
inputs; prism triangles 0-1, 3-4 and 6-7 with four distinct corners), how many share their four
corners with an opposite-signed quad of another strip or of the same strip."""
# side quads (prism triangles 0-1, 3-4, 6-7) left after the pairs' cut, matched by their four corners across strips
d = open(sys.argv[1] + '/strips.bin', 'rb').read()
pos = 0; recs = []; ends = []
while pos + 4 <= len(d):
    m, = struct.unpack_from('<I', d, pos)
    if m == 0x454E4421: ends.append(len(recs)); pos += 4; continue
    h = struct.unpack_from('<10I', d, pos); n = h[1] + h[2]
    vs = [struct.unpack_from('<HHI4Bff', d, pos + 44 + 20 * i) for i in range(n)]
    recs.append((h, vs)); pos += 44 + 20 * n
recs = recs[ends[-2]:ends[-1]]
quads = collections.defaultdict(list)
for si, (h, vs) in enumerate(recs):
    tris = {}
    for t in range(len(vs) // 3):
        q = vs[t*3:t*3+3]; tag = q[0][3] | q[0][4] << 8 | q[0][5] << 16
        sign = 1 if t * 3 < h[1] else -1
        tris[tag] = (sign, [(v[0], v[1], v[2]) for v in q])
    for tag, (sg, c) in tris.items():
        k = (tag - 1) % 8
        if k in (0, 3, 6) and tag + 1 in tris and tris[tag + 1][0] == sg:
            corners = frozenset(c + tris[tag + 1][1])
            if len(corners) == 4:
                quads[corners].append((si, sg))
cross = same = 0
for k, l in quads.items():
    s = [x for x in l]
    if any(a[1] != b[1] and a[0] != b[0] for a in s for b in s): cross += 1
    if any(a[1] != b[1] and a[0] == b[0] for a in s for b in s): same += 1
print('side quads left', sum(len(l) for l in quads.values()), 'matched across strips', cross, 'within a strip', same)
