#!/usr/bin/python3
"""zscan.py LISTFILE...: from rd_replay_tool --list --no-device output, every command from list 7
on that can change SCENE's depth (a draw with SCENE's depth attached and ZWRITE on, i.e. the
printed 'zwrite 0': RD_ZWRITE_ON = 0, rd_state.h; a clear of SCENE's depth; a shadow command),
and the draws on SCENE's colour from list 7 on (what lands between the fill's place and the
aura's paste). FILLRED's scan_plan.py read 'zwrite 1' as a write; it is RD_ZWRITE_OFF."""
import re, sys
for path in sys.argv[1:]:
    fog = None; writes = []; scene = []
    for line in open(path, errors="replace"):
        m = re.match(r"\s*(\d+):(\d+)\s+(\S+)\s+key \S+ ?(.*)", line)
        if not m:
            continue
        l, i, kind, rest = int(m.group(1)), int(m.group(2)), m.group(3), m.group(4)
        st = rest.split("|", 1)[1] if "|" in rest else ""
        tgt = re.search(r"target (\S+) depth (\S+)", st)
        zw = re.search(r"zwrite (\d)", st)
        post = re.search(r"post (\S+)", rest)
        if kind == "POST_STUB" and post and post.group(1) == "FOG" and fog is None:
            fog = "%d:%d" % (l, i)
        if l < 7:
            continue
        if kind == "CLEAR" and rest.startswith("SCENE"):
            writes.append("%d:%d CLEAR %s" % (l, i, rest[:50]))
        if kind.startswith("SHADOW"):
            writes.append("%d:%d %s" % (l, i, kind))
        if tgt and zw:
            if tgt.group(2) == "SCENE" and zw.group(1) == "0":
                writes.append("%d:%d %s %s writes SCENE's depth" % (l, i, kind, post.group(1) if post else ""))
            if tgt.group(1) == "SCENE":
                mask = re.search(r"mask ([0-9a-f]+)", st).group(1)
                ztst = re.search(r"ztst (\d)", st).group(1)
                scene.append("%d:%d %s%s z%s m%s" % (l, i, kind, ("/" + post.group(1)) if post else "", ztst, mask))
    print("%s: fog %s" % (path.split("/")[-1], fog))
    print("  SCENE depth writes from list 7: %s" % (", ".join(writes) if writes else "none"))
    print("  draws on SCENE from list 7: %s" % ", ".join(scene))
