#!/usr/bin/env python3
"""disc_bit_reads_test.py: the North American, August 2001 and June 2001 arms read their disc's bits.

The loader moves each disc's motion-record bits to the European positions
(config/motion_bits.<disc>.txt, MotionDef rows `pal=<host bit> width=<n>
<disc>=<word>:<disc bit>`), so a twin copied from a disc's own source must
read the host bit that holds the disc's bit.  The disc's reads are recorded
here from its ELF (the address in each row).  Four sites once read the
disc's raw positions:
  - ACTGame_CommonLoop (act-game.c): the two hand nibbles, the boy's turn
    to Yorda in BOY STAND and the message block after an attack;
  - isRopeDownEndOnFloor (commonact.c): the floor test that ends a chain
    descent;
  - actAfterFly (commonact.c): the flag a landing shadow's brain restarts
    on (the US brain tests bit 0 of Act+0x20, the European bit 9);
  - ACTItemThrow (act-game.c): the throw speed (the European disc doubles
    parameter 9; the others scale their own, the June 2001 demo's
    parameter 8, by the tick rate).
Reads the sources and the config only (no build, no game).  Prints
`disc_bit_reads_test: ok`.

  disc_bit_reads_test.py [ROOT]
"""
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

failures = []


def check(cond, msg):
    if not cond:
        failures.append(msg)


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="latin-1") as f:
        return re.sub(r"/\*.*?\*/", " ", f.read(), flags=re.S)


def body(src, name):
    """the text of the function `name`'s definition, braces included"""
    m = re.search(r"^[A-Za-z_][^;{}()\n]*\b" + re.escape(name) + r"\s*\([^;{]*\)\s*\{", src, re.M)
    if not m:
        return None
    i = m.end() - 1
    depth = 0
    for j in range(i, len(src)):
        if src[j] == "{":
            depth += 1
        elif src[j] == "}":
            depth -= 1
            if depth == 0:
                return src[i:j + 1]
    return None


def bit_map(disc):
    """{(host word, host bit): (disc word, disc bit)} from config/motion_bits.<disc>.txt"""
    out = {}
    with open(os.path.join(ROOT, "config", "motion_bits.%s.txt" % disc)) as f:
        for line in f:
            m = re.match(r"MotionDef (\w+) pal=(\d+) width=(\d+) %s=(\w+):(\d+)" % disc, line)
            if m:
                for k in range(int(m.group(3))):
                    out[(m.group(1), int(m.group(2)) + k)] = (m.group(4), int(m.group(5)) + k)
    return out


def disc_bit(disc, word, bit):
    """the disc bit a host read of (word, bit) sees; the European disc's host bits are its own"""
    if disc == "pal":
        return (word, bit)
    return bit_map(disc).get((word, bit), (word, None))


# (twin, disc, the disc's own reads: name -> (word, bit), the ELF instruction)
COMMON_LOOP = [
    ("ACTGame_CommonLoop_ntsc", "ntsc", {
        "handL": ("modeBits", 8),    # SCUS_971.13 0x14858c lw 388; srl 0x8; andi 0xf
        "handR": ("modeBits", 12),   # 0x1485f0 srl 0xc
        "ik0": ("modeBits", 8),      # 0x14863c srl 0x4 (& 0xf0: the nibble at 8 times 16)
        "ik1": ("modeBits", 12),     # 0x1486b8 srl 0x8
        "gate": ("flags", 7),        # 0x1488cc lbu 392; dsrl 0x7
        "timer": ("flags", 29)}),    # 0x148cb0 lw 392; srl 0x1d
    ("ACTGame_CommonLoop_aug6", "aug6", {
        "handL": ("modeBits", 8),    # the August preview's ELF 0x146f1c srl 0x8
        "handR": ("modeBits", 12),   # 0x146f80 srl 0xc
        "ik0": ("modeBits", 8),      # 0x146fcc srl 0x4
        "ik1": ("modeBits", 12),     # 0x147048 srl 0x8
        "gate": ("flags", 7),        # 0x14725c lbu 392; dsrl 0x7
        "timer": ("flags", 29)}),    # 0x1475d0 srl 0x1d
    ("ACTGame_CommonLoop_jun26", "jun26", {
        "handL": ("modeBits", 12),   # the June 2001 demo's ELF 0x145510 lw 380; srl 0xc
        "handR": ("modeBits", 8),    # 0x145574 srl 0x8
        "ik0": ("modeBits", 12),     # 0x1455c0 srl 0x8
        "ik1": ("modeBits", 8),      # 0x14563c srl 0x4
        "gate": ("flags", 4),        # 0x145844 lw 384; srl 0x4
        "timer": ("flags", 13)}),    # 0x145b74 srl 0xd
]

HAND = r"%s = \(\(\(&motionKind\[[^\]]*\]\)\s*->modeBits\.w >>\s*(\d+)\)"
IK = r"RequestChangeHandMode\(\s*self, %d, 1,\s*motionIKEffKind\[\(\(&motionKind\[[^\]]*\]\)->modeBits\.w >> (\d+)\)"
GATE = r"self == boyGObj && s->actMode == 1 &&.*?->(flags2|flags)\s*>>\s*(\d+)\)"
TIMER = r"->(flags2|flags)(?: >> (\d+)\))? & 1\)+ \{\s*s->msgBlockTimer ="


def host_reads(b):
    r = {}
    for name in ("handL", "handR"):
        m = re.search(HAND % name, b, re.S)
        r[name] = ("modeBits", int(m.group(1))) if m else None
    for k in (0, 1):
        m = re.search(IK % k, b, re.S)
        r["ik%d" % k] = ("modeBits", int(m.group(1))) if m else None
    m = re.search(GATE, b, re.S)
    r["gate"] = (m.group(1), int(m.group(2))) if m else None
    m = re.search(TIMER, b, re.S)
    r["timer"] = (m.group(1), int(m.group(2) or 0)) if m else None
    return r


game = read("ico2/fumi/src/act-game.c")
for twin, disc, own in COMMON_LOOP:
    b = body(game, twin)
    check(b is not None, "%s: not found" % twin)
    if b is None:
        continue
    got = host_reads(b)
    for name, (word, bit) in own.items():
        h = got.get(name)
        check(h is not None, "%s: the %s read not found" % (twin, name))
        if h is None:
            continue
        sees = disc_bit(disc, h[0], h[1])
        check(sees == (word, bit), "%s: %s reads host %s bit %d, which is the %s disc's %s bit %s; "
              "the disc reads its %s bit %d" % (twin, name, h[0], h[1], disc, sees[0], sees[1], word, bit))

# the European arm (the shared body): its own bits, the European disc's
eu = body(game, "ACTGame_CommonLoop")
got = host_reads(eu or "")
for name, want in (("handL", ("modeBits", 12)), ("handR", ("modeBits", 8)), ("gate", ("flags2", 7)),
                   ("timer", ("flags2", 0))):
    check(got.get(name) == want, "ACTGame_CommonLoop (European): %s reads %s, want %s" %
          (name, got.get(name), want))

# the chain descent's floor test: every disc's code reads its flags bit 0 (SCUS_971.13 0x15e314
# lw 392; andi 0x1 in actCommonRopeDownEnd); the European disc's is host bit 4 (its own bit 4)
act = read("ico2/fumi/src/commonact.c")
for twin, disc in (("isRopeDownEndOnFloor_ntsc", "ntsc"), ("isRopeDownEndOnFloor_aug6jun26", "aug6"),
                   ("isRopeDownEndOnFloor", "pal")):
    b = body(act, twin)
    m = re.search(r"rec->flags\.word(?: >> (\d+)\))? & 1\)", b or "")
    check(m is not None, "%s: the floor test's read not found" % twin)
    if m:
        h = int(m.group(1) or 0)
        want = ("flags", 4) if disc == "pal" else ("flags", 0)
        sees = disc_bit(disc, "flags", h)
        check(sees == want, "%s: reads host flags bit %d, the %s disc's %s; the disc reads %s" %
              (twin, h, disc, sees, want))


def arm(expr, disc):
    """PAL_NTSC(a, b) and plain numbers, for actAfterFly's store"""
    m = re.fullmatch(r"\s*PAL_NTSC\((.*),(.*)\)\s*", expr)
    if m:
        expr = m.group(2) if disc == "ntsc" else m.group(1)
    expr = expr.strip().strip("()")
    m = re.fullmatch(r"1U?L*L?\s*<<\s*(\d+)", expr)
    return 1 << int(m.group(1)) if m else int(expr, 0)


# a landing shadow's brain restarts on the bit actAfterFly sets
enemy = read("ico2/fumi/src/enemy_act.c")
for after, brain, disc, word in (("actAfterFly", "subEnemyBrainMain_ntsc", "ntsc", "flags20"),
                                 ("actAfterFly", "subEnemyBrainMain", "pal", "flags20"),
                                 ("actAfterFly_aug6", "subEnemyBrainMain_aug6", "aug6", "flags18"),
                                 ("actAfterFly_jun26", "subEnemyBrainMain_jun26", "jun26", "flags18")):
    a = body(act, after) or ""
    m = re.search(r"%s\.ll \|= (.+?);" % word, a)
    check(m is not None, "%s: the after-flight store not found" % after)
    b = body(enemy, brain) or ""
    n = re.search(r"\(\(\(int\)\(sub->%s\.ll >> (\d+)\)\) & 1\) != 0\) \{\s*sub->%s\.ll &= ~" % (word, word), b)
    check(n is not None, "%s: the brain's restart test not found" % brain)
    if m and n:
        v = arm(m.group(1), disc)
        check((v >> int(n.group(1))) & 1 == 1,
              "%s (%s disc) sets %s %#x; %s restarts on bit %s" % (after, disc, word, v, brain, n.group(1)))

# the throw speed: the European disc alone doubles parameter 9 (its ELF adds); the US, the August
# preview and the June demo scale (SCUS_971.13 0x1497c8 lwc1 gameParam[9]; 0x1497d8 mul.s 60;
# 0x1497f4 div.s by the tick rate; the June demo 0x146618 lwc1 gameParam[8])
throw = body(game, "ACTItemThrow") or ""
m = re.search(r"(PAL\w*)\(\s*_ACTGame_GetParamF\(9\) \+ _ACTGame_GetParamF\(9\),\s*"
              r"_ACTGame_GetParamF\(PAL_JUN26\(9, 8\)\) \* 60\.0f /", throw)
check(m is not None, "ACTItemThrow: the throw speed's region choice not found")
if m:
    groups = m.group(1).split("_")
    for disc in ("ntsc", "aug6", "jun26", "jpn", "kor", "cn"):
        k = next((i for i, g in enumerate(groups) if disc.upper() in g), 0)
        check(k == 1, "ACTItemThrow: %s takes the European doubling on the %s disc" % (m.group(1), disc))

if failures:
    for f in failures:
        print("disc_bit_reads_test: FAIL " + f)
    sys.exit(1)
print("disc_bit_reads_test: ok")
