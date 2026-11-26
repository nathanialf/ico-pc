"""tools/code_hash_a64.py -- port/platform/code_hash.c's arm64 code hash, rules 1 to 3, and
port/render/xxh3.c's XXH3-64, in Python, for tools/state_legacy_table.py (an earlier
version's functions hashed from its released library, as this build hashes its own).
`python3 -I tools/code_hash_a64.py --selftest` checks XXH3-64 against xxHash's sanity vectors
(port/render/test/texpack_name_test.c's) and the masking against hand-made functions."""
import struct
import sys

M64 = (1 << 64) - 1
P32_1, P32_2, P32_3 = 0x9E3779B1, 0x85EBCA77, 0xC2B2AE3D
P64_1, P64_2, P64_3, P64_4, P64_5 = (0x9E3779B185EBCA87, 0xC2B2AE3D27D4EB4F, 0x165667B19E3779F9,
                                     0x85EBCA77C2B2AE63, 0x27D4EB2F165667C5)
PMX_1, PMX_2 = 0x165667919E3779F9, 0x9FB21C651E98DF25
SECRET = bytes.fromhex(
    "b8fe6c3923a44bbe7c01812cf721ad1cded46de9839097db7240a4a4b7b3671f"
    "cb79e64eccc0e578825ad07dccff7221b8084674f743248ee03590e6813a264c"
    "3c2852bb91c300cb88d0658b1b532ea371644897a20df94e3819ef46a9deacd8"
    "a8fa763fe39c343ff9dcbbc7c70b4f1d8a51e04bcdb45931c89f7ec9d9787364"
    "eac5ac8334d3ebc3c581a0fffa1363eb170ddd51b7f0da49d316552629d4689e"
    "2b16be587d47a1fc8ff8b8d17ad031ce45cb3a8f95160428afd7fbcabb4b407e")


def rd32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def rd64(b, o):
    return struct.unpack_from("<Q", b, o)[0]


def rotl(x, r):
    return ((x << r) | (x >> (64 - r))) & M64


def swap64(x):
    return int.from_bytes(x.to_bytes(8, "little"), "big")


def fold(a, b):
    p = a * b
    return (p & M64) ^ (p >> 64)


def av64(h):
    h ^= h >> 33
    h = h * P64_2 & M64
    h ^= h >> 29
    h = h * P64_3 & M64
    return h ^ (h >> 32)


def av(h):
    h ^= h >> 37
    h = h * PMX_1 & M64
    return h ^ (h >> 32)


def rrmxmx(h, n):
    h ^= rotl(h, 49) ^ rotl(h, 24)
    h = h * PMX_2 & M64
    h ^= (h >> 35) + n
    h = h * PMX_2 & M64
    return h ^ (h >> 28)


def mix16(b, o, s):
    return fold(rd64(b, o) ^ rd64(SECRET, s), rd64(b, o + 8) ^ rd64(SECRET, s + 8))


def xxh3_64(b):
    n = len(b)
    if n <= 16:
        if n > 8:
            lo = rd64(b, 0) ^ (rd64(SECRET, 24) ^ rd64(SECRET, 32))
            hi = rd64(b, n - 8) ^ (rd64(SECRET, 40) ^ rd64(SECRET, 48))
            return av((n + swap64(lo) + hi + fold(lo, hi)) & M64)
        if n >= 4:
            in64 = (rd32(b, n - 4) + (rd32(b, 0) << 32)) & M64
            return rrmxmx(in64 ^ (rd64(SECRET, 8) ^ rd64(SECRET, 16)), n)
        if n > 0:
            c = b[0] << 16 | b[n >> 1] << 24 | b[n - 1] | n << 8
            return av64(c ^ (rd32(SECRET, 0) ^ rd32(SECRET, 4)))
        return av64(rd64(SECRET, 56) ^ rd64(SECRET, 64))
    if n <= 128:
        acc = n * P64_1 & M64
        if n > 32:
            if n > 64:
                if n > 96:
                    acc += mix16(b, 48, 96) + mix16(b, n - 64, 112)
                acc += mix16(b, 32, 64) + mix16(b, n - 48, 80)
            acc += mix16(b, 16, 32) + mix16(b, n - 32, 48)
        acc += mix16(b, 0, 0) + mix16(b, n - 16, 16)
        return av(acc & M64)
    if n <= 240:
        acc = n * P64_1 & M64
        for i in range(8):
            acc += mix16(b, 16 * i, 16 * i)
        acc = av(acc & M64)
        for i in range(8, n // 16):
            acc += mix16(b, 16 * i, 16 * (i - 8) + 3)
        acc += mix16(b, n - 16, 136 - 17)
        return av(acc & M64)
    acc = [P32_3, P64_1, P64_2, P64_3, P64_4, P32_2, P64_5, P32_1]

    def accumulate(o, s):
        for i in range(8):
            v = rd64(b, o + 8 * i)
            k = v ^ rd64(SECRET, s + 8 * i)
            acc[i ^ 1] = (acc[i ^ 1] + v) & M64
            acc[i] = (acc[i] + (k & 0xFFFFFFFF) * (k >> 32)) & M64

    blocks = (n - 1) // 1024
    for blk in range(blocks):
        for s in range(16):
            accumulate(blk * 1024 + s * 64, s * 8)
        for i in range(8):
            a = acc[i]
            a ^= a >> 47
            a ^= rd64(SECRET, 192 - 64 + 8 * i)
            acc[i] = a * P32_1 & M64
    stripes = ((n - 1) - 1024 * blocks) // 64
    for s in range(stripes):
        accumulate(blocks * 1024 + s * 64, s * 8)
    accumulate(n - 64, 192 - 64 - 7)
    r = n * P64_1 & M64
    for i in range(4):
        r += fold(acc[2 * i] ^ rd64(SECRET, 11 + 16 * i), acc[2 * i + 1] ^ rd64(SECRET, 11 + 16 * i + 8))
    return av(r & M64)


def sext(v, bits):
    m = 1 << (bits - 1)
    return (v ^ m) - m


def a64_writes_v2(w):
    """code_hash.c a64_writes_v2: rules 1 and 2's decoder, kept as those rules' hashes were made"""
    rd = 1 << (w & 31)
    rn = 1 << ((w >> 5) & 31)
    opc = (w >> 22) & 3
    v = (w >> 26) & 1
    if w & 0x7C000000 == 0x14000000:
        return (0x7FFFF | 1 << 30) if w & 0x80000000 else 0
    if w & 0x0A000000 == 0x08000000:
        if w & 0x3A000000 == 0x28000000:
            out, idx = 0, (w >> 23) & 3
            if (w >> 22) & 1:
                out |= rd | 1 << ((w >> 10) & 31)
            if idx in (1, 3):
                out |= rn
            return out
        if w & 0x3B000000 == 0x39000000:
            return rd if opc and not v else 0
        if w & 0x3B200000 == 0x38000000:
            idx = (w >> 10) & 3
            out = rd if opc and not v else 0
            if idx in (1, 3):
                out |= rn
            return out
        if w & 0x3B200C00 == 0x38200800:
            return rd if opc and not v else 0
        if w & 0x3B000000 == 0x18000000:
            return rd if not v else 0
        return rd
    if w & 0x1C000000 == 0x10000000 or w & 0x0E000000 == 0x0A000000 or w & 0x1E000000 == 0x1A000000:
        return rd
    if w & 0xFFF00000 == 0xD5300000:
        return rd
    if w & 0xFE000000 == 0xD4000000 or w & 0xFFC00000 == 0xD5000000:
        return 0
    if (w & 0xFE000000 == 0xD6000000 or w & 0x7E000000 == 0x34000000 or
            w & 0x7E000000 == 0x36000000 or w & 0xFF000010 == 0x54000000):
        return 0
    if w & 0x0E000000 == 0x0E000000:
        return rd if (w & 0x5F000000 == 0x1E000000 and ((w >> 16) & 7) == 6) else 0
    return 0xFFFFFFFF


def a64_writes_v3(w):
    """code_hash.c a64_writes_v3 (rules 3, ico_code_a64_writes): the general registers written,
    by the A64 encoding tables' classes; an unknown load or store, an unallocated or SVE / SME
    word: every register"""
    rd = 1 << (w & 31)
    rn = 1 << ((w >> 5) & 31)
    rt2 = 1 << ((w >> 10) & 31)
    rs = 1 << ((w >> 16) & 31)
    call = 0x7FFFF | 1 << 30
    opc = (w >> 22) & 3
    v = (w >> 26) & 1
    if w & 0x7C000000 == 0x14000000:
        return call if w & 0x80000000 else 0
    if w & 0x7E000000 in (0x34000000, 0x36000000) or w & 0xFF000000 == 0x54000000:
        return 0
    if w & 0xFE000000 == 0xD6000000:
        return call if (w >> 21) & 3 == 1 else 0
    if w & 0xFF000000 == 0xD4000000:
        return call if (w >> 21) & 7 == 0 and w & 3 else 0
    if w & 0xFFC00000 == 0xD5000000:
        if w & 0x00200000:
            return rd
        if w & 0xFFFFF01F == 0xD503201F:
            h = (w >> 5) & 0x7F
            if h >> 3 == 1:
                return 1 << 16 | 1 << 17
            if h >> 3 == 3 or h == 7:
                return 1 << 30
            return 1 << 16 if h == 0x28 else 0
        return 0
    if w & 0x1C000000 == 0x10000000:
        return rd
    if w & 0x0A000000 == 0x08000000:
        if w & 0xBE000000 == 0x0C000000:
            return rn if w & 0x00800000 else 0
        if w & 0x3E000000 == 0x08000000:
            return rd | rt2 | rs | 1 << (((w >> 16) + 1) & 31) | rn
        if w & 0x3B000000 == 0x18000000:
            return 0 if v else rd
        if w & 0x3B000000 == 0x19000000:
            return rd | rn | rs
        if w & 0x3A000000 == 0x28000000:
            idx = (w >> 23) & 3
            out = rd | rt2 if (w >> 22) & 1 and not v else 0
            if idx in (1, 3):
                out |= rn
            return out
        if w & 0x3B000000 == 0x39000000:
            return rd if opc and not v else 0
        if w & 0x3B200000 == 0x38000000:
            idx = (w >> 10) & 3
            out = rd if opc and not v else 0
            if idx in (1, 3):
                out |= rn
            return out
        if w & 0x3B200C00 == 0x38200800:
            return rd if opc and not v else 0
        if w & 0x3B200C00 == 0x38200000 and not v:
            if w & 0xFFFFFC00 == 0xF83FD000:
                return 0xFFFFFFFF
            return rd | rs if w & 0xFFE0E000 == 0xF820A000 else rd
        if w & 0x3B200400 == 0x38200400 and not v:
            return rd | (rn if w & 0x800 else 0)
        return 0xFFFFFFFF
    if w & 0x0E000000 == 0x0A000000:
        if w & 0x3FE00000 == 0x3A400000:
            return 0
        if w & 0xFFE07C10 == 0xBA000400 or w & 0xFFFFBC1F == 0x3A00080D:
            return 0
        return rd
    if w & 0x0E000000 == 0x0E000000:
        if w & 0x5F20FC00 == 0x1E200000:
            op = (w >> 16) & 7
            return rd if op <= 1 or 4 <= op <= 6 else 0
        if w & 0x5F200000 == 0x1E000000:
            return rd if (w >> 16) & 6 == 0 else 0
        if w & 0xBFE0FC00 in (0x0E003C00, 0x0E002C00):
            return rd
        return 0
    return 0xFFFFFFFF


def a64_writes_rules(rules, w):
    return a64_writes_v3(w) if rules >= 3 else a64_writes_v2(w)


a64_writes = a64_writes_v3  # code_hash.c ico_code_a64_writes: the current rules


class Text:
    """the program's code range a patch stub may be read from (code_hash.h IcoA64Text): the
    bytes of addresses [lo, hi)"""

    def __init__(self, data, lo, hi=None):
        self.data, self.lo = data, lo
        self.hi = lo + len(data) if hi is None else hi

    def word(self, a):
        if a < self.lo or a + 4 > self.hi or a - self.lo + 4 > len(self.data):
            return None
        return rd32(self.data, a - self.lo)


def patch_site(ws, k, addr, text):
    """code_hash.c a64_patch_site (rules 3): the stub's instruction word k of the function at
    addr stands for, when it is an erratum 843419 patch site, else None"""
    w = ws[k]
    pc = addr + 4 * k
    if text is None or w & 0xFC000000 != 0x14000000:
        return None
    t = pc + sext(w & 0x3FFFFFF, 26) * 4
    if addr <= t < addr + 4 * len(ws) or t < text.lo or t > text.hi or text.hi - t < 8:
        return None
    s0, s1 = text.word(t), text.word(t + 4)
    if s0 is None or s1 is None:
        return None
    if s0 & 0x3B000000 != 0x39000000 or s1 & 0xFC000000 != 0x14000000 or \
            t + 4 + sext(s1 & 0x3FFFFFF, 26) * 4 != pc + 4:
        return None
    for back in (2, 3):
        if k >= back:
            a, apc = ws[k - back], pc - 4 * back
            if a & 0x9F000000 == 0x90000000 and apc & 0xFFF in (0xFF8, 0xFFC) and a & 31 == (s0 >> 5) & 31:
                return s0
    return None


def unpatch(ws, addr, text):
    """code_hash.c ico_code_a64_unpatch: the words with every patch site replaced, and the
    number of sites"""
    out, sites = list(ws), 0
    if text is None:
        return out, 0
    for k in range(2, len(ws)):
        s0 = patch_site(out, k, addr, text)
        if s0 is not None:
            out[k] = s0
            sites += 1
    return out, sites


def a64_page_uses(ws, addr, n, seed=None, writes=a64_writes_v2):
    """code_hash.c a64_flow and mask_a64_pages (rules 2 and 3, by the rules' decoder `writes`):
    the ADD (immediate) and load/store (unsigned offset) words whose base register may hold an
    ADRP page on some path through the function's own branches (a forward data-flow to a fixed
    point: an ADRP makes its register a page, a MOV copies one, any other write ends one, an
    unknown instruction ends all; B and B.cond, CBZ, TBZ inside the function lead to their
    target, BR (a jump table) to every word, B and RET nowhere else).  seed (k, rd): the page one
    ADRP at word k makes, alone (port/platform/state_xbuild.c adrp_users_page: code_hash.h
    ico_code_a64_flow from that word)"""
    words = len(ws)
    succ = []
    for k, w in enumerate(ws):
        pc, nxt, t = addr + 4 * k, [k + 1], None
        if w & 0xFC000000 == 0x14000000:
            t, nxt = pc + sext(w & 0x3FFFFFF, 26) * 4, []
        elif w & 0xFF000010 == 0x54000000 or w & 0x7E000000 == 0x34000000:
            t = pc + sext((w >> 5) & 0x7FFFF, 19) * 4
            if w & 0xFF00001F == 0x5400000E:  # b.al
                nxt = []
        elif w & 0x7E000000 == 0x36000000:
            t = pc + sext((w >> 5) & 0x3FFF, 14) * 4
        elif w & 0xFE000000 == 0xD6000000 and (w >> 21) & 3 != 1:  # br, ret, eret (not blr)
            # br: a jump table's case, any word of the function (what a page register holds
            # there reaches every case); ret, eret: none
            nxt = list(range(words)) if ((w >> 21) & 0xF) == 0 else []
        if t is not None and addr <= t < addr + n and (t - addr) % 4 == 0:
            nxt.append((t - addr) // 4)
        succ.append([x for x in nxt if x < words])
    into = [0] * words
    seen = [False] * words
    if seed is None and words:
        seen[0] = True
    work = list(range(words)) if seed is None else [seed[0]]
    first = seed
    while work:
        k = work.pop()
        if first is None and not seen[k]:
            continue
        w, v = ws[k], into[k]
        wr = writes(w)
        if first is not None:
            out, first = 1 << seed[1], None
        elif wr == 0xFFFFFFFF:
            out = 0
        else:
            out = v & ~wr
            d = w & 31
            if seed is None and w & 0x9F000000 == 0x90000000 and d not in (29, 31):
                out |= 1 << d
            elif w & 0xFFE0FFE0 == 0xAA0003E0 and (v >> ((w >> 16) & 31)) & 1 and d not in (29, 31):
                out |= 1 << d
        for j in succ[k]:
            if not seen[j] or out & ~into[j]:
                seen[j] = True
                into[j] |= out
                work.append(j)
    return [k for k, w in enumerate(ws)
            if seen[k] and (w & 0x7F800000 == 0x11000000 or w & 0x3B000000 == 0x39000000)
            and (into[k] >> ((w >> 5) & 31)) & 1]


def mask_a64(code, addr, rules=3, text=None):
    """code_hash.c ico_code_hash_text's arm64 part: mask_a64 (rules 1) and, for rules 2 and 3,
    mask_a64_pages, by the rules' decoder; rules 3 over the words with the erratum patch sites
    read through text (a Text, None: none) replaced.  The masked words and the kept length in
    bytes"""
    n = len(code)
    words = n // 4
    raw = [rd32(code, 4 * k) for k in range(words)]
    ws = unpatch(raw, addr, text if rules >= 3 else None)[0]
    writes = a64_writes_v3 if rules >= 3 else a64_writes_v2
    pend, keep, out = 0, 0, []
    for k, w in enumerate(ws):
        pc, m = addr + 4 * k, w
        if w & 0x7C000000 == 0x14000000:
            t = pc + sext(w & 0x3FFFFFF, 26) * 4
            if t < addr or t - addr >= n:
                m = w & 0xFC000000
        elif w & 0xFF000010 == 0x54000000 or w & 0x7E000000 == 0x34000000 or w & 0x3B000000 == 0x18000000:
            t = pc + sext((w >> 5) & 0x7FFFF, 19) * 4
            if t < addr or t - addr >= n:
                m = w & ~(0x7FFFF << 5) & 0xFFFFFFFF
        elif w & 0x7E000000 == 0x36000000:
            t = pc + sext((w >> 5) & 0x3FFF, 14) * 4
            if t < addr or t - addr >= n:
                m = w & ~(0x3FFF << 5) & 0xFFFFFFFF
        elif w & 0x9F000000 == 0x10000000:
            t = pc + sext(((w >> 5) & 0x7FFFF) << 2 | ((w >> 29) & 3), 21)
            if t < addr or t - addr >= n:
                m = w & 0x9F00001F
        elif w & 0x9F000000 == 0x90000000:
            m = w & 0x9F00001F
        elif (w & 0x7F800000 == 0x11000000 or w & 0x3B000000 == 0x39000000) and (pend >> ((w >> 5) & 31)) & 1:
            m = w & ~(0xFFF << 10) & 0xFFFFFFFF
        out.append(m)
        wr = writes(w)
        pend = 0 if wr == 0xFFFFFFFF else pend & ~wr
        if w & 0x9F000000 == 0x90000000 and (w & 31) not in (29, 31):
            pend |= 1 << (w & 31)
    for k, w in enumerate(raw):
        if w != 0 and w != 0xD503201F:
            keep = 4 * (k + 1)
    if rules >= 2:
        for k in a64_page_uses(ws, addr, n, writes=writes):
            out[k] &= ~(0xFFF << 10) & 0xFFFFFFFF
    b = b"".join(struct.pack("<I", m) for m in out) + code[4 * words:]
    if n > 4 * words:
        keep = n
    return b[:keep]


def code_hash(code, addr, rules=3, text=None):
    return xxh3_64(mask_a64(code, addr, rules, text)) if code else xxh3_64(b"")


# --- what a paused thread can hold (code_hash.c ico_code_a64_page_carried) ---

A64_CARRY = 0x1FF | (0x3FF << 19)  # x0-x8 (arguments, indirect result) and x19-x28
A64_CALL_KILL = 0x7FFFF | 1 << 30   # a call: x0-x18 and x30 hold nothing of the caller's after it

def a64_must_writes(w):
    """the registers the word surely writes (liveness: an over-claimed write would end tracking
    of a page that lives); 0 for the classes the hash's decoder over-claims"""
    if w & 0x7C000000 == 0x14000000:
        return 0
    if w & 0x0A000000 == 0x08000000:
        if w & 0x3E000000 == 0x08000000 or w & 0x3B000000 == 0x19000000:
            return 0  # exclusive, ordered, CAS; RCpc unscaled, MTE, MOPS
        if (w & 0xFFC00000) == 0xF9800000 or (w & 0xFFE00400) == 0xF8800000 or \
                (w & 0xFFE00C00) == 0xF8A00800 or (w & 0xFF000000) == 0xD8000000:
            return 0  # PRFM, PRFUM
        if w & 0x3B200C00 == 0x38200000:
            return 0  # atomics
    r = a64_writes_v3(w)
    return 0 if r == 0xFFFFFFFF else r

def a64_carries(w, regs, n, j, any_out=False):
    """1 when word j (entered with the page in regs) may hand it to a paused thread; any_out: a
    branch out of the function hands on every register (it may be a jump to a cold part of the
    function that comes back, not a tail call)"""
    f = lambda b: (regs >> b) & 1
    rt, rn, rt2, rm = w & 31, (w >> 5) & 31, (w >> 10) & 31, (w >> 16) & 31
    carry = regs & A64_CARRY
    if a64_writes_v3(w) == 0xFFFFFFFF:
        return regs != 0  # not understood
    if w & 0x7C000000 == 0x14000000:
        if w & 0x80000000:
            return carry != 0  # BL
        t = j + sext(w & 0x3FFFFFF, 26)
        return not (0 <= t < n) and (regs != 0 if any_out else carry != 0)  # B out: a tail call
    if w & 0xFF000000 == 0x54000000 or w & 0x7E000000 == 0x34000000:
        t = j + sext((w >> 5) & 0x7FFFF, 19)
        return not (0 <= t < n) and (regs != 0 if any_out else carry != 0)
    if w & 0x7E000000 == 0x36000000:
        t = j + sext((w >> 5) & 0x3FFF, 14)
        return not (0 <= t < n) and (regs != 0 if any_out else carry != 0)
    if w & 0xFE000000 == 0xD6000000:
        return carry != 0  # BLR, BR (tail call or jump table), RET
    if w & 0xFFE0FFE0 == 0xAA0003E0:
        return False  # MOV: followed
    if w & 0x7F800000 == 0x11000000:  # ADD/SUB (immediate), 64-bit
        if f(rn) and ((w >> 10) & 0xFFF) == 0 and not (w >> 30) & 1:
            return False  # ADD #0: a copy, followed (copies)
        return False      # a base use: the result is no page
    if w & 0x9F000000 in (0x90000000, 0x10000000):
        return False
    if w & 0x3B000000 == 0x39000000 or w & 0x3B200000 == 0x38000000:
        store = ((w >> 22) & 3) == 0
        return bool(store and not (w >> 26) & 1 and f(rt))
    if w & 0x3B200C00 == 0x38200800:
        store = ((w >> 22) & 3) == 0
        return bool(store and not (w >> 26) & 1 and f(rt)) or bool(f(rm))
    if w & 0x3A000000 == 0x28000000:
        store = not (w >> 22) & 1
        return bool(store and not (w >> 26) & 1 and (f(rt) or f(rt2)))
    if w & 0x0A000000 == 0x08000000:
        return bool(f(rt) or f(rt2) or f(rm) or f(rn))  # other loads and stores
    if w & 0x1C000000 == 0x10000000:
        if w & 0x1F800000 == 0x12800000:
            return ((w >> 29) & 3) == 3 and bool(f(rt))
        return bool(f(rn) or (w & 0x1F800000 == 0x13800000 and f(rm)))
    if w & 0x0E000000 == 0x0A000000:
        return bool(f(rn) or f(rm) or (w & 0x1F000000 == 0x1B000000 and f(rt2)))
    if w & 0x0E000000 == 0x0E000000:
        return bool(f(rn))
    if w & 0xFFC00000 == 0xD5000000:
        return bool(f(rt))  # MSR, SYS read Rt
    return bool(f(rt) or f(rn) or f(rt2) or f(rm))

def page_carried(ws, k, any_out=False):
    """code_hash.c ico_code_a64_page_carried (any_out: _out): 1 when the page the ADRP at word k of
    the function (its words ws, patch sites replaced) makes may be held by a paused thread
    (code_hash.h)"""
    n = len(ws)
    rd = ws[k] & 31
    into = [0] * n
    seen = [False] * n
    queued = [False] * n
    work = []

    def push(j, v):
        if 0 <= j < n and (not seen[j] or v & ~into[j]):
            seen[j] = True
            into[j] |= v
            if not queued[j]:
                queued[j] = True
                work.append(j)
    # after the ADRP
    push(k + 1, 1 << rd)
    while work:
        j = work.pop()
        queued[j] = False
        w, v = ws[j], into[j]
        if v == 0:
            continue
        if a64_carries(w, v, n, j, any_out):
            return True
        if w & 0xFC000000 == 0x94000000 or (w & 0xFE000000 == 0xD6000000 and (w >> 21) & 3 == 1):
            out = v & ~A64_CALL_KILL & ~a64_must_writes(w)
        else:
            out = v & ~a64_must_writes(w)
            d = w & 31
            if w & 0xFFE0FFE0 == 0xAA0003E0 and (v >> ((w >> 16) & 31)) & 1 and d not in (29, 31):
                out |= 1 << d
            if w & 0xFF800000 == 0x91000000 and (v >> ((w >> 5) & 31)) & 1 and ((w >> 10) & 0xFFF) == 0 and d not in (29, 31):
                out |= 1 << d  # ADD Xd, Xn, #0
        nxt = [j + 1]
        if w & 0xFC000000 == 0x14000000:
            nxt = [j + sext(w & 0x3FFFFFF, 26)]
        elif w & 0xFF000010 == 0x54000000 or w & 0x7E000000 == 0x34000000:
            nxt.append(j + sext((w >> 5) & 0x7FFFF, 19))
            if w & 0xFF00001F == 0x5400000E: nxt = nxt[1:]
        elif w & 0x7E000000 == 0x36000000:
            nxt.append(j + sext((w >> 5) & 0x3FFF, 14))
        elif w & 0xFE000000 == 0xD6000000 and (w >> 21) & 3 != 1:
            # BR: a jump table's case, any word (a carrying register there escaped already);
            # RET, ERET: none
            nxt = list(range(n)) if ((w >> 21) & 0xF) == 0 else []
        for t in nxt:
            push(t, out)
    return False


# --- paused frames: port/platform/state_frames.c's analysis of one function, in Python ------------
# (state_frames.h says what each part is for and why it is sound; the corpus' "frame",
# "sources" and "dead" lines, made here, are checked against the C twin by code_hash_corpus_test)

FR_UNKNOWN, FR_PAC, FR_RECORD, FR_UNSAVED, FR_EARLY, FR_SP, FR_SHRINK, FR_SPJOIN, FR_SAVEOVER, \
    FR_FP, FR_ALIGN, FR_OUT, FR_CALLPOP, FR_SETUPST, FR_UNREACHED = range(1, 16)
FR_ADRP, FR_ENTRY, FR_FOREIGN = 1, 2, 3
FR_F_LOAD, FR_F_CALL, FR_F_ARG, FR_F_FRAME, FR_F_ADD, FR_F_OTHER = range(1, 7)
FR_ARGS = 0x1FF  # x0-x8: what a branch out or a return hands on
FR_CALL_REGS = 0x1FFFFFFF  # x0-x28: what a call hands on (its callee may read any of them)


def fr_trim(ws):
    """the words up to the last one that is not padding (zero, NOP), as the hash keeps them"""
    n = len(ws)
    while n > 0 and ws[n - 1] in (0, 0xD503201F):
        n -= 1
    return n


def fr_pac_sign(w):
    """PACIAZ, PACIASP, PACIBZ, PACIBSP: the return address signed"""
    return (w & 0xFFFFF01F) == 0xD503201F and 0x18 <= ((w >> 5) & 0x7F) <= 0x1B


def fr_flow(w):
    """a branch, call, return or exception: the end of the entry run"""
    return (w & 0x7C000000) == 0x14000000 or (w & 0xFF000000) in (0x54000000, 0xD4000000) or \
        (w & 0x7E000000) in (0x34000000, 0x36000000) or (w & 0xFE000000) == 0xD6000000


def fr_is_call(w):
    """BL, BLR (and its PAC forms)"""
    return (w & 0xFC000000) == 0x94000000 or \
        ((w & 0xFE000000) == 0xD6000000 and ((w >> 21) & 7) == 1)


def fr_mem(w):
    """a load or store: a dict for the immediate forms (load, rn, rt, rt2 (None), v, x (a 64-bit
    general register or pair), off: its first byte from the base before any write-back, width,
    wb), "reg" for a register offset, "other" for every other kind; None for no load or store"""
    if (w & 0x0A000000) != 0x08000000:
        return None
    rn, rt, v = (w >> 5) & 31, w & 31, (w >> 26) & 1
    if (w & 0x3A000000) == 0x28000000:  # pairs
        opc, ld, idx = (w >> 30) & 3, (w >> 22) & 1, (w >> 23) & 3
        stgp = not v and opc == 1 and not ld
        sc = (4 << opc) if v else (16 if stgp else (8 if opc & 2 else 4))
        return dict(load=bool(ld), rn=rn, rt=rt, rt2=(w >> 10) & 31, v=v, x=not v and opc == 2,
                    off=0 if idx == 1 else sext((w >> 15) & 0x7F, 7) * sc,
                    width=16 if stgp else 2 * sc, wb=idx in (1, 3), step=sc, stgp=stgp)
    size, opc = (w >> 30) & 3, (w >> 22) & 3
    width = 16 if (v and size == 0 and opc & 2) else 1 << size
    load = bool(opc & 1) if v else opc != 0
    if (w & 0x3B000000) == 0x39000000:  # unsigned offset
        return dict(load=load, rn=rn, rt=rt, rt2=None, v=v, x=not v and size == 3 and opc < 2,
                    off=((w >> 10) & 0xFFF) * width, width=width, wb=False, step=0, stgp=False)
    if (w & 0x3B200000) == 0x38000000:  # the 9-bit forms
        idx = (w >> 10) & 3
        return dict(load=load, rn=rn, rt=rt, rt2=None, v=v, x=not v and size == 3 and opc < 2,
                    off=0 if idx == 1 else sext((w >> 12) & 0x1FF, 9), width=width,
                    wb=idx in (1, 3), step=0, stgp=False)
    if (w & 0x3B200C00) == 0x38200800:
        return "reg"
    return "other"


def fr_sp_step(w, st, fp):
    """CFA - sp after the word from st before it (fp: CFA - x29, None while it is not set):
    (state, 0), or (None, FR_SP) for a move of sp this reader does not follow"""
    rn, rd = (w >> 5) & 31, w & 31
    if (w & 0x1F800000) == 0x11000000:  # ADD/SUB (immediate)
        if rd != 31 or (w >> 29) & 1:
            return st, 0
        if not (w >> 31) & 1:
            return None, FR_SP
        imm = ((w >> 10) & 0xFFF) << (12 if (w >> 22) & 1 else 0)
        sub = (w >> 30) & 1
        if rn == 31:
            return (st + imm if sub else st - imm), 0
        if rn == 29 and fp is not None:
            return (fp + imm if sub else fp - imm), 0
        return None, FR_SP
    if (w & 0x1F200000) == 0x0B200000:  # ADD/SUB (extended register): sp by a register
        return (None, FR_SP) if rd == 31 and not (w >> 29) & 1 else (st, 0)
    if (w & 0x1F800000) == 0x12000000:  # logical (immediate): Rd 31 is sp, but for ANDS
        return (None, FR_SP) if rd == 31 and ((w >> 29) & 3) != 3 else (st, 0)
    if (w & 0x0A000000) != 0x08000000 or rn != 31:
        return st, 0
    m = fr_mem(w)
    if isinstance(m, dict):
        if not m["wb"]:
            return st, 0
        if (w & 0x3A000000) == 0x28000000:
            if m["stgp"]:
                return None, FR_SP
            return st - sext((w >> 15) & 0x7F, 7) * m["step"], 0
        return st - sext((w >> 12) & 0x1FF, 9), 0
    if m == "reg":
        return st, 0
    if (w & 0x3B200400) == 0x38200400 and (w & 0x800):
        return None, FR_SP  # LDRAA/LDRAB write-back
    if (w & 0xBE000000) == 0x0C000000 and (w & 0x00800000):
        return None, FR_SP  # SIMD structures, post-index
    if (w & 0x3B000000) == 0x19000000:
        return None, FR_SP  # RCpc, tags, memory copy and set
    return st, 0


def fr_sp_stores(w, st):
    """the 64-bit registers a store through sp puts in the frame: [(reg, is_d, CFA - slot)]"""
    m = fr_mem(w)
    if not isinstance(m, dict) or m["load"] or m["rn"] != 31:
        return []
    base = st - m["off"]
    if (w & 0x3A000000) == 0x28000000:
        if m["x"] or (m["v"] and m["width"] == 16):
            return [(m["rt"], m["v"], base), (m["rt2"], m["v"], base - 8)]
        return []
    if m["x"] or (m["v"] and m["width"] == 8):
        return [(m["rt"], m["v"], base)]
    return []


def fr_setup(ws, n):
    """the frame the entry run sets up: a dict (size, fp, rec, save: x19..x28's CFA - slot or 0,
    dsaved, end, is_setup) or (error, word)"""
    st, fp, r29, r30 = 0, None, None, None
    save, dsaved, written, end = [0] * 10, 0, 0, 0
    marks = set()
    for j in range(n):
        w = ws[j]
        if fr_pac_sign(w):
            return FR_PAC, j
        if fr_flow(w) or a64_writes_v3(w) == 0xFFFFFFFF:
            break
        nst, e = fr_sp_step(w, st, fp)
        if e:
            return e, j
        wr = a64_writes_v3(w)
        if nst < st or ((wr >> 29) & 1 and (w & 0xFFC003FF) != 0x910003FD):
            break  # sp moved up or x29 written: the epilogue of a function with no call before it
        setup = nst != st
        for reg, isd, off in fr_sp_stores(w, st):
            if off <= 0:
                continue  # above the CFA: no slot of this frame
            if isd:
                if 8 <= reg <= 15 and not (dsaved >> (reg - 8)) & 1:
                    dsaved |= 1 << (reg - 8)
                    setup = True
            elif 19 <= reg <= 28 and save[reg - 19] == 0:
                if (written >> (reg - 19)) & 1:
                    return FR_EARLY, j
                save[reg - 19] = off
                setup = True
            elif reg == 29 and r29 is None:
                r29, setup = off, True
            elif reg == 30 and r30 is None:
                r30, setup = off, True
        if (w & 0xFFC003FF) == 0x910003FD:  # ADD x29, sp, #imm
            fp, setup = st - ((w >> 10) & 0xFFF), True
        written |= (wr >> 19) & 0x3FF
        if setup:
            end = j + 1
            marks.add(j)
        st = nst
    if r29 is None or r30 != r29 - 8 or fp != r29:
        return FR_RECORD, end
    if st <= 0 or st % 16 or st > 1 << 30:
        return FR_ALIGN, end
    return dict(size=st, fp=fp, rec=r29, save=save, dsaved=dsaved, end=end, is_setup=marks)


def fr_succ(ws, n, j, st, size, end):
    """the words after word j inside the function (st: CFA - sp at it); None when a branch by
    register is neither a tail call (the frame popped) nor a jump table (the frame set)"""
    w = ws[j]
    nx = [j + 1] if j + 1 < n else []
    # a branch that leaves the function is a tail call only with the frame popped (st 0); with
    # it set it goes to code the analysis does not see (a GCC .cold part that comes back): "out"
    if (w & 0xFC000000) == 0x14000000:
        t = j + sext(w & 0x3FFFFFF, 26)
        return [t] if 0 <= t < n else ([] if st == 0 else "out")
    if (w & 0xFF000000) == 0x54000000 or (w & 0x7E000000) == 0x34000000:
        t = j + sext((w >> 5) & 0x7FFFF, 19)
        if not 0 <= t < n and st != 0:
            return "out"
        out = [] if (w & 0xFF00001F) == 0x5400000E else nx
        return out + ([t] if 0 <= t < n else [])
    if (w & 0x7E000000) == 0x36000000:
        t = j + sext((w >> 5) & 0x3FFF, 14)
        if not 0 <= t < n and st != 0:
            return "out"
        return nx + ([t] if 0 <= t < n else [])
    if (w & 0xFE000000) == 0xD6000000:
        opc = (w >> 21) & 7  # BR, BLR, RET and their PAC forms alike
        if opc == 1:
            return nx
        if opc == 0:
            if st == 0:
                return []
            return "table" if st == size else None
        return []
    return nx


class FrFn:
    """one function's analysis (state_frames.c IcoFrameFn): err (0, or FR_* at word `at`), its
    setup, CFA - sp before each word (None: unreached), each word's successors and predecessors"""

    def __init__(self, ws):
        self.ws, self.n = ws, fr_trim(ws)
        self.err, self.at, self.su, self.state, self.pred, self.succ = 0, 0, None, None, None, None
        s = fr_setup(ws, self.n)
        if isinstance(s, tuple):
            self.err, self.at = s
            if s[0] == FR_RECORD:  # no frame at the entry: one set up later is shrink-wrapping
                for j in range(s[1], self.n):
                    st, e = fr_sp_step(ws[j], 1 << 30, None)
                    if not e and st > 1 << 30:
                        self.err, self.at = FR_SHRINK, j
                        break
            return
        self.su = s
        n = self.n
        for j in range(n):
            w = ws[j]
            wr = a64_writes_v3(w)
            if wr == 0xFFFFFFFF:
                self.err, self.at = FR_UNKNOWN, j
                return
            if fr_pac_sign(w):
                self.err, self.at = FR_PAC, j
                return
            for r in range(10):
                if (wr >> (19 + r)) & 1 and s["save"][r] == 0:
                    self.err, self.at = FR_UNSAVED, j
                    return
        # the stack pointer over the function's own branches; a jump table (a BR with the
        # frame set) leads to every word after the setup that runs with the frame set: the
        # words its other paths do not reach are taken one at a time, in order, as such
        # targets, each followed before the next
        state = [None] * n
        succ = [[] for _ in range(n)]
        tables = []
        state[0] = 0
        work = [0]
        nxt = s["end"]
        while True:
            while work:
                j = work.pop()
                w, st = ws[j], state[j]
                nst, e = fr_sp_step(w, st, s["fp"] if j >= s["end"] else None)
                if e:
                    self.err, self.at = e, j
                    return
                if (j >= s["end"] and nst > st) or nst < 0 or nst > 1 << 30:
                    self.err, self.at = (FR_SHRINK if j >= s["end"] and nst > st else FR_SPJOIN), j
                    return
                sc = fr_succ(ws, n, j, nst, s["size"], s["end"])
                if sc is None or sc == "out":
                    self.err, self.at = (FR_SPJOIN if sc is None else FR_OUT), j
                    return
                if sc == "table":
                    tables.append(j)
                    continue
                succ[j] = sc
                for t in sc:
                    if state[t] is None:
                        state[t] = nst
                        work.append(t)
                    elif state[t] != nst:
                        self.err, self.at = FR_SPJOIN, t
                        return
            if not tables:
                break
            while nxt < n and state[nxt] is not None:
                nxt += 1
            if nxt == n:
                break
            state[nxt] = s["size"]
            work.append(nxt)
        for j in tables:
            succ[j] = [t for t in range(s["end"], n) if state[t] == s["size"]]
        slots = [s["rec"], s["rec"] - 8] + [o for o in s["save"] if o]
        for j in range(n):
            if state[j] is None or j in s["is_setup"]:
                continue
            m = fr_mem(ws[j])
            # x29 after the setup: only reloaded from the record's slot (an epilogue)
            if (a64_writes_v3(ws[j]) >> 29) & 1:
                ok = isinstance(m, dict) and m["load"] and not m["v"] and m["rn"] == 31
                if ok:
                    c0 = state[j] - m["off"]
                    ok = (m["rt"] == 29 and c0 == s["rec"]) or (m["rt2"] == 29 and c0 - 8 == s["rec"])
                if not ok:
                    self.err, self.at = FR_FP, j
                    return
            if not isinstance(m, dict) or m["load"] or m["rn"] not in (29, 31):
                continue
            c0 = (state[j] if m["rn"] == 31 else s["fp"]) - m["off"]
            if any(c0 - m["width"] < o and o - 8 < c0 for o in slots):
                self.err, self.at = FR_SAVEOVER, j
                return
        # a call made with the frame not at its size (popped): its callee's stack arguments would be
        # another frame's words
        for j in range(n):
            if state[j] is not None and fr_is_call(ws[j]) and state[j] != s["size"]:
                self.err, self.at = FR_CALLPOP, j
                return
        # a setup word stores only the save or record it sets up
        for j in sorted(s["is_setup"]):
            m = fr_mem(ws[j])
            if not isinstance(m, dict) or m["load"]:
                continue
            sl = fr_sp_stores(ws[j], state[j])
            ok = bool(sl) and m["rn"] == 31
            for reg, isd, off in sl:
                if isd:
                    ok = ok and 8 <= reg <= 15
                elif 19 <= reg <= 28:
                    ok = ok and s["save"][reg - 19] == off
                elif reg == 29:
                    ok = ok and off == s["rec"]
                elif reg == 30:
                    ok = ok and off == s["rec"] - 8
                else:
                    ok = False
            if not ok:
                self.err, self.at = FR_SETUPST, j
                return
        # no access through x29 reachable from its reload (x29 is then the caller's)
        work = [t for j in range(n) if state[j] is not None and j not in s["is_setup"] and
                (a64_writes_v3(ws[j]) >> 29) & 1 for t in succ[j]]
        seen = set()
        while work:
            j = work.pop()
            if j in seen:
                continue
            seen.add(j)
            m = fr_mem(ws[j])
            if m is not None and (ws[j] >> 5) & 31 == 29:
                self.err, self.at = FR_FP, j
                return
            work.extend(succ[j])
        # every word reached, but padding (a C++ landing pad is entered by the unwinder, not by a
        # branch: its code would not be seen); a jump table reaches every word already
        if not tables:
            for j in range(n):
                if state[j] is None and ws[j] not in (0, 0xD503201F):
                    self.err, self.at = FR_UNREACHED, j
                    return
        self.state, self.succ = state, succ
        self.pred = [[] for _ in range(n)]
        for j in range(n):
            for t in succ[j]:
                self.pred[t].append(j)


def fr_w32(w, r):
    """1 when the word surely writes x<r> as a 32-bit value (zero above bit 31)"""
    if (w & 0x1C000000) == 0x10000000 and (w & 0x1F000000) != 0x10000000:
        return not (w >> 31) & 1 and (w & 31) == r
    if (w & 0x0E000000) == 0x0A000000:
        return not (w >> 31) & 1 and (w & 31) == r and a64_writes_v3(w) != 0
    m = fr_mem(w)
    if not isinstance(m, dict) or not m["load"] or m["v"]:
        return False
    size, opc = (w >> 30) & 3, (w >> 22) & 3
    if (w & 0x3A000000) == 0x28000000:
        return size == 0 and (m["rt"] == r or m["rt2"] == r)
    return m["rt"] == r and ((size < 3 and opc == 1) or (size < 2 and opc == 3))


def fr_sources(fn, k, reg):
    """the definitions of x<reg> that reach word k (before it runs): (sorted [(kind, word, x)],
    excluded), kind FR_ADRP (word: the ADRP), FR_ENTRY (x: the register at the entry),
    FR_FOREIGN (word: the writer, x: FR_F_*); excluded counts the 32-bit writes passed over (a
    copy of xzr is passed over too, uncounted)"""
    ws, out, seen, excl = fn.ws, set(), set(), set()
    work = [(k, reg)]
    while work:
        j, r = work.pop()
        if (j, r) in seen:
            continue
        seen.add((j, r))
        if j == 0:
            out.add((FR_ENTRY, 0, r) if 19 <= r <= 28 else (FR_FOREIGN, 0, FR_F_ARG))
        for p in fn.pred[j]:
            w = ws[p]
            if not (a64_writes_v3(w) >> r) & 1:
                work.append((p, r))
                continue
            rd = w & 31
            if (w & 0x9F000000) == 0x90000000 and rd == r:
                out.add((FR_ADRP, p, r))
            elif (w & 0xFFE0FFE0) == 0xAA0003E0 and rd == r:
                m = (w >> 16) & 31
                if m == 31:
                    pass  # xzr: 0, never a page (not counted: no size of the word needed)
                elif m in (29, 30):
                    out.add((FR_FOREIGN, p, FR_F_FRAME))
                else:
                    work.append((p, m))
            elif (w & 0xFF800000) == 0x91000000 and rd == r:
                if (w >> 10) & 0x1FFF:
                    out.add((FR_FOREIGN, p, FR_F_ADD))
                elif (w >> 5) & 31 in (29, 31):
                    out.add((FR_FOREIGN, p, FR_F_FRAME))
                else:
                    work.append((p, (w >> 5) & 31))
            elif fr_w32(w, r):
                excl.add(p)
            elif fr_is_call(w) or (w & 0xFE000000) == 0xD6000000:
                out.add((FR_FOREIGN, p, FR_F_CALL))
            elif fr_mem(w) is not None:
                out.add((FR_FOREIGN, p, FR_F_LOAD))
            else:
                out.add((FR_FOREIGN, p, FR_F_OTHER))
    return sorted(out), len(excl)


def fr_reads(w):
    """the general registers x0-x30 the word may read (over-claimed where unsure; never 31: sp is
    fr_reads_sp's, xzr holds nothing)"""
    rt, rn, rt2, rm = w & 31, (w >> 5) & 31, (w >> 10) & 31, (w >> 16) & 31
    b = lambda *rs: sum(1 << r for r in set(rs) if r != 31)
    if (w & 0x7C000000) == 0x14000000 or (w & 0xFF000000) in (0x54000000, 0xD4000000):
        return 0
    if (w & 0x7E000000) in (0x34000000, 0x36000000):
        return b(rt)
    if (w & 0xFE000000) == 0xD6000000:
        return b(rn, rt)
    if (w & 0xFFC00000) == 0xD5000000:
        return 0 if w & 0x200000 else b(rt)
    if (w & 0x1C000000) == 0x10000000:
        if (w & 0x1F000000) == 0x10000000:
            return 0
        if (w & 0x1F800000) == 0x12800000:
            return b(rt) if ((w >> 29) & 3) == 3 else 0
        if (w & 0x1F800000) == 0x13000000:
            return b(rn) | (b(rt) if ((w >> 29) & 3) == 1 else 0)
        if (w & 0x1F800000) == 0x13800000:
            return b(rn, rm)
        return b(rn)
    if (w & 0x0A000000) == 0x08000000:
        m = fr_mem(w)
        if isinstance(m, dict):
            if m["load"] or m["v"]:
                return b(rn)
            return b(rn, rt) | (b(m["rt2"]) if m["rt2"] is not None else 0)
        if m == "reg":
            return b(rn, rm) | (b(rt) if not (w >> 26) & 1 and ((w >> 22) & 3) == 0 else 0)
        return b(rt, rn, rt2, rm)
    if (w & 0x0E000000) == 0x0A000000:
        return b(rn, rm, rt2)
    if (w & 0x0E000000) == 0x0E000000:
        return b(rn)
    return b(rt, rn, rt2, rm)


def fr_reads_sp(w):
    """1 when the word reads sp: an ADD/SUB (immediate or extended register) from it, or a load or
    store based on it"""
    if (w >> 5) & 31 != 31:
        return False
    return (w & 0x1F000000) == 0x11000000 or (w & 0x1F200000) == 0x0B200000 or \
        (w & 0x0A000000) == 0x08000000


def fr_compare(w):
    """a word that only sets the flags: CMP, CMN, TST (Rd xzr), CCMP, CCMN"""
    if (w & 0x1FE00000) == 0x1A400000:
        return True
    if (w & 31) != 31 or not (w >> 29) & 1:
        return False
    return (w & 0x1F000000) in (0x11000000, 0x0B000000) or \
        ((w & 0x1F000000) == 0x0A000000 and ((w >> 29) & 3) == 3) or \
        ((w & 0x1F800000) == 0x12000000 and ((w >> 29) & 3) == 3)


def fr_frame_reads(fn):
    """(escapes, every, reads): whether the frame's address may leave the function's own loads
    and stores through sp and x29 (a register made from sp or x29, or loaded from the frame
    record's x29, stored, used as a base, handed to a call in x0-x28 or to a branch out or a return
    in x0-x8), whether a load reads the frame at an offset not known, and the (CFA - first byte,
    width) of every load through sp or x29 (state_frames.c)"""
    ws, n, s, st = fn.ws, fn.n, fn.su, fn.state
    into = [None] * n
    into[0] = 0
    work, reads, every = [0], set(), False
    while work:
        j = work.pop()
        w, t = ws[j], into[j]
        fa = t | 1 << 29  # the frame's addresses: x29 and the registers made from sp or x29
        new = 0
        m = fr_mem(w)
        if j in s["is_setup"]:
            pass
        elif isinstance(m, dict):
            stored = 0 if m["load"] or m["v"] else \
                (1 << m["rt"]) | ((1 << m["rt2"]) if m["rt2"] is not None else 0)
            if stored & fa & ~(1 << 31) or (m["rn"] == 29 and m["wb"]):
                return True, every, reads
            if m["rn"] in (29, 31):
                if m["load"]:
                    if m["rn"] == 29 and j < s["end"]:
                        every = True
                    else:
                        c0 = (st[j] if m["rn"] == 31 else s["fp"]) - m["off"]
                        reads.add((c0, m["width"]))
                        # the frame record's x29 is the caller's frame pointer: a register
                        # loaded from it holds a frame address (x29 itself: the epilogue)
                        ww = m["step"] or m["width"]
                        for r, c in [(m["rt"], c0)] + ([(m["rt2"], c0 - ww)] if m["rt2"] is not None
                                                       else []):
                            if c - ww < s["rec"] and s["rec"] - 8 < c and \
                                    (m["v"] or r not in (29, 31)):
                                if m["v"]:
                                    return True, every, reads
                                new |= 1 << r
            elif (fa >> m["rn"]) & 1:
                return True, every, reads
        elif m is not None:
            rn = (w >> 5) & 31
            if fr_reads(w) & fa & ~(1 << rn) or (rn != 29 and (fa >> rn) & 1):
                return True, every, reads
            if rn in (29, 31):
                every = True
        else:
            src = fr_reads(w) & fa
            if src or fr_reads_sp(w):
                rd, rn = w & 31, (w >> 5) & 31
                if fr_compare(w):
                    pass
                elif (w & 0xFF000000) in (0x91000000, 0xD1000000) and not (w >> 23) & 1 and \
                        rd not in (29, 31) and (rn == 31 or (fa >> rn) & 1):
                    new = 1 << rd  # ADD/SUB Xd, <a frame address>, #imm
                elif (w & 0xFFE0FFE0) == 0xAA0003E0 and rd not in (29, 31):
                    new = 1 << rd  # MOV Xd, <a frame address>
                elif (w & 0x1F800000) == 0x11000000 and rd == 31 and rn in (29, 31) and \
                        not (w >> 29) & 1:
                    pass  # sp from sp or x29: the epilogue
                else:
                    return True, every, reads
        if fr_flow(w) and t & (FR_CALL_REGS if fr_is_call(w) else FR_ARGS):
            return True, every, reads
        out = (t & ~a64_must_writes(w)) | new
        if fr_is_call(w):
            out &= ~A64_CALL_KILL
        for q in fn.succ[j]:
            if into[q] is None or out & ~into[q]:
                into[q] = (into[q] or 0) | out
                work.append(q)
    return False, every, reads


def fr_reads_above(fn, at, fr=None):
    """1 when the function may read the 8 bytes at CFA + at (at >= 0: its caller's frame, where
    stack arguments lie): its frame's address leaves it, a load reads at an offset not known, or a
    load through sp or x29 covers them"""
    esc, every, reads = fr if fr is not None else fr_frame_reads(fn)
    if esc or every:
        return True
    return any(-c < at + 8 and at < -c + wd for c, wd in reads)


def fr_slot_stored(fn, off):
    """1 when a word of the function after its setup may store into the frame word at CFA - off: a
    store through sp or x29 at a known offset covering it, or any other access through sp or x29
    (its offset not known): what its callees may then read as their stack arguments"""
    ws, s, st = fn.ws, fn.su, fn.state
    for j in range(fn.n):
        if st[j] is None or j in s["is_setup"]:
            continue
        m = fr_mem(ws[j])
        if m is None:
            continue
        rn = (ws[j] >> 5) & 31
        if not isinstance(m, dict):
            if rn in (29, 31):
                return True
            continue
        if m["load"] or m["rn"] not in (29, 31):
            continue
        c0 = (st[j] if m["rn"] == 31 else s["fp"]) - m["off"]
        if c0 - m["width"] < off and off - 8 < c0:
            return True
    return False


def fr_tails(fn):
    """the function's tail calls (reached, with its frame popped): [(word, kind, disp)], kind 1 a
    B, B.cond, CBZ or TBZ out of it (disp: its target's offset from the word, in words), 2 a BR
    (its target not known)"""
    ws, n, out = fn.ws, fn.n, []
    for j in range(n):
        if fn.state is None or fn.state[j] != 0:
            continue
        w = ws[j]
        d = None
        if (w & 0xFC000000) == 0x14000000:
            d = sext(w & 0x3FFFFFF, 26)
        elif (w & 0xFF000000) == 0x54000000 or (w & 0x7E000000) == 0x34000000:
            d = sext((w >> 5) & 0x7FFFF, 19)
        elif (w & 0x7E000000) == 0x36000000:
            d = sext((w >> 5) & 0x3FFF, 14)
        elif (w & 0xFE000000) == 0xD6000000 and ((w >> 21) & 7) == 0:
            out.append((j, 2, 0))
            continue
        if d is not None and not 0 <= j + d < n:
            out.append((j, 1, d))
    return out


def fr_restores(fn, j, b):
    """state_frames.c restores: what a word the form takes does to the record's two registers (bit
    0 x29, bit 1 x30 reloaded from the frame record)"""
    w, s, st = fn.ws[j], fn.su, fn.state
    m = fr_mem(w)
    if isinstance(m, dict):
        if not m["load"] or m["v"]:
            return b
        c0 = (st[j] if m["rn"] == 31 else s["fp"]) - m["off"]
        ww = m["step"] or m["width"]
        for r, c in [(m["rt"], c0)] + ([(m["rt2"], c0 - ww)] if m["rt2"] is not None else []):
            if r == 29:
                b = b | 1 if ww == 8 and c == s["rec"] else b & ~1
            elif r == 30:
                b = b | 2 if ww == 8 and c == s["rec"] - 8 else b & ~2
        return b
    return b & ~2 if (a64_writes_v3(w) >> 30) & 1 else b


def fr_quiet_after(fn, k):
    """state_frames.c ico_frames_quiet_after: (0, 0) when every word reachable from word k + 1 (the
    paused call's return) is one of the form's (state_frames.h): NOP or BTI; a branch inside the
    function; an immediate-offset load or store through sp or x29 inside the frame as it is set
    there (an epilogue's pop included); RET with sp back at the CFA and x29 and x30 reloaded from
    the frame record on the path; data processing that neither reads nor writes sp or x29, but
    the epilogue's move of sp up; and the function's frame address never leaves it.  Else (1, the
    first word that is not one of them: a call, a branch out, a BR, a system or exception word, an
    exclusive or atomic access, an access of the stack outside the frame, any load or store through
    a register other than sp and x29...)"""
    ws, n, s, st = fn.ws, fn.n, fn.su, fn.state
    esc, every, _ = fr_frame_reads(fn)
    if esc or every:
        return 1, k
    seen, work = set(), [(k + 1, 0)] if k + 1 < n else []
    while work:
        j, rb = work.pop()
        if (j, rb) in seen:
            continue
        seen.add((j, rb))
        w = ws[j]
        ok = False
        t = None
        nb = rb
        if st[j] is None:
            return 1, j
        if (w & 0xFFFFF01F) == 0xD503201F:
            ok = ((w >> 5) & 0x7F) in (0x00, 0x20, 0x22, 0x24, 0x26)  # NOP, BTI
        elif (w & 0xFC000000) == 0x14000000:
            t = j + sext(w & 0x3FFFFFF, 26)
        elif (w & 0xFF000000) == 0x54000000 or (w & 0x7E000000) == 0x34000000:
            t = j + sext((w >> 5) & 0x7FFFF, 19)
        elif (w & 0x7E000000) == 0x36000000:
            t = j + sext((w >> 5) & 0x3FFF, 14)
        elif (w & 0xFFFFFC1F) == 0xD65F0000:
            # RET: sp back at the CFA, x29 and x30 the record's (reloaded on this path)
            ok = (w >> 5) & 31 == 30 and st[j] == 0 and rb == 3
        elif (w & 0x0A000000) == 0x08000000:
            m = fr_mem(w)
            rn = (w >> 5) & 31
            if isinstance(m, dict) and rn in (29, 31):
                c0 = (st[j] if rn == 31 else s["fp"]) - m["off"]
                nst, e = fr_sp_step(w, st[j], s["fp"])
                ok = not e and nst <= st[j] and c0 - m["width"] >= 0 and c0 <= st[j] and \
                    not (rn == 29 and m["wb"])
                nb = fr_restores(fn, j, rb)
        elif (w & 0x1C000000) == 0x10000000 or (w & 0x0E000000) in (0x0A000000, 0x0E000000):
            nst, e = fr_sp_step(w, st[j], s["fp"])
            wr = a64_writes_v3(w)
            if e or wr == 0xFFFFFFFF:
                ok = False
            elif nst != st[j]:
                ok = nst < st[j] and (w & 0x1F800000) == 0x11000000 and (w >> 5) & 31 in (29, 31)
            else:
                ok = not (wr >> 29) & 1 and not fr_reads_sp(w) and \
                    not (fr_reads(w) >> 29) & 1
            nb = fr_restores(fn, j, rb)
        if t is not None:
            ok = not fr_is_call(w) and 0 <= t < n
        if not ok:
            return 1, j
        work.extend((q, nb) for q in fn.succ[j] if (q, nb) not in seen)
    return 0, 0


def fr_slot_dead(fn, off, fr=None):
    """1 when the frame word at CFA - off is one no instruction can read: the frame's address
    never leaves the function and no load through sp or x29 covers its 8 bytes"""
    esc, every, reads = fr if fr is not None else fr_frame_reads(fn)
    if esc or every:
        return False
    return not any(c - wd < off and off - 8 < c for c, wd in reads)


CORPUS = "test/code_hash_a64_corpus.txt"  # beside this tool: the twins' corpus


def corpus_text(stubs):
    """the code range a corpus entry's stubs make: [lowest, highest + 8), zeros between"""
    if not stubs:
        return None
    lo, hi = min(stubs), max(stubs) + 8
    b = bytearray(hi - lo)
    for t, (w0, w1) in stubs.items():
        struct.pack_into("<II", b, t - lo, w0, w1)
    return Text(bytes(b), lo, hi)


def corpus_hashes(addr, ws, stubs):
    code = b"".join(struct.pack("<I", w) for w in ws)
    text = corpus_text(stubs)
    return [code_hash(code, addr, r, text) for r in (1, 2, 3)]


def read_corpus(path):
    """the corpus' entries {name: (addr, words, stubs, hashes)} and its relations"""
    ent, rel, cur = {}, [], None
    for line in open(path):
        t = line.split()
        if not t or t[0].startswith("#"):
            continue
        if t[0] == "fn":
            cur = ent[t[1]] = [int(t[2], 16), [], {}, None]
        elif t[0] == "from":
            b = ent[t[2]]
            cur = ent[t[1]] = [int(t[3], 16), list(b[1]), dict(b[2]), None]
        elif t[0] == "w":
            cur[1].extend(int(x, 16) for x in t[1:])
        elif t[0] == "set":
            cur[1][int(t[1])] = int(t[2], 16)
        elif t[0] == "stubs":
            cur[2] = {}
        elif t[0] == "stub":
            cur[2][int(t[1], 16)] = (int(t[2], 16), int(t[3], 16))
        elif t[0] == "hash":
            cur[3] = [int(x, 16) for x in t[1:4]]
        elif t[0] in ("same", "differ"):
            rel.append((t[0], t[1], t[2], int(t[3])))
        elif t[0] == "writes":
            rel.append((t[0], int(t[1], 16), int(t[2], 16), int(t[3], 16)))
        elif t[0] in ("carried", "carriedout"):
            rel.append((t[0], t[1], int(t[2]), int(t[3])))
        elif t[0] in ("frame", "sources", "dead", "above", "stored", "tails", "quiet"):
            rel.append((t[0], t[1], [int(x, 16) if ":" not in x else x for x in t[2:]], None))
        else:
            raise ValueError("code_hash_a64: corpus line %r" % line)
    return ent, rel


def corpus_frame_line(kind, name, fn, args):
    """a frame, sources or dead line's values as this twin makes them, for its first fields:
    frame: ERR AT SIZE FP REC DSAVED S19..S28 (0 after an error); sources K REG: EXCL N
    KIND:AT:X...; dead OFF: 1 or 0"""
    if kind == "frame":
        if fn.err:
            return [fn.err, fn.at] + [0] * 14
        s = fn.su
        return [0, 0, s["size"], s["fp"], s["rec"], s["dsaved"]] + s["save"]
    if kind == "sources":
        k, reg = args[0], args[1]
        src, ex = fr_sources(fn, k, reg)
        return [k, reg, ex, len(src)] + ["%x:%x:%x" % t for t in src]
    off = args[0]
    if kind == "above":
        return [off, int(fr_reads_above(fn, off))]
    if kind == "quiet":
        q, at = fr_quiet_after(fn, off)
        return [off, int(not q), at]
    if kind == "stored":
        return [off, int(fr_slot_stored(fn, off))]
    if kind == "tails":
        t = fr_tails(fn)
        return [len(t)] + ["%x:%x:%x" % (j, k, d & 0xFFFFFFFF) for j, k, d in t]
    return [off, int(fr_slot_dead(fn, off))]


def check_corpus(path):
    bad = []
    ent, rel = read_corpus(path)
    got = {}
    for nm, (addr, ws, stubs, want) in ent.items():
        got[nm] = corpus_hashes(addr, ws, stubs)
        if got[nm] != want:
            bad.append("corpus %s: %s, the file says %s" % (nm, got[nm], want))
    fns = {}

    def frfn(name):
        if name not in fns:
            addr, ws, stubs, _ = ent[name]
            fns[name] = FrFn(unpatch(ws, addr, corpus_text(stubs))[0])
        return fns[name]
    for kind, x, y, r in rel:
        if kind in ("frame", "sources", "dead", "above", "stored", "tails", "quiet"):
            got_r = corpus_frame_line(kind, x, frfn(x), y)
            if got_r != y:
                bad.append("corpus: %s %s: %s, the file says %s" % (kind, x, got_r, y))
            continue
        if kind in ("carried", "carriedout"):
            addr, ws, stubs, _ = ent[x]
            uw = unpatch(ws, addr, corpus_text(stubs))[0]
            got_c = int(page_carried(uw, y, kind == "carriedout"))
            if got_c != r:
                bad.append("corpus: %s %s %d: %d, the file says %d" % (kind, x, y, got_c, r))
            continue
        if kind == "writes":
            if a64_writes_v3(x) != y or a64_writes_v2(x) != r:
                bad.append("corpus: writes %08x: %08x %08x, the file says %08x %08x" %
                           (x, a64_writes_v3(x), a64_writes_v2(x), y, r))
            continue
        if (got[x][r - 1] == got[y][r - 1]) != (kind == "same"):
            bad.append("corpus: rules %d should find %s and %s %s" % (r, x, y, kind))
    return bad, len(ent), len(rel)


def selftest():
    vec = {0: 0x2D06800538D394C2, 1: 0xC44BDFF4074EECDB, 6: 0x27B56A84CD2D7325, 12: 0xA713DAF0DFBB77E7,
           24: 0xA3FE70BF9D3510EB, 48: 0x397DA259ECBA1F11, 80: 0xBCDEFBBB2C47C90A, 195: 0xCD94217EE362EC3A,
           403: 0xCDEB804D65C6DEA4, 512: 0x617E49599013CB6B, 2048: 0xDD59E2C3A5F038E0,
           2099: 0xC6B9D9B3FC9AC765, 2240: 0x6E73A90539CF2948, 2367: 0xCB37AEB9E5D361ED}
    buf = bytearray(2367)
    gen = 2654435761
    for i in range(2367):
        buf[i] = gen >> 56
        gen = gen * 11400714785074694797 & M64
    bad = [n for n, h in vec.items() if xxh3_64(bytes(buf[:n])) != h]
    # a page kept in x19 across a loop: used before its ADRP's place, reached by the backward
    # branch; masked by rules 2 only
    f = struct.pack("<5I", 0x14000002, 0xF9400260, 0x90000013, 0x17FFFFFE, 0)  # b +8; ldr x0,[x19]; adrp x19; b -8
    g = struct.pack("<5I", 0x14000002, 0xF9400660, 0x90000013, 0x17FFFFFE, 0)  # ldr x0,[x19,#8]
    if mask_a64(f, 0x1000, 1) == mask_a64(g, 0x1000, 1) or mask_a64(f, 0x1000, 2) != mask_a64(g, 0x1000, 2):
        bad.append("rules 2")
    import os
    cb, ne, nr = check_corpus(os.path.join(os.path.dirname(os.path.abspath(__file__)), CORPUS))
    bad += cb
    print("code_hash_a64: the corpus' %d functions and %d relations under rules 1 to 3" % (ne, nr))
    print("code_hash_a64: %s" % ("ok" if not bad else "FAIL %s" % bad))
    return 0 if not bad else 1


if __name__ == "__main__":
    sys.exit(selftest() if "--selftest" in sys.argv else 2)
