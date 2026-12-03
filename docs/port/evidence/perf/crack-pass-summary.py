#!/usr/bin/env python3
"""v0.9.8 CRACK-PASS: the crack fill's pass break, read from the phone's perf CSV and from
crack-pass.sh's lavapipe runs (run with python3 -I).

usage: crack-pass-summary.py [--rc3 CSV] [--runs DIR] [--out FILE]

--rc3 CSV   a [dev] perf_passes CSV (ico-pc-passes.csv): for every replay with the crack fill's
            snapshot, the passes around it (the last list-3 SCENE pass, the snapshot = the fill's
            colour and depth copies, the pass begun again over SCENE that holds the fill, the fog
            and lists 4-6, labelled "fog" on the local path, and the pass after it), their
            median GPU times, the draws in the fog pass, and what pass follows it.
--runs DIR  crack-pass.sh's output folder: each <dump>-<setting>-<profile>-<fill|nofill>.log,
            the tool's --pass-times --stats --gpu-repeat lines: the pass count, the stores line,
            the crack fill line, the gpu medians and the pass window from the last list-3 pass
            to the first pass after the fog, fill against nofill.

Prints markdown (to --out, or stdout).  Byte arithmetic: colour RGBA8 4 bytes a texel, the
depth and stencil 8 (D32F_S8 as the depth copy is made, rd_core.c rd__depth_copy_take; 5 where a
driver keeps the stencil in a plane of its own)."""
import collections
import csv
import os
import re
import statistics
import sys


def mb(n):
    return n / 1e6


def arithmetic(w, h, out):
    t = w * h
    c, ds = 4 * t, 8 * t
    pair = c + ds
    out.append(f"- SCENE {w}x{h} = {t} texels: colour {mb(c):.1f} MB, depth+stencil {mb(ds):.1f} MB "
               f"(D32S8 as 8 bytes; {mb(5 * t):.1f} MB as 4+1)")
    out.append(f"- the break the fill forces on the local path: SCENE's colour and depth stored at "
               f"the end of list 3's pass ({mb(pair):.1f} MB), copied (read + write, "
               f"{mb(2 * pair):.1f} MB: the `snapshot` entry), loaded again by the fill's pass "
               f"({mb(pair):.1f} MB): {mb(4 * pair):.1f} MB, of which the store + load pair, the "
               f"part a pass placement could save, is {mb(2 * pair):.1f} MB")
    out.append(f"- the fill's own reads (not the break's): the colour copy at least once and the "
               f"depth copy's 13 taps a texel at a reach above 1 (`crack_fill_ps`), 5 at reach 1 "
               f"(`crack_fill1_ps`), from caches: at least {mb(pair):.1f} MB")


def rc3(path, out):
    rows = list(csv.DictReader(open(path, newline="")))
    by = collections.defaultdict(list)
    for r in rows:
        by[int(r["replay"])].append(r)
    win = collections.defaultdict(list)
    after = collections.Counter()
    draws = []
    totals = []
    size = collections.Counter()
    n = 0
    for _, ps in sorted(by.items()):
        idx = [i for i, p in enumerate(ps) if p["kind"] == "snapshot" and p["effect"] == "crack fill"]
        if not idx:
            continue
        i = idx[0]
        n += 1
        totals.append(sum(float(p["gpu_us"]) for p in ps) / 1000.0)
        for j in (-1, 0, 1):
            if 0 <= i + j < len(ps):
                p = ps[i + j]
                win[(j, p["kind"], p["list"], p["effect"], p["target"])].append(float(p["gpu_us"]))
        if i + 1 < len(ps):
            draws.append(int(ps[i + 1]["draws"]))
            size[(int(ps[i + 1]["width"]), int(ps[i + 1]["height"]))] += 1
        if i + 2 < len(ps):
            p = ps[i + 2]
            after[(p["kind"], p["list"], p["effect"], p["target"])] += 1
    out.append(f"## The phone's perf CSV ({path})")
    out.append("")
    out.append(f"{n} of {len(by)} replays drew the crack fill (its snapshot entry); replay GPU "
               f"median {statistics.median(totals):.1f} ms over them." if n else "no crack fill snapshot")
    if not n:
        return
    out.append("")
    out.append("| at | pass | replays | median ms |")
    out.append("|---|---|---|---|")
    for k, v in sorted(win.items()):
        if len(v) >= n / 4:
            out.append(f"| {k[0]:+d} | {k[1]} list {k[2]} {k[3]} {k[4]} | {len(v)} | "
                       f"{statistics.median(v) / 1000.0:.2f} |")
    out.append("")
    out.append(f"The pass after the copies (the fill, the fog and lists 4-6): draws median "
               f"{statistics.median(draws)}, min {min(draws)}, max {max(draws)}; with at most 3 "
               f"draws (nothing of lists 4-6 in it): {sum(1 for d in draws if d <= 3)} of {len(draws)}.")
    out.append("")
    out.append("The pass after that one (where the scene pass would end anyway):")
    for k, c in after.most_common(6):
        out.append(f"- {c}: {k[0]} list {k[1]} {k[2]} {k[3]}")
    out.append("")
    (w, h), _ = size.most_common(1)[0]
    arithmetic(w, h, out)
    out.append("")


PASS = re.compile(r": pass (\d+): (.+?) (\S+) (\d+)x(\d+), list (-?\d+), (\d+) draws, (\d+) pipeline "
                  r"binds, GPU ([\d.]+) us")


def parse(log):
    d = {"passes": [], "lines": {}}
    for line in open(log, errors="replace"):
        line = line.rstrip("\n")
        m = PASS.search(line)
        if m:
            d["passes"].append({"i": int(m[1]), "label": m[2], "target": m[3], "w": int(m[4]),
                                "h": int(m[5]), "list": int(m[6]), "draws": int(m[7]),
                                "us": float(m[9])})
            continue
        for key, pat in (("stats", r": stats: (\d+) draws, (\d+) passes"),
                         ("stores", r": stats: stores: (.*)"),
                         ("crack", r": stats: crack fill (.*)"),
                         ("fog", r": stats: DATE snapshots .*?; (fog local draws [^;]*)"),
                         ("median", r": gpu median of (\d+) replays: total ([\d.]+) ms"),
                         ("gpu", r": gpu: ([\d.]+) ms: .*effects: (.*?); present")):
            m = re.search(pat, line)
            if m:
                d["lines"][key] = m
    return d


def window(passes):
    """from the last list-3 SCENE pass to the first pass after the fog's"""
    if not passes:
        return []
    l3 = [k for k, p in enumerate(passes) if p["list"] == 3 and p["target"] == "SCENE"]
    start = l3[-1] if l3 else 0
    fog = [k for k, p in enumerate(passes) if k > start and p["label"].startswith("fog")]
    end = (fog[-1] + 1) if fog else min(start + 4, len(passes) - 1)
    return passes[start:min(end + 1, len(passes))]


def effect(m, name):
    if not m:
        return None
    e = re.search(re.escape(name) + r" ([\d.]+)", m[2])
    return float(e[1]) if e else None


def runs(folder, out):
    logs = sorted(f for f in os.listdir(folder) if f.endswith("-fill.log"))
    out.append(f"## lavapipe runs ({folder})")
    out.append("")
    out.append("lavapipe is not a tile-based GPU: its times are the work, not a tiler's loads and "
               "stores; read the pass structure, the counts and the fill's draw from these, the "
               "bytes from the arithmetic.")
    out.append("")
    for f in logs:
        base = f[: -len("-fill.log")]
        a = parse(os.path.join(folder, f))
        nf = os.path.join(folder, base + "-nofill.log")
        b = parse(nf) if os.path.exists(nf) else {"passes": [], "lines": {}}
        out.append(f"### {base}")
        out.append("")
        for tag, d in (("fill", a), ("nofill", b)):
            L = d["lines"]
            st = L.get("stats")
            md = L.get("median")
            out.append(f"- {tag}: {st[2] + ' passes, ' + st[1] + ' draws' if st else 'no stats line'}"
                       f"; gpu median {md[2] + ' ms of ' + md[1] if md else '-'}"
                       f"; effects crack fill {effect(L.get('gpu'), 'crack fill')}, fog "
                       f"{effect(L.get('gpu'), 'fog')} ms")
            if L.get("stores"):
                out.append(f"  - stores: {L['stores'][1]}")
            if L.get("crack"):
                out.append(f"  - crack fill {L['crack'][1]}")
            if L.get("fog"):
                out.append(f"  - {L['fog'][1]}")
        out.append("")
        out.append("| fill: pass | draws | us | nofill: pass | draws | us |")
        out.append("|---|---|---|---|---|---|")
        wa, wb = window(a["passes"]), window(b["passes"])
        for k in range(max(len(wa), len(wb))):
            pa = wa[k] if k < len(wa) else None
            pb = wb[k] if k < len(wb) else None

            def cell(p):
                if not p:
                    return "| | |"
                return (f"{p['i']}: {p['label']} {p['target']} {p['w']}x{p['h']} list {p['list']} | "
                        f"{p['draws']} | {p['us']:.0f}")
            out.append(f"| {cell(pa)} | {cell(pb)} |")
        out.append("")
        sc = [p for p in a["passes"] if p["target"] == "SCENE" and p["label"].startswith("fog")]
        if sc:
            arithmetic(sc[0]["w"], sc[0]["h"], out)
            out.append("")


def main(argv):
    rc3p = runsd = outp = None
    i = 1
    while i < len(argv):
        if argv[i] == "--rc3" and i + 1 < len(argv):
            rc3p = argv[i + 1]
            i += 2
        elif argv[i] == "--runs" and i + 1 < len(argv):
            runsd = argv[i + 1]
            i += 2
        elif argv[i] == "--out" and i + 1 < len(argv):
            outp = argv[i + 1]
            i += 2
        else:
            print(__doc__)
            return 2
    out = ["# CRACK-PASS measurement", ""]
    if rc3p:
        rc3(rc3p, out)
    if runsd:
        runs(runsd, out)
    text = "\n".join(out) + "\n"
    if outp:
        open(outp, "w").write(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
