#!/usr/bin/env python3
"""Build mxbmrp3_data.pkz: the plugin's whole data folder in ONE stored zip.

    python3 tools/datapack/pack.py --out dist/staging/mxbmrp3_data.pkz
    python3 tools/datapack/pack.py --verify dist/staging/mxbmrp3_data.pkz
    python3 tools/datapack/pack.py --selftest

WHAT IT WRITES. Every file under mxbmrp3_data/ (the same walk the release
staging copied before), plus LICENSE and THIRD_PARTY_LICENSES.md at the data
root, each as "mxbmrp3_data/<path>" - the name the game looks up for a
registered "mxbmrp3_data\\..." path inside plugins\\mxbmrp3_data.pkz. Plus
shipped_history.txt: one "<size> <fingerprint hex> <path>" line per version of
each of those files ever shipped, which the plugin's startup cleanup uses to
delete loose files an earlier release shipped (core/data_pack.h). No folder
entries: the game and the plugin both find folders from the file names.

WHERE THE HISTORY COMES FROM. The union of three sources, so it is complete in
any checkout:
  - tools/datapack/shipped_history.txt, committed: every version in the PRIVATE
    repo's full history when it was written (that history starts at the first
    public release, 1.5.3.0). The public mirror squashes each run into one
    commit, so a public release run's own git history may not reach the oldest
    releases; this file does. It is frozen: nothing needs adding to it, because
    every later release's files are in the git history of both repos (each
    mirror run is one commit holding the released tree). `--write-baseline`
    regenerates it from a full private clone, which only ever adds lines.
  - this checkout's git history (git log --raw over the shipped paths);
  - the current files, which may be uncommitted.
A missing baseline is an error: a pack without it would leave old loose files
in place, and a loose file beats the packed one.

WHY STORED. The game inflates slowly: a deflated pack added ~10 s to the game's
start in the MX Bikes demo, a stored one nothing (core/data_pack.h).

WHY DETERMINISTIC. Sorted names, a fixed timestamp and fixed attributes, so the
same tree always gives the same bytes: a release rebuilt from the same commit
gives the same SHA-256, and the pack can be diffed between builds.

WHY HERE AND NOT CMake/7-Zip. Python's zipfile writes a stored zip with control
over every header field, which 7-Zip's command line does not give (timestamps
come from the filesystem). The history needs git anyway. Stdlib only.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
import zipfile
import zlib

DATA_DIR = "mxbmrp3_data"
HISTORY_ENTRY = "shipped_history.txt"   # data_pack.h kHistoryEntry
BASELINE = os.path.join("tools", "datapack", "shipped_history.txt")
# Root-level files the release ships beside the data, also carried in the pack
# (at its data root) so every install route has them.
ROOT_FILES = ("LICENSE", "THIRD_PARTY_LICENSES.md")
FIXED_TIME = (2020, 1, 1, 0, 0, 0)


def fingerprint(data):
    """CRC-32 << 32 | Adler-32 (data_pack.h fingerprint())."""
    return (zlib.crc32(data) << 32) | zlib.adler32(data)


def collect(repo):
    """{pack path relative to the data root: absolute source file}."""
    files = {}
    root = os.path.join(repo, DATA_DIR)
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        for name in filenames:
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, root).replace(os.sep, "/")
            files[rel] = full
    for name in ROOT_FILES:
        full = os.path.join(repo, name)
        if os.path.isfile(full):
            files[name] = full
    return files


def git(repo, *args, data=None):
    return subprocess.run(["git", "-C", repo, *args], input=data, capture_output=True, check=True).stdout


def read_baseline(path):
    """The committed baseline as a set of (size, hash, path)."""
    seen = set()
    with open(path, "r", encoding="utf-8") as f:   # universal newlines: autocrlf-safe
        for n, line in enumerate(f, 1):
            m = re.fullmatch(r"(\d+) ([0-9a-f]{16}) (\S.*)\n?", line)
            if not m:
                raise SystemExit("pack.py: %s:%d: not '<size> <16 hex> <path>'" % (path, n))
            seen.add((int(m.group(1)), int(m.group(2), 16), m.group(3)))
    return seen


def history(repo, current, baseline=None):
    """Every (size, hash, path) a commit ever held under the shipped paths,
    plus the current files (which may be uncommitted) and the baseline."""
    seen = set(baseline or ())
    for rel, full in current.items():
        with open(full, "rb") as f:
            data = f.read()
        seen.add((len(data), fingerprint(data), rel))
    try:
        if git(repo, "rev-parse", "--is-shallow-repository").strip() == b"true":
            print("pack.py: note: shallow clone, history = baseline + the commits present",
                  file=sys.stderr)
        raw = git(repo, "log", "--no-renames", "--raw", "--no-abbrev", "--format=",
                  "--", DATA_DIR, *ROOT_FILES)
    except (OSError, subprocess.CalledProcessError):
        print("pack.py: note: not a git checkout, history = baseline + current files",
              file=sys.stderr)
        return sorted(seen, key=lambda t: (t[2].lower(), t[0], t[1]))

    blobs = {}
    for line in raw.decode("utf-8", "surrogateescape").splitlines():
        if not line.startswith(":"):
            continue
        meta, path = line.split("\t", 1)
        new_blob = meta.split()[3]
        if set(new_blob) == {"0"}:
            continue   # a deletion: the old blob is listed by the commit that added it
        if path.startswith(DATA_DIR + "/"):
            rel = path[len(DATA_DIR) + 1:]
        elif path in ROOT_FILES:
            rel = path
        else:
            continue
        blobs.setdefault(new_blob, set()).add(rel)

    if blobs:
        order = sorted(blobs)
        out = git(repo, "cat-file", "--batch", data="".join(b + "\n" for b in order).encode())
        pos = 0
        for blob in order:
            nl = out.index(b"\n", pos)
            header = out[pos:nl].split()
            size = int(header[2])
            data = out[nl + 1:nl + 1 + size]
            pos = nl + 1 + size + 1
            h = fingerprint(data)
            for rel in blobs[blob]:
                seen.add((size, h, rel))
    return sorted(seen, key=lambda t: (t[2].lower(), t[0], t[1]))


def write_pack(out, files, hist):
    entries = sorted(files.items(), key=lambda kv: kv[0].lower())
    lowered = [rel.lower() for rel, _ in entries]
    if HISTORY_ENTRY.lower() in lowered:
        raise SystemExit("pack.py: %s/%s is a reserved name" % (DATA_DIR, HISTORY_ENTRY))
    if len(set(lowered)) != len(lowered):
        raise SystemExit("pack.py: two files differ only in case (the game reads names case-insensitively)")
    text = format_history(hist).encode("utf-8")

    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    tmp = out + ".tmp"
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_STORED) as z:
        def add(rel, data):
            info = zipfile.ZipInfo(DATA_DIR + "/" + rel, FIXED_TIME)
            info.compress_type = zipfile.ZIP_STORED
            info.create_system = 0      # MS-DOS: no Unix mode bits in the header
            info.external_attr = 0x20   # FILE_ATTRIBUTE_ARCHIVE
            z.writestr(info, data)
        for rel, full in entries:
            with open(full, "rb") as f:
                add(rel, f.read())
        add(HISTORY_ENTRY, text)
    os.replace(tmp, out)
    return len(entries)


def format_history(hist):
    return "".join("%d %016x %s\n" % t for t in hist)


def build(repo, out):
    files = collect(repo)
    if not any(rel.startswith("fonts/") for rel in files):
        raise SystemExit("pack.py: %s has no fonts/ - wrong --repo?" % os.path.join(repo, DATA_DIR))
    baseline = os.path.join(repo, BASELINE)
    if not os.path.isfile(baseline):
        raise SystemExit("pack.py: %s is missing (see this script's header)" % baseline)
    hist = history(repo, files, read_baseline(baseline))
    n = write_pack(out, files, hist)
    print("pack.py: %s: %d files + history (%d versions, %.1f MB)"
          % (out, n, len(hist), os.path.getsize(out) / 1e6))


# Sentinels from every subtree players depend on, for --verify (release.yml):
# a path bug that drops a folder would otherwise ship a pack that loads fine and
# draws nothing.
REQUIRED = ("web/index.html", "web/sw.js", "web/js/overlay-render.js", "fonts/", "textures/",
            "icons/", "themes/", "gamepads/", "pitboards/", "gauges/", "spotters/", "languages/", "presets/",
            "brapped/", "LICENSE", "THIRD_PARTY_LICENSES.md", HISTORY_ENTRY)


def write_baseline(repo):
    """Rewrite the committed baseline from this checkout; refuses a shallow
    clone, and keeps every line it already has (it only grows)."""
    if git(repo, "rev-parse", "--is-shallow-repository").strip() == b"true":
        raise SystemExit("pack.py: --write-baseline needs a full clone")
    path = os.path.join(repo, BASELINE)
    old = read_baseline(path) if os.path.isfile(path) else set()
    hist = history(repo, collect(repo), old)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(format_history(hist))
    print("pack.py: %s: %d versions (%d new)" % (path, len(hist), len(hist) - len(old)))


def verify(pack):
    with zipfile.ZipFile(pack) as z:
        infos = z.infolist()
    names = [i.filename for i in infos]
    missing = [r for r in REQUIRED if not any(n.startswith(DATA_DIR + "/" + r) for n in names)]
    deflated = [i.filename for i in infos if i.compress_type != zipfile.ZIP_STORED]
    backslash = [n for n in names if "\\" in n]
    for label, bad in (("missing", missing), ("not stored", deflated), ("'\\' in name", backslash)):
        if bad:
            print("pack.py: %s: %s %s" % (pack, label, bad[:5]), file=sys.stderr)
    if missing or deflated or backslash:
        raise SystemExit(1)
    print("pack.py: %s ok (%d entries, all stored)" % (pack, len(names)))


def selftest():
    assert fingerprint(b"") == 0x0000000000000001
    assert fingerprint(b"a") == 0xe8b7be4300620062   # zlib's crc32 / adler32 of "a"
    with tempfile.TemporaryDirectory() as tmp:
        repo = os.path.join(tmp, "repo")
        os.makedirs(os.path.join(repo, DATA_DIR, "fonts"))
        os.makedirs(os.path.join(repo, DATA_DIR, "web", "js"))

        def put(rel, text):
            with open(os.path.join(repo, rel), "wb") as f:
                f.write(text)
        g = ["-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false"]
        git(tmp, "init", "-q", repo)
        put(DATA_DIR + "/fonts/A.fnt", b"v1")
        put(DATA_DIR + "/web/js/x.js", b"js")
        put(DATA_DIR + "/gone.txt", b"removed later")
        put("LICENSE", b"MIT")
        put("README.md", b"not shipped")
        os.makedirs(os.path.join(repo, os.path.dirname(BASELINE)))
        put(BASELINE, b"%d %016x fonts/Old.fnt\n" % (len(b"before git"), fingerprint(b"before git")))
        git(repo, "add", "-A")
        git(repo, *g, "commit", "-q", "-m", "one")
        put(DATA_DIR + "/fonts/A.fnt", b"v2")
        os.remove(os.path.join(repo, DATA_DIR, "gone.txt"))
        git(repo, "add", "-A")
        git(repo, *g, "commit", "-q", "-m", "two")
        put(DATA_DIR + "/web/js/x.js", b"uncommitted")

        a = os.path.join(tmp, "a.pkz")
        b = os.path.join(tmp, "b.pkz")
        build(repo, a)
        build(repo, b)
        with open(a, "rb") as fa, open(b, "rb") as fb:
            assert fa.read() == fb.read(), "same tree must give the same bytes"

        with zipfile.ZipFile(a) as z:
            names = z.namelist()
            assert names == [DATA_DIR + "/fonts/A.fnt", DATA_DIR + "/LICENSE",
                             DATA_DIR + "/web/js/x.js", DATA_DIR + "/" + HISTORY_ENTRY], names
            for info in z.infolist():
                assert info.compress_type == zipfile.ZIP_STORED
                assert info.date_time == FIXED_TIME
                assert "\\" not in info.filename   # the game fails names written with '\'
            assert z.read(DATA_DIR + "/web/js/x.js") == b"uncommitted"
            hist = set(z.read(DATA_DIR + "/" + HISTORY_ENTRY).decode().splitlines())

        def line(data, rel):
            return "%d %016x %s" % (len(data), fingerprint(data), rel)
        for want in (line(b"v1", "fonts/A.fnt"), line(b"v2", "fonts/A.fnt"),
                     line(b"js", "web/js/x.js"), line(b"uncommitted", "web/js/x.js"),
                     line(b"removed later", "gone.txt"), line(b"MIT", "LICENSE"),
                     line(b"before git", "fonts/Old.fnt")):
            assert want in hist, (want, hist)
        assert not any("README" in h for h in hist), hist

        # --write-baseline only ever adds: the pre-git line survives a rewrite.
        write_baseline(repo)
        assert (len(b"before git"), fingerprint(b"before git"), "fonts/Old.fnt") in \
            read_baseline(os.path.join(repo, BASELINE))

        os.remove(os.path.join(repo, BASELINE))
        try:
            build(repo, a)
            raise AssertionError("a missing baseline must fail the build")
        except SystemExit:
            pass

    # The committed baseline parses and holds every shipped tree's sentinel.
    real = read_baseline(os.path.join(os.path.dirname(os.path.abspath(__file__)), "shipped_history.txt"))
    paths = {p for _, _, p in real}
    for want in ("web/index.html", "LICENSE"):
        assert want in paths, want
    print("pack.py selftest: OK")


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--repo", default=os.path.normpath(os.path.join(here, "..", "..")))
    ap.add_argument("--out")
    ap.add_argument("--verify", metavar="PACK")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--write-baseline", action="store_true",
                    help="regenerate tools/datapack/shipped_history.txt (full private clone)")
    args = ap.parse_args()
    if args.selftest:
        selftest()
    elif args.write_baseline:
        write_baseline(args.repo)
    elif args.verify:
        verify(args.verify)
    elif args.out:
        build(args.repo, args.out)
    else:
        ap.error("--out, --verify, --selftest or --write-baseline")


if __name__ == "__main__":
    main()
