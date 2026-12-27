#!/usr/bin/env python3
# (c) Clayground Contributors - MIT License, see "LICENSE" file
"""Unit suite for .github/scripts/qt_cve_check.py, the Qt check of a release
and of the monthly security watch: which entries of the NVD cover a version,
and how the script ends. No network: data/nvd_qt.json has entries as the NVD
gave them on 2026-12-27, without their texts; the others are written here in
the same form."""

import contextlib
import io
import json
import os
import sys

sys.dont_write_bytecode = True  # no __pycache__ in the source tree
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", ".github", "scripts"))
import qt_cve_check as C  # noqa: E402

FAILED = []


def check(name, got, want):
    ok = got == want
    print(("PASS  " if ok else "FAIL  ") + name + ("" if ok else f"  (got {got!r}, want {want!r})"))
    if not ok:
        FAILED.append(name)


def cpe(version="*", product="qt", vendor="qt", update="*", vulnerable=True, **bounds):
    return {"criteria": f"cpe:2.3:a:{vendor}:{product}:{version}:{update}:*:*:*:*:*:*",
            "vulnerable": vulnerable, **{"version" + k: v for k, v in bounds.items()}}


def node(*matches, operator="OR", **more):
    return {"operator": operator, "negate": False, "cpeMatch": list(matches), **more}


def entry(*nodes, **more):
    return {"id": "CVE-0000-0001", "configurations": [{"nodes": list(nodes), **more}]}


def published(*versions, product="Qt", vendor="Qt", default="unaffected"):
    return {"id": "CVE-0000-0002", "affected": [{"affectedData": [
        {"vendor": vendor, "product": product, "defaultStatus": default, "versions": list(versions)}]}]}


def affected(version, status="affected", **bounds):
    return {"version": version, "status": status, **bounds}


def says(name, cve, want, qt="6.10.1"):
    check(name, C.entry_says(cve, qt), want)


with open(os.path.join(HERE, "data", "nvd_qt.json"), encoding="utf-8") as f:
    RECORDED = {v["cve"]["id"]: v["cve"] for v in json.load(f)["vulnerabilities"]}

# -- entries as the NVD gave them --------------------------------------------
says("a range over 6.10.1, only from the publisher", RECORDED["CVE-2026-6210"], C.YES)
says("... its first version", RECORDED["CVE-2026-6210"], C.YES, "6.9.0")
says("... the version it is fixed in", RECORDED["CVE-2026-6210"], C.NO, "6.11.1")
says("... between its two ranges", RECORDED["CVE-2026-6210"], C.NO, "6.8.8")
says("ranges that all end before", RECORDED["CVE-2024-25580"], C.NO)
says("... and cover an older version", RECORDED["CVE-2024-25580"], C.YES, "6.6.1")
says("one exact other version", RECORDED["CVE-2022-40983"], C.NO)
says("... and that version", RECORDED["CVE-2022-40983"], C.YES, "6.3.2")
check("the NVD ends before 6.10.1, the publisher with it",
      C.sources_say(RECORDED["CVE-2025-14576"], "6.10.1"), (C.NO, C.YES))
says("... which counts", RECORDED["CVE-2025-14576"], C.YES)
says("a weak program that runs on Qt", RECORDED["CVE-2013-4422"], C.NO, "4.8.5")
says("another product of the vendor's", RECORDED["CVE-2026-95509"], C.NO, "2.6.0")

# -- the NVD's ranges, with 6.10.1 at the edge of each kind ------------------
for name, bounds, want in (
        ("starts with it", {"StartIncluding": "6.10.1"}, C.YES),
        ("starts after it", {"StartExcluding": "6.10.1"}, C.NO),
        ("ends with it", {"EndIncluding": "6.10.1"}, C.YES),
        ("ends before it", {"EndExcluding": "6.10.1"}, C.NO),
        ("open upwards", {"StartIncluding": "6.0.0"}, C.YES),
        ("open upwards from a later one", {"StartIncluding": "6.11.0"}, C.NO),
        ("open downwards", {"EndExcluding": "6.10.2"}, C.YES),
        ("two bounds around it", {"StartExcluding": "6.10.0", "EndIncluding": "6.10.2"}, C.YES),
        ("6.9 is less than 6.10", {"EndIncluding": "6.9.9"}, C.NO),
        ("a bound that is no version", {"EndExcluding": "next"}, C.UNKNOWN),
        ("... beside one that rules it out", {"StartIncluding": "6.11.0", "EndExcluding": "next"}, C.NO),
        ("up to 6.10, all of it or the first", {"EndIncluding": "6.10"}, C.UNKNOWN)):
    says("range: " + name, entry(node(cpe(**bounds))), want)

# -- the NVD's single versions -----------------------------------------------
says("a wildcard is every version", entry(node(cpe("*"))), C.YES)
says("no version given", entry(node(cpe("-"))), C.UNKNOWN)
says("the version itself", entry(node(cpe("6.10.1"))), C.YES)
says("its release candidate", entry(node(cpe("6.10.1", update="rc1"))), C.NO)
says("6.10 for 6.10.1", entry(node(cpe("6.10"))), C.UNKNOWN)
says("6.10 for 6.10.0", entry(node(cpe("6.10"))), C.YES, "6.10.0")
says("a module", entry(node(cpe(product="qtsvg", EndExcluding="6.10.2"))), C.YES)
says("an escaped name", entry(node(cpe(product="qt\\:x", EndExcluding="6.10.2"))), C.YES)

# -- nodes in nodes ----------------------------------------------------------
IN, OUT, LINUX = cpe("6.10.1"), cpe("5.15.2"), cpe("-", "linux_kernel", "linux")
says("OR: one of two", entry(node(OUT, IN)), C.YES)
says("OR: another product does not count for Qt", entry(node(OUT, LINUX)), C.NO)
says("AND: on a platform", entry(node(IN), node(LINUX), operator="AND"), C.YES)
says("AND: a platform and another Qt", entry(node(OUT), node(LINUX), operator="AND"), C.NO)
says("AND: one of two Qt conditions fails", entry(node(IN), node(cpe(EndExcluding="6.0.0")), operator="AND"), C.NO)
says("nested: AND inside OR",
     entry(node(OUT, nodes=[node(LINUX, operator="AND", children=[node(IN)])])), C.YES)
says("nested: OR inside AND that fails",
     entry(node(operator="AND", nodes=[node(OUT, cpe("5.12.0")), node(LINUX)])), C.NO)
says("a negated node is not worked out", entry(node(OUT, negate=True)), C.UNKNOWN)
says("Qt only below the weak program",
     entry(node(cpe("1.0", "tool", "kde")), node(cpe("6.10.1", vulnerable=False)), operator="AND"), C.NO)
two = entry(node(OUT))
two["configurations"].append({"nodes": [node(IN)]})
says("the second configuration", two, C.YES)

# -- the publisher's versions ------------------------------------------------
says("publisher: up to and with it", published(affected("6.9.0", lessThanOrEqual="6.10.1")), C.YES)
says("publisher: before it", published(affected("6.9.0", lessThan="6.10.1")), C.NO)
says("publisher: from 0, open upwards", published(affected("0", lessThan="*")), C.YES)
says("publisher: one version", published(affected("6.10.1")), C.YES)
says("publisher: not known", published(affected("6.10.0", "unknown", lessThan="6.11.0")), C.UNKNOWN)
says("publisher: a commit instead of a version", published(affected("1f3a9c", lessThan="77bd02")), C.UNKNOWN)
says("publisher: fixed within the range", published(
    dict(affected("6.9.0", lessThan="7.0"), changes=[{"at": "6.10.1", "status": "unaffected"}])), C.NO)
says("publisher: what is not named is affected", published(
    affected("6.11.0", "unaffected", lessThan="*"), default="affected"), C.YES)
says("publisher: no versions", published(default=None), C.UNKNOWN)
says("a distribution's package only", published(affected("0", lessThan="*"), vendor="Red Hat"), C.UNKNOWN)
says("no version data at all", {"id": "CVE-0000-0003"}, C.UNKNOWN)

# -- severity ----------------------------------------------------------------
check("the highest of several", C.severity_of({"metrics": {
    "cvssMetricV31": [{"cvssData": {"baseSeverity": "MEDIUM"}}],
    "cvssMetricV40": [{"cvssData": {"baseSeverity": "HIGH"}}]}}), "HIGH")
check("CVSS 2 alone", C.severity_of({"metrics": {"cvssMetricV2": [{"baseSeverity": "HIGH", "cvssData": {}}]}}), "HIGH")
check("none", C.severity_of({"metrics": {}}), "UNKNOWN")


# -- the whole script, with an answer in place of the NVD's ------------------
def run(answer, *args, waive=""):
    """Exit code and what was printed. answer: the entries, or an error."""
    def fetch(query):
        if isinstance(answer, Exception):
            raise answer
        return [{"cve": c} for c in answer]
    before = C.fetch, sys.argv, os.environ.get("QT_CVE_WAIVE")
    C.fetch, sys.argv, os.environ["QT_CVE_WAIVE"] = fetch, ["qt_cve_check.py", *args], waive
    out, err = io.StringIO(), io.StringIO()
    try:
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = C.main()
    finally:
        C.fetch, sys.argv = before[:2]
        os.environ.pop("QT_CVE_WAIVE")
        if before[2] is not None:
            os.environ["QT_CVE_WAIVE"] = before[2]
    return code, out.getvalue(), err.getvalue()


ALL = list(RECORDED.values())
code, out, _ = run(ALL, "--qt", "6.10.1")
check("findings end with 2", code, 2)
check("... and are the two that cover it", [i for i in RECORDED if i in out], ["CVE-2026-6210", "CVE-2025-14576"])
check("... with their versions", "Qt SVG: 6.7.0 to before 6.8.8; 6.9.0 to before 6.11.1" in out, True)
check("... and that the sources disagree", out.count("disagree"), 1)
check("... once each, though both lists have them", out.count("**CVE-2026-6210**"), 1)
code, out, _ = run(ALL, "--qt", "6.10.1", "--waive", "CVE-2026-6210", waive="CVE-2025-14576")
check("waived ones end with 0", (code, out.count("(waived)")), (0, 2))
code, out, _ = run(ALL, "--qt", "7.0.0")
check("no entry covers it: 0, and the log says so", (code, "All 6 were left out by their versions" in out), (0, True))
code, out, _ = run([{"id": "CVE-0000-0003"}], "--qt", "6.10.1")
check("undecided and no severity: listed, 2", (code, "[UNKNOWN]" in out, "cannot be compared" in out), (2, True, True))
low = dict(RECORDED["CVE-2026-6210"], metrics={"cvssMetricV31": [{"cvssData": {"baseSeverity": "LOW"}}]})
check("a low one is counted, not a finding", run([low], "--qt", "6.10.1")[0], 0)
check("a high one with --fail-on critical", run([RECORDED["CVE-2026-6210"]], "--qt", "6.10.1", "--fail-on", "critical")[0], 0)
gone = dict(RECORDED["CVE-2026-6210"], vulnStatus="Rejected")
check("a withdrawn one", run([gone], "--qt", "6.10.1")[0], 0)
code, out, err = run(OSError("no route"), "--qt", "6.10.1")
check("the NVD out of reach: 1, nothing in the report", (code, out, "NVD query failed" in err), (1, "", True))
check("not a version: 1", run(ALL, "--qt", "latest")[0], 1)
mention = published(affected("6.10.1"))
mention["affected"][0]["affectedData"][0]["modules"] = ["@somebody <b>`x`"]
check("no mention or markup from outside", "somebody bx: 6.10.1" in run([mention], "--qt", "6.10.1")[1], True)


# -- fetching: pages, and answers that are not whole -------------------------
def fetched(*pages):
    asked, rest, urlopen = [], list(pages), C.urllib.request.urlopen

    def stand_in(req, timeout):
        asked.append(req.full_url)
        return io.BytesIO(json.dumps(rest.pop(0)).encode())
    C.urllib.request.urlopen = stand_in
    try:
        return C.fetch({"virtualMatchString": "cpe:2.3:a:qt"}), asked
    except ValueError as e:
        return str(e).split(" entries")[0], asked
    finally:
        C.urllib.request.urlopen = urlopen


got, asked = fetched({"totalResults": 3, "vulnerabilities": [1, 2]}, {"totalResults": 3, "vulnerabilities": [3]})
check("two pages", (got, [a.rsplit("=", 1)[1] for a in asked]), ([1, 2, 3], ["0", "2"]))
check("an empty answer is an error", fetched({"totalResults": 0, "vulnerabilities": []})[0], "0 of 0")
check("so is one that stops early", fetched({"totalResults": 3, "vulnerabilities": [1]},
                                            {"totalResults": 3, "vulnerabilities": []})[0], "1 of 3")

if FAILED:
    print(f"\n{len(FAILED)} failed")
    sys.exit(1)
print("\nall passed")
