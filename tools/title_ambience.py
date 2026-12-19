#!/usr/bin/env python3
"""tools/title_ambience.py: the title stage's environment sounds on each disc, read only.

For each retail disc (a row of config/regions.txt) this reads the disc image's
boot ELF tables (through port/data/gen/SLUG/table_desc.c, as
tools/unused_content_audit.py does) and the sound banks the rows name (pack
members of DATA.DF), and prints what the game plays when the title stage
(region.h stage_title, 1 on every disc) starts its environment sounds
(ico2/fumi/sound/s_init.c soundSeEnvPlay):

  - the stage row's seEnvFirst..seEnvLast and seSegFirst..seSegLast;
  - each seEnv row: the seDef it plays, its proc (an EE address: 0 for none),
    volumeRate, maxVolumeRange, attenuator, volumeLength and its four bits;
  - the seDef: name, kind, volume, playMode, audible;
  - the bank the kind plays from (the stage's banks last first, then the
    common banks 1..6, as port/ui/gallery.c bankForDef), the seList row's
    program and tone, the bank's .hd and .bd and the packs holding them;
  - the effect's event list from the .hd (sce/libsndn2/sound.c: the SE table
    at header word 0x1C, program, tone, then the events _SgCalledTickProc
    reads) and each keyed record (the tone table at header word 0x24: VAG
    offset, ADSR words, base note, fine, volume, pan, flags) with the VAG's
    length and loop flags from the .bd.

Usage: python3 -I tools/title_ambience.py [--slug SLUG] [--root DIR]
The images: baserom/<image>.iso under --root (default: this checkout).
Reads the directories, the boot ELF and the two bank members only.  Exit 0, 77
when no image is found.
"""
import argparse
import os
import struct
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import content_table_check as ctc  # noqa: E402
import unused_content_audit as uca  # noqa: E402

SLUGS = ["pal", "jpn", "kor", "ntsc", "aug6", "jun26", "cn"]
TITLE_STAGE = 1
COMMON_BANKS = range(6, 0, -1)  # gallery.c FIRST_COMMON_BANK..LAST_COMMON_BANK, last first


class Tables:
    def __init__(self, img):
        self.img = img
        self.slug = img.slug

    def fields(self, rec):
        return self.img.fields("%s_%s" % (self.slug, rec))

    def get(self, rec, blob, field, idx=0):
        off, size, count, kind, signed, bit, width = self.fields(rec)[field]
        at = off + idx * size
        if kind == "BITS":
            v = int.from_bytes(blob[off:off + size], "little") >> bit
            return v & ((1 << width) - 1)
        if kind == "FLOAT":
            return struct.unpack_from("<f", blob, at)[0]
        return int.from_bytes(blob[at:at + size], "little", signed=bool(signed))

    def cstr(self, rec, blob, field):
        off, size, count = self.fields(rec)[field][:3]
        return blob[off:off + size * count].split(b"\0")[0].decode("latin-1")


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def vag_info(bd, start):
    """(blocks to the end flag, loop start block or None, end flag kind) of a VAG at byte start."""
    at, loop = start, None
    while at + 16 <= len(bd):
        flags = bd[at + 1]
        if flags & 4 and loop is None:
            loop = (at - start) // 16
        if flags & 1:
            return (at - start) // 16 + 1, loop, "loop" if flags & 2 else "end"
        at += 16
    return (at - start) // 16, loop, "no end flag"


def events(hd, seq_off, limit=64):
    """[(offset, status, data bytes, delta after)] from seq_off to the end event, with the
    lengths sound.c's handlers advance by in an SE context (status flags 4 and 8 set by
    SgSePlay): a byte without bit 7 reuses the last status; key on/off (A0) 4, key off (80) 3,
    controllers (B0) 3 but 1 and 2 modulation 5, 7 volume, 10 pan and 65 portamento 6, 96 SE
    loop 5; program (C0)
    and bend (E0) 2; FF 51 tempo 4; FF 2F ends; anything else is printed and stops the list
    (sound.c would not advance past it)."""
    out = []
    at = seq_off
    status = None
    for _ in range(limit):
        start = at
        b = hd[at]
        if b & 0x80:
            status = b
            ev = at  # head[4]
        else:
            ev = at - 1  # running status: head[4] one byte back
        hi = status & 0xF0
        e = hd[ev:ev + 6]
        if hi == 0xA0:
            n = 4
        elif hi == 0x80:
            n = 3
        elif hi == 0xB0:
            n = {1: 5, 2: 5, 7: 6, 10: 6, 65: 6, 96: 5}.get(e[1], 3)
            if e[1] not in (1, 2, 6, 7, 10, 64, 65, 96, 98, 99):
                out.append((start, status, e.hex(), "unhandled controller"))
                break
        elif hi in (0xC0, 0xE0):
            n = 2
        elif status == 0xFF and e[1] == 0x2F:
            out.append((start, status, e[:3].hex(), "end"))
            break
        elif status == 0xFF and e[1] == 0x51:
            n = 4
        else:
            out.append((start, status, e.hex(), "unhandled event"))
            break
        data = hd[ev:ev + n]
        at = ev + n
        dt, b = 0, 0x80
        while b & 0x80:
            b = hd[at]
            at += 1
            dt = dt << 7 | (b & 0x7F)
        out.append((start, status, data.hex(), dt))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--slug", choices=SLUGS)
    ap.add_argument("--root", default=None)
    ap.add_argument("--stage", type=int, default=TITLE_STAGE,
                    help="another stage row (to check the reader on a stage that has rows)")
    args = ap.parse_args()
    found = 0
    for slug in [args.slug] if args.slug else SLUGS:
        row = uca.disc_row(slug)

        class A:
            disc = None
            root = args.root
        path = uca.image_path(slug, row, A)
        if not os.path.exists(path):
            print("%s: no image at %s" % (slug, path))
            continue
        found += 1
        img = uca.Img(slug, path)
        t = Tables(img)
        stages = img.rows("stageData")
        env = img.rows("seEnv")
        sedef = img.rows("seDef")
        selist = img.rows("seList")
        sefile = img.rows("seFile")
        for n in (1, 2):
            print("%s: stage %d %r (%s): seEnv rows %d..%d" % (
                slug, n, t.cstr("StgPre", stages[n], "key"), t.cstr("StgPre", stages[n], "dataFile"),
                t.get("StgPre", stages[n], "seEnvFirst"), t.get("StgPre", stages[n], "seEnvLast") - 1))
        # the title screen's held stream (ico2/script/src/op.c titleAdpcm: row 56 on the
        # European disc and its family, 54 on the USA disc and the August preview, 51 on the
        # June preview, whose title is reached through actTitleShortCut_jun26)
        trow = {"ntsc": 54, "aug6": 54, "jun26": 51}.get(slug, 56)
        ad = img.rows("adpcmFile")[trow]
        print("%s: title stream: adpcmFile row %d %s, loop start %d sectors, pass %d sectors, "
              "%d Hz, %d channels" % (slug, trow, t.cstr("AdpcmDataRec", ad, "path"),
                                      t.get("AdpcmDataRec", ad, "loopStart"),
                                      t.get("AdpcmDataRec", ad, "sectors"),
                                      t.get("AdpcmDataRec", ad, "pitch"),
                                      t.get("AdpcmDataRec", ad, "channels")))
        TITLE = args.stage
        st = stages[TITLE]
        e0, e1 = t.get("StgPre", st, "seEnvFirst"), t.get("StgPre", st, "seEnvLast")
        s0, s1 = t.get("StgPre", st, "seSegFirst"), t.get("StgPre", st, "seSegLast")
        print("== %s (%s): stage %d %r, seEnv rows %d..%d, banks %d..%d, reverbDepth %d" % (
            slug, row["id"], TITLE, t.cstr("StgPre", st, "key"), e0, e1 - 1, s0, s1 - 1,
            t.get("StgPre", st, "reverbDepth")))
        members = {}
        for k, (name, _id, _sz) in enumerate(n for p in img.packs().values() for n in p):
            members.setdefault(os.path.normpath(name).lower(), name)
        for e in range(e0, e1):
            r = env[e]
            se = t.get("SeEnvDef", r, "se")
            proc = int.from_bytes(r[4:8], "little")
            print("  seEnv %d: se %d proc 0x%08X volumeRate %g maxVolumeRange %g attenuator %g "
                  "volumeLength %g ownPos %d levelHeight %d stereo %d maxVolumeType %d" % (
                      e, se, proc, t.get("SeEnvDef", r, "volumeRate"),
                      t.get("SeEnvDef", r, "maxVolumeRange"), t.get("SeEnvDef", r, "attenuator"),
                      t.get("SeEnvDef", r, "volumeLength"), t.get("SeEnvDef", r, "ownPos"),
                      t.get("SeEnvDef", r, "levelHeight"), t.get("SeEnvDef", r, "stereo"),
                      t.get("SeEnvDef", r, "maxVolumeType")))
            d = sedef[se]
            kind = t.get("SeDef", d, "kind")
            print("    seDef %d %r kind %d volume %g playMode %d audible %d check 0x%08X" % (
                se, t.cstr("SeDef", d, "name"), kind, t.get("SeDef", d, "volume"),
                t.get("SeDef", d, "playMode"), t.get("SeDef", d, "audible"),
                int.from_bytes(d[44:48], "little")))
            # the kind's row in a bank: the stage's banks last first, then the common banks
            hit = None
            for b in list(range(s1 - 1, s0 - 1, -1)) + list(COMMON_BANKS):
                rows = [j for j, k in enumerate(selist)
                        if t.get("SeKind", k, "num") == b and t.get("SeKind", k, "idx") == kind]
                if rows:
                    hit = (b, rows[-1])
                    break
            if hit is None:
                print("    no bank holds kind %d" % kind)
                continue
            b, j = hit
            prog, tone = t.get("SeKind", selist[j], "prog"), t.get("SeKind", selist[j], "tone")
            hdp = t.cstr("SeBank", sefile[b], "hdPath")
            bdp = t.cstr("SeBank", sefile[b], "bdPath")
            print("    bank %d (seList row %d): prog %d tone %d, %s + %s" % (b, j, prog, tone, hdp, bdp))
            hdm = members.get(os.path.normpath(hdp).lower())
            bdm = members.get(os.path.normpath(bdp).lower())
            if hdm is None or bdm is None:
                print("    bank members not found in any pack (hd %s, bd %s)" % (hdm, bdm))
                continue
            data = {}
            for pack in img.packs():
                names = [n for n, _i, _s in img.packs()[pack]]
                if hdm in names or bdm in names:
                    pd = img.pack_data(pack)
                    for want in (hdm, bdm):
                        key = os.path.normpath(want)
                        if key in pd and want not in data:
                            data[want] = (pack, pd[key])
                if hdm in data and bdm in data:
                    break
            hd, bd = data[hdm][1], data[bdm][1]
            print("    hd in %s (%d bytes), bd in %s (%d bytes)" % (
                data[hdm][0], len(hd), data[bdm][0], len(bd)))
            if u32(hd, 0x0C) != 0x64685353:
                print("    not an SShd header")
                continue
            se_tbl = u32(hd, 0x1C)
            tone_tbl = u32(hd, 0x24)
            ch_tbl = u32(hd, 0x20)
            n_prog = u16(hd, se_tbl)
            pe = u16(hd, se_tbl + 2 * (prog + 1))
            h = se_tbl + (pe // 2) * 2
            seq = se_tbl + u16(hd, h + 2 * (tone + 1))
            print("    SE table at 0x%X (%d programs), tone table at 0x%X, channel table at 0x%X; "
                  "events at 0x%X:" % (se_tbl, n_prog + 1, tone_tbl, ch_tbl, seq))
            evs = events(hd, seq)
            keyed = set()
            for at, status, data_hex, dt in evs:
                print("      +0x%03X %02X: %s, then %s" % (at - seq, status, data_hex, dt))
                raw = bytes.fromhex(data_hex)
                if status & 0xF0 == 0xA0 and len(raw) == 4 and raw[2] != 0:
                    keyed.add((raw[1], raw[3]))
            for note, rec_no in sorted(keyed):
                rec0 = tone_tbl + u16(hd, tone_tbl + rec_no * 2 + 2)
                base = hd[rec0 + 6]
                rec = rec0 + 8 + (note - base) * 16
                k = hd[rec:rec + 16]
                vag = u16(k, 4)
                print("      record %d (8-byte head %s) note %d: %s" % (
                    rec_no, hd[rec0:rec0 + 8].hex(), note, k.hex()))
                # SgVabOpenFakeBody: the VAG word counts 8 bytes when header word 0x7C is
                # all ones, else 16
                shift = 3 if u32(hd, 0x7C) == 0xFFFFFFFF else 4
                blocks, loop, kind_ = vag_info(bd, vag << shift)
                print("        vag word 0x%04X (<<%d = byte 0x%X): %d blocks (%d samples), "
                      "loop start block %s, %s" % (vag, shift, vag << shift, blocks, blocks * 28,
                                                   loop, kind_))
                print("        prio %d owner %d centre %d fine %d ADSR1 0x%04X ADSR2 0x%04X "
                      "[A] %d vol %d pan %d bend range %d vib %d flags 0x%02X" % (
                          k[1], k[0], k[2], struct.unpack_from("<b", k, 3)[0], u16(k, 6), u16(k, 8),
                          k[10], k[11], k[12], k[13], k[14], k[15]))
    return 0 if found else 77


if __name__ == "__main__":
    sys.exit(main())
