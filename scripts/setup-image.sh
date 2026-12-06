#!/usr/bin/env bash
# Add the sensor gateway to a mkqnximage project, then rebuild it.
#
#   scripts/setup-image.sh <image-project> [arch]     # arch: x86_64 (default) or aarch64le
#   scripts/setup-image.sh --clean <image-project>
#
# Writes a marked block at the top of the project's local/snippets files, so it
# runs before anything else added later (such as the boot-test hooks), and can
# be replaced or removed without touching other content.
set -euo pipefail

BEGIN='# >>> qnx-sensor-gateway: managed by scripts/setup-image.sh, do not edit'
END='# <<< qnx-sensor-gateway'

die() { echo "error: $*" >&2; exit 2; }

clean=0
if [[ ${1:-} == --clean ]]; then clean=1; shift; fi
[[ $# -ge 1 ]] || die "usage: $0 [--clean] <image-project> [arch]"
project=$(cd "$1" && pwd) || die "no such project: $1"
arch=${2:-x86_64}
repo=$(cd "$(dirname "$0")/.." && pwd)
snippets=$project/local/snippets
mkdir -p "$snippets"

strip() {
  [[ -f $1 ]] || : > "$1"
  sed -i "\|^${BEGIN}\$|,\|^${END}\$|d" "$1"
}

prepend() {  # prepend FILE CONTENT
  local tmp
  tmp=$(mktemp)
  { printf '%s\n' "$BEGIN" "$2" "$END"; cat "$1"; } > "$tmp"
  mv "$tmp" "$1"
}

strip "$snippets/system_files.custom"
strip "$snippets/post_start.custom"
if (( clean )); then
  echo "Removed qnx-sensor-gateway from $project (rebuild the image to drop it)."
  exit 0
fi

bin=$repo/out/$arch/sensord
[[ -x $bin ]] || die "$bin not found: run 'make ARCH=$arch' first"

prepend "$snippets/system_files.custom" "[perms=755] bin/sensord=$bin"
prepend "$snippets/post_start.custom" 'echo "---> Starting sensord"
/system/bin/sensord &
waitfor /dev/sensor/temp 5'

echo "Building image in $project ..."
(cd "$project" && mkqnximage --build >/dev/null)
echo "Image ready: sensord starts at boot and serves /dev/sensor/temp."
