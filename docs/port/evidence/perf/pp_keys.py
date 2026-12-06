#!/usr/bin/env python3
"""pp_keys.py A B: the VU pre-pass records two pictures share (docs/port/RENDER_PERF_3.md, "The VU
pre-pass's passes").

A and B are files rd_replay_tool wrote under ICO_RD_PP_KEYS=path (port/render/rd_vu_pp_rows.h):
one line a recorded entry, `replay R entry I key K vertices V`. Each file's last replay is its
picture (the earlier ones are the start-up self-tests' and the tool's repeats). Prints each
picture's entries and vertices, and how many of B's entries have a key A has (a multiset match,
as rd__ppr_unchanged): the records a keep-across-pictures cut could have kept."""
import sys
from collections import Counter


def last_replay(path):
    rows = []
    for line in open(path):
        p = line.split()
        if len(p) == 8 and p[0] == "replay":
            rows.append((int(p[1]), p[5], int(p[7])))
    if not rows:
        return []
    r = max(x[0] for x in rows)
    return [(k, v) for (q, k, v) in rows if q == r]


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    a, b = last_replay(sys.argv[1]), last_replay(sys.argv[2])
    have = Counter(k for k, _ in a)
    same = verts = 0
    for k, v in b:
        if have[k] > 0:
            have[k] -= 1
            same += 1
            verts += v
    print("A: %d entries, %d vertices; B: %d entries, %d vertices; B's unchanged from A: %d "
          "entries, %d vertices" % (len(a), sum(v for _, v in a), len(b), sum(v for _, v in b),
                                    same, verts))
    return 0


if __name__ == "__main__":
    sys.exit(main())
