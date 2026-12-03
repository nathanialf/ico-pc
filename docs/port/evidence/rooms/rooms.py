# Input (not in the repo): the retail discs as ico/baserom/Ico_<region>.iso under the
# working directory, read through tools/content_table_check.py (run with the repository's
# tools/ importable). Kept as the source docs/port/GAME_FEATURES.md cites.
import struct, sys, math, re
sys.path.insert(0, "tools")
from content_table_check import Disc, elf_reader, disc_df_shift
T = {  # slug: (iso, boot, objLayout, nObj, exitData, nExit, stageData, nStage, modelData)
 "pal":  ("PAL",  "SCES_507.60", 0x002C2DC8, 3759, 0x0055C518, 261, 0x005F5D50, 106, 0x004FBA80),
 "ntsc": ("USA",  "SCUS_971.13", 0x002A4C48, 3455, 0x00561928, 257, 0x005F2FB8, 104, 0x004D4230),
 "jpn":  ("JPN",  "SCPS_110.03", 0x002C0AF8, 3736, 0x005577F8, 261, 0x005EFD00, 104, 0x004F86D0),
 "kor":  ("KOR",  "SCPS_560.01", 0x002C0B78, 3736, 0x00557608, 261, 0x005EFB10, 104, 0x004F8490),
 "cn":   ("CN",   "SCPS_550.01", 0x002C0B78, 3736, 0x00557888, 261, 0x005EFD90, 104, 0x004F8750),
 "aug6": ("AUG6", "SCUS_971.13", 0x002A0A90, 3417, 0x0055A2D8, 257, 0x005EBC48, 104, 0x004CED88),
 "jun26":("JUN26","CUS97113/SCPS_000.00", 0x0028CA48, 3248, 0x005A79E8, 256, 0x0063C278, 103, 0x0050F298),
}
def floors(cl):
    nf = struct.unpack_from("<i", cl, 0x0C)[0]; fcl = struct.unpack_from("<I", cl, 0x14)[0]
    out = []
    for i in range(nf):
        e = cl[fcl+i*0x70: fcl+(i+1)*0x70]
        v = [struct.unpack_from("<4f", e, k*16)[:3] for k in range(4)]
        n = struct.unpack_from("<3f", e, 0x40); d = struct.unpack_from("<f", e, 0x50)[0]
        nex = struct.unpack_from("<i", e, 0x54)[0]; attr = struct.unpack_from("<i", e, 0x60)[0]
        out.append((v, n, d, nex, attr))
    return out
def inside(v, nex, px, pz):
    n = nex + 2; cross = 0; p2 = v[n]
    for i in range(n+1):
        vx, vz = v[i][0], v[i][2]
        if (vx < px <= p2[0]) or (p2[0] < px <= vx):
            cz = (vz - p2[2]) * (px - p2[0]) / (vx - p2[0]) + p2[2]
            if pz < cz: cross += 1
        p2 = v[i]
    return cross & 1
def below(fl, p, reach=20000.0):
    # ray from p down (+y) as the debug probe does: hits with y >= p.y
    hits = []
    for v, n, d, nex, attr in fl:
        if abs(n[1]) < 1e-6: continue
        y = -(n[0]*p[0] + n[2]*p[2] + d) / n[1]
        if y >= p[1] - 1 and y <= p[1] + reach and inside(v, nex, p[0], p[2]):
            hits.append((round(y - p[1], 1), round(y, 1), hex(attr), round(n[1], 2), [tuple(round(c) for c in vv) for vv in v[:nex+3]]))
    return sorted(hits)
for slug, (iso, boot, OL, nOL, EX, nEX, SD, nSD, MD) in T.items():
    MDS = {"pal":140,"jpn":140,"kor":140,"cn":140,"ntsc":268,"aug6":268,"jun26":332}[slug]
    # the modelData record sizes: (end - start) / count of port/data/gen/<slug>/table_desc.c's
    # "model-path" row (North American 268, as August 2001: (0x0053BA58 - 0x004D4230) / 1582)
    # the June 2001 demo's game and DATA.DF lie under CUS97113/ (port/data/discs.c)
    disc = Disc("ico/baserom/Ico_%s.iso" % iso, boot, disc_df_shift(slug),
                "CUS97113/DFDATAS/DATA.DF" if slug == "jun26" else "DFDATAS/DATA.DF")
    rd = elf_reader(disc.elf())
    stages = {}
    for i in range(nSD):
        b = rd(SD+i*0x194, 0x194); name = b[32:64].split(b"\0")[0].decode("latin-1")
        if name in ("boss_test", "8a_TEST"):
            stages[i] = (name, b[0x80:0xA0].split(b"\0")[0].decode("latin-1"), struct.unpack_from("<2i", b, 0x128), (struct.unpack_from("<I", b, 0x18C)[0] >> 31), struct.unpack_from("<I", b, 0x190)[0] & 1)
    print("==", slug, stages)
    packs = None
    for st, (name, df, (lt, le), attrTop, flag0) in stages.items():
        exits = []
        for i in range(nEX):
            e = rd(EX+i*40, 40)
            if struct.unpack_from("<i", e, 36)[0] == st:
                exits.append((i, struct.unpack_from("<3f", e, 0), struct.unpack_from("<3f", e, 12)))
        rows = []
        for i in range(lt, le):
            g = rd(OL+i*0x4C, 0x4C)
            rows.append((i, struct.unpack_from("<H", g, 0x46)[0], struct.unpack_from("<i", g, 0x2C)[0], tuple(round(x,1) for x in struct.unpack_from("<3f", g, 0x18)), tuple(round(x,1) for x in struct.unpack_from("<3f", g, 12))))
        mdls = sorted(set(r[2] for r in rows if r[1] == 7))
        colls = []
        for m in mdls:
            rec = rd(MD+m*MDS, MDS)
            cl = [x for x in re.findall(rb"[\x20-\x7e]+", rec) if x.endswith(b".cl")]
            colls.append((m, cl[0].decode("latin-1") if cl else "NULL"))
        print(" stage", st, name, df, "labels", lt, le, "attrTop", attrTop, "flag0", flag0, "exits into it:", exits)
        print("  kind-7 rows", [(r[0], r[2], r[3]) for r in rows if r[1] == 7], "collision", colls)
        shadows = [r for r in rows if r[1] == 4]
        print("  first kind-4 row", shadows[0] if shadows else None, "kinds", sorted(set(r[1] for r in rows)))
        # floors
        if packs is None:
            packs = {}
            for mname, mid, data in disc.packs():
                if mname.endswith(".cl"): packs.setdefault(mname, data)
        cands = [("origin (exitData[0] world)", (0.0, 0.0, 0.0))]
        for i, pos, rot in exits: cands.append(("exit %d world (negated)" % i, tuple(-x for x in pos)))
        if shadows:
            cands.append(("first shadow row world (negated)", tuple(-x for x in shadows[0][3])))
            cands.append(("first shadow row as stored (the port's v0.10.3)", shadows[0][3]))
        for m, cp in colls:
            key = [k for k in packs if cp.endswith(k) or k.endswith(cp.split("/")[-1])]
            if not key: print("  collision", cp, "NOT FOUND in packs"); continue
            fl = floors(packs[key[0]])
            ys = [f[0][0][1] for f in fl]
            if not ys: print("  collision", key[0], "no floors"); continue
            print("  collision %s: %d floors, y range %.0f..%.0f" % (key[0], len(fl), min(ys), max(ys)))
            for label, p in cands:
                print("   %-45s %-28s floors below (drop, y, attr, ny): %s" % (label, p, below(fl, p)[:3]))
