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

out=$repo/out/$arch
for b in sensord gatewayd diagd; do
  [[ -x $out/$b ]] || die "$out/$b not found: run 'make ARCH=$arch' first"
done

prepend "$snippets/system_files.custom" "[perms=755] bin/sensord=$out/sensord
[perms=755] bin/gatewayd=$out/gatewayd
[perms=755] bin/diagd=$out/diagd
[perms=644] etc/gatewayd.conf = {
# DEMO: planted problem, a credential baked into the image
port=8080
admin_password=Gw-Admin-2026!
}"
prepend "$snippets/post_start.custom" 'echo "---> Starting sensord"
/system/bin/sensord &
waitfor /dev/sensor/temp 5
echo "---> Starting gatewayd"
/system/bin/gatewayd &
echo "---> Starting diagd"
/system/bin/diagd &'

echo "Building image in $project ..."
"$repo/scripts/build-image.sh" "$project" >/dev/null
echo "Image ready: sensord (/dev/sensor/temp) and gatewayd (port 8080) start at boot."
