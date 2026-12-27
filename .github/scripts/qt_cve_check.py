#!/usr/bin/env python3
"""Check the pinned Qt version against published CVEs (NVD).

Used by the monthly security watch and as a release quality gate for the
Clayground Web Runtime (see SECURITY.md).

Usage:
    qt_cve_check.py --qt 6.10.1 [--fail-on high|critical] [--waive CVE-a,CVE-b]

The NVD is asked for every entry on Qt, and this script compares the versions
in each entry itself: asked for one version, the NVD answers with entries that
do not cover it and leaves out those that give a range. Two lists are read,
what the NVD filed under the vendor Qt and what the Qt company published. Many
of the latter wait for the NVD's own version data and carry only Qt's.

An entry whose versions cannot be compared counts as covering the version
asked for, and one without a severity as severe enough: both are listed and
wait for somebody to look.

Waived CVE ids (also read from env QT_CVE_WAIVE, comma-separated) are
reported but do not fail the check - that is the explicit "I looked at this
and accept it for this release" mechanism.

Exit codes: 0 = clean (or all findings waived), 2 = unwaived findings,
1 = error (treat as failure - the check could not run).

Tested without a network by tools/ci/tests/run_qt_cve_check_tests.py.
"""
import argparse
import json
import os
import re
import sys
import urllib.parse
import urllib.request

NVD_API = "https://services.nvd.nist.gov/rest/json/cves/2.0"
SEVERITY_RANK = {"NONE": 0, "LOW": 0, "MEDIUM": 1, "HIGH": 2, "CRITICAL": 3}

# The entries the NVD filed under the vendor, and those published by the Qt
# company, which hands out CVE ids itself
QUERIES = (
    {"virtualMatchString": "cpe:2.3:a:qt"},
    {"sourceIdentifier": "a59d8014-47c4-4630-ab43-e1b13cbe58e3"},
)

# Who has published Qt, and which products of theirs are not the framework.
# Any other one counts as Qt: a module has Qt's version.
QT_VENDORS = {"qt", "qt_group", "qt_company", "the_qt_company", "theqtcompany",
              "digia", "nokia", "trolltech"}
NOT_QT = {"axivion", "qt_for_mcus", "qt_insight_tracker", "qt_creator", "qtcreator",
          "qt_design_studio", "qt_installer_framework", "qt_visual_studio_tools", "squish"}

# What an entry, or a part of it, says about the version asked for. OTHER is
# a part about something else than Qt.
YES, NO, UNKNOWN, OTHER = "covered", "not covered", "undecided", "other"

PRE_RELEASE = r"(alpha|beta|rc|pre|dev|tp)"
VERSION_RE = re.compile(r"v?(\d+(?:\.\d+)*)(?:[-_. ]*" + PRE_RELEASE + r"[-_. ]*(\d*))?$", re.I)


# -- versions ----------------------------------------------------------------

def parse(text):
    """A version as something that can be compared, or None. 6.8 is 6.8.0,
    and a pre-release comes before its release."""
    match = VERSION_RE.match(str(text).replace("\\", "").strip())
    if not match:
        return None
    numbers = [int(n) for n in match.group(1).split(".")]
    while len(numbers) > 1 and numbers[-1] == 0:
        numbers.pop()
    pre = (0, match.group(2).lower(), int(match.group(3) or 0)) if match.group(2) else (1, "", 0)
    return numbers, pre


def is_series_of(text, qt):
    """Whether text is a shorter version that qt belongs to, as 6.8 is for
    6.8.3. It can mean every 6.8 or only the first one."""
    short, full = str(text).strip().split("."), qt.split(".")
    return len(short) < len(full) and full[:len(short)] == short and parse(text) != parse(qt)


def in_range(qt, start="", after="", through="", before=""):
    """Whether start <= qt, after < qt, qt <= through and qt < before; an
    empty bound is open."""
    version, unsure = parse(qt), False
    for bound, holds in ((start, lambda b: version >= b), (after, lambda b: version > b),
                         (through, lambda b: version <= b), (before, lambda b: version < b)):
        if not bound:
            continue
        value = parse(bound)
        if value is None or (bound == through and is_series_of(bound, qt)):
            unsure = True
        elif not holds(value):
            return NO
    return UNKNOWN if unsure else YES


def is_version(qt, text):
    if parse(text) is None or is_series_of(text, qt):
        return UNKNOWN
    return YES if parse(text) == parse(qt) else NO


# -- the NVD's version data: configurations of CPE matches -------------------

def named(name):
    return re.sub(r"[\s_]+", "_", str(name or "").replace("\\", "").strip().lower())


def is_qt(vendor, product):
    vendor, product = named(vendor), named(product)
    return vendor in QT_VENDORS and product not in NOT_QT and (vendor == "qt" or product.startswith("qt"))


def cpe_fields(match):
    fields = re.split(r"(?<!\\):", match.get("criteria", ""))
    return fields + [""] * (7 - len(fields))


def first_of(order, parts):
    parts = list(parts)
    return next((says for says in order if says in parts), OTHER)


def either(parts):
    return first_of((YES, UNKNOWN, NO), parts)


def both(parts):
    return first_of((NO, UNKNOWN, YES), parts)


def match_says(match, qt):
    _, _, _, vendor, product, version, update = cpe_fields(match)[:7]
    if not is_qt(vendor, product):
        return OTHER
    bounds = [match.get(key, "") for key in ("versionStartIncluding", "versionStartExcluding",
                                             "versionEndIncluding", "versionEndExcluding")]
    if version == "*":
        says = in_range(qt, *bounds)  # without a bound, every version
    elif any(bounds):
        says = UNKNOWN
    else:
        says = is_version(qt, version)  # "-", no version given, is undecided
        if says == YES and re.match(PRE_RELEASE, update, re.I):
            says = NO
    if match.get("vulnerable", True):
        return says
    # Here Qt is only what the weak product runs on. That can rule the entry
    # out, but it does not make Qt the weak one.
    return NO if says == NO else OTHER


def node_says(node, qt):
    """A configuration or a node in it: matches and further nodes, joined by
    AND or OR."""
    parts = [match_says(m, qt) for m in node.get("cpeMatch", [])]
    parts += [node_says(n, qt) for n in node.get("nodes", []) + node.get("children", [])]
    join = both if str(node.get("operator") or "OR").upper() == "AND" else either
    says = join(parts)
    return UNKNOWN if node.get("negate") and says != OTHER else says


def cpe_matches(node):
    found = list(node.get("cpeMatch", []))
    for n in node.get("nodes", []) + node.get("children", []):
        found += cpe_matches(n)
    return found


# -- the publisher's version data --------------------------------------------

def product_says(product, qt):
    if not is_qt(product.get("vendor"), product.get("product")):
        return OTHER
    statuses = {"affected": YES, "unaffected": NO}
    found = []
    for v in product.get("versions", []):
        first, status = str(v.get("version", "")), v.get("status")
        through, before = v.get("lessThanOrEqual", ""), v.get("lessThan", "")
        if through or before:
            inside = in_range(qt, start="" if first in ("0", "*") else first or "?",
                              through="" if through == "*" else through,
                              before="" if before == "*" else before)
            for change in v.get("changes", []):
                reached = in_range(qt, start=change.get("at") or "?")
                if reached != NO:
                    status = change.get("status") if reached == YES else None
        else:
            inside = YES if first == "*" else is_version(qt, first)
        if inside == YES:
            found.append(statuses.get(status, UNKNOWN))
        elif inside == UNKNOWN:
            found.append(UNKNOWN)
    return either(found) if found else statuses.get(product.get("defaultStatus"), UNKNOWN)


# -- an entry ----------------------------------------------------------------

def products_of(cve):
    return [p for a in cve.get("affected", []) for p in a.get("affectedData", [])]


def sources_say(cve, qt):
    """What the NVD's data and the publisher's say, each by itself."""
    return (either(node_says(c, qt) for c in cve.get("configurations", [])),
            either(product_says(p, qt) for p in products_of(cve)))


def entry_says(cve, qt):
    """Whether an entry covers a Qt version. It does when either source says
    so. It does not when one says so and the other says nothing certain."""
    says = sources_say(cve, qt)
    for verdict in (YES, NO, UNKNOWN):
        if verdict in says:
            return verdict
    # Nothing names Qt as the weak part. That settles it when the entry names
    # something else of the vendor's or Qt as what the weak part runs on.
    vendors = [p.get("vendor") for p in products_of(cve)]
    vendors += [cpe_fields(m)[3] for c in cve.get("configurations", []) for m in cpe_matches(c)]
    return NO if any(named(v) in QT_VENDORS for v in vendors) else UNKNOWN


def severity_of(cve):
    """The highest severity anybody gave; CVSS 2 only when there is no newer."""
    metrics = cve.get("metrics", {})
    for keys in (("cvssMetricV40", "cvssMetricV31", "cvssMetricV30"), ("cvssMetricV2",)):
        found = [str(m.get("cvssData", {}).get("baseSeverity") or m.get("baseSeverity") or "").upper()
                 for key in keys for m in metrics.get(key, [])]
        found = [s for s in found if s in SEVERITY_RANK]
        if found:
            return max(found, key=SEVERITY_RANK.get)
    return "UNKNOWN"


def versions_text(cve):
    """The versions an entry gives for Qt, for whoever reads the report."""
    parts = []
    for p in products_of(cve):
        if is_qt(p.get("vendor"), p.get("product")):
            ranges = [str(v.get("version", "?"))
                      + (f" to {v['lessThanOrEqual']}" if v.get("lessThanOrEqual") else "")
                      + (f" to before {v['lessThan']}" if v.get("lessThan") else "")
                      for v in p.get("versions", []) if v.get("status") == "affected"]
            where = ", ".join(p.get("modules", [])) or p.get("packageName") or "Qt"
            parts.append(f"{where}: {'; '.join(ranges) or 'no versions'}")
    for m in [m for c in cve.get("configurations", []) for m in cpe_matches(c)] if not parts else []:
        fields = cpe_fields(m)
        if is_qt(fields[3], fields[4]):
            bounds = [f"{word} {m[key]}" for word, key in
                      (("from", "versionStartIncluding"), ("after", "versionStartExcluding"),
                       ("to", "versionEndIncluding"), ("before", "versionEndExcluding")) if m.get(key)]
            parts.append(" ".join([fields[4], *(bounds or [fields[5]])]))
    # It ends up in an issue: no markup and no mentions from outside
    return re.sub(r"[^\w .,:;()+*/|-]", "", " | ".join(parts))


# -- the NVD -----------------------------------------------------------------

def fetch(query):
    entries, total = [], None
    while total is None or len(entries) < total:
        url = NVD_API + "?" + urllib.parse.urlencode(dict(query, startIndex=len(entries)))
        req = urllib.request.Request(url, headers={"User-Agent": "clayground-cve-check"})
        with urllib.request.urlopen(req, timeout=60) as resp:
            data = json.load(resp)
        page, total = data.get("vulnerabilities", []), data.get("totalResults", 0)
        if not page:
            # There have been entries on Qt for twenty years. None, or fewer
            # than announced, is a broken answer and not a clean one.
            raise ValueError(f"{len(entries)} of {total} entries for {query}")
        entries += page
    return entries


def fetch_cves():
    found = {}
    for query in QUERIES:
        for item in fetch(query):
            found[item["cve"]["id"]] = item["cve"]
    return list(found.values())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--qt", required=True, help="Qt version, e.g. 6.10.1")
    ap.add_argument("--fail-on", default="high", choices=["high", "critical"])
    ap.add_argument("--waive", default="")
    args = ap.parse_args()

    waived = {c.strip() for c in
              (args.waive + "," + os.environ.get("QT_CVE_WAIVE", "")).split(",")
              if c.strip()}
    threshold = SEVERITY_RANK["HIGH" if args.fail_on == "high" else "CRITICAL"]

    if parse(args.qt) is None:
        print(f"ERROR: not a Qt version: {args.qt}", file=sys.stderr)
        return 1
    try:
        cves = [c for c in fetch_cves() if c.get("vulnStatus") != "Rejected"]
    except Exception as e:
        print(f"ERROR: NVD query failed: {e}", file=sys.stderr)
        return 1

    covering, findings = 0, []
    for cve in cves:
        says, sev = entry_says(cve, args.qt), severity_of(cve)
        if says == NO:
            continue
        covering += 1
        if SEVERITY_RANK.get(sev, threshold) >= threshold:
            findings.append((cve, says, sev))
    findings.sort(key=lambda f: (-SEVERITY_RANK.get(f[2], threshold), f[0]["id"]))

    print(f"## Qt {args.qt} CVE check")
    print()
    print(f"The NVD lists {len(cves)} CVE(s) on Qt; {covering} cover Qt {args.qt}, "
          f"{len(findings)} of them at {args.fail_on}+ severity.")
    if not covering:
        print(f"All {len(cves)} were left out by their versions.")
    unwaived = []
    for cve, says, sev in findings:
        cve_id = cve["id"]
        mark = " (waived)" if cve_id in waived else ""
        why = versions_text(cve)
        if says == UNKNOWN:
            why = "versions cannot be compared, counted as covered" + (f": {why}" if why else "")
        elif NO in sources_say(cve, args.qt):
            why += " (the NVD's versions and the publisher's disagree, counted as covered)"
        print(f"- **{cve_id}** [{sev}]{mark} - "
              f"https://nvd.nist.gov/vuln/detail/{cve_id}" + (f" - {why}" if why else ""))
        if cve_id not in waived:
            unwaived.append(cve_id)

    if unwaived:
        print()
        print(f"{len(unwaived)} unwaived finding(s). Bump Qt or waive "
              f"explicitly via the QT_CVE_WAIVE repository variable.")
        return 2
    print()
    print("Clean.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
