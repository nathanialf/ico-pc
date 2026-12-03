"""Extract every shadow chain's level sprites from rd_replay_tool --list output.

usage: python3 -I extract.py LISTDIR OUT.json
LISTDIR holds <name>.list files (rd_replay_tool DUMP - --list --no-device).
For each SCREEN drawn into SHADOW0..2 it records the sprite's corners (GS
pixels), UVs (texels), the bound texture's size and TFX/TCC, the target's GS
size, and the state the list prints (alpha test, Z test, blend, FBA, DATE,
colour mask, filters); plus the wrap and the UV offset in force (the last
WRAP / UVOFFSET command before it)."""
import json
import os
import re
import sys

SCREEN = re.compile(
    r"^ *(\d+):(\d+) +SCREEN +key \S+ (\w+) space (\d+) n (\d+) xy \(([-0-9.]+),([-0-9.]+)\)-\(([-0-9.]+),"
    r"([-0-9.]+)\) tex (\d+) (\d+)x(\d+) uv \(([-0-9.]+),([-0-9.]+)\)-\(([-0-9.]+),([-0-9.]+)\) "
    r"filter (\d)/(\d) \| (.*)$")
TARGET = re.compile(r"^ *(\d+):(\d+) +TARGET +key \S+ colour (\S+) depth \S+ gs (\d+)x(\d+)")
TEXTURE = re.compile(r"^ *(\d+):(\d+) +TEXTURE +key \S+ tex (\d+) (\d+)x(\d+) fn (\d+) tcc (\d+) target (\S+)")
WRAP = re.compile(r"^ *(\d+):(\d+) +WRAP +key \S+ (\d+) (\d+)")
UVOFF = re.compile(r"^ *(\d+):(\d+) +UVOFFSET +key \S+ (.*)$")
FRAME = re.compile(r"listed \d+ commands of frame (\d+) \((\d+)x(\d+)")


def kv(rest):
    out = {}
    toks = rest.split()
    for i in range(0, len(toks) - 1, 2):
        out[toks[i]] = toks[i + 1]
    return out


def main(argv):
    d, outp = argv[1], argv[2]
    res = []
    for name in sorted(os.listdir(d)):
        if not name.endswith(".list"):
            continue
        tgt, tgs, tex, wrap, uvoff, frame = None, None, None, ("?", "?"), None, None
        sprites, comps = [], 0
        for line in open(os.path.join(d, name), errors="replace"):
            m = FRAME.search(line)
            if m:
                frame = [int(m.group(1)), int(m.group(2)), int(m.group(3))]
            m = TARGET.match(line)
            if m:
                tgt, tgs = m.group(3), (int(m.group(4)), int(m.group(5)))
                continue
            m = TEXTURE.match(line)
            if m:
                tex = {"w": int(m.group(4)), "h": int(m.group(5)), "fn": int(m.group(6)),
                       "tcc": int(m.group(7)), "target": m.group(8)}
                continue
            m = WRAP.match(line)
            if m:
                wrap = (m.group(3), m.group(4))
                continue
            m = UVOFF.match(line)
            if m:
                uvoff = m.group(3)
                continue
            m = SCREEN.match(line)
            if not m:
                continue
            st = kv(m.group(19))
            target = st.get("target")
            if target in ("SHADOW0", "SHADOW1", "SHADOW2"):
                sprites.append({
                    "cmd": "%s:%s" % (m.group(1), m.group(2)), "level": int(target[-1]),
                    "prim": m.group(3), "space": int(m.group(4)), "n": int(m.group(5)),
                    "x0": float(m.group(6)), "y0": float(m.group(7)),
                    "x1": float(m.group(8)), "y1": float(m.group(9)),
                    "srcW": int(m.group(11)), "srcH": int(m.group(12)),
                    "u0": float(m.group(13)), "v0": float(m.group(14)),
                    "u1": float(m.group(15)), "v1": float(m.group(16)),
                    "mag": int(m.group(17)), "min": int(m.group(18)),
                    "gs": list(tgs) if tgs else None, "tex": tex, "wrap": list(wrap),
                    "uvoffset": uvoff, "state": st})
            elif target == "SCENE" and tex and tex["target"] in ("SHADOW0", "SHADOW1", "SHADOW2"):
                comps += 1
        pth = os.path.join(d, name[:-5] + ".path")
        dump = open(pth).read().strip() if os.path.exists(pth) else name[:-5]
        res.append({"dump": dump, "frame": frame, "levels": sprites, "composites": comps})
    json.dump(res, open(outp, "w"), indent=1)
    n = sum(1 for r in res if r["levels"])
    print("extract: %d listings, %d with a shadow chain, %d level sprites" %
          (len(res), n, sum(len(r["levels"]) for r in res)))


if __name__ == "__main__":
    main(sys.argv)
