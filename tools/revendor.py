#!/usr/bin/env python3
"""Replace a vendored C/C++ library with the version vendored.json names.

Renovate (renovate.json) raises a PR that bumps a library's `version` in
mxbmrp3/vendor/vendored.json, but it can't replace the source files itself: on
the hosted app, postUpgradeTasks only run Mend's own allow-listed commands. So
that PR opens as a draft, and this script finishes it on the PR branch:

    python3 tools/revendor.py cpp-httplib      # then commit and push

It downloads each file the library vendors from upstream at that version and
overwrites the copy at the manifest's `path`. Files are fetched one by one from
the tag, never as a release archive, so what lands is exactly upstream's file
and the `vendored-manifest` gate can check it.

Per-library knowledge lives in SOURCES below, the one place that knows how each
upstream lays out its files:
  * nlohmann/json ships its single header under single_include/;
  * miniz is vendored as its split sources, and miniz_export.h is OURS (a
    hand-written static-link stub, see vendored.json), so it is never fetched;
  * stb tags no releases, so its header comes from master and the script
    refuses it unless the banner there names the version asked for.

A library missing from SOURCES fails loudly: add an entry when vendoring one.
Evaluated first: Renovate postUpgradeTasks (not runnable on the hosted app, see
above), a git submodule (changes how every build and the SBOM find the code),
and a package manager (none covers these header-only C++ libraries for MSVC
without new tooling on Thomas's machine).

Network: raw.githubusercontent.com. Usage: from the repo root.
"""

import json
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "mxbmrp3" / "vendor" / "vendored.json"
RAW = "https://raw.githubusercontent.com"

# name -> (url template with {tag}, [(upstream file, file under `path` or '' when path is the file)])
SOURCES = {
    "nlohmann/json": ("v{v}", [("single_include/nlohmann/json.hpp", "")]),
    "cpp-httplib": ("v{v}", [("httplib.h", "")]),
    "doctest": ("v{v}", [("doctest/doctest.h", "")]),
    "miniz": ("{v}", [(f, f) for f in (
        "miniz.c", "miniz.h", "miniz_common.h", "miniz_tdef.c", "miniz_tdef.h",
        "miniz_tinfl.c", "miniz_tinfl.h", "miniz_zip.c", "miniz_zip.h")]),
    "stb_truetype": ("master", [("stb_truetype.h", "")]),
}
STB_BANNER = re.compile(r"stb_truetype\.h - v([\d.]+)")


def fetch(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "revendor"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.split("\n\n")[1])
        return 2
    name = sys.argv[1]
    deps = {d["name"]: d for d in json.loads(MANIFEST.read_text(encoding="utf-8"))["deps"]}
    dep = deps.get(name)
    if dep is None:
        print(f"ERROR: '{name}' is not in vendored.json (have: {', '.join(deps)})")
        return 1
    if name not in SOURCES:
        print(f"ERROR: tools/revendor.py has no SOURCES entry for '{name}'; add one")
        return 1
    tag_tpl, files = SOURCES[name]
    tag = tag_tpl.format(v=dep["version"])
    base = ROOT / dep["path"]
    fetched = []
    for upstream, local in files:
        data = fetch(f"{RAW}/{dep['repo']}/{tag}/{upstream}")
        if name == "stb_truetype":
            m = STB_BANNER.search(data.decode("utf-8", errors="replace"))
            if not m or m.group(1) != dep["version"]:
                print(f"ERROR: stb master is {m.group(1) if m else 'unknown'}, vendored.json asks for {dep['version']}")
                return 1
        fetched.append((base / local if local else base, data))
    for dest, data in fetched:   # write only once every file arrived
        dest.write_bytes(data)
        print(f"wrote {dest.relative_to(ROOT)}  ({len(data)} bytes)")
    print(f"{name} {dep['version']} vendored; run python3 tools/check_vendored_manifest.py")
    return 0


if __name__ == "__main__":
    sys.exit(main())
