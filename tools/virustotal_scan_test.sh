#!/usr/bin/env bash
# ============================================================================
# tools/virustotal_scan_test.sh - virustotal_scan.sh really spaces its requests.
#
# WHAT IT PINS. The free VirusTotal key allows 4 requests a minute and 500 a
# day, so every request in virustotal_scan.sh waits REQ_GAP seconds after the
# one before. The 1.36.0 release run uploaded all six files and then got
# "QuotaExceeded" on every verdict: pace() ran inside $( ), in a subshell, so
# the time of the last request never reached the main shell and no request
# ever waited. The poll loop asked about the first file nonstop for minutes
# and spent the day's quota, and the release notes shipped without their
# VirusTotal table. Nothing failed, because the script is built never to block
# a release - which is also why only a test can see this.
#
# HOW. A fake `curl` first on PATH answers like the API (an upload id, then a
# completed analysis) and logs when each call arrives. pace() counts in whole
# seconds, so a gap of N can come out as anything above N-1: with VT_REQ_GAP=2
# every gap must be at least 1 s (the real 16 s keeps 15 s, still 4 a minute).
# Before the fix every gap was ~15 ms.
# It also checks the notes row each file gets, so a fix that broke parsing
# cannot pass by sending fewer requests. Needs bash and jq; ~6 s.
# ============================================================================
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/bin"
cat > "$WORK/bin/curl" <<'FAKE'
#!/usr/bin/env bash
date +%s.%N >> "$VT_FAKE_LOG"
for a in "$@"; do
    case "$a" in
        file=@*) echo '{"data":{"id":"an-1"}}'; exit 0 ;;
    esac
done
echo '{"data":{"attributes":{"status":"completed","stats":{"malicious":0,"suspicious":0,"undetected":70,"harmless":0},"results":{}}}}'
FAKE
chmod +x "$WORK/bin/curl"

echo one > "$WORK/a.bin"
echo two > "$WORK/b.bin"
export VT_FAKE_LOG="$WORK/calls.log"

PATH="$WORK/bin:$PATH" VT_API_KEY=test VT_REQ_GAP=2 GITHUB_STEP_SUMMARY=/dev/null \
    "$HERE/virustotal_scan.sh" "$WORK/out.md" "$WORK/a.bin" "$WORK/b.bin" > "$WORK/stdout.txt"

fail=0
calls=$(wc -l < "$VT_FAKE_LOG")
if [[ $calls -ne 4 ]]; then
    echo "FAIL: expected 4 requests (2 uploads + 2 lookups), saw $calls"; fail=1
fi
# Each gap between consecutive requests, in ms; GAP-1 s is the floor (above).
short=$(awk 'NR > 1 { gap = ($1 - prev) * 1000; if (gap < 1000) printf "%d ", gap } { prev = $1 }' "$VT_FAKE_LOG")
if [[ -n "$short" ]]; then
    echo "FAIL: requests not spaced by VT_REQ_GAP=2s; gaps under 1 s (ms): $short"; fail=1
fi
for f in a.bin b.bin; do
    if ! grep -q "^| \`$f\` | \[Scan report\](https://www.virustotal.com/gui/file/" "$WORK/out.md"; then
        echo "FAIL: no notes row for $f"; fail=1
    fi
done

if [[ $fail -ne 0 ]]; then
    echo "--- out.md"; cat "$WORK/out.md"
    exit 1
fi
echo "PASS: $calls requests, each at least 1 s apart (VT_REQ_GAP=2); both files reported"
