#!/usr/bin/env python3
"""Split a build's ctest suite into N shards of about equal measured cost.

    tools/ci_shard.py split --tests <ctest --show-only=json-v1 output> \
        --costs tools/ci_costs/<suite>.txt --shards N --index K [--include RE] [--exclude RE]... \
        [--fixture-tests run|skip] [--parallel P] [--cost-data <file>] --out <file>
    tools/ci_shard.py check --tests <ctest --show-only=json-v1 output> --costs <table> [--floor S]
    tools/ci_shard.py costs <ctest output log>... > tools/ci_costs/<suite>.txt
    tools/ci_shard.py --selftest

`split` writes the names of shard K (1..N), one a line, for
`ctest --tests-from-file <file>`. Every shard of the same build computes the
same partition from the same two inputs, so the N shards together run every
test exactly once:

- tests that share a fixture (FIXTURES_SETUP / FIXTURES_REQUIRED /
  FIXTURES_CLEANUP: `rd_pixel` and the `rd_replay_tool*` tests that read its
  dump, `state_recover_files` and its readers, `texpack_disc` and its readers)
  form one group and go to one shard, so ctest never runs a fixture's setup
  test twice;
- groups go heaviest first to the shard whose estimated time grows least
  (ties to the lower shard, then by the group's first test name), so the
  result is a pure function of the test list, the cost table, N and P. A
  shard run at `ctest --parallel P` takes about max(its seconds / P, its
  longest test): with --parallel P (the CI runners: 4) a test as long as a
  quarter of a shard gets a shard to itself plus small tests in the other
  three slots, instead of a shard of the average seconds that then waits on
  it. P 1 (the default) is the plain least-seconds split;
- with --include RE only the tests whose names match the regular expression
  (re.search) are split (the linux-arm64 job's filtered tests), with
  --exclude RE the matching tests are left out (the linux-arm64 job's gating
  list; repeatable, and an empty RE excludes nothing, so the workflow's
  ICO_CI_EXCLUDE can be passed when it is empty), with --fixture-tests skip
  the tests that replay the committed fixtures (a `-DFIXTURES=` argument in
  the test's command,
  docs/port/TESTING_FIXTURES.md) are left out, and with --fixture-tests only
  they alone are split (the linux-arm64-fixtures job); the other tests are not
  in any shard;
- with --exclude-label L (repeatable) the tests with the ctest label L are
  left out (the gating shards: `bench`, the rc bench's own tests, which the
  workflow's non-gating `bench` job runs);
- a test the cost table does not name (a new test) costs the table's median;
- with --cost-data FILE the shard's tests and their seconds are also written
  as a CTestCostData.txt ("<name> 1 <seconds>"): written to the build's
  Testing/Temporary/CTestCostData.txt, ctest --parallel starts the costliest
  first, so a long test does not start last and finish alone.

`check` is the guard that keeps the tables complete (the `tests` jobs run it
before the split): it fails when a test of the build is not in the table, or
when a test that replays the committed fixtures (it always runs: its input is
in the repository) has less than --floor seconds (default 1) in it, the
0.00 a test kept from the days it skipped for want of a machine-local dump.
tools/ci_costs_update.py fills the missing lines from the merge checks' logs.

The cost table is "<name> <seconds>" lines ('#' starts a comment); a
CTestCostData.txt ("<name> <runs> <average>" up to a '---' line) is read too.
`costs` makes a table from ctest's own output ("Test #12: name ...   Passed
1.23 sec", with or without GitHub's timestamp prefix), the largest time when a
test appears twice. docs/port/TESTING.md ("CI") says where the committed table
comes from.
"""

import argparse
import glob
import json
import os
import re
import statistics
import sys

_TEST_LINE = re.compile(r"Test +#\d+: (\S+) \.+[^0-9\n]*?([0-9]+(?:\.[0-9]+)?) sec")


def read_costs(path):
    costs = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            if line == "---":
                break  # CTestCostData.txt: the failed tests follow
            parts = line.split()
            try:
                if len(parts) == 2:
                    costs[parts[0]] = float(parts[1])
                elif len(parts) == 3:
                    costs[parts[0]] = float(parts[2])
                else:
                    raise ValueError
            except ValueError:
                sys.exit(f"ci_shard: {path}: not a cost line: {line!r}")
    return costs


def costs_from_logs(paths):
    costs = {}
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                if "Test " not in line or " sec" not in line:
                    continue
                m = _TEST_LINE.search(line)
                if m:
                    name, sec = m.group(1), float(m.group(2))
                    costs[name] = max(sec, costs.get(name, 0.0))
    return costs


def _prop_list(value):
    if isinstance(value, list):
        out = []
        for v in value:
            out.extend(str(v).split(";"))
        return [v for v in out if v]
    return [v for v in str(value).split(";") if v]


def reads_fixtures(command):
    """The test replays the committed fixtures: its command has -DFIXTURES=."""
    return any(str(a).startswith("-DFIXTURES=") for a in command or [])


def read_tests_full(path):
    """[{name, fixtures, labels, command}] in ctest's order, from --show-only=json-v1."""
    with open(path, encoding="utf-8") as f:
        info = json.load(f)
    tests = []
    for t in info.get("tests", []):
        fixtures, labels = [], []
        for p in t.get("properties", []):
            if p.get("name") in ("FIXTURES_SETUP", "FIXTURES_REQUIRED", "FIXTURES_CLEANUP"):
                fixtures.extend(_prop_list(p.get("value", [])))
            elif p.get("name") == "LABELS":
                labels.extend(_prop_list(p.get("value", [])))
        tests.append({"name": t["name"], "fixtures": fixtures, "labels": labels,
                      "command": [str(a) for a in t.get("command", []) or []]})
    return tests


def read_tests(path):
    """[(name, [fixture names])] in ctest's order, from --show-only=json-v1."""
    return [(t["name"], t["fixtures"]) for t in read_tests_full(path)]


def shard_time(load, top, parallel):
    """A shard's estimated seconds at ctest --parallel P: its seconds / P, at
    least its longest test."""
    return max(load / parallel, top)


def partition(tests, costs, shards, parallel=1):
    """The N shards: a list of N lists of test names, and each shard's cost.

    A group goes to the shard whose estimated time (shard_time) is least with
    it, then the least seconds, then the lower shard; at P 1 that is the
    least seconds so far, the split before --parallel existed."""
    if shards < 1:
        raise ValueError("shards must be at least 1")
    known = [costs[n] for n, _ in tests if n in costs]
    default = statistics.median(known) if known else 1.0
    # union-find over test names and fixture keys
    parent = {}

    def find(x):
        parent.setdefault(x, x)
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[max(ra, rb)] = min(ra, rb)

    for name, fixtures in tests:
        find("t:" + name)
        for fx in fixtures:
            union("t:" + name, "f:" + fx)
    order = {name: i for i, (name, _) in enumerate(tests)}
    groups = {}
    for name, _ in tests:
        groups.setdefault(find("t:" + name), []).append(name)
    weighted = []
    for members in groups.values():
        members.sort(key=order.get)
        cost = sum(costs.get(n, default) for n in members)
        top = max(costs.get(n, default) for n in members)
        weighted.append((cost, top, members))
    weighted.sort(key=lambda g: (-g[0], g[2][0]))
    load = [0.0] * shards
    tops = [0.0] * shards
    out = [[] for _ in range(shards)]
    for cost, top, members in weighted:
        k = min(range(shards),
                key=lambda i: (shard_time(load[i] + cost, max(tops[i], top), parallel), load[i], i))
        load[k] += cost
        tops[k] = max(tops[k], top)
        out[k].extend(members)
    for names in out:
        names.sort(key=order.get)
    unknown = sorted(n for n, _ in tests if n not in costs)
    return out, load, unknown, default


def select(full, include=None, exclude=None, fixture_tests="run", exclude_labels=None):
    """The tests a split covers: --include, --exclude (one regular expression
    or a list of them; an empty one excludes nothing), --fixture-tests,
    --exclude-label (a test with any of these ctest labels is left out)."""
    nolab = set(l for l in exclude_labels or [] if l)
    keep = re.compile(include) if include else None
    if isinstance(exclude, str):
        exclude = [exclude]
    drops = [re.compile(e) for e in exclude or [] if e]
    out = []
    for t in full:
        if keep and not keep.search(t["name"]):
            continue
        if any(d.search(t["name"]) for d in drops):
            continue
        if nolab and nolab.intersection(t.get("labels", [])):
            continue
        if fixture_tests == "skip" and reads_fixtures(t["command"]):
            continue
        if fixture_tests == "only" and not reads_fixtures(t["command"]):
            continue
        out.append(t)
    return out


def cmd_split(args):
    full = read_tests_full(args.tests)
    chosen = select(full, args.include, args.exclude, args.fixture_tests, args.exclude_label)
    if args.exclude_label:
        left = [t["name"] for t in full
                if set(args.exclude_label).intersection(t.get("labels", []))]
        print(f"ci_shard: --exclude-label {','.join(args.exclude_label)}: {len(left)} tests "
              "left out")
    nfx = sum(1 for t in full if reads_fixtures(t["command"]))
    if args.fixture_tests == "skip":
        print(f"ci_shard: --fixture-tests skip: the {nfx} tests that replay the committed "
              "fixtures are left out")
    elif args.fixture_tests == "only":
        print(f"ci_shard: --fixture-tests only: the {nfx} tests that replay the committed fixtures")
    tests = [(t["name"], t["fixtures"]) for t in chosen]
    if not tests:
        sys.exit(f"ci_shard: {args.tests} lists no test")
    costs = read_costs(args.costs)
    if not 1 <= args.index <= args.shards:
        sys.exit(f"ci_shard: --index {args.index} is outside 1..{args.shards}")
    if args.parallel < 1:
        sys.exit("ci_shard: --parallel must be at least 1")
    out, load, unknown, default = partition(tests, costs, args.shards, args.parallel)
    for k, names in enumerate(out, 1):
        if not names:
            sys.exit(f"ci_shard: shard {k} of {args.shards} would be empty ({len(tests)} tests)")
    mine = out[args.index - 1]
    with open(args.out, "w", encoding="utf-8") as f:
        for name in mine:
            f.write(name + "\n")
    if args.cost_data:
        os.makedirs(os.path.dirname(os.path.abspath(args.cost_data)), exist_ok=True)
        with open(args.cost_data, "w", encoding="utf-8") as f:
            for name in mine:
                f.write(f"{name} 1 {costs.get(name, default):.2f}\n")
            f.write("---\n")
    print(f"ci_shard: {len(tests)} tests in {args.shards} shards by the cost table {args.costs}"
          f" (estimated at --parallel {args.parallel})")
    for k, names in enumerate(out, 1):
        mark = "  <- this shard" if k == args.index else ""
        top = max((costs.get(n, default) for n in names), default=0.0)
        est = shard_time(load[k - 1], top, args.parallel)
        print(f"ci_shard: shard {k}: {len(names)} tests, {load[k - 1]:.0f} s of test time, "
              f"longest {top:.0f} s, about {est / 60:.1f} min{mark}")
    if unknown:
        shown = ", ".join(unknown[:12]) + (", ..." if len(unknown) > 12 else "")
        print(f"ci_shard: {len(unknown)} tests not in the cost table, counted at the median "
              f"{default:.2f} s: {shown}")
    return 0


def check_table(full, costs, floor=1.0):
    """The guard's findings: [(name, reason)] for the tests the table lacks and
    the fixture tests it holds below `floor` seconds."""
    bad = []
    for t in full:
        name = t["name"]
        if name not in costs:
            bad.append((name, "not in the table"))
        elif reads_fixtures(t["command"]) and costs[name] < floor:
            bad.append((name, f"replays the committed fixtures but has {costs[name]:.2f} s"))
    return bad


def cmd_check(args):
    full = read_tests_full(args.tests)
    costs = read_costs(args.costs)
    bad = check_table(full, costs, args.floor)
    nfx = sum(1 for t in full if reads_fixtures(t["command"]))
    if not bad:
        print(f"ci_shard check: {args.costs}: every one of the {len(full)} tests has a line, "
              f"the {nfx} fixture tests at least {args.floor:g} s")
        return 0
    for name, why in bad:
        print(f"ci_shard check: {args.costs}: {name}: {why}")
    print(f"ci_shard check: {len(bad)} of {len(full)} tests would be split by a guess: "
          "add their lines with tools/ci_costs_update.py (docs/port/TESTING.md, \"The CI shards\")")
    return 1


def cmd_costs(args):
    costs = costs_from_logs(args.logs)
    if not costs:
        sys.exit("ci_shard: no 'Test #N: name ... sec' line in " + " ".join(args.logs))
    print("# ctest seconds per test (tools/ci_shard.py costs " + " ".join(args.logs) + ")")
    for name in sorted(costs):
        print(f"{name} {costs[name]:.2f}")
    return 0


def selftest():
    fails = 0

    def check(cond, what):
        nonlocal fails
        if not cond:
            print("ci_shard selftest: FAIL " + what)
            fails += 1

    tests = [("a", []), ("b", []), ("pix", ["dump"]), ("rep1", ["dump"]), ("rep2", ["dump"]),
             ("c", []), ("new", []), ("d", [])]
    costs = {"a": 100, "b": 90, "pix": 50, "rep1": 10, "rep2": 10, "c": 40, "d": 5}
    for n in (1, 2, 3, 5):
        out, load, unknown, default = partition(tests, costs, n)
        names = [x for shard in out for x in shard]
        check(sorted(names) == sorted(t for t, _ in tests), f"N={n}: every test exactly once")
        check(len(names) == len(set(names)), f"N={n}: no test twice")
        owner = {x: k for k, shard in enumerate(out) for x in shard}
        check(owner["pix"] == owner["rep1"] == owner["rep2"], f"N={n}: a fixture's tests together")
        check(unknown == ["new"] and default == 40, f"N={n}: the unknown test at the median")
        again = partition(list(tests), dict(costs), n)[0]
        check(again == out, f"N={n}: the same partition twice")
    out, load, _, _ = partition(tests, costs, 2)
    check(abs(load[0] - load[1]) <= 40, f"N=2: loads {load} within the largest small group")
    # --parallel: the long test's shard is as long as the test, with small tests beside it
    longt = [("long", [])] + [(f"s{i:02d}", []) for i in range(40)]
    lc = {"long": 400.0, **{f"s{i:02d}": 50.0 for i in range(40)}}
    pout, pload, _, _ = partition(longt, lc, 2, parallel=4)
    powner = {x: k for k, shard in enumerate(pout) for x in shard}
    ptimes = [shard_time(pload[k], max(lc[n] for n in pout[k]), 4) for k in range(2)]
    check(max(ptimes) == 400, f"P=4: no shard longer than the long test ({ptimes})")
    check(len(pout[powner["long"]]) > 1, "P=4: the long test's shard also runs small tests")
    flat = partition(longt, lc, 2)[1]
    check(max(flat) - min(flat) <= 50, f"P=1: the least-seconds split ({flat})")
    for n in (1, 2, 3, 5):
        check(partition(tests, costs, n, 1)[0] == partition(tests, costs, n)[0],
              f"N={n}: --parallel 1 is the plain split")
    # selection and the guard
    full = [{"name": "rd_a_ab", "fixtures": [], "labels": [],
             "command": ["cmake", "-DFIXTURES=/x/fixtures", "-P", "s.cmake"]},
            {"name": "unit", "fixtures": [], "labels": [], "command": ["unit"]},
            {"name": "disc", "fixtures": [], "labels": [], "command": ["disc"]}]
    check([t["name"] for t in select(full, fixture_tests="skip")] == ["unit", "disc"],
          "--fixture-tests skip leaves out the fixture test")
    check([t["name"] for t in select(full, fixture_tests="only")] == ["rd_a_ab"],
          "--fixture-tests only keeps the fixture test alone")
    check([t["name"] for t in select(full, exclude="^disc$")] == ["rd_a_ab", "unit"], "--exclude")
    check([t["name"] for t in select(full, exclude=["^disc$", "", "^unit$"])] == ["rd_a_ab"],
          "--exclude twice, an empty one ignored")
    check([t["name"] for t in select(full, exclude="")] == ["rd_a_ab", "unit", "disc"],
          "an empty --exclude excludes nothing")
    labelled = [dict(t) for t in full]
    labelled[1]["labels"] = ["core", "bench"]
    check([t["name"] for t in select(labelled, exclude_labels=["bench"])] == ["rd_a_ab", "disc"],
          "--exclude-label leaves out a test with the label")
    check([t["name"] for t in select(labelled, exclude_labels=[])] == ["rd_a_ab", "unit", "disc"],
          "no --exclude-label leaves out nothing")
    bad = check_table(full, {"rd_a_ab": 0.0, "unit": 1.0}, 1.0)
    check(sorted(n for n, _ in bad) == ["disc", "rd_a_ab"],
          f"check: a missing line and a fixture test at 0.00 fail ({bad})")
    check(not check_table(full, {"rd_a_ab": 30.0, "unit": 0.01, "disc": 0.0}, 1.0),
          "check: a complete table passes (a skipped non-fixture test may be 0.00)")
    # the order inside a shard is ctest's
    check(out[0] == sorted(out[0], key=[t for t, _ in tests].index), "shard order is ctest's")
    m = _TEST_LINE.search("2026-11-03T11:57:39.1Z   2/748 Test #158: texpack_disc ....***Skipped   0.07 sec")
    check(m is not None and m.group(1) == "texpack_disc" and m.group(2) == "0.07", "log line parse")
    m = _TEST_LINE.search("  1/9 Test   #1: fpenv ......   Passed    12.50 sec")
    check(m is not None and m.group(1) == "fpenv" and m.group(2) == "12.50", "log line parse, padded")
    # the committed tables (one a suite) parse
    here = os.path.dirname(os.path.abspath(__file__))
    tables = sorted(glob.glob(os.path.join(here, "ci_costs", "*.txt")))
    check(len(tables) >= 6, f"{len(tables)} cost tables in tools/ci_costs")
    for t in tables:
        check(len(read_costs(t)) > 100, f"{os.path.basename(t)} names more than 100 tests")
    print("ci_shard selftest: " + ("ok" if not fails else f"{fails} failed"))
    return 1 if fails else 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    sp = sub.add_parser("split", help="write one shard's test names")
    sp.add_argument("--tests", required=True, help="ctest --show-only=json-v1 output")
    sp.add_argument("--costs", required=True, help="cost table (or CTestCostData.txt)")
    sp.add_argument("--shards", type=int, required=True)
    sp.add_argument("--index", type=int, required=True, help="1-based shard number")
    sp.add_argument("--include", help="split only the tests whose name matches this regex")
    sp.add_argument("--exclude", action="append",
                    help="leave out the tests whose name matches this regex (repeatable; an empty one excludes nothing)")
    sp.add_argument("--exclude-label", action="append",
                    help="leave out the tests with this ctest label (repeatable): the non-gating "
                         "bench tests")
    sp.add_argument("--fixture-tests", choices=("run", "skip", "only"), default="run",
                    help="skip: leave out the tests that replay the committed fixtures; only: split them alone")
    sp.add_argument("--parallel", type=int, default=1,
                    help="the ctest --parallel the shard runs at (the estimate's P)")
    sp.add_argument("--cost-data", help="also write the shard's CTestCostData.txt here")
    sp.add_argument("--out", required=True, help="file for ctest --tests-from-file")
    sp.set_defaults(func=cmd_split)
    kp = sub.add_parser("check", help="fail on a test the cost table lacks or holds at 0")
    kp.add_argument("--tests", required=True, help="ctest --show-only=json-v1 output")
    kp.add_argument("--costs", required=True, help="cost table")
    kp.add_argument("--floor", type=float, default=1.0,
                    help="the least seconds a fixture test's line may hold")
    kp.set_defaults(func=cmd_check)
    cp = sub.add_parser("costs", help="a cost table from ctest output logs")
    cp.add_argument("logs", nargs="+")
    cp.set_defaults(func=cmd_costs)
    args = ap.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
