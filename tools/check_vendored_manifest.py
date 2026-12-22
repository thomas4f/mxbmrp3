#!/usr/bin/env python3
"""Vendored-manifest drift check: vendored.json vs the files actually vendored.

Renovate (renovate.json) compares the manifest against UPSTREAM and opens a
PR that bumps `version`; tools/revendor.py then replaces the files. Nothing
else stops the drift between the two: a bumped manifest with the old files (a
Renovate PR merged before re-vendoring), or a re-vendored library with a
forgotten manifest bump, after which the release SBOM (tools/gen_sbom.py)
misreports what ships and Renovate compares the wrong baseline.

This script closes it mechanically: each manifest entry's `version` is compared
against the version the vendored source SELF-declares (its version macro, or
the versioned banner comment for libs without one). Runs in the unit-tests CI
job; pure stdlib, no network.

A manifest entry with no extractor registered below is reported loudly (and
fails the check) rather than skipped, so a newly vendored library can't create
a silent blind spot — add an extractor when you add the dependency.

It also keeps Renovate from going blind, offline: every vendored library must
have a tools/revendor.py SOURCES entry (or its Renovate PR can't be finished),
one with `repoHasReleases: false` must be named in renovate.json (it needs its
own datasource there), and every regex custom manager in renovate.json must
still find a pin in its files (a reworded pin would otherwise silently drop out
of Renovate's view).

And it keeps the pip hash locks honest: each tools/requirements*.txt is
generated from the .in beside it (`uv pip compile --generate-hashes`, the
command in its header), so a hand edit to one side - or a Renovate PR that
bumped the .in but failed to re-lock - leaves a pin the lock doesn't carry.

Usage: python3 tools/check_vendored_manifest.py   (from the repo root)
Exit codes: 0 = manifest matches sources, 1 = drift (or uncheckable entry).
"""

import fnmatch
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MANIFEST = ROOT / "mxbmrp3" / "vendor" / "vendored.json"


def _grep(path: Path, pattern: str) -> str:
    """First capture group of `pattern` in `path`, or '' if absent."""
    m = re.search(pattern, path.read_text(encoding="utf-8", errors="replace"))
    return m.group(1) if m else ""


def _defines(path: Path, prefix: str) -> str:
    """Join MAJOR/MINOR/PATCH #defines with `prefix` into 'x.y.z'."""
    text = path.read_text(encoding="utf-8", errors="replace")
    parts = []
    for field in ("MAJOR", "MINOR", "PATCH"):
        m = re.search(rf"#define\s+{prefix}_{field}\s+(\d+)", text)
        if not m:
            return ""
        parts.append(m.group(1))
    return ".".join(parts)


# Manifest `name` -> callable(dep) returning the self-declared version string.
# `path` in the manifest may be a file or a directory (miniz); each extractor
# knows which file inside carries the version.
EXTRACTORS = {
    "nlohmann/json": lambda p: _defines(p, "NLOHMANN_JSON_VERSION"),
    "cpp-httplib": lambda p: _grep(p, r'#define\s+CPPHTTPLIB_VERSION\s+"([\d.]+)"'),
    "doctest": lambda p: _defines(p, "DOCTEST_VERSION"),
    # stb has no version macro; the header's own banner comment is the source
    # of truth (matches the manifest's repoHasReleases note).
    "stb_truetype": lambda p: _grep(p, r"stb_truetype\.h - v([\d.]+)"),
    # miniz's MZ_VERSION macro is the internal ABI version (11.x — see the
    # manifest note); the RELEASE version is the banner on miniz.h line 1.
    "miniz": lambda p: _grep(p / "miniz.h", r"miniz\.c\s+([\d.]+)\s"),
}


RENOVATE = ROOT / "renovate.json"


def _js_to_py_regex(pattern: str) -> str:
    """Renovate's JS named groups (?<n>...) are Python's (?P<n>...)."""
    return re.sub(r"\(\?<(?=[A-Za-z])", "(?P<", pattern)


def check_renovate(deps: list) -> bool:
    """True when Renovate or revendor.py would miss something."""
    sys.path.insert(0, str(ROOT / "tools"))
    from revendor import SOURCES  # noqa: E402 - the tool's own table, one source
    config = json.loads(RENOVATE.read_text(encoding="utf-8"))
    raw = RENOVATE.read_text(encoding="utf-8")
    # Renovate sees the committed tree, so match against tracked files only.
    tracked = subprocess.run(["git", "ls-files"], cwd=ROOT, capture_output=True,
                             text=True, check=True).stdout.splitlines()
    failed = False
    for dep in deps:
        if dep["name"] not in SOURCES:
            print(f"FAIL  {dep['name']}: no SOURCES entry in tools/revendor.py")
            failed = True
        if dep.get("repoHasReleases") is False and f'\\"{dep["name"]}\\"' not in raw:
            print(f"FAIL  {dep['name']}: has no releases, so renovate.json needs a "
                  f"custom datasource and manager naming it")
            failed = True
    # config:recommended's default ignorePaths hide **/vendor/** and **/tests/**,
    # which silently dropped vendored.json and tests/web from Renovate once.
    must_see = ["mxbmrp3/vendor/vendored.json", "tests/web/package.json"]
    ignore = config.get("ignorePaths")
    if ignore is None:
        print("FAIL  renovate.json: no `ignorePaths`, so config:recommended's default "
              "hides " + ", ".join(must_see))
        failed = True
    else:
        for f in must_see:
            hit = [g for g in ignore if fnmatch.fnmatch(f, g.replace("**/", "*"))]
            if hit:
                print(f"FAIL  renovate.json: ignorePaths {hit} hides {f} from Renovate")
                failed = True
    for mgr in config.get("customManagers", []):

        if mgr.get("customType") != "regex":
            continue
        files = [f for f in tracked if any(re.search(pat.strip("/"), f)
                                           for pat in mgr["managerFilePatterns"])]
        text = "\n".join((ROOT / f).read_text(encoding="utf-8", errors="replace") for f in files)
        for ms in mgr["matchStrings"]:
            if not re.search(_js_to_py_regex(ms), text):
                print(f"FAIL  renovate.json: `{ms}` finds no pin in "
                      f"{', '.join(mgr['managerFilePatterns'])} — the pin moved or was reworded")
                failed = True
            else:
                print(f"ok    renovate.json: {ms}")
    return failed


def _pkg(name: str) -> str:
    """PEP 503 normalised package name, as uv writes it into the lock."""
    return re.sub(r"[-_.]+", "-", name).lower()


def _pins(path: Path) -> tuple:
    """(name -> version for `name==version` lines, bare names, -c files), with
    every file a `-r` line includes folded in: uv compiles those into this lock."""
    pins, bare, cons = {}, [], []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        if line.startswith("-c "):
            cons.append(path.parent / line[3:].strip())
        elif line.startswith("-r "):
            sub_pins, sub_bare, sub_cons = _pins(path.parent / line[3:].strip())
            pins.update(sub_pins)
            bare.extend(sub_bare)
            cons.extend(sub_cons)
        elif "==" in line:
            name, ver = line.split("==", 1)
            pins[_pkg(name)] = ver.strip()
        else:
            bare.append(_pkg(line))
    return pins, bare, cons


def check_pip_locks() -> bool:
    """True when a tools/requirements*.in and its generated hash lock disagree."""
    config = json.loads(RENOVATE.read_text(encoding="utf-8"))
    patterns = config.get("pip-compile", {}).get("managerFilePatterns", [])
    failed = False
    for src in sorted((ROOT / "tools").glob("requirements*.in")):
        bad = False
        lock = src.with_suffix(".txt")
        rel = lock.relative_to(ROOT).as_posix()
        if not lock.exists():
            print(f"FAIL  {rel}: missing - generate it from {src.name} (see its header)")
            failed = True
            continue
        text = lock.read_text(encoding="utf-8")
        cmd = text.splitlines()[1] if text.count("\n") > 1 else ""
        # Renovate's pip-compile manager parses this header back into a command
        # and refuses an option written `--opt value`: it wants `--opt=value`
        # (and `--output-file=`, never `-o`), else the lock is skipped silently.
        want = (f"uv pip compile --universal --generate-hashes --python-version=3.11 "
                f"{src.name} --output-file={lock.name}")
        if cmd.strip("# ").strip() != want:
            print(f"FAIL  {rel}: header must be exactly `{want}` (the `=` forms are "
                  f"what Renovate can parse) - regenerate with that command")
            bad = True
        if not any(re.search(p.strip("/"), rel) for p in patterns):
            print(f"FAIL  {rel}: no renovate.json pip-compile pattern matches it")
            bad = True
        locked = {}
        for m in re.finditer(r"^([A-Za-z0-9][\w.-]*)==([^\s;\\]+)", text, re.M):
            locked.setdefault(_pkg(m.group(1)), set()).add(m.group(2))
        entries = re.split(r"\n(?=[A-Za-z0-9])", text)
        unhashed = [e.split("==")[0] for e in entries[1:] if "--hash=sha256:" not in e]
        if unhashed:
            print(f"FAIL  {rel}: no hash for {', '.join(unhashed)}")
            bad = True
        pins, bare, cons = _pins(src)
        # Renovate's pip-compile manager regenerates the locks that -r include a
        # bumped file and ignores -c, so a -c lock is left behind on every bump
        # (requirements-survey.txt on markdown-it-py 4.4.0, #1059).
        for c in cons:
            print(f"FAIL  {src.name}: `-c {c.name}` - Renovate would not regenerate this lock "
                  f"when {c.name} is bumped; keep the pins in one .in and `-r` it instead")
            bad = True
        for c in cons:
            pins.update({n: v for n, v in _pins(c)[0].items() if n in bare})
        for name in bare:
            if name not in pins:
                print(f"FAIL  {src.name}: `{name}` has no == pin here or in a -c file")
                bad = True
        for name, ver in pins.items():
            if ver not in locked.get(name, set()):
                print(f"FAIL  {rel}: {src.name} pins {name}=={ver} but the lock has "
                      f"{sorted(locked.get(name, [])) or 'nothing'} - re-run the header's command")
                bad = True
        failed = failed or bad
        if not bad:
            print(f"ok    {rel}: {len(pins)} pins, {len(locked)} locked packages, all hashed")
    return failed


def main() -> int:
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    deps = manifest["deps"]
    failed = check_renovate(deps)
    failed = check_pip_locks() or failed
    for dep in deps:
        name, pinned = dep["name"], dep["version"]
        path = ROOT / dep["path"]
        extractor = EXTRACTORS.get(name)
        if extractor is None:
            print(f"FAIL  {name}: no version extractor registered in "
                  f"tools/check_vendored_manifest.py — add one for the new dependency")
            failed = True
            continue
        if not path.exists():
            print(f"FAIL  {name}: manifest path {dep['path']} does not exist")
            failed = True
            continue
        actual = extractor(path)
        if not actual:
            print(f"FAIL  {name}: could not extract a version from {dep['path']} "
                  f"(extractor pattern no longer matches?)")
            failed = True
        elif actual != pinned:
            print(f"FAIL  {name}: manifest pins {pinned} but {dep['path']} "
                  f"self-declares {actual} — bump `version` in vendored.json")
            failed = True
        else:
            print(f"ok    {name}: {pinned}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
