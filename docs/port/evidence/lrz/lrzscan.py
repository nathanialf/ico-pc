#!/usr/bin/env python3
"""lrzscan.py MODMAP NTRACE NDTRACE [-v]: list 0's pass (lists 0-2 + list 3's volumes) of the last
scene submit, draw by draw, under turnip's LRZ rules for an a640 (a6xx_gen2: no GPU direction
tracking, no LRZ feedback, no LRZ fast clear), Mesa d2ae4da1 src/freedreno/vulkan/tu_lrz.cc
tu6_calculate_lrz_state. Per draw: entry, discard (by entry name), zt/zop/zw, colour mask, blend,
stencil test, rasterised (NDTRACE: no depth test) and shaded (NTRACE) fragments; the LRZ verdict
(test on, write on) and the pass's break points (rp-wide LRZ write off, LRZ invalid) with the
rasterised fragments from each break to the pass's end."""
import sys
mm = {}
for l in open(sys.argv[1]):
    h, w, n = l.split('\t'); mm[h] = n.strip()

def scene(path):
    subs = []; cur = None
    for l in open(path):
        t = l.split()
        if not t: continue
        if t[0] == 'S': cur = []; subs.append(cur)
        elif cur is not None and t[0] in ('R', 'D'): cur.append(t)
    sc = [s for s in subs if sum(1 for x in s if x[0] == 'R') > 2][-1]
    out = []; inl0 = False; rline = None
    for t in sc:
        if t[0] == 'R':
            inl0 = (' d I' in ' '.join(t)) and rline is None
            if rline is not None and not inl0: break
            if inl0: rline = ' '.join(t)
        elif t[0] == 'D' and inl0:
            f = dict(zip(t[8::2], t[9::2]))
            out.append(dict(fs=mm.get(t[1], t[1]), vs=mm.get(t[3], t[3]), shaded=int(t[7]),
                            occ=int(f['occ']), zw=int(f['zw']), zt=int(f['zt']), zop=int(f['zop']),
                            cw=int(f['cw']), bl=int(f['bl']), st=int(f['st'])))
    return rline, out

ZOP = {0: 'NEVER', 1: 'LESS', 2: 'EQUAL', 3: 'LEQUAL', 4: 'GREATER', 5: 'NOTEQUAL', 6: 'GEQUAL', 7: 'ALWAYS'}
def discards(fs):
    # vu_prelit.hlsl / common.hlsli ICO_VU_LEAN: only the nd (no-discard) lean entries are
    # discard-free; date_clear_ps is empty (SHADOWVOL: no output, no discard)
    if fs.startswith('date_clear_ps'): return False
    if '_nd_' in fs or fs.endswith('_nd_ps'): return False
    return True

rl, n = scene(sys.argv[2])
_, nd = scene(sys.argv[3])
if len(n) != len(nd):
    print('nd not aligned', len(n), len(nd)); sys.exit(1)
verbose = '-v' in sys.argv
print('pass:', rl)
valid = True; wr_off = None; inval = None; prev_dir = None; color_z = False
rows = []
for i, (d, e) in enumerate(zip(n, nd)):
    rast = e['shaded'] if not d['fs'].startswith('date_clear_ps') else e['occ']
    kill = discards(d['fs'])
    blend_bad = d['bl'] or (d['cw'] not in (15,)) and d['cw'] != 0
    no_color = d['cw'] == 0
    test = valid and d['zt'] == 1
    write = test and d['zw'] == 1 and not kill
    why = []
    if d['zt'] == 1 and valid:
        op = d['zop']
        if op in (7, 5):
            if d['zw']: valid = False; inval = inval or (i, 'Z write + %s' % ZOP[op]); write = False; test = False
            else: test = False; why.append('temp off: %s' % ZOP[op])
        elif op in (2, 0): test = False; why.append('temp off: %s' % ZOP[op])
        else:
            dr = 'GE' if op in (4, 6) else 'LE'
            if prev_dir and dr != prev_dir:
                if d['zw']: valid = False; inval = inval or (i, 'direction change with Z write')
                else: test = False; why.append('temp off: direction')
            if d['zw']: prev_dir = dr
        if d['st'] and wr_off is None:
            # stencil ALWAYS (the volumes): not killed; INCR/DECR on pass, KEEP on depth fail:
            # tu_lrz_track_stencil_tag_state: a depth-dependent stencil write that is not the
            # REPLACE tagging form -> rp-wide write off
            wr_off = (i, 'stencil write based on depth test')
        if blend_bad and d['zw'] and wr_off is None: wr_off = (i, 'Z write + blend or partial colour mask')
        if no_color and d['zw'] and color_z and wr_off is None: wr_off = (i, 'Z write + no colour writes')
        if not no_color: color_z = True
    if wr_off is not None: write = False
    if not valid: test = write = False
    rows.append((i, d, rast, kill, test, write, why))
    if verbose:
        print('%3d %-26s rast %9d shaded %9d zt %d %-7s zw %d cw %2d bl %d st %d kill %d | lrz test %d write %d %s' % (
            i, d['fs'][:26], rast, d['shaded'], d['zt'], ZOP.get(d['zop'], d['zop']), d['zw'], d['cw'], d['bl'], d['st'],
            kill, test, write, ' '.join(why)))
tot = sum(r[2] for r in rows)
def after(k): return sum(r[2] for r in rows if r[0] >= k)
print('draws %d, rasterised %.2f M, shaded %.2f M' % (len(rows), tot / 1e6, sum(r[1]['shaded'] for r in rows) / 1e6))
print('LRZ invalid at:', inval, ('after it %.2f M rasterised' % (after(inval[0]) / 1e6)) if inval else '')
print('LRZ write off for the pass at:', wr_off, ('draw %s; from it %.2f M rasterised' % (rows[wr_off[0]][1]['fs'], after(wr_off[0]) / 1e6)) if wr_off else '')
lw = [r for r in rows if r[5]]
print('draws writing LRZ: %d (%.2f M rasterised); draws testing LRZ: %d (%.2f M)' % (
    len(lw), sum(r[2] for r in lw) / 1e6, sum(1 for r in rows if r[4]), sum(r[2] for r in rows if r[4]) / 1e6))
# first draw of each kind of LRZ-write stopper in the pass, whether or not an earlier one already stopped it
firsts = {}
for i, d, rast, kill, test, write, why in rows:
    if d['zw'] and (d['bl'] or d['cw'] not in (0, 15)): firsts.setdefault('Z write + blend/partial mask', i)
    if d['zw'] and kill: firsts.setdefault('Z write + discard (that draw only)', i)
    if d['st']: firsts.setdefault('stencil (volumes)', i)
    if d['zt'] and d['zop'] in (7, 5) and d['zw']: firsts.setdefault('Z write + ALWAYS', i)
    if d['zt'] and d['zop'] not in (4, 6): firsts.setdefault('compare not GEQUAL/GREATER', i)
    if d['zt'] == 0: firsts.setdefault('depth test off', i)
for k, i in sorted(firsts.items(), key=lambda x: x[1]):
    print('first %-40s at draw %3d (%s); rasterised from it to the end %.2f M' % (k, i, rows[i][1]['fs'], after(i) / 1e6))
kinds = {}
for i, d, rast, kill, test, write, why in rows:
    k = (d['fs'].replace('_nodual', ''), d['zw'], d['bl'], d['cw'], d['st'])
    a = kinds.setdefault(k, [0, 0, 0]); a[0] += 1; a[1] += rast; a[2] += d['shaded']
print('| entry | zw | blend | colour mask | stencil | draws | rasterised M | shaded M |')
for k, a in sorted(kinds.items(), key=lambda x: -x[1][1]):
    print('| %s | %d | %d | %d | %d | %d | %.2f | %.2f |' % (k + (a[0], a[1] / 1e6, a[2] / 1e6)))
