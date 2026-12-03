# Input (not in the repo): the retail discs as ico/baserom/Ico_<region>.iso under the
# working directory, read through tools/content_table_check.py (run with the repository's
# tools/ importable). Kept as the source docs/port/GAME_FEATURES.md cites.
import sys
sys.path.insert(0, "tools")
src = open("docs/port/evidence/rooms/rooms.py").read()
head = src.split("for slug, (iso, boot, OL")[0]
exec(head)
disc = Disc("ico/baserom/Ico_PAL.iso", "SCES_507.60", disc_df_shift("pal"))
packs = {}
for mname, mid, data in disc.packs():
    if mname.endswith(".cl"): packs.setdefault(mname, data)
key = [k for k in packs if k.endswith("st08a.cl")]
fl = floors(packs[key[0]])
cx, fy, cz = 1111.0, -1323.7, 81.0
y0 = fy - 20.0
print("centre", below(fl, (cx, y0, cz))[:2])
for axis, sgn in (("z", 1), ("z", -1), ("x", 1), ("x", -1)):
    row = []
    for d in (25, 50, 100, 150, 200, 300, 400, 500, 750, 1000, 1200):
        p = (cx + sgn*d, y0, cz) if axis == "x" else (cx, y0, cz + sgn*d)
        b = below(fl, p)
        row.append((d, round(b[0][1], 1) if b else None))
    print("  %s%s" % ("+" if sgn > 0 else "-", axis), row)
