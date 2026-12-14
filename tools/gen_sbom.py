#!/usr/bin/env python3
# ============================================================================
# tools/gen_sbom.py
# Emit a CycloneDX 1.6 SBOM for a release from the two lists that already exist:
#   * THIRD_PARTY_LICENSES.md - every third-party component we ship or keep in
#     the tree. Each entry's **License:** (an SPDX expression) and **Ships in:**
#     lines become the component's licence and scope; nothing is repeated here.
#   * mxbmrp3/vendor/vendored.json - version, path and purl of the C/C++ code we
#     vendor as source, matched to its licence entry by its GitHub project URL.
#
# GitHub's dependency graph doesn't see vendored C++ source, fonts,
# icons, the statically linked C runtime or the installer stubs, so this is how
# the release documents what third-party material is actually in it. Shipped
# components are scope=required; "development only" ones (doctest, stb) are
# scope=optional so tooling isn't conflated with product. Art and fonts are
# type=data, code type=library.
#
# --check validates both lists without writing anything: every licence entry
# carries License + Ships in, and every vendored dep has a licence entry. It is
# the `sbom` CTest gate, so a new THIRD_PARTY_LICENSES.md entry without them
# fails before a release does.
#
# Usage: python tools/gen_sbom.py --version 1.27.0.267 --out dist/mxbmrp3.cdx.json
#        python tools/gen_sbom.py --check
# ============================================================================
import argparse
import datetime
import json
import os
import re
import sys
import uuid

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = os.path.join(REPO_ROOT, "mxbmrp3", "vendor", "vendored.json")
LICENSES = os.path.join(REPO_ROOT, "THIRD_PARTY_LICENSES.md")
DEV_ONLY = "development only"


def _field(block, key):
    """The rest of a '**Key:** value' line in one entry, or ''."""
    m = re.search(r"(?m)^\*\*" + key + r":\*\*[ \t]*(.*)$", block)
    return m.group(1).strip() if m else ""


def licence_entries(text):
    """Every '## ' entry of THIRD_PARTY_LICENSES.md that names a project.

    The licence texts reproduced at the end of the file (OFL, Apache) are '## '
    sections too, but name no project, so they are not components."""
    entries, errors = [], []
    for block in re.split(r"(?m)^## ", text)[1:]:
        name = block.split("\n", 1)[0].strip()
        if not re.search(r"(?m)^\*\*Projects?:\*\*", block):
            continue
        lic, ships = _field(block, "License"), _field(block, "Ships in")
        if not lic or not ships:
            errors.append("THIRD_PARTY_LICENSES.md '{}' lacks a **License:** or **Ships in:** line".format(name))
            continue
        entries.append({"name": name, "project": _field(block, "Project"), "license": lic, "ships": ships})
    return entries, errors


def component(entry, dep):
    """One CycloneDX component: a licence entry, plus its vendored dep if any."""
    c = {
        "type": "data" if entry["ships"] == "data pack" else "library",
        "name": dep["name"] if dep else entry["name"],
        "scope": "optional" if entry["ships"] == DEV_ONLY else "required",
        "licenses": [{"expression": entry["license"]}],
    }
    if entry["project"]:
        c["externalReferences"] = [{"type": "website", "url": entry["project"]}]
    props = [{"name": "mxbmrp3:ships-in", "value": entry["ships"]}]
    if not dep:
        c["properties"] = props
        return c
    repo = dep.get("repo") or ""
    ver = dep["version"]
    c["version"] = ver
    if repo:
        # A versioned github purl (pkg:github/owner/repo@X.Y) only resolves when the
        # repo actually tags releases. For repos that don't (repoHasReleases: false,
        # e.g. nothings/stb — its version is the header's own comment), emit the
        # unversioned purl; the component's "version" field still carries it.
        if dep.get("repoHasReleases") is False:
            c["purl"] = "pkg:github/{}".format(repo)
        else:
            c["purl"] = "pkg:github/{}@{}".format(repo, ver)
        c["externalReferences"] = [
            {"type": "vcs", "url": "https://github.com/{}".format(repo)}
        ]
    props.append({"name": "mxbmrp3:vendored-path", "value": dep["path"]})
    props.append({"name": "mxbmrp3:shipped", "value": "true" if dep.get("shipped") else "false"})
    if dep.get("note"):
        props.append({"name": "mxbmrp3:note", "value": dep["note"]})
    c["properties"] = props
    return c


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", help="mxbmrp3 release version (e.g. 1.27.0.267)")
    ap.add_argument("--check", action="store_true", help="validate the two lists, write nothing")
    ap.add_argument("--out", help="output path (default: stdout)")
    ap.add_argument("--timestamp", help="RFC3339 UTC timestamp (default: now)")
    args = ap.parse_args()
    if not args.check and not args.version:
        ap.error("--version is required unless --check")

    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    with open(LICENSES, encoding="utf-8") as f:
        entries, errors = licence_entries(f.read())

    by_url = {e["project"].rstrip("/").lower(): e for e in entries if e["project"]}
    deps_by_entry = {}
    for dep in manifest.get("deps", []):
        url = "https://github.com/{}".format(dep.get("repo") or "").lower()
        entry = by_url.get(url)
        if entry is None:
            errors.append("vendored dep '{}' has no THIRD_PARTY_LICENSES.md entry with **Project:** {}".format(dep["name"], url))
        elif entry["ships"] == DEV_ONLY and dep.get("shipped"):
            errors.append("'{}' is shipped in vendored.json but development only in THIRD_PARTY_LICENSES.md".format(dep["name"]))
        else:
            deps_by_entry[entry["name"]] = dep
    if errors:
        for e in errors:
            print("ERROR: " + e, file=sys.stderr)
        return 1
    components = [component(e, deps_by_entry.get(e["name"])) for e in entries]
    if args.check:
        print("SBOM sources OK: {} components ({} vendored)".format(len(components), len(deps_by_entry)))
        return 0

    ts = args.timestamp or datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    bom = {
        "bomFormat": "CycloneDX",
        "specVersion": "1.6",
        "serialNumber": "urn:uuid:" + str(uuid.uuid4()),
        "version": 1,
        "metadata": {
            "timestamp": ts,
            "tools": {"components": [{"type": "application", "name": "gen_sbom.py", "group": "mxbmrp3"}]},
            "component": {
                "type": "application",
                "name": "mxbmrp3",
                "version": args.version,
                "description": "HUD, immersion, and streaming plugin for MX Bikes, GP Bikes, and Kart Racing Pro.",
                "externalReferences": [
                    {"type": "vcs", "url": "https://github.com/thomas4f/mxbmrp3"}
                ],
            },
        },
        "components": components,
    }

    out = json.dumps(bom, indent=2)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(out + "\n")
        shipped = sum(1 for c in components if c["scope"] == "required")
        print("SBOM written: {} ({} components, {} shipped)".format(
            args.out, len(components), shipped))
    else:
        print(out)


if __name__ == "__main__":
    sys.exit(main())
