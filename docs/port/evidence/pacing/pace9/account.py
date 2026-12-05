#!/usr/bin/env python3
"""PACE5: per 10 s block of a phone log, the GPU's time budget and what the
render and game threads did during the GPU's idle time.  Usage:
account.py LOG [stage,kind ...]   (kinds: scene, play, pause)"""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..', '..', 'tools'))
import report_read as rr  # noqa: E402


def f(rx, s, n=1, conv=float):
    m = re.search(rx, s)
    if not m:
        return None
    if n == 1:
        return conv(m.group(1))
    return tuple(conv(m.group(i)) for i in range(1, n + 1))


def main():
    path = sys.argv[1]
    want = sys.argv[2:]
    lines = open(path, errors='replace').read().splitlines()
    lg = rr.Log(os.path.basename(path), '\n'.join(lines))
    # tail end of each block: its GPU between replays line
    ends = []
    for b in lg.blocks:
        e = b.line
        for i in range(b.line, min(b.line + 120, len(lines))):
            if lines[i - 1].startswith('window: GPU between replays'):
                e = i
                break
            if i > b.line and re.match(r'window: \d+ presents', lines[i - 1]):
                break
        ends.append(e)
    rows = []
    prev = 0
    for b, e in zip(lg.blocks, ends):
        k = b.stage_key()
        tag = '%s,%s' % (k[0], k[1])
        reg = lines[prev:e]
        prev = e
        if want and tag not in want:
            continue
        if b.shown is None or b.shown < 5:
            continue
        get = lambda p: next((l for l in reg if l.startswith(p)), '')
        P = lines[b.line - 1]
        G = get('window: game thread:')
        S = get('window: step rule: in 10 s')
        B = get('window: GPU between replays')
        PS = get('window: perf scene:')
        D = get('window: disc:')
        r = {'line': b.line, 'scene': tag, 'shown': b.shown, 'presents': b.presents}
        r['refused'] = f(r'(\d+) refused', P)
        r['charged'], r['own'], r['owncount'] = f(r'charged ([\d.]+) s for \d+ presents, their own ([\d.]+) s \((\d+) timed\)', P, 3) or (None,) * 3
        r['ceil'], r['ceilsteps'], r['ceilrule'] = f(r'([\d.]+) s lost at its ceiling in (\d+) steps \(([\d.]+) s where', P, 3) or (None,) * 3
        r['halved'] = f(r'halved by (\d+) steps late', P)
        r['span'] = f(r'GPU span ([\d.]+) ms', P)
        r['alone'], r['over'] = f(r'longest replay on the render thread alone ([\d.]+) ms of \d+, (\d+) over', P, 2) or (None, None)
        r['over12'] = f(r'(\d+) steps over 12', P)
        r['skipped'] = f(r'skipped (\d+) presents', P)
        r['idle_n'], r['idle_avg'], r['idle_max'] = f(r'the GPU idle before (\d+) of them \(([\d.]+) ms on average, the longest ([\d.]+)', B, 3) or (None,) * 3
        r['readw_n'], r['readw_ms'] = f(r'read waits (\d+) \(([\d.]+) ms', G, 2) or (None, None)
        for name, rx in (('rw_interp', r'the interpolation (\d+) \(([\d.]+) ms\)'),
                         ('rw_fence', r"frame slot's fence (\d+) \(([\d.]+) ms\)"),
                         ('rw_ring', r'the ring and the uploads (\d+) \(([\d.]+) ms\)'),
                         ('rw_walk', r'the walk (\d+) \(([\d.]+) ms\)'),
                         ('rw_hand', r'the hand-over \(the picture not yet begun there\) (\d+) \(([\d.]+) ms\)')):
            v = f(rx, G, 2)
            r[name] = v[1] if v else None
        r['rt_cpu'], r['rt_idle'] = f(r'render thread: CPU ([\d.]+) ms a picture, idle (\d+) %', G, 2) or (None, None)
        r['rt_waitframe'] = f(r'waited for a frame ([\d.]+) ms', G)
        r['rt_interp'], r['rt_walk'], r['rt_submit'], r['rt_gpuw'] = f(r'interp ([\d.]+) ms, walk ([\d.]+) ms, submit ([\d.]+) ms, GPU and display waits ([\d.]+) ms', G, 4) or (None,) * 4
        r['held_back'] = f(r'(\d+) further presents held back', G)
        r['late_by_pics'] = f(r'steps started late by the pictures: (\d+)', G)
        r['missed'] = f(r'steps that missed their period: (\d+)', G)
        r['backoff'] = f(r'(\d+) steps planned at the whole period', G)
        r['leftout'] = f(r'(\d+) long steps of the game', G)
        r['step_ms'], r['step_cpu'] = f(r'game thread: step ([\d.]+) ms \(CPU ([\d.]+) ms', G, 2) or (None, None)
        r['sub_ms'] = f(r'submit thread: ([\d.]+) ms a picture', G)
        r['sub_waits'], r['sub_wait_ms'] = f(r'the render thread waited for it (\d+) times \(([\d.]+) ms\)', G, 2) or (None, None)
        r['rule_held'], r['rule_passed'] = f(r'(\d+) held by a step\'s period.*?(\d+) passed by the rule', S, 2) or (None, None)
        r['h_reads'], r['h_interp'], r['h_sub'], r['h_fence'] = f(r'the measured reads (\d+), the interpolation (\d+), the submit thread (\d+), the GPU\'s slot fence (\d+)', S, 4) or (None,) * 4
        r['iw_n'], r['iw_avg'], r['iw_notidle'] = f(r'(\d+) waits for it before an ask \(([\d.]+) ms on average; (\d+) not idle', S, 3) or (None,) * 3
        r['keep'] = f(r'\((\d+) keep frames\)', PS)
        r['ps_cpu'] = f(r"render thread's own CPU ([\d.]+) ms", PS)
        r['ps_present'] = f(r'present calls ([\d.]+) ms \(', PS)
        lc = [float(x) for l in reg if l.startswith('window: bench: live check: kept picture')
              for x in re.findall(r'([\d.]+) ms (?:on the render thread copying it out|copying it out on a thread of its own)', l)]
        lcb = [float(x) for l in reg if l.startswith('window: bench: live check: kept picture')
               for x in re.findall(r'copied on the render thread in ([\d.]+) ms', l)]
        lcg = [float(x) for l in reg if l.startswith('window: bench: live check: kept picture')
               for x in re.findall(r'([\d.]+) ms on the game thread for', l)]
        kg = [float(x) for l in reg if l.startswith('window: bench: kept ')
              for x in re.findall(r'([\d.]+) ms on the game thread', l)]
        r['lc_n'] = len(lc)
        r['lc_rt'] = sum(lc) + sum(lcb)
        r['lc_gt'] = sum(lcg) + sum(kg)
        r['kept_n'] = len(kg)
        r['disc_wait'] = f(r'game thread waited ([\d.]+) ms', D) or 0.0
        r['benchlines'] = sum(1 for l in reg if l.startswith('window: bench:'))
        rows.append(r)
    return rows


def show(rows):
    cols = ['line', 'scene', 'shown', 'presents', 'keep', 'own', 'charged', 'ceil', 'ceilrule',
            'idle_n', 'idle_avg', 'refused', 'halved', 'rule_held', 'h_reads', 'h_interp',
            'h_sub', 'h_fence', 'iw_n', 'iw_avg', 'iw_notidle', 'readw_n', 'readw_ms',
            'rw_interp', 'rw_fence', 'rw_ring', 'rw_walk', 'rt_cpu', 'rt_idle', 'rt_interp',
            'rt_walk', 'rt_submit', 'rt_gpuw', 'ps_cpu', 'sub_ms', 'sub_waits', 'sub_wait_ms',
            'late_by_pics', 'missed', 'backoff', 'leftout', 'over12', 'alone', 'over',
            'lc_n', 'lc_rt', 'lc_gt', 'disc_wait', 'step_ms', 'step_cpu', 'span']
    print('\t'.join(cols))
    for r in rows:
        print('\t'.join('' if r.get(c) is None else (('%.2f' % r[c]) if isinstance(r[c], float) else str(r[c])) for c in cols))


if __name__ == '__main__':
    show(main())
