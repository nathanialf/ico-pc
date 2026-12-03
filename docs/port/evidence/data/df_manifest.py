"""Print the DATA.DF manifest block of a disc image (archive_test manifest's format).
usage: python3 -I df_manifest.py <slug> <iso> [df_lsn_shift]"""
import struct, sys, zlib

slug, path = sys.argv[1], sys.argv[2]
shift = int(sys.argv[3]) if len(sys.argv) > 3 else 0
S = 2048
f = open(path, "rb")

def sec(n, c=1):
    f.seek(n * S); return f.read(n and c * S or c * S)

def rec_find(lsn, size, name):
    data = b"".join(sec(lsn + i) for i in range((size + S - 1) // S))
    for s in range(0, len(data), S):
        o = 0
        while o + 33 <= S and data[s + o]:
            r = data[s + o:]; ln = r[0]; nl = r[32]
            ident = r[33:33 + nl]
            if not (nl == 1 and ident[0] <= 1):
                nm = ident.split(b";")[0].rstrip(b".").upper().decode()
                if nm == name:
                    return struct.unpack("<I", r[2:6])[0], struct.unpack("<I", r[10:14])[0]
            o += ln
    raise SystemExit("not found " + name)

pvd = sec(16)
root = struct.unpack("<II", pvd[156 + 2:156 + 6] + pvd[156 + 10:156 + 14])
d = rec_find(root[0], root[1], "DFDATAS")
lsn, size = rec_find(d[0], d[1], "DATA.DF")
lsn += shift
size -= shift * S
f.seek(lsn * S)
count = struct.unpack("<I", f.read(4))[0]
dirlen = 4 + 40 * count
f.seek(lsn * S)
dirb = f.read(dirlen)
ents = []
for i in range(count):
    off, sz = struct.unpack("<II", dirb[4 + 40 * i + 32:4 + 40 * i + 40])
    assert off + sz <= size
    ents.append((off, sz))
up, camel = slug.upper(), slug[0].upper() + slug[1:]
out = ["/* BEGIN DATA.DF MANIFEST %s */" % slug,
       "#define DF_%s_SIZE %du" % (up, size), "#define DF_%s_COUNT %du" % (up, count),
       "#define DF_%s_DIR_CRC 0x%08xu" % (up, zlib.crc32(dirb)),
       "static const IcoDfManifestEntry dfMembers%s[] = {" % camel]
for off, sz in ents:
    c = 0
    pos = off
    while pos < off + sz:
        n = min(1 << 20, off + sz - pos)
        f.seek(lsn * S + pos); c = zlib.crc32(f.read(n), c); pos += n
    out.append("    {%du, %du, 0x%08xu}," % (off, sz, c))
out += ["};", "/* END DATA.DF MANIFEST %s */" % slug]
print("\n".join(out))
