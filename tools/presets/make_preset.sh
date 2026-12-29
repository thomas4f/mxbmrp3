#!/usr/bin/env bash
# ============================================================================
# tools/presets/make_preset.sh
# Turn a player's settings file into a shipped layout preset:
#
#   tools/presets/make_preset.sh <mxbmrp3_settings.ini> <id> "<Name>"
#
# writes mxbmrp3_data/presets/<id>/preset.ini. The PLUGIN does the work, not this
# script: the settings file is loaded into the real DLL under Wine (so every
# format migration runs on it) and written back out by the same code that keeps
# a player's own layout as "My layout" (SettingsManager::buildPresetText) - only
# what differs from this build's defaults, plus the place, size and on/off of
# every HUD that shows. One setup for every session: the file's Practice profile
# is copied to the others first (Auto-switch ships off, so it is the one most
# players see). It rides on preset_test.cpp's last case, which reads the
# three MXBMRP3_PRESET_* variables below; see that file and
# core/settings_presets.cpp.
#
# Re-run it after a settings-format change (SETTINGS_VERSION) to restamp the
# presets: preset_test fails while a shipped preset carries an older version.
# Requires what run_tests.sh does (mingw-w64, wine).
# ============================================================================
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${HERE}/../.." && pwd)"

if [ "$#" -ne 3 ]; then
    echo "usage: $0 <settings.ini> <id> <Name>" >&2
    exit 2
fi
src="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
id="$2"
name="$3"
case "${id}" in
    *[!a-z0-9_-]*|"") echo "id must be lowercase letters, digits, - or _" >&2; exit 2 ;;
esac
out="${ROOT}/mxbmrp3_data/presets/${id}/preset.ini"
mkdir -p "$(dirname "${out}")"
rm -f "${out}.new"

# Wine maps the unix root to Z:.
export MXBMRP3_PRESET_FROM="Z:${src}"
export MXBMRP3_PRESET_OUT="Z:${out}.new"
export MXBMRP3_PRESET_NAME="${name}"
"${ROOT}/tests/integration/run_tests.sh" preset >/dev/null 2>&1 || true

[ -s "${out}.new" ] || { echo "no preset written (run tests/integration/run_tests.sh preset to see why)" >&2; exit 1; }
mv "${out}.new" "${out}"
echo "wrote ${out}"
