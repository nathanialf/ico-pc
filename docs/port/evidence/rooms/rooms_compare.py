# Input (not in the repo): the retail discs as ico/baserom/Ico_<region>.iso under the
# working directory, read through tools/content_table_check.py (run with the repository's
# tools/ importable). Kept as the source docs/port/GAME_FEATURES.md cites.
"""The climbing test room (PAL stage 91, 8a_TEST) against the shipped trolley room (stage 8,
st08a (TRUCK)): the stage rows, the layout rows by kind, the models' parts and vertices, the
collision files' floor counts, bounding boxes and the floor polygons both hold. Read-only on
the European ISO through tools/content_table_check.py's Disc / elf_reader and rooms.py's
floor parser. Output: evidence/rooms/rooms-compare.txt."""
import struct, sys, math, os
sys.path.insert(0, "tools")
from content_table_check import Disc, elf_reader
here = os.path.dirname(os.path.abspath(__file__))
src = open(os.path.join(here, "rooms.py")).read(); ns = {"struct": struct, "math": math}
exec(src[src.index("def floors"):src.index("for slug, (iso")], ns)
disc = Disc("ico/baserom/Ico_PAL.iso", "SCES_507.60", 0)
rd = elf_reader(disc.elf())
SD = 0x005F5D50; OL = 0x002C2DC8; MD = 0x004FBA80
def stage(i):
    b = rd(SD + i * 0x194, 0x194)
    return dict(name=b[32:64].split(b"\0")[0].decode(), df=b[0x80:0xA0].split(b"\0")[0].decode(),
                labels=struct.unpack_from("<2i", b, 0x128), cam=struct.unpack_from("<i", b, 0x118)[0])
def rows(lt, le):
    out = []
    for i in range(lt, le):
        g = rd(OL + i * 0x4C, 0x4C); kind = struct.unpack_from("<H", g, 0x46)[0]
        mdl = struct.unpack_from("<i", g, 0x2C)[0]
        out.append((i, kind, mdl, rd(MD + mdl * 0x8C + 48, 64).split(b"\0")[0].decode()))
    return out
from collections import Counter
packs = {}
for name, mid, data in disc.packs():
    packs.setdefault(name, data)
def members(prefix):
    return sorted((n, len(d)) for n, d in packs.items() if n.startswith(prefix) and not n.endswith(".tm2"))
def clinfo(n):
    fl = ns["floors"](packs[n]); vs = [v for f in fl for v in f[0]]
    polys = set(tuple(tuple(round(c, 1) for c in v) for v in f[0][:f[3] + 3]) for f in fl)
    bb = tuple(round(x) for x in (min(v[0] for v in vs), max(v[0] for v in vs), min(v[1] for v in vs), max(v[1] for v in vs), min(v[2] for v in vs), max(v[2] for v in vs)))
    return fl, polys, bb
def verts(n):
    b = packs[n]; tbl, np_ = struct.unpack_from("<iI", b, 4); tot = 0
    for i in range(np_):
        part = struct.unpack_from("<i", b, tbl + 4 * i)[0]; tot += struct.unpack_from("<iI", b, part + 0x90)[1]
    return np_, tot
for i in (8, 91):
    s = stage(i); r = rows(*s["labels"])
    print("stage", i, s, "rows", len(r), "kinds", sorted(Counter(k for _, k, _, _ in r).items()))
    print("  kind-7 models and their collision:", [(m, c) for _, k, m, c in r if k == 7])
for n, sz in members("object/sdf/st08a/model/st08a") + members("object/sdf/8test/model/"):
    print(n, sz, "bytes, parts/vertices", verts(n))
P = {}
for n, _ in members("object/sdf/st08a/collis/st08a") + members("object/sdf/8test/collis/"):
    fl, P[n], bb = clinfo(n); print(n, "floors", len(fl), "bbox x y z", bb)
t = P["object/sdf/8test/collis/st08a.cl"]
for n, p in P.items():
    if n != "object/sdf/8test/collis/st08a.cl":
        print("floor polygons the test room shares with", n, ":", len(t & p), "of its", len(t))
