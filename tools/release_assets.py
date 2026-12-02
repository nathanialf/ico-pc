#!/usr/bin/env python3
"""release_assets.py: the files a GitHub release must carry, built onto a draft and checked before it is published.

The list is tools/release_assets.txt (16 names by pattern, each with the
group that attaches it: `local` from the maintainer's host through
`gh release create --draft`, `arm64` from ci.yml's linux-arm64 job, `apple`
from the Apple packages workflow, ios.yml). Every place that names a
release's files reads it from there.

A release is never visible before its sixteen files are on it. The order
(docs/BUILDING.md, "Packages"):

  1. the tag pushed; `gh release create TAG --draft` with the seven local
     files (a draft is listed only for those with push access);
  2. `build TAG`: this script dispatches ci.yml and ios.yml on the tag
     (`--ref TAG`, input tag=TAG), watches both runs, and dispatches a
     workflow again (at most --redispatch times) when its run ended without
     its files; the runs attach their files to the draft;
  3. `check TAG --draft`: the draft holds all sixteen, uploaded, not empty;
  4. `publish TAG`: the same check and more, then
     `gh release edit TAG --draft=false`. Nothing else publishes; a failed
     check publishes nothing.

  release_assets.py list TAG [--group G]...
      the names, one a line (`--group local`: the files given to
      `gh release create`, each under dist/).
  release_assets.py check TAG [--group G]... [--draft] [--repo OWNER/NAME]
      exit 0 when the release TAG exists (with --draft: and is still a
      draft) and holds every listed name, uploaded and not empty; else exit
      1 naming each missing file (as a GitHub Actions error line there).
  release_assets.py attach TAG FILE... [--repo R] [--wait-min M]
                    [--draft-only] [--dry-run]
      the workflows' attach steps: every FILE must be a listed name of TAG
      and not empty; waits up to M minutes (default 20) for the release.
      On a draft: `gh release upload --clobber` (a second run replaces its
      files; no player sees a draft). On a published release: only the
      files absent, empty or unfinished there are uploaded, a good file is
      never replaced (so a run for a published release is harmless);
      --draft-only refuses a published release (the rehearsal). Three tries
      30 s apart, then each file's size on the release must equal the
      local one. --dry-run: the checks, the upload printed and not made.
  release_assets.py build TAG [--ref REF] [--group G]... [--rehearse]
                    [--timeout-min M] [--every S] [--redispatch N]
      the CI-built groups (arm64, apple; default both) onto the draft TAG:
      for each group whose files are not all on it, a dispatched run
      already going on REF is followed, else its workflow is dispatched on
      REF (default TAG) with tag=TAG (and rehearse=true with --rehearse);
      every S seconds (default 60) the runs and the draft are looked at; a
      run that ended with its files missing is dispatched again, at most N
      more times (default 2; ios.yml's own second build already covers one
      lost macOS runner). A group is done when its files are on the draft
      and its run has ended. Exit 0: every group done. Exit 1 (each missing
      file named, the runs' addresses printed): a group failed after its
      dispatches, or M minutes passed (default 180). Run it again to
      resume: a group whose files are on the draft is not built again.
  release_assets.py publish TAG [--repo R]
      publishes the draft TAG only when the git tag exists on GitHub, the
      draft holds all sixteen files and no dispatched ci.yml or ios.yml run
      on TAG is still going (it could replace a file while players fetch
      it); then checks the published release again. Exit 1 publishes
      nothing. A release already published is only checked.
  release_assets.py rehearse [--tag T] [--ref REF] [--keep] [build options]
      the build path end to end without a release: a throwaway draft T
      (default v0.0.0, which must be no git tag and no published release)
      aimed at REF (default main), `build T --ref REF --rehearse` (ios.yml's
      first builds stop on purpose so its second builds run; ci.yml skips
      its tag check), `check T --draft --group arm64 --group apple`, then
      the draft deleted (kept with --keep). Never publishes.
  release_assets.py --selftest
      the list's shape, the check, the attach policy, the build's decisions
      and the publish guard on made-up releases and runs; no network.

Why: v0.11.16's Apple run lost its macOS job to GitHub's runner capacity
("The job was not acquired by Runner of type hosted even after multiple
attempts", run 45685575562) and the published release stood without its
macOS files until the owner noticed; v0.11.5 kept 13 of 16 files for good
(43331763849). Those runs were started by the release's publication, so a
release was always seen before its files. A draft release's `created`
event triggers no workflow (GitHub's "Events that trigger workflows",
release), so the runs are dispatched instead (workflow_dispatch on the tag;
the REST dispatch answers with the run's id).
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
CI_GROUPS = ("arm64", "apple")
# the workflow that builds and attaches each CI-built group
WORKFLOW = {"arm64": "ci.yml", "apple": "ios.yml"}
COUNT = 16
REPO = "nathanialf/ico-pc"
REHEARSAL_TAG = "v0.0.0"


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
    assets: the release's assets (name, size, state)."""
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


# ---- GitHub, through gh (GH is the one seam the selftest replaces) ----

def run_gh(args, stdin=None):
    """(exit code, stdout, stderr) of gh with args."""
    r = subprocess.run(["gh"] + args, input=stdin, capture_output=True, text=True)
    return r.returncode, r.stdout, r.stderr


GH = run_gh


def gh_json(args, stdin=None):
    rc, out, err = GH(args, stdin)
    if rc != 0:
        return None, (err or out).strip()
    try:
        return json.loads(out or "null"), ""
    except json.JSONDecodeError as e:
        return None, f"gh output is not JSON: {e}"


def release(repo, tag):
    """The release named by tag, draft or published ({isDraft, assets, url}),
    or None with the reason. `gh release view` finds a draft by its tag name
    too (cli/cli pkg/cmd/release/shared/fetch.go, fetchDraftRelease); the
    REST "Get a release by tag name" returns a published release only."""
    for t in (1, 2, 3):
        d, err = gh_json(["release", "view", tag, "--repo", repo, "--json", "isDraft,assets,url,tagName"])
        # "release not found" is an answer; a network error is tried again
        if d is not None or "not found" in err.lower() or t == 3:
            return d, err
        time.sleep(10)


def tag_exists(repo, tag):
    d, _ = gh_json(["api", f"repos/{repo}/git/ref/tags/{tag}"])
    return isinstance(d, dict) and d.get("ref") == f"refs/tags/{tag}"


def run_info(repo, run_id):
    return gh_json(["api", f"repos/{repo}/actions/runs/{run_id}"])


def dispatched_runs(repo, workflow, ref, since=None):
    """The workflow_dispatch runs of workflow on ref (a run on a tag carries
    the tag as its branch), newest first, made at or after since (ISO time)
    when given; None when GitHub did not answer."""
    d, _ = gh_json(["api", f"repos/{repo}/actions/workflows/{workflow}/runs"
                    f"?event=workflow_dispatch&branch={ref}&per_page=20"])
    if not isinstance(d, dict):
        return None
    return [r for r in d.get("workflow_runs", [])
            if not since or r.get("created_at", "") >= since]


def dispatch(repo, workflow, ref, inputs):
    """Dispatch workflow on ref; (run id, "") or (None, reason). The REST
    dispatch answers 200 with workflow_run_id (GitHub's REST "Create a
    workflow dispatch event"); when an answer carries none, the newest
    dispatched run on ref made since the call is taken."""
    since = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 10))
    body = json.dumps({"ref": ref, "inputs": inputs})
    rc, out, err = GH(["api", "-X", "POST", f"repos/{repo}/actions/workflows/{workflow}/dispatches",
                       "--input", "-"], body)
    if rc != 0:
        return None, (err or out).strip()
    try:
        rid = json.loads(out).get("workflow_run_id") if out.strip() else None
    except (json.JSONDecodeError, AttributeError):
        rid = None
    if rid:
        return int(rid), ""
    for _ in range(12):
        runs = dispatched_runs(repo, workflow, ref, since)
        if runs:
            return int(runs[0]["id"]), ""
        time.sleep(10)
    return None, f"dispatched, but no run of {workflow} on {ref} appeared in 2 minutes"


def say(msg):
    print(f"release_assets: {time.strftime('%H:%MZ', time.gmtime())} {msg}", flush=True)


def report_missing(tag, miss, where=""):
    gha = os.environ.get("GITHUB_ACTIONS") == "true"
    for n, why in miss:
        line = f"{tag}: {n} {why}{where}"
        print(f"::error::{line}" if gha else f"MISSING {line}", flush=True)


# ---- the decisions, kept free of GitHub for the selftest ----

def attach_plan(listed_sizes, rel, draft_only):
    """What attach uploads: (names, clobber, refusal). On a draft every file,
    replacing; on a published release only the files not good there,
    replacing only a broken one (a good file is never replaced)."""
    if rel.get("isDraft"):
        return sorted(listed_sizes), True, ""
    if draft_only:
        return [], False, "the release is published and this attach is for a draft only"
    up = sorted(n for n, _ in missing(sorted(listed_sizes), rel.get("assets", [])))
    present = {a.get("name") for a in rel.get("assets", [])}
    return up, any(n in present for n in up), ""


def decide(files_missing, run, dispatches, allowed):
    """One group's next step in `build`: 'done', 'wait', 'dispatch' or
    'failed'. run: None (no run followed) or {status, conclusion};
    dispatches: the runs this build started or followed; allowed: how many
    it may (1 + redispatch)."""
    ended = run is None or run.get("status") == "completed"
    if not files_missing:
        return "done" if ended else "wait"
    if not ended:
        return "wait"
    return "dispatch" if dispatches < allowed else "failed"


def publish_refusals(tag, rel, expected, tag_ok, going):
    """Why the draft must not be published (empty: it may be). going: the
    dispatched runs on the tag still queued or in progress."""
    why = []
    if not tag_ok:
        why.append(f"no git tag {tag} on GitHub (publishing would make one at the draft's target)")
    for n, w in missing(expected, rel.get("assets", [])):
        why.append(f"{n} {w}")
    for r in going:
        why.append(f"run {r.get('id')} ({r.get('name')}) is still {r.get('status')}: "
                   "it could replace a file after publication")
    return why


# ---- commands ----

def cmd_list(a):
    for n in names(a.tag, a.group):
        print(n)
    return 0


def cmd_check(a):
    expected = names(a.tag, a.group)
    rel, err = release(a.repo, a.tag)
    if rel is None:
        report_missing(a.tag, [(n, "absent") for n in expected], f" (no release: {err})")
        return 1
    if a.draft and not rel.get("isDraft"):
        print(f"{a.tag}: the release is published, not a draft", flush=True)
        return 1
    miss = missing(expected, rel.get("assets", []))
    if miss:
        report_missing(a.tag, miss)
        return 1
    print(f"{a.tag}: all {len(expected)} files on the {'draft' if rel.get('isDraft') else 'release'}",
          flush=True)
    return 0


def cmd_attach(a):
    listed = set(names(a.tag))
    sizes, paths = {}, {}
    for f in a.files:
        n = os.path.basename(f)
        if n not in listed:
            sys.exit(f"release_assets: {n} is not a file of {a.tag} (tools/release_assets.txt)")
        if not os.path.isfile(f) or os.path.getsize(f) == 0:
            sys.exit(f"release_assets: {f} is missing or empty")
        sizes[n], paths[n] = os.path.getsize(f), f
    deadline = time.time() + a.wait_min * 60
    while True:
        rel, err = release(a.repo, a.tag)
        if rel is not None:
            break
        if time.time() >= deadline:
            report_missing(a.tag, [(n, "not attached") for n in sizes],
                           f" (no release after {a.wait_min} minutes: {err})")
            return 1
        say(f"waiting for the release {a.tag}")
        time.sleep(30)
    up, clobber, refusal = attach_plan(sizes, rel, a.draft_only)
    if refusal:
        report_missing(a.tag, [(n, "not attached") for n in sizes], f" ({refusal})")
        return 1
    for n in sorted(set(sizes) - set(up)):
        print(f"{a.tag} is published and holds {n} already: not replaced", flush=True)
    if not up:
        return 0
    cmd = ["release", "upload", a.tag] + [paths[n] for n in up] + \
        (["--clobber"] if clobber else []) + ["--repo", a.repo]
    if a.dry_run:
        print("dry run, not made: gh " + " ".join(cmd), flush=True)
        return 0
    for t in (1, 2, 3):
        rc, out, err = GH(cmd)
        sys.stdout.write(out)
        if rc == 0:
            break
        say(f"upload try {t} of 3 failed (exit {rc}): {(err or '').strip()}")
        if t == 3:
            report_missing(a.tag, [(x, "upload failed") for x in up])
            return 1
        # a try cut off part way leaves a file of these names the next try
        # must replace (each is absent or broken on the release, or a draft's)
        if "--clobber" not in cmd:
            cmd.insert(-2, "--clobber")
        time.sleep(30)
    rel, err = release(a.repo, a.tag)
    have = {x.get("name"): x for x in ((rel or {}).get("assets") or [])}
    bad = [(n, "absent after the upload" if n not in have else
            f"size {have[n].get('size')} on the release, {sizes[n]} here")
           for n in up if n not in have or have[n].get("size") != sizes[n]]
    if bad:
        report_missing(a.tag, bad)
        return 1
    for n in up:
        print(f"attached to {a.tag}: {n} ({sizes[n]} bytes)", flush=True)
    return 0


def build(repo, tag, ref, groups, rehearse, timeout_min, every, redispatch):
    """The CI-built groups onto the draft tag (see `build` above); 0 or 1."""
    rel, err = release(repo, tag)
    if rel is None:
        say(f"STOP: no release {tag} ({err}); make the draft first (gh release create {tag} --draft)")
        return 1
    if not rel.get("isDraft"):
        say(f"STOP: {tag} is published; build attaches to a draft only")
        return 1
    want = {g: names(tag, [g]) for g in groups}
    allowed = 1 + redispatch
    state = {g: {"run": None, "id": None, "n": 0, "urls": []} for g in groups}
    # a dispatched run already going on this ref (a build stopped part way)
    # is followed, not doubled
    for g in groups:
        runs = dispatched_runs(repo, WORKFLOW[g], ref)
        if runs is None:
            say(f"STOP: GitHub did not list the runs of {WORKFLOW[g]}; try again")
            return 1
        going = [r for r in runs if r.get("status") != "completed"]
        if going:
            r = going[0]
            state[g].update(run=r, id=r["id"], n=1, urls=[r.get("html_url", "")])
            say(f"{g}: following run {r['id']} of {WORKFLOW[g]}, already {r.get('status')}")
    deadline = time.time() + timeout_min * 60
    inputs = {"tag": tag}
    if rehearse:
        inputs["rehearse"] = "true"
    verdict = {}
    lost = 0
    while True:
        rel, err = release(repo, tag)
        if rel is None:
            lost += 1
            if lost >= 5 or "not found" in err.lower():
                say(f"STOP: the draft {tag} cannot be read ({err})")
                return 1
            say(f"the draft {tag} could not be read ({err}); next round")
            time.sleep(every)
            continue
        lost = 0
        if not rel.get("isDraft"):
            say(f"STOP: {tag} was published while building")
            return 1
        assets = rel.get("assets", [])
        for g in groups:
            s = state[g]
            if s["id"] is not None:
                d, _ = run_info(repo, s["id"])
                if d is not None:
                    s["run"] = d
            miss = missing(want[g], assets)
            step = decide(bool(miss), s["run"] if s["id"] is not None else None, s["n"], allowed)
            if step == "dispatch":
                if s["id"] is not None:
                    say(f"{g}: run {s['id']} ended {s['run'].get('conclusion')} without "
                        + ", ".join(n for n, _ in miss) + f"; dispatching {WORKFLOW[g]} again "
                        f"({s['n'] + 1} of {allowed})")
                else:
                    say(f"{g}: dispatching {WORKFLOW[g]} on {ref} for {tag} ({s['n'] + 1} of {allowed})")
                rid, e = dispatch(repo, WORKFLOW[g], ref, inputs)
                s["n"] += 1
                if rid is None:
                    say(f"{g}: the dispatch failed: {e}")
                    s["id"], s["run"] = None, None
                    step = "failed" if s["n"] >= allowed else "wait"
                else:
                    s["id"], s["run"] = rid, {"status": "queued"}
                    url = f"https://github.com/{repo}/actions/runs/{rid}"
                    s["urls"].append(url)
                    say(f"{g}: run {rid} {url}")
                    step = "wait"
            verdict[g] = (step, miss)
        if all(v[0] in ("done", "failed") for v in verdict.values()):
            break
        if time.time() >= deadline:
            say(f"STOP: {timeout_min} minutes passed")
            break
        say("waiting for " + "; ".join(
            f"{g} ({len(v[1])} files missing, run {state[g]['id']} "
            f"{(state[g]['run'] or {}).get('status')})" for g, v in verdict.items() if v[0] == "wait"))
        time.sleep(every)
    ok = True
    for g in groups:
        step, miss = verdict[g]
        if step == "done":
            say(f"{g}: all {len(want[g])} files on the draft")
            continue
        ok = False
        report_missing(tag, miss, f" ({g}, {WORKFLOW[g]})")
        for u in state[g]["urls"]:
            say(f"{g}: run {u}")
        if step == "wait":
            say(f"{g}: its run is still going; run build again to follow it")
    return 0 if ok else 1


def cmd_build(a):
    return build(a.repo, a.tag, a.ref or a.tag, a.group or list(CI_GROUPS), a.rehearse,
                 a.timeout_min, a.every, a.redispatch)


def cmd_publish(a):
    expected = names(a.tag)
    rel, err = release(a.repo, a.tag)
    if rel is None:
        say(f"STOP: no release {a.tag} ({err}); nothing published")
        return 1
    if not rel.get("isDraft"):
        say(f"{a.tag} is published already; checking it")
        miss = missing(expected, rel.get("assets", []))
        report_missing(a.tag, miss)
        return 1 if miss else 0
    going = []
    for w in WORKFLOW.values():
        runs = dispatched_runs(a.repo, w, a.tag)
        if runs is None:
            print(f"NOT PUBLISHED {a.tag}: GitHub did not list the runs of {w}; try again", flush=True)
            return 1
        going += [r for r in runs if r.get("status") != "completed"]
    why = publish_refusals(a.tag, rel, expected, tag_exists(a.repo, a.tag), going)
    if why:
        for w in why:
            print(f"NOT PUBLISHED {a.tag}: {w}", flush=True)
        return 1
    rc, out, err = GH(["release", "edit", a.tag, "--draft=false", "--repo", a.repo])
    if rc != 0:
        say(f"STOP: gh release edit {a.tag} --draft=false failed: {(err or out).strip()}")
        return 1
    rel, err = release(a.repo, a.tag)
    if rel is None or rel.get("isDraft"):
        say(f"STOP: {a.tag} is not published after the edit ({err})")
        return 1
    miss = missing(expected, rel.get("assets", []))
    if miss:
        report_missing(a.tag, miss, " (after publication)")
        return 1
    say(f"published {a.tag} with all {len(expected)} files: {rel.get('url')}")
    return 0


def cmd_rehearse(a):
    t = a.tag
    if tag_exists(a.repo, t):
        say(f"STOP: {t} is a git tag on GitHub; a rehearsal needs a name that is none")
        return 1
    rel, _ = release(a.repo, t)
    if rel is not None and not rel.get("isDraft"):
        say(f"STOP: {t} is a published release; a rehearsal needs a name that is none")
        return 1
    if rel is None:
        rc, out, err = GH(["release", "create", t, "--draft", "--target", a.ref, "--repo", a.repo,
                           "--title", f"{t} rehearsal (deleted after)",
                           "--notes", "A rehearsal of the release builds; never published."])
        if rc != 0:
            say(f"STOP: could not make the draft {t}: {(err or out).strip()}")
            return 1
        say(f"draft {t} made, aimed at {a.ref}")
    else:
        say(f"draft {t} exists; using it")
    rc = build(a.repo, t, a.ref, list(CI_GROUPS), True, a.timeout_min, a.every, a.redispatch)
    if rc == 0:
        rc = cmd_check(argparse.Namespace(tag=t, group=list(CI_GROUPS), draft=True, repo=a.repo))
    say(f"rehearsal {'passed' if rc == 0 else 'FAILED'}: the {len(names(t, list(CI_GROUPS)))} "
        f"CI-built files {'are' if rc == 0 else 'are not all'} on the draft {t}")
    if a.keep:
        say(f"draft {t} kept (--keep); delete it with: gh release delete {t} --yes -R {a.repo}")
    else:
        drc, out, err = GH(["release", "delete", t, "--yes", "--repo", a.repo])
        say(f"draft {t} deleted" if drc == 0 else
            f"could not delete the draft {t}: {(err or out).strip()}")
    return rc


# ---- selftest ----

class FakeGitHub:
    """Enough of gh for the selftest: one release, the git tags, the runs."""

    def __init__(self, tag, assets, draft=True, tags=(), runs=()):
        self.tag, self.assets, self.draft = tag, assets, draft
        self.tags, self.runs, self.calls = set(tags), list(runs), []

    def __call__(self, args, stdin=None):
        self.calls.append(args)
        if args[:2] == ["release", "view"]:
            if args[2] != self.tag:
                return 1, "", "release not found"
            return 0, json.dumps({"isDraft": self.draft, "assets": self.assets,
                                  "url": "u", "tagName": self.tag}), ""
        if args[:2] == ["release", "edit"]:
            self.draft = False
            return 0, "", ""
        if args[0] == "api" and "/git/ref/tags/" in args[1]:
            t = args[1].rsplit("/", 1)[1]
            return (0, json.dumps({"ref": f"refs/tags/{t}"}), "") if t in self.tags else (1, "", "Not Found")
        if args[0] == "api" and "/runs?" in args[1]:
            return 0, json.dumps({"workflow_runs": self.runs}), ""
        return 1, "", "not faked: " + " ".join(args)


def selftest():
    global GH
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
    assert set(WORKFLOW) == set(CI_GROUPS)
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

    # attach: a draft takes every file, replacing; a published release only
    # its absent or broken ones, a good one never replaced; --draft-only
    # refuses a published release
    mac = {"ico-pc-v1.2.3-macos-arm64.zip": 5, "ico-pc-v1.2.3-macos-arm64.dmg": 6}
    assert attach_plan(mac, {"isDraft": True, "assets": full}, False) == (sorted(mac), True, "")
    assert attach_plan(mac, {"isDraft": False, "assets": full}, False) == ([], False, "")
    assert attach_plan(mac, {"isDraft": False, "assets": part}, False) == (sorted(mac), False, "")
    broken = [dict(a, size=0) if a["name"].endswith(".dmg") else a for a in full]
    assert attach_plan(mac, {"isDraft": False, "assets": broken}, False) == (
        ["ico-pc-v1.2.3-macos-arm64.dmg"], True, "")
    assert attach_plan(mac, {"isDraft": False, "assets": part}, True)[2]
    assert attach_plan(mac, {"isDraft": True, "assets": part}, True) == (sorted(mac), True, "")

    # build's decisions: files there and the run ended = done; a run going =
    # wait (also with the files there: it may still replace one); a run ended
    # without them = dispatch while dispatches remain, then failed
    done = {"status": "completed", "conclusion": "success"}
    red = {"status": "completed", "conclusion": "failure"}
    going = {"status": "in_progress"}
    assert decide(False, None, 0, 3) == "done"
    assert decide(False, done, 1, 3) == "done"
    assert decide(False, going, 1, 3) == "wait"
    assert decide(True, None, 0, 3) == "dispatch"
    assert decide(True, going, 1, 3) == "wait"
    assert decide(True, red, 1, 3) == "dispatch"
    assert decide(True, red, 3, 3) == "failed"
    # a run red with its files on the draft (ios.yml after a lost first
    # build and a good second) is done: the files are the verdict
    assert decide(False, red, 1, 3) == "done"

    # publish: refused without the tag, with a file missing, with a run going
    rel_full = {"isDraft": True, "assets": full}
    assert publish_refusals("v1.2.3", rel_full, all16, True, []) == []
    assert publish_refusals("v1.2.3", rel_full, all16, False, [])
    assert len(publish_refusals("v1.2.3", {"isDraft": True, "assets": part}, all16, True, [])) == 2
    assert publish_refusals("v1.2.3", rel_full, all16, True,
                            [{"id": 1, "name": "ci", "status": "queued"}])

    # the commands on a fake gh: the edit is made only when every guard passes
    saved, out = GH, sys.stdout
    try:
        sys.stdout = open(os.devnull, "w")
        pub = argparse.Namespace(tag="v1.2.3", repo="o/r")
        GH = FakeGitHub("v1.2.3", part, draft=True, tags={"v1.2.3"})
        assert cmd_publish(pub) == 1 and GH.draft
        assert not any(c[:2] == ["release", "edit"] for c in GH.calls)
        GH = FakeGitHub("v1.2.3", full, draft=True, tags=set())
        assert cmd_publish(pub) == 1 and GH.draft
        GH = FakeGitHub("v1.2.3", full, draft=True, tags={"v1.2.3"},
                        runs=[{"id": 9, "name": "Apple packages", "status": "in_progress"}])
        assert cmd_publish(pub) == 1 and GH.draft
        GH = FakeGitHub("v1.2.3", full, draft=True, tags={"v1.2.3"},
                        runs=[{"id": 9, "name": "ci", "status": "completed"}])
        assert cmd_publish(pub) == 0 and not GH.draft
        assert sum(1 for c in GH.calls if c[:2] == ["release", "edit"]) == 1
        # check --draft: a published release fails it, a full draft passes
        chk = argparse.Namespace(tag="v1.2.3", group=None, draft=True, repo="o/r")
        GH = FakeGitHub("v1.2.3", full, draft=False)
        assert cmd_check(chk) == 1
        GH = FakeGitHub("v1.2.3", full, draft=True)
        assert cmd_check(chk) == 0
        GH = FakeGitHub("v1.2.3", part, draft=True)
        assert cmd_check(chk) == 1
        # build on a published release stops and dispatches nothing
        GH = FakeGitHub("v1.2.3", part, draft=False)
        assert build("o/r", "v1.2.3", "v1.2.3", list(CI_GROUPS), False, 1, 0, 2) == 1
        assert not any("dispatches" in " ".join(c) for c in GH.calls)
        # build with every file on the draft and no run going dispatches nothing
        GH = FakeGitHub("v1.2.3", full, draft=True)
        assert build("o/r", "v1.2.3", "v1.2.3", list(CI_GROUPS), False, 1, 0, 2) == 0
        assert not any("dispatches" in " ".join(c) for c in GH.calls)
        # build whose dispatch is refused gives up after its allowance, exit 1
        GH = FakeGitHub("v1.2.3", part, draft=True)
        assert build("o/r", "v1.2.3", "v1.2.3", ["apple"], False, 1, 0, 1) == 1
        assert sum(1 for c in GH.calls if "dispatches" in " ".join(c)) == 2
    finally:
        sys.stdout.close()
        sys.stdout = out
        GH = saved
    print(f"release_assets selftest: ok ({COUNT} names, groups {counts})")
    return 0


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--selftest":
        return selftest()
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="cmd", required=True)
    repo = os.environ.get("GITHUB_REPOSITORY") or REPO
    for c in ("list", "check", "attach", "build", "publish", "rehearse"):
        s = sub.add_parser(c)
        if c == "rehearse":
            s.add_argument("--tag", default=REHEARSAL_TAG)
            s.add_argument("--ref", default="main")
            s.add_argument("--keep", action="store_true")
        else:
            s.add_argument("tag")
        s.add_argument("--repo", default=repo)
        if c in ("list", "check"):
            s.add_argument("--group", action="append", choices=GROUPS)
        if c == "check":
            s.add_argument("--draft", action="store_true")
        elif c == "attach":
            s.add_argument("files", nargs="+")
            s.add_argument("--wait-min", type=int, default=20)
            s.add_argument("--draft-only", action="store_true")
            s.add_argument("--dry-run", action="store_true")
        elif c in ("build", "rehearse"):
            if c == "build":
                s.add_argument("--ref", default="")
                s.add_argument("--group", action="append", choices=CI_GROUPS)
                s.add_argument("--rehearse", action="store_true")
            s.add_argument("--timeout-min", type=int, default=180)
            s.add_argument("--every", type=int, default=60)
            s.add_argument("--redispatch", type=int, default=2)
    a = p.parse_args()
    if a.cmd != "list" and not a.tag.startswith("v"):
        sys.exit(f"release_assets: a release tag is vX.Y.Z, not {a.tag}")
    return {"list": cmd_list, "check": cmd_check, "attach": cmd_attach, "build": cmd_build,
            "publish": cmd_publish, "rehearse": cmd_rehearse}[a.cmd](a)


if __name__ == "__main__":
    sys.exit(main())
