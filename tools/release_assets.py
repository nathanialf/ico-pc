#!/usr/bin/env python3
"""release_assets.py: the files a GitHub release must carry, and the check.

The list is tools/release_assets.txt (16 names by pattern, each with the
group that attaches it: `local` from the maintainer's host through
`gh release create`, `arm64` from the tag's ci.yml run, `apple` from the
Apple packages workflow). Every place that names a release's files reads it
from there: the release script, the Apple packages workflow's final job and
the check after a release.

  release_assets.py list TAG [--group G]...
      the names, one a line (the release script's `gh release create`
      files: `--group local`, each under dist/).
  release_assets.py check TAG [--group G]... [--repo OWNER/NAME]
      exit 0 when the release TAG exists and holds every listed name,
      uploaded and not empty; else exit 1 naming each missing file (as a
      GitHub Actions error line when run there). Needs gh, signed in.
  release_assets.py attach TAG FILE... [--repo R] [--wait-min M] [--dry-run]
      what the workflows' attach steps run: every FILE must be a listed
      name of TAG and not empty; waits up to M minutes (default 20) for the
      release to exist, then `gh release upload --clobber` (a re-run
      replaces the file), tried three times 30 s apart (each failed try
      logged), then checks the release holds each FILE at its local size.
      --dry-run: the same checks, the upload printed and not made, the
      release only looked at (ios.yml's rehearsal).
  release_assets.py wait TAG [--repo R] [--timeout-min M] [--every S]
                    [--apple-redispatch N]
      after `gh release create`: looks every S seconds (default 60) until
      the release holds all 16 files, at most M minutes (default 150). When
      the tag's Apple packages run has ended and an Apple file is still
      missing, it starts the workflow again for the tag
      (`gh workflow run ios.yml -f tag=TAG`, at most N times, default 2; the
      workflow's own second build already covers one lost runner, so this is
      for a run that failed outright). A tag whose ci.yml run has ended
      without the arm64 files is reported with the way to make them
      (docs/BUILDING.md, "Packages"); nothing is started for it. Exit 0:
      all 16 there. Exit 1: the names still missing, each on a line.
  release_assets.py --selftest
      the list's shape and the check's logic on made-up asset lists; no
      network.

Why a check: v0.11.16's Apple run lost its macOS job to GitHub's runner
capacity ("The job was not acquired by Runner of type hosted even after
multiple attempts", run 45685575562) and the release stood without its
macOS files until the owner noticed; v0.11.5 kept 13 of 16 files for good
(an Apple-only compile error in the release's Apple run, 43331763849). The
release script waited for main's CI alone and never looked at the files the
runs after the release add.
"""

import argparse
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, "release_assets.txt")
GROUPS = ("local", "arm64", "apple")
COUNT = 16
REPO = "nathanialf/ico-pc"


def load(path=LIST):
    """[(group, pattern)] from the list file; exits on a malformed line."""
    out = []
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            if len(parts) != 2 or parts[0] not in GROUPS or "{tag}" not in parts[1]:
                sys.exit(f"{path}:{n}: expected '<{'|'.join(GROUPS)}> <name with {{tag}}>': {line}")
            out.append((parts[0], parts[1]))
    return out


def names(tag, groups=None, entries=None):
    entries = load() if entries is None else entries
    return [p.replace("{tag}", tag) for g, p in entries if not groups or g in groups]


def missing(expected, assets):
    """The expected names not on the release: absent, empty or not uploaded.
    assets: the release's `assets` list (name, size, state) from the API."""
    have = {a.get("name"): a for a in assets}
    out = []
    for n in expected:
        a = have.get(n)
        if a is None:
            out.append((n, "absent"))
        elif a.get("state", "uploaded") != "uploaded":
            out.append((n, "state " + str(a.get("state"))))
        elif not a.get("size"):
            out.append((n, "empty"))
    return out


def gh_json(args):
    r = subprocess.run(["gh"] + args, capture_output=True, text=True)
    if r.returncode != 0:
        return None, (r.stderr or r.stdout).strip()
    try:
        return json.loads(r.stdout or "null"), ""
    except json.JSONDecodeError as e:
        return None, f"gh output is not JSON: {e}"


def release_assets(repo, tag):
    """The release's assets, or None with the reason when there is no release."""
    d, err = gh_json(["api", f"repos/{repo}/releases/tags/{tag}"])
    if d is None:
        return None, err
    return d.get("assets", []), ""


def latest_run(repo, workflow, event, branch, since=None):
    """The newest run of a workflow for an event and branch (a tag's push and
    release runs carry the tag as their branch), created at or after since
    (an ISO time) when given; None when there is none."""
    q = f"repos/{repo}/actions/workflows/{workflow}/runs?per_page=20&event={event}"
    if branch:
        q += f"&branch={branch}"
    d, _ = gh_json(["api", q])
    if not d:
        return None
    for r in d.get("workflow_runs", []):
        if since and r.get("created_at", "") < since:
            continue
        return r
    return None


def say(msg):
    print(f"release_assets: {time.strftime('%H:%MZ', time.gmtime())} {msg}", flush=True)


def report_missing(tag, miss, where=""):
    gha = os.environ.get("GITHUB_ACTIONS") == "true"
    for n, why in miss:
        line = f"{tag}: {n} {why}{where}"
        print(f"::error::{line}" if gha else f"MISSING {line}", flush=True)


def cmd_list(a):
    for n in names(a.tag, a.group):
        print(n)
    return 0


def cmd_check(a):
    expected = names(a.tag, a.group)
    assets, err = release_assets(a.repo, a.tag)
    if assets is None:
        report_missing(a.tag, [(n, "absent") for n in expected], f" (no release: {err})")
        return 1
    miss = missing(expected, assets)
    if miss:
        report_missing(a.tag, miss)
        return 1
    print(f"{a.tag}: all {len(expected)} files on the release")
    return 0


def cmd_attach(a):
    listed = set(names(a.tag))
    sizes = {}
    for f in a.files:
        n = os.path.basename(f)
        if n not in listed:
            sys.exit(f"release_assets: {n} is not a file of {a.tag} (tools/release_assets.txt)")
        if not os.path.isfile(f) or os.path.getsize(f) == 0:
            sys.exit(f"release_assets: {f} is missing or empty")
        sizes[n] = os.path.getsize(f)
    deadline = time.time() + a.wait_min * 60
    while True:
        assets, err = release_assets(a.repo, a.tag)
        if assets is not None:
            break
        if time.time() >= deadline:
            report_missing(a.tag, [(n, "not attached") for n in sizes],
                           f" (no release after {a.wait_min} minutes: {err})")
            return 1
        say(f"waiting for the release {a.tag}")
        time.sleep(30)
    cmd = ["gh", "release", "upload", a.tag] + list(a.files) + ["--clobber", "--repo", a.repo]
    if a.dry_run:
        print("dry run, not made: " + " ".join(cmd))
        return 0
    for n in (1, 2, 3):
        r = subprocess.run(cmd)
        if r.returncode == 0:
            break
        say(f"upload try {n} of 3 failed (exit {r.returncode})")
        if n == 3:
            report_missing(a.tag, [(x, "upload failed") for x in sizes])
            return 1
        time.sleep(30)
    assets, err = release_assets(a.repo, a.tag)
    have = {x.get("name"): x for x in (assets or [])}
    bad = [(n, "absent after the upload" if n not in have else
            f"size {have[n].get('size')} on the release, {sz} here")
           for n, sz in sizes.items() if n not in have or have[n].get("size") != sz]
    if bad:
        report_missing(a.tag, bad)
        return 1
    for n, sz in sizes.items():
        print(f"attached to {a.tag}: {n} ({sz} bytes)")
    return 0


def cmd_wait(a):
    expected = names(a.tag)
    apple = set(names(a.tag, ["apple"]))
    arm64 = set(names(a.tag, ["arm64"]))
    deadline = time.time() + a.timeout_min * 60
    dispatched = 0
    since = None  # the creation time of the last dispatch we started
    arm64_said = False
    while True:
        assets, err = release_assets(a.repo, a.tag)
        miss = missing(expected, assets or [])
        if assets is not None and not miss:
            say(f"{a.tag}: all {len(expected)} files on the release")
            return 0
        names_missing = {n for n, _ in miss}
        if assets is None:
            say(f"{a.tag}: no release yet ({err})")
        else:
            say(f"{a.tag}: {len(expected) - len(miss)} of {len(expected)} files; waiting for "
                + ", ".join(sorted(names_missing)))
        if assets is not None and names_missing & apple:
            if since is None:
                run = latest_run(a.repo, "ios.yml", "release", a.tag)
            else:
                run = latest_run(a.repo, "ios.yml", "workflow_dispatch", "", since)
            if run and run.get("status") == "completed":
                say(f"Apple packages run {run['id']} ended {run.get('conclusion')} "
                    f"without {', '.join(sorted(names_missing & apple))}")
                if dispatched >= a.apple_redispatch:
                    say("no Apple run left to start")
                else:
                    now = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 5))
                    r = subprocess.run(["gh", "workflow", "run", "ios.yml", "-R", a.repo,
                                        "-f", f"tag={a.tag}"], capture_output=True, text=True)
                    if r.returncode == 0:
                        dispatched += 1
                        since = now
                        say(f"started the Apple packages workflow for {a.tag} again "
                            f"({dispatched} of {a.apple_redispatch})")
                    else:
                        say(f"could not start the Apple packages workflow: {r.stderr.strip()}")
            elif run is None and since is None:
                say(f"no Apple packages run for the release {a.tag} yet")
        if assets is not None and names_missing & arm64 and not arm64_said:
            run = latest_run(a.repo, "ci.yml", "push", a.tag)
            if run and run.get("status") == "completed":
                arm64_said = True
                say(f"the tag's ci run {run['id']} ended {run.get('conclusion')} without the "
                    "arm64 files: re-run its linux-arm64 job, or build them by dispatch "
                    "(docs/BUILDING.md, \"Packages\")")
        if time.time() >= deadline:
            report_missing(a.tag, miss or [(n, "absent") for n in expected],
                           f" after {a.timeout_min} minutes")
            return 1
        time.sleep(a.every)


def selftest():
    entries = load()
    assert len(entries) == COUNT, f"{LIST}: {len(entries)} entries, not {COUNT}"
    counts = {g: sum(1 for e in entries if e[0] == g) for g in GROUPS}
    assert counts == {"local": 7, "arm64": 6, "apple": 3}, counts
    all16 = names("v1.2.3", entries=entries)
    assert len(set(all16)) == COUNT, "a name is listed twice"
    assert "ico-pc-v1.2.3-macos-arm64.dmg" in all16
    assert names("v1.2.3", ["apple"], entries) == [
        "ico-pc-v1.2.3-ios-unsigned.ipa", "ico-pc-v1.2.3-macos-arm64.zip",
        "ico-pc-v1.2.3-macos-arm64.dmg"]
    full = [{"name": n, "size": 10, "state": "uploaded"} for n in all16]
    assert missing(all16, full) == []
    # v0.11.16 before its re-run: the macOS pair absent
    part = [a for a in full if "macos" not in a["name"]]
    assert [n for n, _ in missing(all16, part)] == [
        "ico-pc-v1.2.3-macos-arm64.zip", "ico-pc-v1.2.3-macos-arm64.dmg"]
    # an upload cut off: present but not uploaded, or empty
    cut = [dict(a) for a in full]
    cut[0]["state"] = "starter"
    cut[1]["size"] = 0
    assert [w for _, w in missing(all16, cut)] == ["state starter", "empty"]
    # an extra file on the release is not a failure
    assert missing(all16, full + [{"name": "x", "size": 1, "state": "uploaded"}]) == []
    print(f"release_assets selftest: ok ({COUNT} names, groups {counts})")
    return 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--selftest":
        return selftest()
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    for c in ("list", "check", "attach", "wait"):
        s = sub.add_parser(c)
        s.add_argument("tag")
        s.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY") or REPO)
        if c in ("list", "check"):
            s.add_argument("--group", action="append", choices=GROUPS)
        elif c == "attach":
            s.add_argument("files", nargs="+")
            s.add_argument("--wait-min", type=int, default=20)
            s.add_argument("--dry-run", action="store_true")
        else:
            s.add_argument("--timeout-min", type=int, default=150)
            s.add_argument("--every", type=int, default=60)
            s.add_argument("--apple-redispatch", type=int, default=2)
    a = p.parse_args()
    if a.cmd != "list" and not a.tag.startswith("v"):
        sys.exit(f"release_assets: a release tag is vX.Y.Z, not {a.tag}")
    return {"list": cmd_list, "check": cmd_check, "attach": cmd_attach,
            "wait": cmd_wait}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
