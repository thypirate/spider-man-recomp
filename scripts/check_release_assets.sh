#!/usr/bin/env bash
# Check a folder of release assets: only build kits, each matching its .sha256, none holding a built game, disc, BIOS,
# save, generated content, or a picture, sound or video that is not on the allow list, and each holding its required
# files (the Windows kit: the setup launcher SpiderMan.exe).
#
#   scripts/check_release_assets.sh DIR            a folder of kits and their .sha256 files
#   scripts/check_release_assets.sh --stage DIR    a staged kit tree (scripts/package_source_kit.sh)
#
# The rules are shared with the other ports: port-common/kit/check_release_assets.py. Needs the port-common submodule and
# Python 3.9+. .github/workflows/check-release.yml runs it on a published release's downloads. Works offline.
set -euo pipefail
MODE=assets
if [[ "${1:-}" == --stage ]]; then MODE=stage; shift; fi
DIR="${1:?usage: scripts/check_release_assets.sh [--stage] DIR}"
CHECK="$(cd "$(dirname "$0")/.." && pwd)/port-common/kit/check_release_assets.py"
[[ -f "${CHECK}" ]] || { echo "::error::no ${CHECK} (git submodule update --init port-common)" >&2; exit 1; }
for py in python3 python py; do
  if "${py}" -I -B -c 'import sys; sys.exit(sys.version_info < (3, 9))' 2>/dev/null; then
    exec "${py}" -I -B "${CHECK}" "${MODE}" "${DIR}" SpiderMan_Recompiled SpiderMan.exe .decompbuddy.json
  fi
done
echo "::error::the kit check needs Python 3.9+" >&2
exit 1
