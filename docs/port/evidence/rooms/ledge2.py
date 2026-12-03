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
# every floor face whose y range lies within the box y -1990..-720 near group 20's plan
cx, cz = 1111.0, 81.0
print("x\\z " + " ".join("%6d" % z for z in range(-450, 651, 75)))
for x in range(-100, 2351, 75):
    cells = []
    for z in range(-450, 651, 75):
        b = below(fl, (float(x), -1990.0, float(z)))
        y = b[0][1] if b else None
        cells.append("     ." if y is None or y > -700 else "%6d" % y)
    print("%5d " % x + " ".join(cells))
