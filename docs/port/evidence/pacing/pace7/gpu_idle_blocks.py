#!/usr/bin/env python3
"""The 10 s blocks of an app log, scene by scene: pictures shown, the GPU's
span a picture, the GPU's idle time (the "GPU between replays" line) and
the pictures it would have held, and the rules' counts of the same block
(the step rule's holds and what set the held pictures' reads, the
allowance's refusals and halvings, late skips, the step plan's back-off,
the pictures' misses, the idle ask's not-idle waits, the submit thread's
present call).

usage: gpu_idle_blocks.py <app log> [scene regex]
"""
import re
import sys


def grab(pat, s, d=None):
    m = re.search(pat, s)
    return m.group(1) if m else d


def blocks(lines):
    out, cur = [], {}
    for i, l in enumerate(lines):
        if l.startswith('window: ') and 'presents, 0 movie presents' in l:
            cur = {'refused': grab(r'not held, (\d+) refused', l),
                   'skipLate': grab(r'late (\d+), slow', l),
                   'halved': grab(r'halved by (\d+) steps late', l),
                   'wakeOnly': grab(r'(\d+) steps past their due time by the wake alone', l),
                   'allowance': grab(r'the wake allowance ([\d.]+) ms', l)}
        elif l.startswith('window: game thread: step'):
            cur.update(held=grab(r'; (\d+) further presents held back', l),
                       backoff=grab(r'(\d+) steps planned at the whole period', l),
                       picMiss=grab(r'steps that missed their period: \d+ \((\d+) the pictures', l),
                       present=grab(r'submit thread: [\d.]+ ms a picture \(submit [\d.]+, present ([\d.]+)', l))
        elif l.startswith('window: step rule: in 10 s'):
            cur.update(by=re.findall(r'(\d+)', grab(r"held ones' reads ended by ([^;]*)", l, '')),
                       notIdle=grab(r'(\d+) not idle by the step', l))
        elif l.startswith('window: perf scene:'):
            cur.update(line=i + 1,
                       scene=grab(r'perf scene: (stage \d+ \w+ \([^)]*\)[^,]*)', l, '?'),
                       shown=float(grab(r'rate: shown ([\d.]+)', l, 'nan')),
                       span=float(grab(r'GPU a picture: span ([\d.]+) ms', l, 'nan')))
            out.append(dict(cur))
        elif l.startswith('window: GPU between replays') and out:
            m = re.search(r'the GPU idle before (\d+) of them \(([\d.]+) ms', l)
            out[-1]['idleMs'] = int(m.group(1)) * float(m.group(2)) if m else 0.0
    return out


def main():
    lines = open(sys.argv[1], errors='replace').read().split('\n')
    pat = sys.argv[2] if len(sys.argv) > 2 else '.'
    print('line scene | shown, GPU span ms, 1000/span, GPU idle ms in the block (pictures at the span) '
          '| step rule held (reads by: measured, interpolation, submit thread, slot fence) | allowance '
          'refused, halved, wake-only steps, wake allowance ms | late skips, back-off steps, the pictures\' '
          'misses, not idle, present call ms')
    for b in blocks(lines):
        if not re.search(pat, b['scene']) or b['shown'] < 5:
            continue
        idle = b.get('idleMs', float('nan'))
        by = b.get('by') or ['-'] * 4
        print('%d %s | %.1f, %.1f, %.1f, %.0f (%.1f) | %s (%s) | %s, %s, %s, %s | %s, %s, %s, %s, %s' % (
            b['line'], b['scene'][:26], b['shown'], b['span'], 1000 / b['span'], idle, idle / b['span'],
            b.get('held'), ' '.join(by), b.get('refused'), b.get('halved'), b.get('wakeOnly'),
            b.get('allowance'), b.get('skipLate'), b.get('backoff'), b.get('picMiss'), b.get('notIdle'),
            b.get('present')))


main()
