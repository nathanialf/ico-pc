#!/usr/bin/env python3
"""The pictures a 10 s block lost against what its times allow, scene by
scene, split by what took them (an app log's 10 s lines).

Per block: shown and allowed (the perf scene line's "rate: shown S a second,
the pictures' times allow A"), lost = (A - S) x 10; the GPU's idle time
("GPU between replays": the GPU idle before N of them (M ms on average))
and the pictures it would have held at the block's mean span; the present
allowance's own rate (600 steps x the period over the GPU figure it
charges: its 10 s part's "GPU span X ms (the median of the last 8)" where
the line holds it, else the perf scene line's GPU work median); keep
frames (a picture made again from the frame before, cheap on the GPU);
the allowance's refusals and halvings, the step rule's holds and what set
them, the back-off's steps, the late skips, the idle ask's not-idle waits.

usage: lost_pictures.py <app log> [scene regex]
"""
import re
import sys

P_MS = 16.6833


def grab(pat, s, d=None):
    m = re.search(pat, s)
    return m.group(1) if m else d


def num(pat, s, d=float('nan')):
    v = grab(pat, s)
    return float(v) if v is not None else d


def blocks(lines):
    out, cur = [], {}
    for i, l in enumerate(lines):
        if l.startswith('window: ') and 'presents, 0 movie presents' in l:
            cur = {'presents': num(r'^window: (\d+) presents', l),
                   'refused': num(r'not held, (\d+) refused', l),
                   'skipLate': num(r'late (\d+), slow', l),
                   'halved': num(r'halved by (\d+) steps late', l),
                   'wakeOnly': num(r'(\d+) steps past their due time by the wake alone', l),
                   'chargeMs': num(r'GPU span ([\d.]+) ms \(the median', l),
                   'credit': grab(r'(the balance [^;]*at its ceiling[^;]*)', l, '')}
        elif l.startswith('window: game thread: step'):
            cur.update(held=num(r'; (\d+) further presents held back', l),
                       backoff=num(r'(\d+) steps planned at the whole period', l),
                       picMiss=num(r'steps that missed their period: \d+ \((\d+) the pictures', l))
        elif l.startswith('window: step rule: in 10 s'):
            by = re.findall(r'(\d+)', grab(r"held ones' reads ended by ([^;]*)", l, ''))
            cur.update(by=by, notIdle=num(r'(\d+) not idle by the step', l))
        elif l.startswith('window: perf scene:'):
            cur.update(line=i + 1,
                       scene=grab(r'perf scene: (stage \d+ \w+ \([^)]*\)[^,]*)', l, '?'),
                       keep=num(r'pictures \((\d+) keep frames', l),
                       shown=num(r'rate: shown ([\d.]+)', l),
                       allow=num(r"the pictures' times allow ([\d.]+)", l),
                       medMs=num(r"the pictures' GPU work median ([\d.]+) ms", l))
            out.append(dict(cur))
        elif l.startswith('window: per second (the timed') and out:
            v = [float(x.split('/')[0]) for x in re.findall(r' (\d+\.\d+/[\d.]+k?/[\d.]+/[\d.]+/\d+)', l)]
            out[-1]['secMed'] = sum(v) / len(v) if v else float('nan')
        elif l.startswith('window: GPU between replays') and out:
            m = re.search(r'the GPU idle before (\d+) of them \(([\d.]+) ms', l)
            out[-1]['idleMs'] = int(m.group(1)) * float(m.group(2)) if m else 0.0
            out[-1]['meanMs'] = num(r'its span ([\d.]+) ms', l)
    return out


def scene_key(name):
    return re.sub(r' \(.*?\)+', '', name).strip()


def main():
    lines = open(sys.argv[1], errors='replace').read().split('\n')
    pat = sys.argv[2] if len(sys.argv) > 2 else '.'
    print('line scene | shown allow lost | idle ms (its pictures) | mean span, charged G (src), '
          'the allowance\'s own rate a s | pictures the charge took, the rest of the idle | keep '
          '| refused halved wake-only | step rule held (measured interp submit fence) | back-off '
          'steps, the pictures\' misses, late skips, not idle')
    sums = {}
    for b in blocks(lines):
        if not re.search(pat, b['scene']) or b['shown'] < 5:
            continue
        idle = b.get('idleMs', float('nan'))
        mean = b.get('meanMs', float('nan'))
        g, src = ((b['chargeMs'], 'line') if b['chargeMs'] == b['chargeMs'] else
                  (b.get('secMed', b['medMs']), 'sec'))
        own = 600 * P_MS / g / 10 if g else float('nan')
        lost = (b['allow'] - b['shown']) * 10
        charge = max(0.0, b['presents'] * (g - mean)) / mean
        rest = idle / mean - charge
        by = b.get('by') or ['-'] * 4
        print('%d %s | %.1f %.1f %.0f | %.0f (%.1f) | %.2f, %.2f (%s), %.1f | %.1f, %.1f | %d | '
              '%d %d %d | %d (%s) | %d, %d, %d, %d %s' % (
                  b['line'], b['scene'][:28], b['shown'], b['allow'], lost, idle, idle / mean,
                  mean, g, src, own, charge, rest, b['keep'], b['refused'], b['halved'],
                  b['wakeOnly'], b.get('held', -1), ' '.join(by), b.get('backoff', -1),
                  b.get('picMiss', -1), b['skipLate'], b.get('notIdle', -1), b['credit']))
        k = scene_key(b['scene'])
        t = sums.setdefault(k, [0] * 9)
        for j, v in enumerate((1, b['shown'] * 10, b['allow'] * 10, lost, idle / mean, charge,
                               rest, b.get('backoff', 0), b.get('held', 0))):
            t[j] += v
    print()
    print('scene: blocks | shown allowed lost (pictures in its blocks) | the GPU idle\'s pictures: '
          'the charge, the rest | back-off steps, step rule holds')
    for k, t in sums.items():
        print('%s: %d | %.0f %.0f %.0f | %.0f: %.0f, %.0f | %d, %d' % (k, *t))


main()
