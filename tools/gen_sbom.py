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
# Two shipped components are not vendored source, yet a scanner needs their
# version to match advisories against them. Each is read from where it is
# actually decided, never restated in a third place:
#   * WiX Toolset: the pin the release workflow installs (VERSION_PINS below,
#     the same line Renovate bumps).
#   * Microsoft C/C++ runtime: the MSVC toolset folder of the compiler that just
#     built the release (--msvc-build, the CMake build tree). The runtime is
#     linked statically, so the toolset IS the runtime's version. Read from
#     CMakeFiles/<cmake ver>/CMakeCXXCompiler.cmake, not CMakeCache.txt: under
#     the Visual Studio generators the release uses, CMake never caches
#     CMAKE_CXX_COMPILER, but it writes it to that file for every generator.
#
# --check validates both lists without writing anything: every licence entry
# carries License + Ships in, every vendored dep has a licence entry, and every
# VERSION_PINS line is still found, and the toolset reader parses sample lines
# in both path styles (it has no other test off Windows). It is the `sbom` CTest gate, so a new
# THIRD_PARTY_LICENSES.md entry without them, or a moved pin, fails before a
# release does.
#
# Usage: python tools/gen_sbom.py --version 1.27.0.267 --out dist/mxbmrp3.cdx.json \
#            --msvc-build build/msvc
#        python tools/gen_sbom.py --check
# ============================================================================
import argparse
import datetime
import glob
import json
import os
import re
import sys
import uuid

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MANIFEST = os.path.join(REPO_ROOT, "mxbmrp3", "vendor", "vendored.json")
LICENSES = os.path.join(REPO_ROOT, "THIRD_PARTY_LICENSES.md")
DEV_ONLY = "development only"
MSVC_RUNTIME = "Microsoft C/C++ runtime"

# Licence-entry name -> (file, regex whose group 1 is the version that ships).
VERSION_PINS = {
    "WiX Toolset": (os.path.join(".github", "workflows", "release.yml"),
                    r"dotnet tool install --global wix --version ([0-9][0-9.]*)"),
}


def pinned_versions(errors):
    """Each VERSION_PINS entry's version, read from its file."""
    found = {}
    for name, (rel, pattern) in VERSION_PINS.items():
        try:
            with open(os.path.join(REPO_ROOT, rel), encoding="utf-8") as f:
                m = re.search(pattern, f.read())
        except OSError as e:
            m = None
            errors.append("{}: cannot read {} ({})".format(name, rel, e))
        if m:
            found[name] = m.group(1)
        else:
            errors.append("{}: no version pin matching '{}' in {}".format(name, pattern, rel))
    return found


TOOLSET_RE = re.compile(r"""(?m)^set\(CMAKE_CXX_COMPILER\s+"?[^\n]*[/\\]VC[/\\]Tools[/\\]MSVC[/\\]([0-9]+\.[0-9]+\.[0-9]+)[/\\]""")

# What CMakeCXXCompiler.cmake says for a VS-generator build, in both slash
# styles; --check proves TOOLSET_RE still reads them.
TOOLSET_SAMPLES = {
    'set(CMAKE_CXX_COMPILER "C:/Program Files/Microsoft Visual Studio/2022/Enterprise/VC/Tools/MSVC/14.44.35207/bin/Hostx64/x64/cl.exe")': "14.44.35207",
    'set(CMAKE_CXX_COMPILER "C:\\VS\\VC\\Tools\\MSVC\\14.50.35717\\bin\\Hostx64\\x64\\cl.exe")': "14.50.35717",
}


def msvc_toolset_version(build_dir):
    """The MSVC toolset (= static runtime) version of a CMake build tree: the
    folder its C++ compiler lives in, .../VC/Tools/MSVC/<version>/bin/...
    None when no CMakeCXXCompiler.cmake under it names one."""
    found = set()
    for path in glob.glob(os.path.join(build_dir, "CMakeFiles", "*", "CMakeCXXCompiler.cmake")):
        with open(path, encoding="utf-8", errors="replace") as f:
            m = TOOLSET_RE.search(f.read())
        if m:
            found.add(m.group(1))
    # Two CMake versions configuring one tree leave two files; they must agree.
    return found.pop() if len(found) == 1 else None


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


def component(entry, dep, version=None):
    """One CycloneDX component: a licence entry, plus its vendored dep if any.
    `version` is a non-vendored component's version (see VERSION_PINS)."""
    c = {
        "type": "data" if entry["ships"] == "data pack" else "library",
        "name": dep["name"] if dep else entry["name"],
        "scope": "optional" if entry["ships"] == DEV_ONLY else "required",
        "licenses": [{"expression": entry["license"]}],
    }
    if version:
        c["version"] = version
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
    ap.add_argument("--msvc-build", help="CMake build tree of the MSVC release build; gives the "
                                         "static C/C++ runtime its version (required with --out)")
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
    versions = pinned_versions(errors)
    if not any(e["name"] == MSVC_RUNTIME for e in entries):
        errors.append("THIRD_PARTY_LICENSES.md has no '{}' entry".format(MSVC_RUNTIME))
    for line, want in TOOLSET_SAMPLES.items():
        m = TOOLSET_RE.search(line)
        if not m or m.group(1) != want:
            errors.append("toolset reader no longer parses: " + line)
    if not args.check and args.out:
        # A release SBOM without the runtime's version can't be matched against
        # advisories, so the release step must say which build it describes.
        if not args.msvc_build:
            errors.append("--msvc-build is required with --out (the release build's CMake tree)")
        else:
            try:
                toolset = msvc_toolset_version(args.msvc_build)
            except OSError as e:
                toolset = None
                errors.append("cannot read {}: {}".format(args.msvc_build, e))
            if toolset:
                versions[MSVC_RUNTIME] = toolset
            elif not errors:
                errors.append("no single MSVC toolset in " + os.path.join(
                    args.msvc_build, "CMakeFiles", "*", "CMakeCXXCompiler.cmake"))
    if errors:
        for e in errors:
            print("ERROR: " + e, file=sys.stderr)
        return 1
    components = [component(e, deps_by_entry.get(e["name"]), versions.get(e["name"])) for e in entries]
    if args.check:
        print("SBOM sources OK: {} components ({} vendored, pins: {})".format(
            len(components), len(deps_by_entry),
            ", ".join("{} {}".format(k, v) for k, v in sorted(versions.items()))))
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
