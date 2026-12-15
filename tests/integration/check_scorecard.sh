#!/usr/bin/env bash
# OpenSSF Scorecard's file-based checks, offline: every workflow token least-
# privilege, every action / npm / pip install pinned by hash, no dangerous
# workflow pattern (untrusted input in a run: line, pull_request_target
# checkouts), no committed binaries. Each must score 10.
#
# Why a gate: most workflow and install-script edits here are AI-written, and a
# new step that widens a token or installs by name reads fine in review. The
# public score (scorecard.dev) would only show it weeks later, if anyone looked.
#
# Standard tool, not a home-made lint: this is the `scorecard` CLI itself, in
# --local mode (no GitHub API, no network). Its API-side checks (branch
# protection, code review, signed releases) cannot run offline, and
# Vulnerabilities needs the OSV database - Renovate's osvVulnerabilityAlerts
# covers that one.
#
# It reads a copy of the TRACKED files only, so build/ and node_modules/ (real
# binaries, untracked) don't count against Binary-Artifacts.
#
# Requires: scorecard (./tools/install_deps.sh scorecard), python3, git.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMP="$(mktemp -d)"
REPORT="$(mktemp)"
trap 'rm -rf "$TMP" "$REPORT"' EXIT

cd "$ROOT"
git ls-files -z | tar --null -T - --ignore-failed-read -cf - 2>/dev/null | tar -xf - -C "$TMP"

scorecard --local="$TMP" --format=json --show-details \
    --checks=Binary-Artifacts,Dangerous-Workflow,Pinned-Dependencies,Token-Permissions \
    > "$REPORT"

python3 - "$REPORT" <<'PY'
import json, sys
report = json.load(open(sys.argv[1]))
failed = False
for check in report["checks"]:
    ok = check["score"] == 10
    print(f"{'ok  ' if ok else 'FAIL'}  {check['name']}: {check['score']}/10 - {check['reason']}")
    if not ok:
        failed = True
        for line in check.get("details") or []:
            if line.startswith("Warn"):
                print(f"        {line}")
sys.exit(1 if failed else 0)
PY
